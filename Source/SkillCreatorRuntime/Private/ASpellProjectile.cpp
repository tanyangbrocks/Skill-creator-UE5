#include "ASpellProjectile.h"
#include "ProjectileSplit.h"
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
            return;
        }
        if (OnHitPlayer)   // NPC 技能：由發射者決定怎麼打（元素／能量傷害管線）
        {
            OnHitPlayer(PlayerTarget.Get(), NewTile);
            Destroy();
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
            return;
        }
        if (UCombatantRegistrySubsystem* Reg = W->GetSubsystem<UCombatantRegistrySubsystem>())
        {
            ICombatant* CasterC = CasterActor.IsValid() ? Reg->FindByActor(CasterActor.Get()) : nullptr;
            if (ICombatant* Hit = CasterC ? Reg->FindHostileToAt(NewTile, *CasterC) : Reg->FindHostileAt(NewTile))
            {
                AActor* HitActor = Hit->AsActor();
                if (HitActor && PiercedActors.Contains(HitActor)) return;   // 已穿過的敵人，身體還沒離開
                if (TryDeflect(Hit, /*bFlipOwner=*/true)) return;            // 偏折護盾：彈回去，不造成傷害
                if (OnHitEnemy) OnHitEnemy(Hit, NewTile);
                if (PierceRemaining > 0)
                {
                    --PierceRemaining;
                    if (HitActor) PiercedActors.Add(HitActor);
                    return;   // 穿過去繼續飛
                }
                if (OnEnded) OnEnded(Hit, NewTile);   // 〔等待命中〕：消失之前通知定義圖騰繼續
                Destroy();
                return;
            }
            // 反彈：撞上非敵對、非施法者的實體（中立 NPC、路人…）就彈回去
            if (BouncesRemaining > 0 && CasterC)
            {
                ICombatant* Other = Reg->FindAnyAt(NewTile, CasterC);
                if (Other && Other->IsAlive() && Other->AsActor() != CasterActor.Get())
                {
                    BounceOffEntity();
                    return;
                }
            }
        }
    }
}

bool ASpellProjectile::IsSolidTile(const FGridPos& P) const
{
    if (!VoxelWorld) return false;
    FTileWorld3D* TW = VoxelWorld->GetTileWorld();
    return TW && TW->GetTile(P.X, P.Y, P.Z) != EMaterialType::Air;
}

void ASpellProjectile::OnHitSolidTile(FGridPos TilePos)
{
    if (BouncesRemaining > 0 && BounceOffSolid(TilePos))
    {
        --BouncesRemaining;
        return;
    }
    if (OnEnded) OnEnded(nullptr, TilePos);   // 落地也算「命中」（沒有對象）
    Destroy();
}

TArray<ASpellProjectile*> ASpellProjectile::SplitInto(int32 N)
{
    TArray<ASpellProjectile*> Out;
    UWorld* W = GetWorld();
    if (!W || !VoxelWorld) return Out;
    const int32 Pieces = ProjectileSplit::ClampPieces(float(N));
    const int32 Remain = FMath::Max(1, MaxRange - TilesTravelled);   // 剩餘飛行距離
    for (const FVector& Dir : ProjectileSplit::Directions(TileDir, Pieces))
    {
        ASpellProjectile* C = W->SpawnActor<ASpellProjectile>();
        if (!C) continue;
        C->Init(CurrentPos, Dir, VoxelWorld);
        C->BaseDamage       = BaseDamage;
        C->MaxRange         = Remain;
        C->MoveInterval     = MoveInterval;
        C->PierceRemaining  = PierceRemaining;
        C->BouncesRemaining = BouncesRemaining;
        C->HomingStrength   = HomingStrength;
        C->CasterActor      = CasterActor;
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
        if (Delta[A] == 0) continue;
        FGridPos Probe = CurrentPos;
        if (A == 0) Probe.X = HitTile.X; else if (A == 1) Probe.Y = HitTile.Y; else Probe.Z = HitTile.Z;
        if (IsSolidTile(Probe)) { bFlip[A] = true; bAny = true; }
    }
    if (!bAny)
        for (int32 A = 0; A < 3; ++A) if (Delta[A] != 0) { bFlip[A] = true; bAny = true; }
    if (!bAny) return false;   // 沒位移卻撞上（不該發生）：照一般撞牆處理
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
    if (!Target) return false;
    USpecialStatusComponent* SS = Target->GetSpecialStatusComp();
    AActor* TA = Target->AsActor();
    if (!SS || !TA || !(SS->bDeflects || SS->bReflectsProjectiles)) return false;
    if (!SS->bReflectsProjectiles)   // 反射攻擊（投射物）任何方向都彈回去；偏折護盾只管正前方 120°（半角 60°）：用世界座標的水平向量判斷
    {
        FVector Fwd = TA->GetActorForwardVector(); Fwd.Z = 0.f; Fwd = Fwd.GetSafeNormal();
        FVector ToProj = GetActorLocation() - TA->GetActorLocation(); ToProj.Z = 0.f; ToProj = ToProj.GetSafeNormal();
        if (FVector::DotProduct(Fwd, ToProj) < 0.5f) return false;
    }
    TileDir = -TileDir;   // 反射方向
    FloatPos = FVector((float)CurrentPos.X, (float)CurrentPos.Y, (float)CurrentPos.Z);
    bMoveCancelled = true;
    if (bFlipOwner) CasterActor = TA;
    return true;
}

void ASpellProjectile::BounceOffEntity()
{
    --BouncesRemaining;
    const float AX = FMath::Abs(TileDir.X), AY = FMath::Abs(TileDir.Y), AZ = FMath::Abs(TileDir.Z);
    if (AX >= AY && AX >= AZ) TileDir.X = -TileDir.X;
    else if (AY >= AZ)        TileDir.Y = -TileDir.Y;
    else                      TileDir.Z = -TileDir.Z;
    FloatPos = FVector((float)CurrentPos.X, (float)CurrentPos.Y, (float)CurrentPos.Z);
    bMoveCancelled = true;
}

// 追蹤：每 0.1 秒找一次最近的敵對實體（8 格內），每走一格把方向往目標偏一點
void ASpellProjectile::OnBeforeStep()
{
    if (HomingStrength <= 0.f) return;
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Reg) return;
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
            if (!C || !C->IsAlive() || !C->AsActor()) continue;
            if (PiercedActors.Contains(C->AsActor())) continue;   // 剛穿過的不再追
            const FGridPos P = C->GetPosition();
            const float Sq = FVector::DistSquared(FloatPos, FVector((float)P.X, (float)P.Y, (float)P.Z));
            if (Sq < BestSq) { BestSq = Sq; Best = C->AsActor(); }
        }
        HomingTarget = Best;
    }
    ICombatant* T = HomingTarget.IsValid() ? Reg->FindByActor(HomingTarget.Get()) : nullptr;
    if (!T || !T->IsAlive()) { HomingTarget.Reset(); return; }
    const FGridPos P = T->GetPosition();
    const FVector To = FVector((float)P.X, (float)P.Y, (float)P.Z) - FloatPos;
    if (To.SizeSquared() < 1.f) return;
    const float Turn = 1.f - FMath::Exp(-HomingStrength * 2.f * MoveInterval);
    TileDir = (TileDir + (To.GetSafeNormal() - TileDir) * Turn).GetSafeNormal();
}
