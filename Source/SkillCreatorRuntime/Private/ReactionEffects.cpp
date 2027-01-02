#include "ReactionEffects.h"
#include "UEffectPlayer.h"
#include "EffectIds.h"
#include "ICombatant.h"
#include "FCombatResolver.h"
#include "UCombatantRegistrySubsystem.h"
#include "UPhenomenonSubsystem.h"
#include "UElementalAuraComponent.h"
#include "USpecialStatusComponent.h"
#include "AbnormalStatusEffects.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialRegistry.h"
#include "WorldScale.h"
#include "Knockback.h"
#include "GameFramework/Actor.h"
#include "ADroppedItemActor.h"
#include "AMirrorImageActor.h"
#include "EngineUtils.h"
#include "UDecorationSubsystem.h"
#include "Phenomenon.h"
#include "Engine/World.h"
#include "DiagLog.h"

namespace
{
using E  = ESkillElementType;
using M  = EMaterialType;
// ── 一次反應的共用情境 ──────────────────────────────────────────────────────
struct FCtx
{
    UWorld*                      W   = nullptr;
    UPhenomenonSubsystem*        Ph  = nullptr;
    UCombatantRegistrySubsystem* Reg = nullptr;
    FTileWorld3D*                TW  = nullptr;
    ICombatant*                  T   = nullptr;     // 承受反應的目標
    ICombatant*                  Caster = nullptr;
    FGridPos                     P;                 // 反應點（目標腳下格）
    FVector2D                    Dir = FVector2D(1.0, 0.0);   // 施放者→目標（格座標 X、Z）
};

FRandomStream GRng(20261225);

// ── 輔助 ──────────────────────────────────────────────────────────────────
bool HasElem(ICombatant* C, E Elem)
{
    if (!C) { SC_DECISION_CHANGE(BlastExit, "HasElem", false, "C", TEXT("")); return false; }
    const UElementalAuraComponent* A = C->GetAuraComp();
    if (!A) { SC_DECISION_CHANGE(BlastExit, "HasElem", false, "A", TEXT("")); return false; }
    TArray<E> Set;
    A->GetElementSet(Set);
    return Set.Contains(Elem);
}

USpecialStatusComponent* SS(ICombatant* C) { return C ? C->GetSpecialStatusComp() : nullptr; }

template<typename TStatus, typename... TArgs>
void Add(ICombatant* C, int32 Layers, TArgs... Args)
{
    USpecialStatusComponent* S = SS(C);
    if (!S) { SC_DECISION_CHANGE(BlastExit, "Add", false, "S", TEXT("")); return; }
    for (int32 i = 0; i < Layers; ++i)
        S->ApplyStatus(MakeUnique<TStatus>(Args...), C->AsElementalTarget());
}

bool Has(ICombatant* C, FName Id) { USpecialStatusComponent* S = SS(C); return S && S->HasStatus(Id); }
int32 Stacks(ICombatant* C, FName Id) { USpecialStatusComponent* S = SS(C); return S ? S->GetStackCount(Id) : 0; }
void Remove(ICombatant* C, FName Id) { if (USpecialStatusComponent* S = SS(C)) S->RemoveStatus(Id, C->AsElementalTarget()); }

float RemainingOf(ICombatant* C, FName Id)
{
    USpecialStatusComponent* S = SS(C);
    if (!S) { SC_DECISION_CHANGE(BlastExit, "RemainingOf", false, "S", TEXT("")); return 0.f; }
    TArray<FStatusDisplaySnapshot> Snaps;
    S->GetStatusSnapshots(Snaps);
    for (const FStatusDisplaySnapshot& X : Snaps) if (X.StatusId == Id) return X.RemainingDuration;
    return 0.f;
}

// 同一目標同一反應的冷卻（秒）
bool OnCooldown(const TCHAR* Key, ICombatant* C, float Seconds)
{
    static TMap<FString, double> Last;
    const FString K = FString::Printf(TEXT("%s_%p"), Key, C);
    const double Now = FPlatformTime::Seconds();
    if (const double* T0 = Last.Find(K)) if (Now - *T0 < Seconds) return true;
    Last.Add(K, Now);
    return false;
}

bool InMat(FCtx& C, ICombatant* T, M Mat)
{
    if (!C.TW || !T) { SC_DECISION_CHANGE(BlastExit, "InMat", false, "C_TW_T", TEXT("")); return false; }
    const FGridPos P = T->GetPosition();
    return C.TW->GetTile(P.X, P.Y, P.Z) == Mat;
}

float Dist(const FGridPos& A, const FGridPos& B)
{
    const float X = float(A.X - B.X), Y = float(A.Y - B.Y), Z = float(A.Z - B.Z);
    return FMath::Sqrt(X*X + Y*Y + Z*Z);
}

// 設計半徑（遊戲單位）→ 掃方塊的 tile 半徑，上限 Phenomenon::ReactionScanCapUnits（效能；見 docs/審查-距離單位.md）
int32 Rx(float Units) { return FMath::Max(1, WorldScale::UnitsI(FMath::Min(Units, Phenomenon::ReactionScanCapUnits))); }

// 球形範圍內逐格（含空氣）
void ForSphere(FCtx& C, int32 R, TFunction<void(int32, int32, int32, M)> Fn)
{
    if (!C.TW) { SC_DECISION_CHANGE(BlastExit, "ForSphere", false, "C_TW", TEXT("")); return; }
    for (int32 dy = -R; dy <= R; ++dy)
    for (int32 dz = -R; dz <= R; ++dz)
    for (int32 dx = -R; dx <= R; ++dx)
    {
        if (dx*dx + dy*dy + dz*dz > R*R) { SC_EXIT(BlastExit, "ForSphere", "dx_dx_dy_dy_dz_dz_R_R"); continue; }
        const int32 x = C.P.X + dx, y = C.P.Y + dy, z = C.P.Z + dz;
        if (!C.TW->InBounds(x, y, z)) { SC_EXIT(BlastExit, "ForSphere", "C_TW_InBounds_x_y_z"); continue; }
        Fn(x, y, z, C.TW->GetTile(x, y, z));
    }
}

void ForEntities(FCtx& C, float R, TFunction<void(ICombatant&)> Fn)
{
    if (!C.Reg) { SC_DECISION_CHANGE(BlastExit, "ForEntities", false, "C_Reg", TEXT("")); return; }
    for (ICombatant* X : C.Reg->GetAllAlive())
        if (X && Dist(X->GetPosition(), C.P) <= R) Fn(*X);
}

void Convert(FCtx& C, int32 R, M From, M To, float Chance = 1.f)
{
    ForSphere(C, R, [&](int32 x, int32 y, int32 z, M Mat) {
        if (Mat == From && (Chance >= 1.f || GRng.FRand() < Chance)) C.TW->SetTile(x, y, z, To);
    });
}

void Override(FCtx& C, int32 R, const FTileOverride& O, float Sec, TFunction<bool(M)> Filter = nullptr)
{
    if (C.TW) C.TW->ApplyTileOverrideSphere(C.P.X, C.P.Y, C.P.Z, R, O, Sec, Filter);
}

FTileOverride Lum(int32 Delta) { FTileOverride O; O.LuminanceDelta = Delta; return O; }

void FillGas(FCtx& C, int32 R, M Gas, float Density)
{
    ForSphere(C, R, [&](int32 x, int32 y, int32 z, M Mat) {
        if (Mat == M::Air && GRng.FRand() < Density) C.TW->SetTile(x, y, z, Gas);
    });
}

void Knock(FCtx& C, ICombatant& X, float P)
{
    FKnockbackSpec S;
    S.ForceLevel = P;
    const FVector2D Out(float(X.GetPosition().X - C.P.X), float(X.GetPosition().Z - C.P.Z));
    S.Dir = Out.IsNearlyZero() ? C.Dir : Out;
    FCombatResolver::ApplyKnockback(X, S);
}

void Spell(FCtx& C, ICombatant* X, float Dmg, E Elem) { if (X) FCombatResolver::DealSpellDamage(*X, Dmg, Elem, NAME_None, C.Caster); }

bool IsFloraTile(M Mat) { return Mat == M::Wood || Mat == M::Leaves || Mat == M::FallenLeaf || Mat == M::Wood_Rotten; }
bool IsMetalTile(M Mat) { return FMaterialRegistry::Get(Mat).NativeElement == E::Metal; }
bool IsNotAir(M Mat) { return Mat != M::Air; }

// ══ 33 條（docs/設定-元素作用與克制.md §九）══════════════════════════════
void Rx0(FCtx& C)   // 斫伐
{
    ForSphere(C, Rx(3.f), [&](int32 x, int32 y, int32 z, M Mat) { if (IsFloraTile(Mat)) C.TW->DestroyTile(x, y, z, EDestroyReason::Slash); });
    Add<FBleedStatus>(C.T, HasElem(C.T, E::Wood) ? 2 : 1);
}

void Rx1(FCtx& C)   // 脆裂
{
    FTileOverride O; O.BrittlenessMul = 1.5f;
    Override(C, Rx(3.f), O, 8.f, IsMetalTile);
    if (Has(C.T, AbnormalStatusId::Frozen))
    {
        if (!OnCooldown(TEXT("brittle"), C.T, 5.f))
        {
            Remove(C.T, AbnormalStatusId::Frozen);
            FCombatResolver::DealTrueDamage(*C.T, C.T->GetMaxHp() * 0.06f);
            Add<FBleedStatus>(C.T, 1);
        }
    }
    else Add<FFrostbiteStatus>(C.T, 1);
}

void Rx2(FCtx& C)   // 鋒嘯
{
    for (int32 i = 1; i <= 8; ++i)
    {
        const int32 x = C.P.X + FMath::RoundToInt(C.Dir.X * i), z = C.P.Z + FMath::RoundToInt(C.Dir.Y * i);
        if (!C.TW || !C.TW->InBounds(x, C.P.Y, z)) { SC_EXIT(BlastExit, "Rx2", "C_TW_C_TW_InBounds_x_C_P_Y_z"); continue; }
        const M Mat = C.TW->GetTile(x, C.P.Y, z);
        if (Mat == M::Leaves || Mat == M::FallenLeaf || Mat == M::Grass) C.TW->SetTile(x, C.P.Y, z, M::Air);
    }
    ForEntities(C, WorldScale::Units(9.f), [&](ICombatant& X) {
        const FVector2D Rel(float(X.GetPosition().X - C.P.X), float(X.GetPosition().Z - C.P.Z));
        const float Along = float(FVector2D::DotProduct(Rel, C.Dir));
        const float Side  = FMath::Abs(float(Rel.X * C.Dir.Y - Rel.Y * C.Dir.X));
        if (&X != C.T && (Along < 0.f || Along > 8.f || Side > 1.5f)) { SC_DECISION_CHANGE(BlastExit, "Rx2", false, "X_C_T_Along_0_f_Along_8_f_Side_1_5f", TEXT("")); return; }
        Add<FBleedStatus>(&X, 2);
        FKnockbackSpec S; S.ForceLevel = 4.f; S.Dir = C.Dir;
        FCombatResolver::ApplyKnockback(X, S);
    });
}

void Rx3(FCtx& C)   // 蝕金
{
    FTileOverride O; O.HardnessMul = 0.5f;
    Override(C, Rx(4.f), O, 8.f, IsMetalTile);
    Add<FWeaknessStatus>(C.T, 2);
    Add<FDarkErosionStatus>(C.T, 1);
}

void Rx4(FCtx& C)   // 毒刃
{
    const bool bBleeding = Has(C.T, AbnormalStatusId::Bleed);
    Add<FPoisonStatus>(C.T, bBleeding ? 5 : 3);
    Add<FBleedStatus>(C.T, 2);
}

void Rx5(FCtx& C)   // 凍枯
{
    Convert(C, Rx(5.f), M::Grass, M::Dirt_Dry);
    Convert(C, Rx(5.f), M::Leaves, M::FallenLeaf);
    const bool bWood = HasElem(C.T, E::Wood);
    Add<FFrostbiteStatus>(C.T, bWood ? 4 : 2);
    if (bWood) Add<FWeaknessStatus>(C.T, 1);
}

void Rx6(FCtx& C)   // 播種
{
    Convert(C, Rx(6.f), M::Dirt_Dry, M::Grass, 0.3f);
    ForSphere(C, Rx(6.f), [&](int32 x, int32 y, int32 z, M Mat) {
        if (Mat == M::Grass && GRng.FRand() < 0.2f && y > 0 && C.TW->GetTile(x, y - 1, z) == M::Air) C.TW->SetTile(x, y - 1, z, M::Leaves);
    });
    if (HasElem(C.T, E::Wood) && !OnCooldown(TEXT("sow"), C.T, 3.f)) C.T->RestoreHp(C.T->GetMaxHp() * 0.03f);
}

void Rx7(FCtx& C)   // 光合
{
    Convert(C, Rx(6.f), M::Dirt_Dry, M::Grass, 0.6f);
    if (HasElem(C.T, E::Wood) && C.Ph) C.Ph->StartRegen(C.T->AsActor(), 0.01f, 5.f);
}

void Rx8(FCtx& C)   // 朽木
{
    Convert(C, Rx(4.f), M::Wood, M::Wood_Rotten);
    Convert(C, Rx(4.f), M::Leaves, M::FallenLeaf);
    Convert(C, Rx(4.f), M::Grass, M::Dirt_Dry);
    if (HasElem(C.T, E::Wood)) { Add<FDarkErosionStatus>(C.T, 2); Add<FWeaknessStatus>(C.T, 1); }
    else Add<FDarkErosionStatus>(C.T, 1);
}

void Rx9(FCtx& C)   // 雷擊
{
    ForSphere(C, Rx(2.f), [&](int32 x, int32 y, int32 z, M Mat) {
        if (Mat == M::Wood || Mat == M::Leaves || Mat == M::FallenLeaf) C.TW->ApplyElementalImpact(x, y, z, E::Fire);
    });
    if (HasElem(C.T, E::Wood)) { Spell(C, C.T, 15.f, E::Thunder); Add<FOnFireStatus>(C.T, 1); }
    else Spell(C, C.T, 5.f, E::Thunder);
}

void Rx10(FCtx& C)   // 折光
{
    Override(C, Rx(6.f), Lum(5), 8.f, [](M Mat) { return Mat == M::Water; });
    if (Has(C.T, AbnormalStatusId::Wet)) { Remove(C.T, AbnormalStatusId::Wet); Add<FGlowingStatus>(C.T, 1); }
}

void Rx11(FCtx& C)   // 墨染
{
    FTileOverride O; O.OpacitySet = 255;
    Override(C, Rx(6.f), O, 8.f, [](M Mat) { return Mat == M::Water; });
    if (InMat(C, C.T, M::Water) || Has(C.T, AbnormalStatusId::Wet)) Add<FVisionBlackStatus>(C.T, 2);
}

void Rx12(FCtx& C)   // 汙濁
{
    FTileOverride O; O.ContactSet = static_cast<int32>(EContactEffect::Poison);
    Override(C, Rx(6.f), O, 10.f, [](M Mat) { return Mat == M::Water; });
    Add<FPoisonStatus>(C.T, Has(C.T, AbnormalStatusId::Wet) ? 2 : 1);
}

void Rx13(FCtx& C)   // 燒結
{
    Convert(C, Rx(3.f), M::Dirt_Dry, M::Stone_Cobble);
    int32 N = HasElem(C.T, E::Earth) ? 2 : 0;
    if (C.TW && C.TW->GetTile(C.P.X, C.P.Y + 1, C.P.Z) == M::Sand) N += 1;
    Add<FBurnStatus>(C.T, N);
}

void Rx14(FCtx& C)   // 灼日
{
    Convert(C, Rx(8.f), M::Water, M::Steam, 0.1f);
    Override(C, Rx(8.f), Lum(6), 5.f, IsNotAir);
    ForEntities(C, WorldScale::Units(8.f), [&](ICombatant& X) {
        if (!HasElem(&X, E::Dark)) { SC_DECISION_CHANGE(BlastExit, "Rx14", false, "HasElem_X_E_Dark", TEXT("")); return; }
        Spell(C, &X, X.GetMaxHp() * 0.05f, E::Fire);
        Add<FBlindStatus>(&X, 1, 0.75f);
    });
}

void Rx15(FCtx& C)   // 幽炎
{
    ForSphere(C, Rx(3.f), [&](int32 x, int32 y, int32 z, M Mat) {
        if (Mat != M::Fire) { SC_DECISION_CHANGE(BlastExit, "Rx15", false, "Mat_M_Fire", TEXT("")); return; }
        const uint8 St = C.TW->GetCell(x, y, z).CA_State;
        C.TW->SetTile(x, y, z, M::Fire, static_cast<uint8>(FMath::Min<int32>(255, int32(St) * 2)));
        C.TW->ApplyTileOverride(x, y, z, Lum(-15), 6.f);
    });
    Add<FDarkErosionStatus>(C.T, 1);
    Add<FBurnStatus>(C.T, 1);
    if (Has(C.T, AbnormalStatusId::OnFire))
        Add<FOnFireStatus>(C.T, 1, FMath::Min(7.f, RemainingOf(C.T, AbnormalStatusId::OnFire) + 2.f));
}

void Rx16(FCtx& C)   // 毒焰
{
    int32 Count = 0;
    ForSphere(C, Rx(4.f), [&](int32 x, int32 y, int32 z, M Mat) {
        if (Mat != M::Miasma) { SC_DECISION_CHANGE(BlastExit, "Rx16", false, "Mat_M_Miasma", TEXT("")); return; }
        C.TW->SetTile(x, y, z, M::Fire, static_cast<uint8>(WorldScale::CaTicks(static_cast<float>(GRng.RandRange(30, 90)))));
        ++Count;
    });
    if (Count > 0) { if (C.Ph) C.Ph->Explode(C.P, Phenomenon::EExplosionTier::Small, TArray<E>{ E::Fire }, nullptr, false); }
    else FillGas(C, Rx(2.f), M::Miasma, 1.f);
    const int32 N = FMath::Min(10, Stacks(C.T, AbnormalStatusId::Poison));
    if (N > 0) { Remove(C.T, AbnormalStatusId::Poison); Spell(C, C.T, N * 6.f, E::Fire); }
    else { Add<FBurnStatus>(C.T, 1); Add<FPoisonStatus>(C.T, 1); }
}

void Rx17(FCtx& C)   // 凍土
{
    FTileOverride O; O.HardnessSet = 3.f;
    Override(C, Rx(6.f), O, 8.f, [](M Mat) { return Mat == M::Grass || Mat == M::Dirt_Dry || Mat == M::Sand; });
    if (C.Ph) C.Ph->StartField(UPhenomenonSubsystem::EFieldKind::FrozenGround, C.P);
}

void Rx18(FCtx& C)   // 晶輝
{
    Override(C, Rx(6.f), Lum(6), 8.f, [](M Mat) { return FMaterialRegistry::Get(Mat).NativeElement == E::Earth; });
    if (HasElem(C.T, E::Earth)) Add<FBasicElemResistStatus>(C.T, 1, 3.f);
}

void Rx19(FCtx& C)   // 塌陷
{
    TWeakObjectPtr<AVoxelWorldActor> WVW = AVoxelWorldActor::FindInWorld(C.W);
    const FGridPos Center = C.P;
    if (C.Ph) C.Ph->ScheduleAfter(1.f, [WVW, Center]() {
        AVoxelWorldActor* VW = WVW.Get();
        FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
        if (!TW) { SC_DECISION_CHANGE(BlastExit, "Rx19", false, "TW", TEXT("")); return; }
        const int32 ER = Rx(2.f), EH = Rx(3.f);   // 半徑 2、深 3 遊戲單位（掃方塊有上限）
        for (int32 dx = -ER; dx <= ER; ++dx)
        for (int32 dz = -ER; dz <= ER; ++dz)
        {
            if (dx*dx + dz*dz > ER*ER) { SC_EXIT(BlastExit, "Rx19", "dx_dx_dz_dz_ER_ER"); continue; }
            for (int32 dy = 0; dy <= EH; ++dy)   // 向下（Y 增大）
            {
                const int32 x = Center.X + dx, y = Center.Y + dy, z = Center.Z + dz;
                if (!TW->InBounds(x, y, z)) { SC_EXIT(BlastExit, "Rx19", "TW_InBounds_x_y_z"); continue; }
                const M Mat = TW->GetTile(x, y, z);
                if (Mat == M::Dirt_Dry || Mat == M::Grass || Mat == M::Sand) TW->SetTile(x, y, z, M::Air);
            }
        }
    });
    ForEntities(C, WorldScale::Units(2.f), [&](ICombatant& X) { Add<FDarkErosionStatus>(&X, 1); });
}

void Rx20(FCtx& C)   // 震盪
{
    if (C.Ph) C.Ph->Explode(C.P, Phenomenon::EExplosionTier::Small, TArray<E>{ E::Thunder });
    ForEntities(C, WorldScale::Units(6.f), [&](ICombatant& X) {
        if (!OnCooldown(TEXT("quake"), &X, 3.f)) Add<FDizzyStatus>(&X, 1, 0.5f);
        Add<FParalysisStatus>(&X, 1);
    });
}

void Rx21(FCtx& C)   // 瘠土
{
    Convert(C, Rx(5.f), M::Grass, M::Dirt_Dry);
    Add<FPoisonStatus>(C.T, HasElem(C.T, E::Earth) ? 2 : 1);
}

void Rx22(FCtx& C)   // 寒潮
{
    Convert(C, Rx(10.f), M::Mist, M::Water);
    Convert(C, Rx(10.f), M::Steam, M::Water);
    ForEntities(C, WorldScale::Units(10.f), [&](ICombatant& X) {
        Add<FFrostbiteStatus>(&X, 2);
        Knock(C, X, 3.f);
        if (Has(&X, AbnormalStatusId::Wet)) Add<FFrozenStatus>(&X, 1, 2.f);
    });
}

void Rx23(FCtx& C)   // 霜華
{
    Override(C, Rx(6.f), Lum(5), 5.f, [](M Mat) { return Mat == M::Water || Mat == M::Ice; });
    Add<FGlowingStatus>(C.T, 1);
    Add<FFrostbiteStatus>(C.T, 1);
    if (Has(C.T, AbnormalStatusId::Frozen)) Add<FFrozenStatus>(C.T, 1, 3.f);
}

void Rx24(FCtx& C)   // 冥寒
{
    Override(C, Rx(6.f), Lum(-4), 6.f, IsNotAir);
    Add<FFrostbiteStatus>(C.T, 2);
    Add<FDarkErosionStatus>(C.T, 1);
    Add<FFearStatus>(C.T, 1);
}

void Rx25(FCtx& C)   // 寒毒
{
    const int32 N = Stacks(C.T, AbnormalStatusId::Frostbite);
    if (N > 0) Add<FPoisonStatus>(C.T, FMath::Min(5, N));
    else { Add<FFrostbiteStatus>(C.T, 1); Add<FPoisonStatus>(C.T, 1); }
}

void Rx26(FCtx& C)   // 流光
{
    Convert(C, Rx(8.f), M::Steam, M::Air);
    Convert(C, Rx(8.f), M::Mist, M::Air);
    Convert(C, Rx(8.f), M::Miasma, M::Air);
    Override(C, Rx(8.f), Lum(4), 3.f, IsNotAir);
    ForEntities(C, WorldScale::Units(8.f), [&](ICombatant& X) {
        Remove(&X, AbnormalStatusId::VisionFog);
        Remove(&X, AbnormalStatusId::VisionBlack);
        Remove(&X, AbnormalStatusId::Blind);
    });
}

void Rx27(FCtx& C)   // 陰風
{
    Convert(C, Rx(8.f), M::Fire, M::Air, 0.5f);
    Override(C, Rx(8.f), Lum(-3), 6.f, IsNotAir);
    ForEntities(C, WorldScale::Units(8.f), [&](ICombatant& X) { Add<FFearStatus>(&X, 2); Add<FBadLuckStatus>(&X, 1); });
}

void Rx28(FCtx& C)   // 雷暴
{
    if (C.Ph) C.Ph->StartField(UPhenomenonSubsystem::EFieldKind::Storm, C.P);
    Add<FParalysisStatus>(C.T, 1);
    Knock(C, *C.T, 4.f);
}

void Rx29(FCtx& C)   // 毒瘴
{
    FillGas(C, Rx(8.f), M::Miasma, 0.4f);
    if (C.Ph) C.Ph->StartField(UPhenomenonSubsystem::EFieldKind::MiasmaPoison, C.P);
}

void Rx30(FCtx& C)   // 磷光
{
    Override(C, Rx(4.f), Lum(6), 8.f, IsNotAir);
    FillGas(C, Rx(2.f), M::Miasma, 1.f);
    Add<FPoisonStatus>(C.T, 2);
    Add<FGlowingStatus>(C.T, 1);
}

void Rx31(FCtx& C)   // 幽電
{
    Override(C, Rx(6.f), Lum(-4), 6.f, IsNotAir);
    Add<FParalysisStatus>(C.T, 2);
    Add<FDarkErosionStatus>(C.T, 1);
    Add<FEnergySealStatus>(C.T, 1, 2.f);
}

void Rx32(FCtx& C)   // 電毒
{
    if (C.Ph) C.Ph->StartField(UPhenomenonSubsystem::EFieldKind::ChargedGas, C.P);
    const int32 N = FMath::Min(10, Stacks(C.T, AbnormalStatusId::Poison));
    if (N > 0) { Spell(C, C.T, N * 3.f, E::Thunder); Add<FParalysisStatus>(C.T, 1); }
    else { Add<FPoisonStatus>(C.T, 1); Add<FParalysisStatus>(C.T, 1); }
}

void Rx33(FCtx& C)   // 雷爆
{
    if (C.Ph) C.Ph->Explode(C.P, Phenomenon::EExplosionTier::Large, TArray<E>{ E::Fire, E::Thunder }, C.T);
}

void Rx34(FCtx& C)   // 濃霧
{
    FillGas(C, Rx(8.f), M::Mist, 0.6f);
    ForEntities(C, WorldScale::Units(8.f), [&](ICombatant& X) { Add<FVisionFogStatus>(&X, 1); });
    Add<FVisionFogStatus>(C.T, 1);
}

void Rx35(FCtx& C)   // 超導
{
    FTileOverride O; O.ConductivitySet = 1.f;
    Override(C, Rx(6.f), O, 5.f, [](M Mat) { return Mat == M::Water || Mat == M::Ice; });
    if (Has(C.T, AbnormalStatusId::Paralysis)) Add<FParalysisStatus>(C.T, 1);
    else Add<FParalysisStatus>(C.T, 2);
    if (InMat(C, C.T, M::Water) || InMat(C, C.T, M::Ice))
        ForEntities(C, WorldScale::Units(24.f), [&](ICombatant& X) {
            if (&X != C.T && (InMat(C, &X, M::Water) || InMat(C, &X, M::Ice))) Spell(C, &X, 5.f, E::Thunder);
        });
}

void Rx36(FCtx& C)   // 閃耀
{
    Override(C, Rx(12.f), Lum(15), 0.5f, IsNotAir);
    ForEntities(C, WorldScale::Units(64.f), [&](ICombatant& X) {
        if (&X == C.Caster) { SC_DECISION_CHANGE(BlastExit, "Rx36", false, "X_C_Caster", TEXT("")); return; }
        float Dot = 1.f;
        if (AActor* A = X.AsActor())
        {
            const FVector F = A->GetActorForwardVector();
            const FVector2D To(float(C.P.X - X.GetPosition().X), float(C.P.Z - X.GetPosition().Z));
            Dot = float(F.X * To.X + F.Y * To.Y);
        }
        if (Dot > 0.f) { Add<FBlindStatus>(&X, 1, 1.5f); Add<FDizzyStatus>(&X, 1, 0.5f); }
        else Add<FBlindStatus>(&X, 1, 0.75f);
    });
}

void Rx37(FCtx& C)   // 調和
{
    Convert(C, Rx(12.f), M::Miasma, M::Air);
    if (C.Ph) C.Ph->StartField(UPhenomenonSubsystem::EFieldKind::Harmony, C.P);
    ForEntities(C, WorldScale::Units(48.f), [&](ICombatant& X) {
        if (UElementalAuraComponent* A = X.GetAuraComp()) A->Reset();   // 移除元素附著（天生元素不受影響）
        for (const FName& Id : { AbnormalStatusId::VisionBlack, AbnormalStatusId::VisionFog, AbnormalStatusId::Blind,
                                 AbnormalStatusId::Weakness, AbnormalStatusId::Fear, AbnormalStatusId::BadLuck })
            Remove(&X, Id);
    });
}

void Rx38(FCtx& C)   // 腐化
{
    Convert(C, Rx(6.f), M::Grass, M::Dirt_Dry);
    Convert(C, Rx(6.f), M::Leaves, M::FallenLeaf);
    Convert(C, Rx(6.f), M::Wood, M::Wood_Rotten);
    FillGas(C, Rx(3.f), M::Miasma, 1.f);
    Add<FPoisonStatus>(C.T, HasElem(C.T, E::Wood) ? 5 : 3);
}

void Rx39(FCtx& C)   // 凋零
{
    Convert(C, Rx(8.f), M::Grass, M::Dirt_Dry);
    Convert(C, Rx(8.f), M::Leaves, M::Ash);
    Convert(C, Rx(8.f), M::FallenLeaf, M::Ash);
    Add<FPoisonStatus>(C.T, 1);
    Add<FDarkErosionStatus>(C.T, 1);
    Add<FWitherStatus>(C.T, 1);
}

// ══ 其餘反應的世界效果（2026-12-25 續）：擴散、強磁、紮根、沙塵、超載、幻象、沸騰、燃燒、融化 ══
void RxSpread(FCtx& C)   // 擴散（火＋風）
{
    static const int32 Ox[] = { 1, -1, 0, 0 };
    static const int32 Oz[] = { 0, 0, 1, -1 };
    ForSphere(C, Rx(6.f), [&](int32 x, int32 y, int32 z, M Mat) {
        if (Mat != M::Fire) { SC_DECISION_CHANGE(BlastExit, "RxSpread", false, "Mat_M_Fire", TEXT("")); return; }
        const uint8 St = C.TW->GetCell(x, y, z).CA_State;
        C.TW->SetTile(x, y, z, M::Fire, static_cast<uint8>(FMath::Min(255, FMath::RoundToInt(St * 1.5f))));   // 燃燒時間 ×1.5
        for (int32 k = 0; k < 4; ++k)                                                                          // 橫向蔓延機率提高
        {
            const int32 nx = x + Ox[k], nz = z + Oz[k];
            if (!C.TW->InBounds(nx, y, nz)) { SC_EXIT(BlastExit, "RxSpread", "C_TW_InBounds_nx_y_nz"); continue; }
            const FMaterialData& ND = FMaterialRegistry::Get(C.TW->GetTile(nx, y, nz));
            if ((ND.bFlammable || ND.AutoignitionTemp >= 0.f) && GRng.FRand() < 0.5f) C.TW->ApplyElementalImpact(nx, y, nz, E::Fire);
        }
    });
    if (!Has(C.T, AbnormalStatusId::OnFire)) { SC_DECISION_CHANGE(BlastExit, "RxSpread", false, "Has_C_T_AbnormalStatusId_OnFire", TEXT("")); return; }
    ForEntities(C, WorldScale::Units(6.f), [&](ICombatant& X) {
        if (&X != C.T && !Has(&X, AbnormalStatusId::OnFire)) Add<FOnFireStatus>(&X, 1);   // 傳染一次
    });
    Add<FOnFireStatus>(C.T, 1, FMath::Min(7.f, RemainingOf(C.T, AbnormalStatusId::OnFire) + 2.f));   // +2 秒，上限 7
    Add<FBurnStatus>(C.T, 1);
    if (C.Ph) C.Ph->Explode(C.P, Phenomenon::EExplosionTier::Small, TArray<E>{ E::Fire });          // 小爆炸
}

void RxMagnet(FCtx& C)   // 強磁（土＋金）
{
    if (C.W && C.TW && C.Ph)
    {
        const FVector Dest = WorldScale::TileToWorld(C.P.X, C.P.Y, C.P.Z, C.TW->Height);
        const float R = Phenomenon::MagnetRadiusTiles * WorldScale::TileSizeCm;
        for (TActorIterator<ADroppedItemActor> It(C.W); It; ++It)
            if (Phenomenon::IsMagneticItem(It->ItemId) && FVector::Dist(It->GetActorLocation(), Dest) <= R)
                C.Ph->StartPull(*It, Dest, Phenomenon::MagnetPullSpeedTiles * WorldScale::TileSizeCm, Phenomenon::MagnetPullDuration);
    }
    // 目標含金元素或持有鐵製物品：被拉向攻擊來源（沒有施放者＝反應點朝向攻擊者的方向）；不造成傷害
    if ((HasElem(C.T, E::Metal) || C.T->HasMagneticItem()) && !C.T->IsSuperArmored())
    {
        const float D = FMath::Clamp(Phenomenon::MagnetEntityBaseTiles * (Knockback::ReferenceMass / FMath::Max(1.f, C.T->GetEffectiveMass())), WorldScale::Units(5.f), WorldScale::Units(40.f));
        C.T->ApplyKnockbackMotion(-C.Dir, D, Phenomenon::MagnetEntityDuration, 0.f);
    }
}

void RxRoot(FCtx& C)   // 紮根（土＋木）
{
    Convert(C, Rx(4.f), M::Dirt_Dry, M::Grass);
    // 雜草裝飾 3～5 株（落在半徑 4 格內、有草地且上方是空氣的格；資產 SM_Weed_Grass 沒匯入時靜默略過）
    if (C.TW && C.W)
        if (UDecorationSubsystem* Deco = C.W->GetSubsystem<UDecorationSubsystem>())
        {
            const int32 Want = GRng.RandRange(3, 5);
            int32 Placed = 0;
            for (int32 Try = 0; Try < 24 && Placed < Want; ++Try)
            {
                const int32 WR = Rx(4.f);   // 雜草落點半徑 4 遊戲單位（有上限）
                const int32 x = C.P.X + GRng.RandRange(-WR, WR), z = C.P.Z + GRng.RandRange(-WR, WR), y = C.P.Y;
                for (int32 dy = -2; dy <= 2; ++dy)
                {
                    if (!C.TW->InBounds(x, y + dy, z) || C.TW->GetTile(x, y + dy, z) != M::Grass) { SC_EXIT(BlastExit, "RxRoot", "C_TW_InBounds_x_y_dy_z_C_TW_GetTile_x_y_dy_z_M_Grass"); continue; }
                    if (C.TW->GetTile(x, y + dy - 1, z) != M::Air) { SC_EXIT(BlastExit, "RxRoot", "C_TW_GetTile_x_y_dy_1_z_M_Air"); continue; }
                    const FVector Loc = WorldScale::TileToWorld(x, y + dy - 1, z, C.TW->Height) - FVector(0.f, 0.f, WorldScale::TileSizeCm * 0.5f);
                    FTransform T(FRotator(0.f, GRng.FRand() * 360.f, 0.f), Loc, FVector(FMath::Lerp(0.7f, 1.3f, GRng.FRand())));
                    if (Deco->AddRuntimeDecoration(FName(TEXT("Weed_Grass")), T)) ++Placed;
                    break;
                }
            }
        }
    static TMap<const void*, double> RootEnd;
    const double Now = FPlatformTime::Seconds();
    float Dur = Phenomenon::RootDuration;
    if (const double* End = RootEnd.Find(C.T))
        if (Now < *End + Phenomenon::RootRepeatWindow) Dur = Phenomenon::RootRepeatDuration;   // 解除後 3 秒內再被紮根只有 1 秒
    Add<FRootedStatus>(C.T, 1, Dur);
    RootEnd.Add(C.T, Now + Dur);
    // 解除條件（受火元素傷害、單次傷害 ≥ 最大生命 20%）：FCombatResolver::NotifyDamageTaken
}

void RxDust(FCtx& C)   // 沙塵（土＋風）
{
    Convert(C, Rx(8.f), M::Dirt_Dry, M::Sand, 0.2f);
    TArray<FIntVector> Movers;
    ForSphere(C, Rx(8.f), [&](int32 x, int32 y, int32 z, M Mat) { if (Mat == M::Sand && GRng.FRand() < 0.3f) Movers.Add(FIntVector(x, y, z)); });
    for (const FIntVector& P : Movers)    // 沿風向位移 2～4 格後重新落下（由 CA 處理下落）
    {
        const int32 D = WorldScale::UnitsI(static_cast<float>(GRng.RandRange(2, 4)));   // 位移 2～4 遊戲單位
        const int32 nx = P.X + FMath::RoundToInt(C.Dir.X * D), nz = P.Z + FMath::RoundToInt(C.Dir.Y * D);
        if (C.TW->InBounds(nx, P.Y, nz) && C.TW->GetTile(nx, P.Y, nz) == M::Air)
        {
            C.TW->SetTile(P.X, P.Y, P.Z, M::Air);
            C.TW->SetTile(nx, P.Y, nz, M::Sand);
        }
    }
    if (!Has(C.T, AbnormalStatusId::Wet)) Add<FDustStatus>(C.T, 1);      // 潮濕者免疫沙塵
    Add<FVisionBlackStatus>(C.T, 1);
}

void RxOverload(FCtx& C)   // 超載（雷＋金）的世界效果：導電方塊帶電（實體效果在 UElementalAuraComponent）
{
    if (C.Ph) C.Ph->ChargeConductors(C.P);
}

void RxIllusion(FCtx& C)   // 幻象（光＋金）
{
    Override(C, Rx(4.f), Lum(4), 5.f, IsMetalTile);          // 金屬表面反光（純視覺）
    if (Has(C.T, AbnormalStatusId::Mirror)) { SC_EXIT(BlastExit, "RxIllusion", "Has_C_T_AbnormalStatusId_Mirror"); Add<FMirrorStatus>(C.T, 1, Phenomenon::MirrorDuration); return; }
    Add<FMirrorStatus>(C.T, 1, Phenomenon::MirrorDuration);
    AActor* Owner = C.T->AsActor();
    if (!Owner || !C.W) { SC_DECISION_CHANGE(BlastExit, "RxIllusion", false, "Owner_C_W", TEXT("")); return; }
    const int32 Count = GRng.RandRange(Phenomenon::MirrorMinCount, Phenomenon::MirrorMaxCount);
    for (int32 i = 0; i < Count; ++i)
    {
        const float Ang = GRng.FRand() * 2.f * PI;
        const float Rad = FMath::Lerp(Phenomenon::MirrorMinOffsetTiles, Phenomenon::MirrorMaxOffsetTiles, GRng.FRand()) * WorldScale::TileSizeCm;
        const FVector Off(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad, 0.f);
        if (AMirrorImageActor* Img = C.W->SpawnActor<AMirrorImageActor>(Owner->GetActorLocation() + Off, Owner->GetActorRotation()))
            Img->Init(Owner, Off, Phenomenon::MirrorDuration);
    }
}

void RxFoundry(FCtx& C)   // 熔鑄（火＋金；2026-12-25 我設計，docs/設定-元素作用與克制.md §十）
{
    // 世界：3 格內金屬材質（各種礦）進入「熔融」8 秒：亮度 +8、硬度 ×0.6、接觸＝燃燒；
    // 已經在熔融（或任何臨時覆蓋）中的金屬格再被熱到：30% 完全熔成岩漿流出。
    FTileOverride O;
    O.LuminanceDelta = 8; O.HardnessMul = 0.6f; O.ContactSet = static_cast<int32>(EContactEffect::Burning);
    ForSphere(C, Rx(3.f), [&](int32 x, int32 y, int32 z, M Mat) {
        if (!IsMetalTile(Mat)) { SC_DECISION_CHANGE(BlastExit, "RxFoundry", false, "IsMetalTile_Mat", TEXT("")); return; }
        if (C.TW->HasTileOverride(x, y, z) && GRng.FRand() < 0.3f) C.TW->SetTile(x, y, z, M::Lava);
        else C.TW->ApplyTileOverride(x, y, z, O, 8.f);
    });
    // 實體：目標帶金元素或持鐵製物品＝金屬體，燒傷 2 層＋虛弱 1 層；否則燒傷 1 層。
    const bool bMetalBody = HasElem(C.T, E::Metal) || C.T->HasMagneticItem();
    Add<FBurnStatus>(C.T, bMetalBody ? 2 : 1);
    if (bMetalBody) Add<FWeaknessStatus>(C.T, 1);
    // 3 格內其他金屬體也被餘熱波及：燒傷 1 層
    ForEntities(C, WorldScale::Units(3.f), [&](ICombatant& X) { if (&X != C.T && (HasElem(&X, E::Metal) || X.HasMagneticItem())) Add<FBurnStatus>(&X, 1); });
}

void RxBoil(FCtx& C)   // 沸騰（火＋水）的世界效果：附近的水變蒸氣
{
    Convert(C, Rx(3.f), M::Water, M::Steam, 0.5f);
}

void RxBurn(FCtx& C)   // 燃燒（火＋木）的世界效果：附近可燃材質著火
{
    ForSphere(C, Rx(2.f), [&](int32 x, int32 y, int32 z, M Mat) {
        if (FMaterialRegistry::Get(Mat).bFlammable) C.TW->ApplyElementalImpact(x, y, z, E::Fire);
    });
}

void RxMelt(FCtx& C)   // 融化（火＋冰）的世界效果：冰變水
{
    Convert(C, Rx(4.f), M::Ice, M::Water);
}

using FReactionFn = void (*)(FCtx&);
const TMap<FString, FReactionFn>& Table()
{
    static const TMap<FString, FReactionFn> T = []() {
        TMap<FString, FReactionFn> Out;
        struct FRow { const TCHAR* Name; FReactionFn Fn; };
        static const FRow Rows[] = {
        { TEXT("斫伐"), &Rx0 },
        { TEXT("脆裂"), &Rx1 },
        { TEXT("鋒嘯"), &Rx2 },
        { TEXT("蝕金"), &Rx3 },
        { TEXT("毒刃"), &Rx4 },
        { TEXT("凍枯"), &Rx5 },
        { TEXT("播種"), &Rx6 },
        { TEXT("光合"), &Rx7 },
        { TEXT("朽木"), &Rx8 },
        { TEXT("雷擊"), &Rx9 },
        { TEXT("折光"), &Rx10 },
        { TEXT("墨染"), &Rx11 },
        { TEXT("汙濁"), &Rx12 },
        { TEXT("燒結"), &Rx13 },
        { TEXT("灼日"), &Rx14 },
        { TEXT("幽炎"), &Rx15 },
        { TEXT("毒焰"), &Rx16 },
        { TEXT("凍土"), &Rx17 },
        { TEXT("晶輝"), &Rx18 },
        { TEXT("塌陷"), &Rx19 },
        { TEXT("震盪"), &Rx20 },
        { TEXT("瘠土"), &Rx21 },
        { TEXT("寒潮"), &Rx22 },
        { TEXT("霜華"), &Rx23 },
        { TEXT("冥寒"), &Rx24 },
        { TEXT("寒毒"), &Rx25 },
        { TEXT("流光"), &Rx26 },
        { TEXT("陰風"), &Rx27 },
        { TEXT("雷暴"), &Rx28 },
        { TEXT("毒瘴"), &Rx29 },
        { TEXT("磷光"), &Rx30 },
        { TEXT("幽電"), &Rx31 },
        { TEXT("電毒"), &Rx32 },
        { TEXT("雷爆"), &Rx33 },
        { TEXT("濃霧"), &Rx34 },
        { TEXT("超導"), &Rx35 },
        { TEXT("閃耀"), &Rx36 },
        { TEXT("調和"), &Rx37 },
        { TEXT("腐化"), &Rx38 },
        { TEXT("凋零"), &Rx39 },
        { TEXT("擴散"), &RxSpread },
        { TEXT("強磁"), &RxMagnet },
        { TEXT("紮根"), &RxRoot },
        { TEXT("沙塵"), &RxDust },
        { TEXT("超載"), &RxOverload },
        { TEXT("幻象"), &RxIllusion },
        { TEXT("熔鑄"), &RxFoundry },
        { TEXT("沸騰"), &RxBoil },
        { TEXT("燃燒"), &RxBurn },
        { TEXT("融化"), &RxMelt },
        };
        for (const FRow& R : Rows) Out.Add(R.Name, R.Fn);
        return Out;
    }();
    return T;
}
} // namespace

bool FReactionEffects::Handles(const FString& ReactionName) { return Table().Contains(ReactionName); }

bool FReactionEffects::Trigger(const FString& ReactionName, AActor* Owner, ICombatant* Caster)
{
    const FReactionFn* Fn = Table().Find(ReactionName);
    if (!Fn || !Owner) { SC_DECISION_CHANGE(BlastExit, "FReactionEffects::Trigger", false, "Fn_Owner", TEXT("")); return false; }
    // 特效：元素反應（變體 elem_reaction.<反應名小寫>，找不到退回 elem_reaction；沒素材靜默略過）
    UEffectPlayer::PlayAt(Owner, FName(*(FString(EffectId::ElemReaction) + TEXT(".") + ReactionName.ToLower())), Owner->GetActorLocation());
    UWorld* W = Owner->GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    ICombatant* Target = Reg ? Reg->FindByActor(Owner) : nullptr;
    if (!Target || !Target->IsAlive()) { SC_DECISION_CHANGE(BlastExit, "FReactionEffects::Trigger", false, "Target_Target_IsAlive", TEXT("")); return false; }

    FCtx C;
    C.W      = W;
    C.Reg    = Reg;
    C.Ph     = UPhenomenonSubsystem::Get(Owner);
    AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W);
    C.TW     = VW ? VW->GetTileWorld() : nullptr;
    C.T      = Target;
    C.Caster = Caster;
    C.P      = Target->GetPosition();
    if (Caster)
        C.Dir = FVector2D(float(Target->GetPosition().X - Caster->GetPosition().X), float(Target->GetPosition().Z - Caster->GetPosition().Z));
    else
    {
        const FVector F = Owner->GetActorForwardVector();
        C.Dir = FVector2D(-F.X, -F.Y);            // 沒有施放者：假設攻擊者在目標面前
    }
    C.Dir = C.Dir.GetSafeNormal();
    if (C.Dir.IsNearlyZero()) C.Dir = FVector2D(1.0, 0.0);

    SC_DIAG(Reaction, Info, TEXT("%s @ (%d,%d,%d)"), *ReactionName, C.P.X, C.P.Y, C.P.Z);
    (*Fn)(C);
    return true;
}
