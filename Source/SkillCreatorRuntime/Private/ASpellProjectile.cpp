#include "ASpellProjectile.h"
#include "DiagLog.h"
#include "UEffectPlayer.h"
#include "EffectIds.h"
#include "ProjectileSplit.h"
#include "ProjectilePatterns.h"
#include "AVoxelWorldActor.h"
#include "ASkillCreatorCharacter.h"
#include "ABeastCharacter.h"
#include "ICombatant.h"
#include "UCombatantRegistrySubsystem.h"
#include "FCombatResolver.h"
#include "USpecialStatusComponent.h"
#include "AMirrorImageActor.h"
#include "WorldScale.h"
#include "GameFramework/PlayerController.h"
#include "TileWorld3D.h"
#include "MaterialType.h"

ASpellProjectile::ASpellProjectile()
{
    // ABaseProjectile constructor 已設 PrimaryActorTick.bCanEverTick = true
}

void ASpellProjectile::Init(FGridPos InOrigin, FVector InDir, AVoxelWorldActor* InVoxelWorld)
{
    InitBase(InOrigin, InDir, InVoxelWorld);
    UEffectPlayer::PlayAttached(this, FName(EffectId::ProjBolt), GetRootComponent());   // 特效：飛行中的能量彈（2027-01-02；沒素材略過）
}

void ASpellProjectile::OnTileEntered(FGridPos NewTile)
{
    // 敵人投射物：命中玩家 tile → 走 B-3 物理傷害管線（含 S-4 彈反）
    if (PlayerTarget.IsValid() && PlayerTarget->IsAlive()
        && PlayerTarget->OccupiesTile(NewTile))   // 身體方盒（原本只認中心那 1 個 tile）
    {
        if (TryDeflect(PlayerTarget.Get(), /*bFlipOwner=*/false))   // 偏折護盾：彈開，不造成傷害（彈回去的不會再打玩家）
        {
            PlayerTarget.Reset();
            OnHitPlayer = nullptr;
            SC_EXIT(SpellExit, "ASpellProjectile::OnTileEntered", "TryDeflect_PlayerTarget_Get_bFlipOwner_false");
            return;
        }
        if (OnHitPlayer)   // NPC 技能：由發射者決定怎麼打（元素／能量傷害管線）
        {
            { FDamageSourceScope Scope(FName(TEXT("projectile"))); OnHitPlayer(PlayerTarget.Get(), NewTile); }
            Destroy();
            SC_EXIT(SpellExit, "ASpellProjectile::OnTileEntered", "OnHitPlayer");
            return;
        }
        // C-2: 傳 OriginEnemy（投射物發射者）而非 this，S-4 彈反才能凍結正確目標
        // 發射者的攻擊力懲罰與身上元素（虛弱、恐懼、克制）
        FAttackerInfo ProjAtkInfo;
        if (ABeastCharacter* Origin = OriginEnemy.Get())
            ProjAtkInfo = FCombatResolver::MakeAttackerInfo(*Origin);
        ProjAtkInfo.Hit = FDamageHitLocation::AtPoint(FVector(NewTile.X, NewTile.Y, NewTile.Z));   // 投射物進入的 tile＝命中點（身體部位；2026-12-26）
        const FAttackerInfo* ProjAtkInfoPtr = &ProjAtkInfo;   // 沒有發射者時是預設值（效果等同 nullptr）
        PlayerTarget->TakePhysicalDamage(BaseDamage,
            bUseAttackerStats ? &AttackerStats : nullptr,
            OriginEnemy.Get(),
            ProjAtkInfoPtr);
        Destroy();
        return;
    }

    // 玩家技能：透過 UCombatantRegistrySubsystem 找 IsHostile 目標
    if (UWorld* W = GetWorld())
    {
        // 鏡像假身：打到就消失（不打自己的假身），投射物用掉
        if (AMirrorImageActor::DestroyInRadius(W, GetActorLocation(), WorldScale::Units(0.5f) * WorldScale::TileSizeCm,   /* 0.5 格（原 3 tile＝19 cm） */ GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr) > 0)
        {
            Destroy();
            SC_EXIT(SpellExit, "ASpellProjectile::OnTileEntered", "AMirrorImageActor_DestroyInRadius_W_GetActorLocation_Wor");
            return;
        }
        if (UCombatantRegistrySubsystem* Reg = W->GetSubsystem<UCombatantRegistrySubsystem>())
        {
            ICombatant* CasterC = CasterActor.IsValid() ? Reg->FindByActor(CasterActor.Get()) : nullptr;
            if (ICombatant* Hit = CasterC ? Reg->FindHostileToAt(NewTile, *CasterC) : Reg->FindHostileAt(NewTile))
            {
                AActor* HitActor = Hit->AsActor();
                if (HitActor && PiercedActors.Contains(HitActor)) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::OnTileEntered", false, "HitActor_PiercedActors_Contains_HitActor", TEXT("")); return; }
                if (IsGhost() && LockedTarget.IsValid() && HitActor != LockedTarget.Get()) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::OnTileEntered", false, "IsGhost_LockedTarget_IsValid_HitActor_LockedTarget_Get", TEXT("")); return; }
                if (TryDeflect(Hit, /*bFlipOwner=*/true)) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::OnTileEntered", false, "TryDeflect_Hit_bFlipOwner_true", TEXT("")); return; }
                if (OnHitEnemy) { FDamageSourceScope Scope(FName(TEXT("projectile"))); OnHitEnemy(Hit, NewTile); }
                if (PierceRemaining > 0)
                {
                    --PierceRemaining;
                    if (HitActor) PiercedActors.Add(HitActor);
                    SC_EXIT(SpellExit, "ASpellProjectile::OnTileEntered", "PierceRemaining_0");
                    return;   // 穿過去繼續飛
                }
                UEffectPlayer::PlayAt(this, FName(EffectId::ProjHitBurst), GetActorLocation());   // 特效：命中爆點（2027-01-02）
                if (OnEnded) OnEnded(Hit, NewTile);   // 〔等待命中〕：消失之前通知定義圖騰繼續
                Destroy();
                SC_EXIT(SpellExit, "ASpellProjectile::OnTileEntered", "ICombatant_Hit_CasterC_Reg_FindHostileToAt_NewTile_Caste");
                return;
            }
            // 反彈：撞上非敵對、非施法者的實體（中立 NPC、路人…）就彈回去
            if (BouncesRemaining > 0 && CasterC)
            {
                ICombatant* Other = Reg->FindAnyAt(NewTile, CasterC);
                if (Other && Other->IsAlive() && Other->AsActor() != CasterActor.Get())
                {
                    BounceOffEntity();
                    SC_EXIT(SpellExit, "ASpellProjectile::OnTileEntered", "Other_Other_IsAlive_Other_AsActor_CasterActor_Get");
                    return;
                }
            }
        }
    }
}

bool ASpellProjectile::IsSolidTile(const FGridPos& P) const
{
    if (!VoxelWorld) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::IsSolidTile", false, "VoxelWorld", TEXT("")); return false; }
    FTileWorld3D* TW = VoxelWorld->GetTileWorld();
    return TW && TW->GetTile(P.X, P.Y, P.Z) != EMaterialType::Air;
}

void ASpellProjectile::OnHitSolidTile(FGridPos TilePos)
{
    if (IsGhost()) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::OnHitSolidTile", false, "IsGhost", TEXT("")); return; }
    if (BouncesRemaining > 0 && BounceOffSolid(TilePos))
    {
        --BouncesRemaining;
        ResetPathAnchor();   // 反彈後繼續用同一種路徑走
        SC_EXIT(SpellExit, "ASpellProjectile::OnHitSolidTile", "BouncesRemaining_0_BounceOffSolid_TilePos");
        return;
    }
    UEffectPlayer::PlayAt(this, FName(EffectId::ProjHitBurst), GetActorLocation());   // 特效：撞地形的爆點（2027-01-02）
    if (OnHitTerrain) OnHitTerrain(TilePos);   // 命中地形：交接元素與爆破請求（2027-01-02）
    if (OnEnded) OnEnded(nullptr, TilePos);   // 落地也算「命中」（沒有對象）
    Destroy();
}

TArray<ASpellProjectile*> ASpellProjectile::SplitInto(int32 N)
{
    TArray<ASpellProjectile*> Out;
    UWorld* W = GetWorld();
    if (!W || !VoxelWorld) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::SplitInto", false, "W_VoxelWorld", TEXT("")); return Out; }
    const int32 Pieces = ProjectileSplit::ClampPieces(float(N));
    const int32 Remain = FMath::Max(1, MaxRange - TilesTravelled);   // 剩餘飛行距離
    for (const FVector& Dir : ProjectileSplit::Directions(TileDir, Pieces))
    {
        ASpellProjectile* C = W->SpawnActor<ASpellProjectile>();
        if (!C) { SC_EXIT(SpellExit, "ASpellProjectile::SplitInto", "C"); continue; }
        C->Init(CurrentPos, Dir, VoxelWorld);
        C->BaseDamage       = BaseDamage;
        C->MaxRange         = Remain;
        C->MoveInterval     = MoveInterval;
        C->PierceRemaining  = PierceRemaining;
        C->BouncesRemaining = BouncesRemaining;
        C->HomingStrength   = HomingStrength;
        C->CasterActor      = CasterActor;
        C->HomingLevel      = HomingLevel;   // 追蹤、路徑、加速也一起繼承
        C->LockedTarget     = LockedTarget;
        C->PathName         = PathName;
        C->PathSeed         = PathSeed;
        if (SpeedMul != 1.f) C->ApplySpeedPercent((SpeedMul - 1.f) * 100.f);
        C->HitFactory       = HitFactory;
        C->Generation       = Generation + 1;
        C->DamageScale      = ProjectileSplit::DamageEach(DamageScale, Pieces);   // 總傷害不變
        if (C->HitFactory) C->OnHitEnemy = C->HitFactory(C->DamageScale);
        Out.Add(C);
    }
    Destroy();
    return Out;
}

// 撞上實心 tile：這一步有變動的軸裡，單獨走那一軸就會撞牆的，把那一軸的方向反過來（平面反射）；
// 斜角（單軸都不撞、合起來才撞）就整個反向。反彈後從目前所在的 tile 重新出發。
bool ASpellProjectile::BounceOffSolid(const FGridPos& HitTile)
{
    const int32 Delta[3] = { HitTile.X - CurrentPos.X, HitTile.Y - CurrentPos.Y, HitTile.Z - CurrentPos.Z };
    bool bFlip[3] = { false, false, false };
    bool bAny = false;
    for (int32 A = 0; A < 3; ++A)
    {
        if (Delta[A] == 0) { SC_EXIT(SpellExit, "ASpellProjectile::BounceOffSolid", "Delta_A_0"); continue; }
        FGridPos Probe = CurrentPos;
        if (A == 0) Probe.X = HitTile.X; else if (A == 1) Probe.Y = HitTile.Y; else Probe.Z = HitTile.Z;
        if (IsSolidTile(Probe)) { bFlip[A] = true; bAny = true; }
    }
    if (!bAny)
        for (int32 A = 0; A < 3; ++A) if (Delta[A] != 0) { bFlip[A] = true; bAny = true; }
    if (!bAny) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::BounceOffSolid", false, "bAny", TEXT("")); return false; }
    if (bFlip[0]) TileDir.X = -TileDir.X;
    if (bFlip[1]) TileDir.Y = -TileDir.Y;
    if (bFlip[2]) TileDir.Z = -TileDir.Z;
    FloatPos = FVector((float)CurrentPos.X, (float)CurrentPos.Y, (float)CurrentPos.Z);
    ++TilesTravelled;   // 反彈也算飛行距離，射程到了照樣消失（也避免卡在縫裡無限彈）
    return true;
}

// 撞上實體：把行進方向最大的那一軸反過來
bool ASpellProjectile::TryDeflect(ICombatant* Target, bool bFlipOwner)
{
    if (!Target) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::TryDeflect", false, "Target", TEXT("")); return false; }
    USpecialStatusComponent* SS = Target->GetSpecialStatusComp();
    AActor* TA = Target->AsActor();
    if (!SS || !TA || !(SS->bDeflects || SS->bReflectsProjectiles)) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::TryDeflect", false, "SS_TA_SS_bDeflects_SS_bReflectsProjectiles", TEXT("")); return false; }
    if (!SS->bReflectsProjectiles)   // 反射攻擊（投射物）任何方向都彈回去；偏折護盾只管正前方 120°（半角 60°）：用世界座標的水平向量判斷
    {
        FVector Fwd = TA->GetActorForwardVector(); Fwd.Z = 0.f; Fwd = Fwd.GetSafeNormal();
        FVector ToProj = GetActorLocation() - TA->GetActorLocation(); ToProj.Z = 0.f; ToProj = ToProj.GetSafeNormal();
        if (FVector::DotProduct(Fwd, ToProj) < 0.5f) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::TryDeflect", false, "FVector_DotProduct_Fwd_ToProj_0_5f", TEXT("")); return false; }
    }
    TileDir = -TileDir;   // 反射方向
    FloatPos = FVector((float)CurrentPos.X, (float)CurrentPos.Y, (float)CurrentPos.Z);
    bMoveCancelled = true;
    if (bFlipOwner) CasterActor = TA;
    return true;
}

void ASpellProjectile::BounceOffEntity()
{
    ResetPathAnchor();   // 反彈後繼續用同一種路徑走

    --BouncesRemaining;
    const float AX = FMath::Abs(TileDir.X), AY = FMath::Abs(TileDir.Y), AZ = FMath::Abs(TileDir.Z);
    if (AX >= AY && AX >= AZ) TileDir.X = -TileDir.X;
    else if (AY >= AZ)        TileDir.Y = -TileDir.Y;
    else                      TileDir.Z = -TileDir.Z;
    FloatPos = FVector((float)CurrentPos.X, (float)CurrentPos.Y, (float)CurrentPos.Z);
    bMoveCancelled = true;
}

// 追蹤：每 0.1 秒找一次最近的敵對實體（8 格內），每走一格把方向往目標偏一點
bool ASpellProjectile::StepLegacyHoming()
{
    if (HomingStrength <= 0.f) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::StepLegacyHoming", false, "HomingStrength_0_f", TEXT("")); return false; }
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Reg) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::StepLegacyHoming", false, "Reg", TEXT("")); return false; }
    ICombatant* CasterC = CasterActor.IsValid() ? Reg->FindByActor(CasterActor.Get()) : nullptr;
    RetargetTimer -= MoveInterval;
    if (!HomingTarget.IsValid() || RetargetTimer <= 0.f)
    {
        RetargetTimer = 0.1f;
        const float R = WorldScale::Units(8.f);   // 【我補的】偵測範圍 8 格
        float BestSq = R * R;
        AActor* Best = nullptr;
        const TArray<ICombatant*> Cands = CasterC ? Reg->GetAllHostileTo(*CasterC) : Reg->GetAllHostile();
        for (ICombatant* C : Cands)
        {
            if (!C || !C->IsAlive() || !C->AsActor()) { SC_EXIT(SpellExit, "ASpellProjectile::StepLegacyHoming", "C_C_IsAlive_C_AsActor"); continue; }
            if (PiercedActors.Contains(C->AsActor())) { SC_EXIT(SpellExit, "ASpellProjectile::StepLegacyHoming", "PiercedActors_Contains_C_AsActor"); continue; }
            const FGridPos P = C->GetPosition();
            const float Sq = FVector::DistSquared(FloatPos, FVector((float)P.X, (float)P.Y, (float)P.Z));
            if (Sq < BestSq) { BestSq = Sq; Best = C->AsActor(); }
        }
        HomingTarget = Best;
    }
    ICombatant* T = HomingTarget.IsValid() ? Reg->FindByActor(HomingTarget.Get()) : nullptr;
    if (!T || !T->IsAlive()) { SC_EXIT(SpellExit, "ASpellProjectile::StepLegacyHoming", "T_T_IsAlive"); HomingTarget.Reset(); return false; }
    const FGridPos P = T->GetPosition();
    const FVector To = FVector((float)P.X, (float)P.Y, (float)P.Z) - FloatPos;
    if (To.SizeSquared() < 1.f) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::StepLegacyHoming", false, "To_SizeSquared_1_f", TEXT("")); return true; }
    const float Turn = 1.f - FMath::Exp(-HomingStrength * 2.f * MoveInterval);
    TileDir = (TileDir + (To.GetSafeNormal() - TileDir) * Turn).GetSafeNormal();
    return true;
}

void ASpellProjectile::OnBeforeStep()
{
    if (IsGhost())
    {
        GhostAge += MoveInterval;
        if (GhostAge > 60.f) { SC_EXIT(SpellExit, "ASpellProjectile::OnBeforeStep", "GhostAge_60_f"); Destroy(); return; }
    }
    bool bSteering = false;
    if (!HomingLevel.IsNone()) bSteering = StepLevelHoming();
    else if (HomingStrength > 0.f) bSteering = StepLegacyHoming();
    if (bSteering) { SC_EXIT(SpellExit, "ASpellProjectile::OnBeforeStep", "bSteering"); bPathInit = false; return; }
    TickPath();
}

bool ASpellProjectile::IsGhost() const
{
    return !HomingLevel.IsNone() && ProjectilePatterns::HomingOf(HomingLevel).bIgnoreEverything;
}

bool ASpellProjectile::StepLevelHoming()
{
    const ProjectilePatterns::FHoming H = ProjectilePatterns::HomingOf(HomingLevel);
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Reg) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::StepLevelHoming", false, "Reg", TEXT("")); return false; }
    ICombatant* CasterC = CasterActor.IsValid() ? Reg->FindByActor(CasterActor.Get()) : nullptr;
    ICombatant* T = nullptr;
    if (H.bLockAtCast && LockedTarget.IsValid())
    {
        ICombatant* C = Reg->FindByActor(LockedTarget.Get());
        if (C && C->IsAlive()) T = C;
    }
    if (!T)
    {
        const float R = WorldScale::Units(H.DetectUnits);   // 小追蹤 6 格；長期、絕對鎖定的目標死了就找 20 格內最近的敵方單位
        float BestSq = R * R;
        const TArray<ICombatant*> Cands = CasterC ? Reg->GetAllHostileTo(*CasterC) : Reg->GetAllHostile();
        for (ICombatant* C : Cands)
        {
            if (!C || !C->IsAlive() || !C->AsActor()) { SC_EXIT(SpellExit, "ASpellProjectile::StepLevelHoming", "C_C_IsAlive_C_AsActor"); continue; }
            if (PiercedActors.Contains(C->AsActor())) { SC_EXIT(SpellExit, "ASpellProjectile::StepLevelHoming", "PiercedActors_Contains_C_AsActor"); continue; }
            const FGridPos P = C->GetPosition();
            const float Sq = FVector::DistSquared(FloatPos, FVector((float)P.X, (float)P.Y, (float)P.Z));
            if (Sq < BestSq) { BestSq = Sq; T = C; }
        }
        if (T && H.bLockAtCast) LockedTarget = T->AsActor();
    }
    if (!T) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::StepLevelHoming", false, "T", TEXT("")); return false; }
    const FGridPos P = T->GetPosition();
    const FVector ToN = (FVector((float)P.X, (float)P.Y, (float)P.Z) - FloatPos).GetSafeNormal();
    if (ToN.IsNearlyZero()) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::StepLevelHoming", false, "ToN_IsNearlyZero", TEXT("")); return true; }
    const float Angle = FMath::Acos(FMath::Clamp(FVector::DotProduct(TileDir, ToN), -1.f, 1.f));
    const float Step = FMath::DegreesToRadians(H.TurnDegPerSec) * MoveInterval;
    if (Angle <= Step) { SC_EXIT(SpellExit, "ASpellProjectile::StepLevelHoming", "Angle_Step"); TileDir = ToN; return true; }
    FVector Axis = FVector::CrossProduct(TileDir, ToN);
    if (Axis.SizeSquared() < 1e-6f) Axis = FVector::CrossProduct(TileDir, FVector(0, 1, 0));
    TileDir = TileDir.RotateAngleAxisRad(Step, Axis.GetSafeNormal()).GetSafeNormal();
    return true;
}

void ASpellProjectile::TickPath()
{
    if (PathName.IsNone()) { SC_DECISION_CHANGE(SpellExit, "ASpellProjectile::TickPath", false, "PathName_IsNone", TEXT("")); return; }
    if (!bPathInit)
    {
        PathAnchor = FloatPos; PathDir = TileDir; PathStartTiles = TilesTravelled; bPathInit = true;
    }
    const float G = float(WorldScale::GrainCurrent);
    const float DistTiles = float(TilesTravelled - PathStartTiles + 1);   // 這一步走完後的距離
    const float DistUnits = DistTiles / G;
    const ProjectilePatterns::FBasis B = ProjectilePatterns::TileBasisOf(PathDir);
    const float Eff = ProjectilePatterns::EffectiveForward(PathName, DistUnits);
    const FVector Off = ProjectilePatterns::PathOffset(PathName, B, DistUnits, DistTiles * MoveInterval, PathSeed) * G;
    const FVector Desired = PathAnchor + PathDir.GetSafeNormal() * (Eff * G) + Off;
    FloatPos = Desired - TileDir;   // 基底接著會 += TileDir，所以先減掉
}

void ASpellProjectile::ApplySpeedPercent(float Percent)
{
    if (BaseMoveInterval <= 0.f) BaseMoveInterval = MoveInterval;
    SpeedMul = ProjectilePatterns::AccelerateMul(SpeedMul, Percent);
    MoveInterval = BaseMoveInterval / FMath::Max(0.01f, SpeedMul);
}

void ASpellProjectile::RotateDir(TCHAR Axis, float Degrees)
{
    TileDir = ProjectilePatterns::RotateDirection(TileDir, Axis, Degrees).GetSafeNormal();
    ResetPathAnchor();
}

void ASpellProjectile::PhaseJump(float Units)
{
    FloatPos += TileDir * (Units * float(WorldScale::GrainCurrent));
    CurrentPos = FGridPos(FMath::RoundToInt(FloatPos.X), FMath::RoundToInt(FloatPos.Y), FMath::RoundToInt(FloatPos.Z));
    for (int32 i = 0; i < 64 && IsSolidTile(CurrentPos); ++i)   // 落在實心裡：往前推到第一個空位
    {
        FloatPos += TileDir;
        CurrentPos = FGridPos(FMath::RoundToInt(FloatPos.X), FMath::RoundToInt(FloatPos.Y), FMath::RoundToInt(FloatPos.Z));
    }
    SetActorLocation(FloatPos);
    ResetPathAnchor();
}
