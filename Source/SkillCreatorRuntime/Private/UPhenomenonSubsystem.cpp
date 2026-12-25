#include "UPhenomenonSubsystem.h"
#include "ICombatant.h"
#include "FCombatResolver.h"
#include "UCombatantRegistrySubsystem.h"
#include "USpecialStatusComponent.h"
#include "AbnormalStatusEffects.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "Engine/World.h"

using namespace Phenomenon;

UPhenomenonSubsystem* UPhenomenonSubsystem::Get(const UObject* WorldContext)
{
    UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
    return W ? W->GetSubsystem<UPhenomenonSubsystem>() : nullptr;
}

static float TileDistance(const FGridPos& A, const FGridPos& B)
{
    const float Dx = float(A.X - B.X), Dy = float(A.Y - B.Y), Dz = float(A.Z - B.Z);
    return FMath::Sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
}

void UPhenomenonSubsystem::Explode(FGridPos Center, EExplosionTier Tier, const TArray<ESkillElementType>& Elements,
                                   ICombatant* ZeroDistanceTarget, bool bDestroyTerrain)
{
    UWorld* W = GetWorld();
    if (!W) return;
    const float Radius = ExplosionRadiusTiles(Tier);

    // 1) 地形
    if (bDestroyTerrain)
        if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W))
            if (FTileWorld3D* TW = VW->GetTileWorld())
                TW->Explode(Center.X, Center.Y, Center.Z, FMath::RoundToInt(Radius));

    UCombatantRegistrySubsystem* Reg = W->GetSubsystem<UCombatantRegistrySubsystem>();
    if (!Reg) return;
    const TArray<ICombatant*> All = Reg->GetAllAlive();

    // 2) 傷害（元素平分；無元素＝能量傷害）
    const float CenterDmg = ExplosionCenterDamage(Tier);
    for (ICombatant* T : All)
    {
        if (!T || !T->IsAlive()) continue;
        const float Falloff = (T == ZeroDistanceTarget) ? 1.f : Knockback::Falloff(TileDistance(T->GetPosition(), Center), Radius);
        if (Falloff <= 0.f) continue;
        const float Dmg = CenterDmg * Falloff;
        if (Elements.Num() == 0)
            FCombatResolver::DealSpellDamage(*T, Dmg, ESkillElementType::None, NAME_None, nullptr);
        else
            for (ESkillElementType E : Elements)
                FCombatResolver::DealSpellDamage(*T, Dmg / Elements.Num(), E, NAME_None, nullptr);
    }

    // 3) 群體擊退（含上揚）。0 距離目標：爆心視為它自己 → 方向不明，改用「與其他爆心相同的預設方向」＝原地不推。
    FKnockbackSpec Spec;
    Spec.ForceLevel = ExplosionKnockbackP(Tier);
    Spec.UpwardCoef = Knockback::ExplosionUpward;
    FCombatResolver::ApplyGroupKnockback(All, Center, Radius, Spec);
}

int32 UPhenomenonSubsystem::LightningStrike(FGridPos Pos, float Damage, int32 ParalysisLayers)
{
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Reg) return 0;
    int32 Hits = 0;
    for (ICombatant* T : Reg->GetAllAlive())
    {
        if (!T || TileDistance(T->GetPosition(), Pos) > LightningHitRadiusTiles) continue;
        FCombatResolver::DealSpellDamage(*T, Damage, ESkillElementType::Thunder, NAME_None, nullptr);
        if (USpecialStatusComponent* SS = T->GetSpecialStatusComp())
            for (int32 i = 0; i < ParalysisLayers; ++i)
                SS->ApplyStatus(MakeUnique<FParalysisStatus>(), T->AsElementalTarget());
        ++Hits;
    }
    return Hits;
}

void UPhenomenonSubsystem::StartField(EFieldKind Kind, FGridPos Center, float RadiusTiles, float Duration, float Interval)
{
    FField F;
    F.Kind   = Kind;
    F.Center = Center;
    switch (Kind)
    {
    case EFieldKind::Harmony:
        F.RadiusTiles = RadiusTiles > 0.f ? RadiusTiles : HarmonyRadiusTiles;
        F.Remaining   = Duration   > 0.f ? Duration   : HarmonyDuration;
        F.Interval    = Interval   > 0.f ? Interval   : HarmonyInterval;
        break;
    case EFieldKind::Storm:
        F.RadiusTiles = RadiusTiles > 0.f ? RadiusTiles : StormRadiusTiles;
        F.Remaining   = Duration   > 0.f ? Duration   : StormDuration;
        F.Interval    = Interval   > 0.f ? Interval   : StormInterval;
        break;
    case EFieldKind::ChargedGas:
        F.RadiusTiles = RadiusTiles > 0.f ? RadiusTiles : ChargedGasRadiusTiles;
        F.Remaining   = Duration   > 0.f ? Duration   : ChargedGasDuration;
        F.Interval    = Interval   > 0.f ? Interval   : ChargedGasInterval;
        break;
    }
    // 同種類、同中心再觸發＝重置時間，不疊加
    for (FField& E : Fields)
        if (E.Kind == F.Kind && E.Center == F.Center) { E.Remaining = F.Remaining; E.RadiusTiles = F.RadiusTiles; return; }
    Fields.Add(F);
}

void UPhenomenonSubsystem::Tick(float DeltaTime)
{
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
}

void UPhenomenonSubsystem::RunFieldTick(const FField& F)
{
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Reg) return;

    switch (F.Kind)
    {
    case EFieldKind::Harmony:
        for (ICombatant* T : Reg->GetAllAlive())
        {
            if (!T || TileDistance(T->GetPosition(), F.Center) > F.RadiusTiles) continue;
            const float Amt = HarmonyAmount(T->GetMaxHp(), Rng.FRand() < 0.5f);   // 各 50%
            if (Amt > 0.f) FCombatResolver::DealTrueDamage(*T, Amt);
            else           T->RestoreHp(-Amt);
        }
        break;

    case EFieldKind::Storm:
    {
        // 在水平圓盤內隨機一點落雷（高度取領域中心）
        const float Ang = Rng.FRand() * 2.f * PI;
        const float Rad = FMath::Sqrt(Rng.FRand()) * F.RadiusTiles;
        const FGridPos P(F.Center.X + FMath::RoundToInt(FMath::Cos(Ang) * Rad), F.Center.Y,
                         F.Center.Z + FMath::RoundToInt(FMath::Sin(Ang) * Rad));
        LightningStrike(P);
        break;
    }

    case EFieldKind::ChargedGas:
    {
        AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W);
        FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
        if (!TW) break;
        for (ICombatant* T : Reg->GetAllAlive())
        {
            if (!T || TileDistance(T->GetPosition(), F.Center) > F.RadiusTiles) continue;
            const FGridPos P = T->GetPosition();
            if (TW->GetTile(P.X, P.Y, P.Z) != EMaterialType::Miasma) continue;       // 只電到身在瘴氣裡的
            FCombatResolver::DealSpellDamage(*T, ChargedGasDamage, ESkillElementType::Thunder, NAME_None, nullptr);
        }
        break;
    }
    }
}
