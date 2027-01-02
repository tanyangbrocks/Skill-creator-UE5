#include "UPhenomenonSubsystem.h"
#include "UEffectPlayer.h"
#include "EffectIds.h"
#include "EmotionHooks.h"
#include "UTerrainImpactSubsystem.h"
#include "TerrainFracture.h"
#include "ICombatant.h"
#include "FCombatResolver.h"
#include "UCombatantRegistrySubsystem.h"
#include "USpecialStatusComponent.h"
#include "AbnormalStatusEffects.h"
#include "ADroppedItemActor.h"
#include "AMirrorImageActor.h"
#include "APhysicalItemActor.h"
#include "ItemRegistry.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "DrawDebugHelpers.h"
#include "MaterialRegistry.h"
#include "DiagLog.h"

using namespace Phenomenon;

UPhenomenonSubsystem* UPhenomenonSubsystem::Get(const UObject* WorldContext)
{
    UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
    return W ? W->GetSubsystem<UPhenomenonSubsystem>() : nullptr;
}

// 物品的抗爆（2026-12-25；設定：實體物品取其材質的值）：方塊／礦石＝所放置材質的 BlastResistance；
// 工具依階級（木 0、石 2、鐵 3、高階 4）；武器 1；其餘（碎片、消耗品…）0
static float ItemBlastResistance(EItemId Id)
{
    const FItemData& D = FItemRegistry::Get(Id);
    if (D.PlaceAs != EMaterialType::Air) { SC_DECISION_CHANGE(BlastExit, "ItemBlastResistance", false, "D_PlaceAs_EMaterialType_Air", TEXT("")); return FMaterialRegistry::Get(D.PlaceAs).BlastResistance; }
    if (D.bIsTool)
    {
        static const float ByTier[] = { 0.f, 2.f, 3.f, 4.f };
        SC_EXIT(BlastExit, "ItemBlastResistance", "D_bIsTool");
        return ByTier[FMath::Clamp(D.ToolTier, 0, 3)];
    }
    if (D.bIsWeapon) { SC_DECISION_CHANGE(BlastExit, "ItemBlastResistance", false, "D_bIsWeapon", TEXT("")); return 1.f; }
    return 0.f;
}

// 現象的實體減傷係數（1＝不減）：爆炸 ＝ (1 − 抗爆) × (1 − 該爆炸 Id 的抗性)；其他 ＝ (1 − 該 Id 的抗性)
static float PhenomenonDamageFactor(ICombatant& T, FName Id, bool bExplosion)
{
    const FCharacterStats& S = T.GetStats();
    float F = 1.f - S.GetPhenomenonResistance(Id);
    if (bExplosion) F *= 1.f - FMath::Clamp(S.BlastResistance, 0.f, 1.f);
    return F;
}

static float TileDistance(const FGridPos& A, const FGridPos& B)
{
    const float Dx = float(A.X - B.X), Dy = float(A.Y - B.Y), Dz = float(A.Z - B.Z);
    return FMath::Sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
}

// 事件廣播＋除錯用佔位視覺（正式特效與音效資產還沒有；只在有 DrawDebug 的建置裡畫）
void UPhenomenonSubsystem::Announce(FName Id, FGridPos Center, float RadiusTiles, const FColor& Color)
{
    OnPhenomenonTriggered.Broadcast(Id, Center);
#if ENABLE_DRAW_DEBUG
    UWorld* W = GetWorld();
    AVoxelWorldActor* VW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (W && TW)
        DrawDebugSphere(W, WorldScale::TileToWorld(Center.X, Center.Y, Center.Z, TW->Height),
                        RadiusTiles * WorldScale::TileSizeCm, 16, Color, false, 0.6f);
#endif
}

void UPhenomenonSubsystem::Trigger(FName Id, FGridPos Center, const TArray<ESkillElementType>& Elements, ICombatant* ZeroDistanceTarget)
{
    const FPhenomenonDef* D = FindDef(Id);
    if (!D)
    {
        SC_DIAG(Phenomenon, Warn, TEXT("找不到現象 Id：%s"), *Id.ToString());
        return;
    }
    switch (D->Kind)
    {
    case EPhenomenonKind::Explosion:
        Explode(Center, D->RadiusTiles <= WorldScale::Units(6.f) ? EExplosionTier::Small : (D->RadiusTiles <= WorldScale::Units(16.f) ? EExplosionTier::Large : EExplosionTier::Huge),
                Elements, ZeroDistanceTarget);
        break;
    case EPhenomenonKind::Lightning:
        LightningStrike(Center, D->CenterDamage);
        break;
    case EPhenomenonKind::Field:
    {
        EFieldKind K = EFieldKind::Harmony;
        if      (Id == FName(TEXT("field_storm")))         K = EFieldKind::Storm;
        else if (Id == FName(TEXT("field_chargedgas")))    K = EFieldKind::ChargedGas;
        else if (Id == FName(TEXT("field_frozenground")))  K = EFieldKind::FrozenGround;
        else if (Id == FName(TEXT("field_miasmapoison")))  K = EFieldKind::MiasmaPoison;
        StartField(K, Center, D->RadiusTiles, D->Duration, D->Interval);
        break;
    }
    }
}

// 摧毀範圍內的掉落物（設定：掉落物遇到爆炸或岩漿直接被摧毀）
void UPhenomenonSubsystem::DestroyDroppedItems(FGridPos Center, float RadiusTiles, float Strength)
{
    UWorld* W = GetWorld();
    AVoxelWorldActor* VW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!W || !TW) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::DestroyDroppedItems", false, "W_TW", TEXT("")); return; }
    const FVector C = WorldScale::TileToWorld(Center.X, Center.Y, Center.Z, TW->Height);
    const float R = RadiusTiles * WorldScale::TileSizeCm;
    TArray<ADroppedItemActor*> Victims;
    for (TActorIterator<ADroppedItemActor> It(W); It; ++It)
        if (FVector::Dist(It->GetActorLocation(), C) <= R) Victims.Add(*It);
    for (ADroppedItemActor* A : Victims) A->Destroy();
    // 實體物品（APhysicalItemActor：拿得起來、能丟的那種）：有效強度 ≥ 該物品的抗爆（取其材質的值）才被摧毀；掉落物不看門檻、一律摧毀
    TArray<APhysicalItemActor*> PhysVictims;
    for (TActorIterator<APhysicalItemActor> It(W); It; ++It)
    {
        const float Dist = static_cast<float>(FVector::Dist(It->GetActorLocation(), C));
        if (Dist > R) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::DestroyDroppedItems", "Dist_R"); continue; }
        const float Eff = Strength * (1.f - 0.5f * Dist / FMath::Max(1.f, R));
        if (Eff >= ItemBlastResistance(It->GetInventoryItemId())) PhysVictims.Add(*It);
    }
    for (APhysicalItemActor* A : PhysVictims) A->Destroy();
    AMirrorImageActor::DestroyInRadius(W, C, R);      // 鏡像假身被爆炸打到也消失
}

void UPhenomenonSubsystem::TickLavaDestroysDrops()
{
    UWorld* W = GetWorld();
    AVoxelWorldActor* VW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!W || !TW) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::TickLavaDestroysDrops", false, "W_TW", TEXT("")); return; }
    TArray<ADroppedItemActor*> Victims;
    for (TActorIterator<ADroppedItemActor> It(W); It; ++It)
    {
        const FGridPos P = WorldScale::WorldToTile(It->GetActorLocation(), TW->Height);
        if (TW->GetTile(P.X, P.Y, P.Z) == EMaterialType::Lava) Victims.Add(*It);
    }
    for (ADroppedItemActor* A : Victims) A->Destroy();
}

// 地形破裂（plan-terrain-fracture.md T2／T3）：爆炸類的地形破壞統一送 UTerrainImpactSubsystem（分塊＋方向＋新裂面）
static void SubmitTerrainImpact(UWorld* W, FGridPos Center, int32 RadiusTiles, float Strength, FName Form, const FVector& DirTile, float Force)
{
    if (!W || RadiusTiles <= 0) { SC_DECISION_CHANGE(BlastExit, "SubmitTerrainImpact", false, "W_RadiusTiles_0", TEXT("")); return; }
    TerrainFracture::FImpact I;
    I.Center    = FIntVector(Center.X, Center.Y, Center.Z);
    I.Direction = DirTile;
    I.Force     = Force >= 0.f ? Force : Knockback::ExplosionPByRadius(static_cast<float>(RadiusTiles));
    I.FormId    = Form.IsNone() ? TerrainFracture::FFormRegistry::Explosion() : Form;
    if (UTerrainImpactSubsystem* TI = UTerrainImpactSubsystem::Get(W))
    {
        TI->SubmitVolume(I, RadiusTiles, Strength);
        SC_EXIT(BlastExit, "SubmitTerrainImpact", "UTerrainImpactSubsystem_TI_UTerrainImpactSubsystem_Get_W");
        return;
    }
    // 備援：找不到子系統就走舊路徑（單一碎塊）
    if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W))
        if (FTileWorld3D* TW = VW->GetTileWorld())
            TW->Explode(Center.X, Center.Y, Center.Z, RadiusTiles, 1.f, Strength);
}

void UPhenomenonSubsystem::Explode(FGridPos Center, EExplosionTier Tier, const TArray<ESkillElementType>& Elements,
                                   ICombatant* ZeroDistanceTarget, bool bDestroyTerrain)
{
    UWorld* W = GetWorld();
    if (!W) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::Explode", false, "W", TEXT("")); return; }
    const float Radius = ExplosionRadiusTiles(Tier);
    // 特效：依等級 boom_small／boom_large／boom_huge（沒素材靜默略過；大小由登記表的預設縮放決定）
    if (AVoxelWorldActor* BoomVW = AVoxelWorldActor::FindInWorld(W))
        if (FTileWorld3D* BoomTW = BoomVW->GetTileWorld())
    {
        const FVector BoomPos = WorldScale::TileToWorld(Center.X, Center.Y, Center.Z, BoomTW->Height);
        UEffectPlayer::PlayAt(this, FName(Tier == EExplosionTier::Small ? EffectId::BoomSmall : (Tier == EExplosionTier::Large ? EffectId::BoomLarge : EffectId::BoomHuge)), BoomPos);
    }

    // 1) 地形（吃材質抗爆門檻）＋掉落物
    if (bDestroyTerrain)
        SubmitTerrainImpact(W, Center, FMath::RoundToInt(CapTerrainRadiusTiles(Radius)), ExplosionStrength(Tier), NAME_None, FVector::ZeroVector, ExplosionKnockbackP(Tier));   // 地形破壞半徑有上限（效能）
    DestroyDroppedItems(Center, Radius, ExplosionStrength(Tier));

    UCombatantRegistrySubsystem* Reg = W->GetSubsystem<UCombatantRegistrySubsystem>();
    if (!Reg) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::Explode", false, "Reg", TEXT("")); return; }
    // 〔爆炸保護〕／〔免疫爆炸傷害〕（2026-12-31）：免疫等級 >= 這顆爆炸等級的目標，不受傷害也不被推（其他目標照常；爆炸本身無差別，含施放者與友軍）
    const int32 TierLevel = Tier == EExplosionTier::Small ? 1 : (Tier == EExplosionTier::Large ? 2 : 3);
    TArray<ICombatant*> All = Reg->GetAllAlive();
    All.RemoveAll([TierLevel](ICombatant* C) { USpecialStatusComponent* SS = C ? C->GetSpecialStatusComp() : nullptr; return SS && SS->IsImmuneToDamageType(FName(TEXT("explosion")), TierLevel); });
    FDamageSourceScope ExplosionScope(FName(TEXT("explosion")));

    // 2) 傷害（元素平分；無元素＝能量傷害；吃實體抗爆）
    const FName ExplosionId = Tier == EExplosionTier::Small ? FName(TEXT("explosion_small")) : (Tier == EExplosionTier::Large ? FName(TEXT("explosion_large")) : FName(TEXT("explosion_huge")));
    const float CenterDmg = ExplosionCenterDamage(Tier);
    for (ICombatant* T : All)
    {
        if (!T || !T->IsAlive()) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::Explode", "T_T_IsAlive"); continue; }
        const float Falloff = (T == ZeroDistanceTarget) ? 1.f : Knockback::Falloff(TileDistance(T->GetPosition(), Center), Radius);
        if (Falloff <= 0.f) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::Explode", "Falloff_0_f"); continue; }
        const float Dmg = CenterDmg * Falloff * PhenomenonDamageFactor(*T, ExplosionId, true);
        if (Dmg <= 0.f) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::Explode", "Dmg_0_f"); continue; }
        EmotionHooks::Send(T->AsActor(), TEXT("explosion_near"), Falloff);   // 情緒：近距離目睹爆炸（越近越驚）
        // 範圍攻擊的命中部位（2026-12-26 已定）：爆炸範圍碰到軀幹＝全身被打中算軀幹；只擦到頭算頭；只擦到四肢算四肢
        const FDamageHitLocation Area = FDamageHitLocation::InArea(FVector(Center.X, Center.Y, Center.Z), Radius);
        if (Elements.Num() == 0)
            FCombatResolver::DealSpellDamage(*T, Dmg, ESkillElementType::None, NAME_None, nullptr, &Area);
        else
            for (ESkillElementType E : Elements)
                FCombatResolver::DealSpellDamage(*T, Dmg / Elements.Num(), E, NAME_None, nullptr, &Area);
    }

    // 3) 群體擊退（含上揚；抗擊退與抗爆分開，擊退不吃抗爆）
    FKnockbackSpec Spec;
    Spec.ForceLevel = ExplosionKnockbackP(Tier);
    Spec.UpwardCoef = Knockback::ExplosionUpward;
    FCombatResolver::ApplyGroupKnockback(All, Center, Radius, Spec);

    Announce(Tier == EExplosionTier::Small ? FName(TEXT("explosion_small")) : (Tier == EExplosionTier::Large ? FName(TEXT("explosion_large")) : FName(TEXT("explosion_huge"))),
             Center, Radius, FColor::Orange);
}

void UPhenomenonSubsystem::TerrainOnlyBlast(FGridPos Center, int32 RadiusTiles, FName Form, FVector DirTile, float Force)
{
    if (RadiusTiles <= 0) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::TerrainOnlyBlast", false, "RadiusTiles_0", TEXT("")); return; }
    SubmitTerrainImpact(GetWorld(), Center, RadiusTiles, ExplosionStrength(TierByRadius(static_cast<float>(RadiusTiles))), Form, DirTile, Force);
}

void UPhenomenonSubsystem::SpellExplosion(FGridPos Center, int32 RadiusTiles, float KnockbackP, float Upward, float KnockbackRadiusTiles, const TArray<ICombatant*>* SkipKnockback)
{
    UWorld* W = GetWorld();
    if (!W || RadiusTiles <= 0) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::SpellExplosion", false, "W_RadiusTiles_0", TEXT("")); return; }
    const EExplosionTier Tier = TierByRadius(static_cast<float>(RadiusTiles));
    SubmitTerrainImpact(W, Center, RadiusTiles, ExplosionStrength(Tier), NAME_None, FVector::ZeroVector, KnockbackP > 0.f ? KnockbackP : -1.f);
    DestroyDroppedItems(Center, static_cast<float>(RadiusTiles), ExplosionStrength(Tier));
    if (KnockbackP > 0.f)
        if (UCombatantRegistrySubsystem* Reg = W->GetSubsystem<UCombatantRegistrySubsystem>())
        {
            FKnockbackSpec Spec;
            Spec.ForceLevel = KnockbackP;
            Spec.UpwardCoef = Upward;
            TArray<ICombatant*> Hostiles = Reg->GetAllHostile();
            Hostiles.RemoveAll([Tier](ICombatant* C) { USpecialStatusComponent* SS = C ? C->GetSpecialStatusComp() : nullptr; return SS && SS->IsImmuneToDamageType(FName(TEXT("explosion")), Tier == EExplosionTier::Small ? 1 : (Tier == EExplosionTier::Large ? 2 : 3)); });
            if (SkipKnockback) Hostiles.RemoveAll([SkipKnockback](ICombatant* C) { return SkipKnockback->Contains(C); });
            FCombatResolver::ApplyGroupKnockback(Hostiles, Center,
                KnockbackRadiusTiles > 0.f ? KnockbackRadiusTiles : static_cast<float>(RadiusTiles), Spec);
        }
}

int32 UPhenomenonSubsystem::LightningStrike(FGridPos Pos, float Damage, int32 ParalysisLayers)
{
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Reg) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::LightningStrike", false, "Reg", TEXT("")); return 0; }
    int32 Hits = 0;
    for (ICombatant* T : Reg->GetAllAlive())
    {
        if (!T || TileDistance(T->GetPosition(), Pos) > LightningHitRadiusTiles) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::LightningStrike", "T_TileDistance_T_GetPosition_Pos_LightningHitRadiusTiles"); continue; }
        FCombatResolver::DealSpellDamage(*T, Damage * PhenomenonDamageFactor(*T, FName(TEXT("lightning")), false), ESkillElementType::Thunder, NAME_None, nullptr);
        if (USpecialStatusComponent* SS = T->GetSpecialStatusComp())
            for (int32 i = 0; i < ParalysisLayers; ++i)
                SS->ApplyStatus(MakeUnique<FParalysisStatus>(), T->AsElementalTarget());
        ++Hits;
    }
    Announce(FName(TEXT("lightning")), Pos, LightningHitRadiusTiles, FColor::Yellow);
    return Hits;
}

void UPhenomenonSubsystem::StartField(EFieldKind Kind, FGridPos Center, float RadiusTiles, float Duration, float Interval)
{
    FField F;
    F.Kind   = Kind;
    F.Center = Center;
    auto Pick = [](float V, float Def) { return V > 0.f ? V : Def; };
    switch (Kind)
    {
    case EFieldKind::Harmony:
        F.RadiusTiles = Pick(RadiusTiles, HarmonyRadiusTiles); F.Remaining = Pick(Duration, HarmonyDuration); F.Interval = Pick(Interval, HarmonyInterval); break;
    case EFieldKind::Storm:
        F.RadiusTiles = Pick(RadiusTiles, StormRadiusTiles);   F.Remaining = Pick(Duration, StormDuration);   F.Interval = Pick(Interval, StormInterval);   break;
    case EFieldKind::ChargedGas:
        F.RadiusTiles = Pick(RadiusTiles, ChargedGasRadiusTiles); F.Remaining = Pick(Duration, ChargedGasDuration); F.Interval = Pick(Interval, ChargedGasInterval); break;
    case EFieldKind::FrozenGround:
        F.RadiusTiles = Pick(RadiusTiles, FrozenGroundRadiusTiles); F.Remaining = Pick(Duration, FrozenGroundDuration); F.Interval = Pick(Interval, FrozenGroundInterval); break;
    case EFieldKind::MiasmaPoison:
        F.RadiusTiles = Pick(RadiusTiles, MiasmaPoisonRadiusTiles); F.Remaining = Pick(Duration, MiasmaPoisonDuration); F.Interval = Pick(Interval, MiasmaPoisonInterval); break;
    }
    // 同種類、同中心再觸發＝重置時間，不疊加
    for (FField& E : Fields)
        if (E.Kind == F.Kind && E.Center == F.Center) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::StartField", "E_Kind_F_Kind_E_Center_F_Center"); E.Remaining = F.Remaining; E.RadiusTiles = F.RadiusTiles; return; }
    Fields.Add(F);
    static const TCHAR* const Ids[] = { TEXT("field_harmony"), TEXT("field_storm"), TEXT("field_chargedgas"), TEXT("field_frozenground"), TEXT("field_miasmapoison") };
    Announce(FName(Ids[static_cast<int32>(Kind)]), Center, F.RadiusTiles, FColor::Purple);
}

void UPhenomenonSubsystem::ScheduleAfter(float DelaySeconds, TFunction<void()> Fn)
{
    if (Fn) Scheduled.Add({ FMath::Max(0.f, DelaySeconds), MoveTemp(Fn) });
}

void UPhenomenonSubsystem::StartRegen(AActor* Actor, float RatioPerSec, float Duration)
{
    if (!Actor || RatioPerSec <= 0.f || Duration <= 0.f) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::StartRegen", false, "Actor_RatioPerSec_0_f_Duration_0_f", TEXT("")); return; }
    for (FRegen& R : Regens)
        if (R.Actor.Get() == Actor) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::StartRegen", "R_Actor_Get_Actor"); R.Remaining = Duration; R.Ratio = RatioPerSec; return; }
    Regens.Add({ Actor, RatioPerSec, Duration, 0.f });
}

void UPhenomenonSubsystem::StartPull(AActor* Actor, const FVector& DestWorld, float SpeedCmPerSec, float Duration)
{
    if (!Actor || SpeedCmPerSec <= 0.f || Duration <= 0.f) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::StartPull", false, "Actor_SpeedCmPerSec_0_f_Duration_0_f", TEXT("")); return; }
    for (FPull& P : Pulls)
        if (P.Actor.Get() == Actor) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::StartPull", "P_Actor_Get_Actor"); P.Dest = DestWorld; P.Speed = SpeedCmPerSec; P.Remaining = Duration; return; }
    Pulls.Add({ Actor, DestWorld, SpeedCmPerSec, Duration });
}

void UPhenomenonSubsystem::TickPulls(float DeltaTime)
{
    for (int32 i = Pulls.Num() - 1; i >= 0; --i)
    {
        FPull& P = Pulls[i];
        AActor* A = P.Actor.Get();
        P.Remaining -= DeltaTime;
        if (!A || P.Remaining <= 0.f) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::TickPulls", "A_P_Remaining_0_f"); Pulls.RemoveAtSwap(i); continue; }
        const FVector Delta = P.Dest - A->GetActorLocation();
        const float Dist = static_cast<float>(Delta.Size());
        if (Dist <= 5.f) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::TickPulls", "Dist_5_f"); Pulls.RemoveAtSwap(i); continue; }
        A->SetActorLocation(A->GetActorLocation() + Delta / Dist * FMath::Min(Dist, P.Speed * DeltaTime));
    }
}

int32 UPhenomenonSubsystem::ChargeConductors(FGridPos Start, int32 SearchRadius, int32 MaxSteps, float Duration)
{
    SearchRadius = FMath::Min(SearchRadius, WorldScale::UnitsI(ReactionScanCapUnits));   // 找起點是掃方塊，有上限（效能）
    UWorld* W = GetWorld();
    AVoxelWorldActor* VW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!TW) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::ChargeConductors", false, "TW", TEXT("")); return 0; }

    auto Conductive = [&](int32 x, int32 y, int32 z) {
        if (!TW->InBounds(x, y, z)) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::ChargeConductors", false, "TW_InBounds_x_y_z", TEXT("")); return false; }
        const EMaterialType M = TW->GetTile(x, y, z);
        if (M == EMaterialType::Air) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::ChargeConductors", false, "M_EMaterialType_Air", TEXT("")); return false; }
        return TW->GetEffectiveConductivity(x, y, z, FMaterialRegistry::Get(M)) >= ChargeConductivityThreshold;
    };

    // 找起點：搜尋半徑內離 Start 最近的導電方塊
    bool bFound = false;
    FIntVector Best(0, 0, 0);
    float BestD = TNumericLimits<float>::Max();
    for (int32 dy = -SearchRadius; dy <= SearchRadius; ++dy)
    for (int32 dz = -SearchRadius; dz <= SearchRadius; ++dz)
    for (int32 dx = -SearchRadius; dx <= SearchRadius; ++dx)
    {
        const int32 x = Start.X + dx, y = Start.Y + dy, z = Start.Z + dz;
        const float D = float(dx*dx + dy*dy + dz*dz);
        if (D < BestD && Conductive(x, y, z)) { BestD = D; Best = FIntVector(x, y, z); bFound = true; }
    }
    if (!bFound) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::ChargeConductors", false, "bFound", TEXT("")); return 0; }

    TArray<FIntVector> Queue;
    TArray<int32> Depth;   // 與 Queue 對應：離起點的步數（連鎖距離）
    TSet<FIntVector> Seen;
    Queue.Add(Best); Depth.Add(0);
    Seen.Add(Best);
    constexpr int32 Dx[] = { 1,-1, 0, 0, 0, 0 };
    constexpr int32 Dy[] = { 0, 0, 1,-1, 0, 0 };
    constexpr int32 Dz[] = { 0, 0, 0, 0, 1,-1 };
    int32 Head = 0;
    while (Head < Queue.Num() && Queue.Num() < ChargeHardCapCells)
    {
        const FIntVector Cur = Queue[Head];
        const int32 CurDepth = Depth[Head];
        ++Head;
        if (CurDepth >= MaxSteps) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::ChargeConductors", "CurDepth_MaxSteps"); continue; }
        for (int32 i = 0; i < 6 && Queue.Num() < ChargeHardCapCells; ++i)
        {
            const FIntVector N(Cur.X + Dx[i], Cur.Y + Dy[i], Cur.Z + Dz[i]);
            if (Seen.Contains(N) || !Conductive(N.X, N.Y, N.Z)) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::ChargeConductors", "Seen_Contains_N_Conductive_N_X_N_Y_N_Z"); continue; }
            Seen.Add(N);
            Queue.Add(N); Depth.Add(CurDepth + 1);
        }
    }

    FTileOverride Glow;
    Glow.LuminanceDelta = ChargeLuminance;
    for (const FIntVector& P : Queue)
    {
        bool bExists = false;
        for (FCharged& C : Charged) if (C.Pos == P) { C.Remaining = Duration; bExists = true; break; }
        if (!bExists) Charged.Add({ P, Duration });
        TW->ApplyTileOverride(P.X, P.Y, P.Z, Glow, Duration);
    }
    Announce(FName(TEXT("overload_charge")), FGridPos(Best.X, Best.Y, Best.Z), 3.f, FColor::Cyan);
    return Queue.Num();
}

void UPhenomenonSubsystem::TickCharged(float DeltaTime)
{
    if (Charged.Num() == 0) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::TickCharged", false, "Charged_Num_0", TEXT("")); return; }
    for (int32 i = Charged.Num() - 1; i >= 0; --i)
    {
        Charged[i].Remaining -= DeltaTime;
        if (Charged[i].Remaining <= 0.f) Charged.RemoveAtSwap(i);
    }
    ChargeCheckTimer += DeltaTime;
    if (ChargeCheckTimer < 0.1f || Charged.Num() == 0) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::TickCharged", false, "ChargeCheckTimer_0_1f_Charged_Num_0", TEXT("")); return; }
    ChargeCheckTimer = 0.f;

    UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Reg) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::TickCharged", false, "Reg", TEXT("")); return; }
    for (ICombatant* T : Reg->GetAllAlive())
    {
        if (!T) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::TickCharged", "T"); continue; }
        const FGridPos P = T->GetPosition();
        // 觸碰＝身體所在格或腳下格是帶電方塊（我補的；觸碰一次即解除該格）
        for (int32 i = 0; i < Charged.Num(); ++i)
        {
            const FIntVector& C = Charged[i].Pos;
            const bool bTouch = (C.X == P.X && C.Z == P.Z && (C.Y == P.Y || C.Y == P.Y + 1));
            if (!bTouch) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::TickCharged", "bTouch"); continue; }
            const FGridPos Where(C.X, C.Y, C.Z);
            Charged.RemoveAtSwap(i);
            Explode(Where, EExplosionTier::Small, TArray<ESkillElementType>(), nullptr, false);    // 小爆炸（不破壞地形）
            FCombatResolver::DealSpellDamage(*T, ChargeTouchDamage, ESkillElementType::Thunder, NAME_None, nullptr);
            break;
        }
    }
}

void UPhenomenonSubsystem::Tick(float DeltaTime)
{
    TickPulls(DeltaTime);
    TickCharged(DeltaTime);
    // 領域
    for (int32 i = Fields.Num() - 1; i >= 0; --i)
    {
        FField& F = Fields[i];
        F.Remaining -= DeltaTime;
        F.Accum     += DeltaTime;
        int32 Guard = 0;
        while (F.Accum >= F.Interval && Guard++ < 8)
        {
            F.Accum -= F.Interval;
            RunFieldTick(F);
        }
        if (F.Remaining <= 0.f) Fields.RemoveAtSwap(i);
    }

    // 延遲執行（執行中可能再 ScheduleAfter，所以先搬出到期的）
    TArray<TFunction<void()>> Due;
    for (int32 i = Scheduled.Num() - 1; i >= 0; --i)
    {
        Scheduled[i].Remaining -= DeltaTime;
        if (Scheduled[i].Remaining <= 0.f) { Due.Add(MoveTemp(Scheduled[i].Fn)); Scheduled.RemoveAtSwap(i); }
    }
    for (TFunction<void()>& Fn : Due) if (Fn) Fn();

    // 持續回復
    if (Regens.Num() > 0)
    {
        UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
        for (int32 i = Regens.Num() - 1; i >= 0; --i)
        {
            FRegen& R = Regens[i];
            AActor* A = R.Actor.Get();
            R.Remaining -= DeltaTime;
            R.Accum     += DeltaTime;
            if (!A || R.Remaining <= 0.f) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::Tick", "A_R_Remaining_0_f"); Regens.RemoveAtSwap(i); continue; }
            while (R.Accum >= 1.f)
            {
                R.Accum -= 1.f;
                if (ICombatant* C = Reg ? Reg->FindByActor(A) : nullptr)
                    C->RestoreHp(C->GetMaxHp() * R.Ratio);
            }
        }
    }

    // 岩漿摧毀掉落物（每 0.5 秒檢查一次）
    LavaCheckTimer += DeltaTime;
    if (LavaCheckTimer >= 0.5f) { LavaCheckTimer = 0.f; TickLavaDestroysDrops(); }
}

void UPhenomenonSubsystem::RunFieldTick(const FField& F)
{
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Reg) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::RunFieldTick", false, "Reg", TEXT("")); return; }
    AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W);
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;

    auto InMat = [&](ICombatant* T, EMaterialType Mat) {
        if (!TW) { SC_DECISION_CHANGE(BlastExit, "UPhenomenonSubsystem::RunFieldTick", false, "TW", TEXT("")); return false; }
        const FGridPos P = T->GetPosition();
        return TW->GetTile(P.X, P.Y, P.Z) == Mat;
    };

    switch (F.Kind)
    {
    case EFieldKind::Harmony:
        for (ICombatant* T : Reg->GetAllAlive())
        {
            if (!T || TileDistance(T->GetPosition(), F.Center) > F.RadiusTiles) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::RunFieldTick", "T_TileDistance_T_GetPosition_F_Center_F_RadiusTiles"); continue; }
            const float Amt = HarmonyAmount(T->GetMaxHp(), Rng.FRand() < 0.5f);   // 各 50%
            if (Amt > 0.f) FCombatResolver::DealTrueDamage(*T, Amt * PhenomenonDamageFactor(*T, FName(TEXT("field_harmony")), false));
            else           T->RestoreHp(-Amt);
        }
        break;

    case EFieldKind::Storm:
    {
        // 在水平圓盤內隨機一點落雷（高度取領域中心）
        const float Ang = Rng.FRand() * 2.f * PI;
        const float Rad = FMath::Sqrt(Rng.FRand()) * F.RadiusTiles;
        LightningStrike(FGridPos(F.Center.X + FMath::RoundToInt(FMath::Cos(Ang) * Rad), F.Center.Y,
                                 F.Center.Z + FMath::RoundToInt(FMath::Sin(Ang) * Rad)));
        break;
    }

    case EFieldKind::ChargedGas:
        for (ICombatant* T : Reg->GetAllAlive())
        {
            if (!T || TileDistance(T->GetPosition(), F.Center) > F.RadiusTiles || !InMat(T, EMaterialType::Miasma)) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::RunFieldTick", "T_TileDistance_T_GetPosition_F_Center_F_RadiusTiles_InMa"); continue; }
            FCombatResolver::DealSpellDamage(*T, ChargedGasDamage * PhenomenonDamageFactor(*T, FName(TEXT("field_chargedgas")), false), ESkillElementType::Thunder, NAME_None, nullptr);
        }
        break;

    case EFieldKind::FrozenGround:
        for (ICombatant* T : Reg->GetAllAlive())
        {
            if (!T || TileDistance(T->GetPosition(), F.Center) > F.RadiusTiles) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::RunFieldTick", "T_TileDistance_T_GetPosition_F_Center_F_RadiusTiles"); continue; }
            USpecialStatusComponent* SS = T->GetSpecialStatusComp();
            if (SS && SS->GetStackCount(AbnormalStatusId::Frostbite) < FrozenGroundMaxLayers)
                SS->ApplyStatus(MakeUnique<FFrostbiteStatus>(), T->AsElementalTarget());
        }
        break;

    case EFieldKind::MiasmaPoison:
        for (ICombatant* T : Reg->GetAllAlive())
        {
            if (!T || TileDistance(T->GetPosition(), F.Center) > F.RadiusTiles || !InMat(T, EMaterialType::Miasma)) { SC_EXIT(BlastExit, "UPhenomenonSubsystem::RunFieldTick", "T_TileDistance_T_GetPosition_F_Center_F_RadiusTiles_InMa"); continue; }
            USpecialStatusComponent* SS = T->GetSpecialStatusComp();
            if (SS && SS->GetStackCount(AbnormalStatusId::Poison) < MiasmaPoisonMaxLayers)
                SS->ApplyStatus(MakeUnique<FPoisonStatus>(), T->AsElementalTarget());
        }
        break;
    }
}
