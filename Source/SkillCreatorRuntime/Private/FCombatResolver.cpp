#include "FCombatResolver.h"
#include "ICombatant.h"
#include "ElementCounter.h"
#include "ImpactDamage.h"
#include "UElementalAuraComponent.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"

// 受擊者身體所在格是否為水（Water 材質）。用於「身在水中受到的雷傷 ×2」。
// 以 actor 座標換算 tile（與 ASkillCreatorCharacter::ApplyEnvironmentalDamage 相同的取法）。
static bool IsTargetInWater(ICombatant& Target)
{
    AActor* A = Target.AsActor();
    if (!A) return false;
    UWorld* W = A->GetWorld();
    if (!W) return false;
    FTileWorld3D* TW = nullptr;
    for (TActorIterator<AVoxelWorldActor> It(W); It; ++It)
    {
        TW = It->GetTileWorld();
        break;
    }
    if (!TW) return false;
    const FGridPos P = WorldScale::WorldToTile(A->GetActorLocation(), TW->Height);
    return TW->GetTile(P.X, P.Y, P.Z) == EMaterialType::Water;
}

// ── 私有輔助 ────────────────────────────────────────────────────────────────

bool FCombatResolver::CheckHitDodge(const FCharacterStats& Def, const FCharacterStats* Atk)
{
    if (!Atk) return true;  // 無攻擊者資訊 = 自動命中
    if (Atk->HitRate < 1.f && FMath::FRand() > Atk->HitRate) return false;
    const float ExcessHit = FMath::Max(0.f, Atk->HitRate - 1.f);
    const float EffDodge  = FMath::Max(0.f, Def.DodgeRate - ExcessHit);
    if (FMath::FRand() < EffDodge) return false;
    return true;
}

float FCombatResolver::ApplyCrit(float Base, const FCharacterStats& Def, const FCharacterStats* Atk)
{
    if (!Atk || Base <= 0.f) return Base;
    const float EffCritRate = FMath::Max(0.f, Atk->CritRate - Def.AntiCrit);
    if (FMath::FRand() < EffCritRate)
    {
        const float EffCritMult = FMath::Max(1.f, Atk->CritDmgMult - Def.AntiCritDmgReduction);
        Base *= EffCritMult;
        const float EffSuperRate = FMath::Max(0.f, Atk->SuperCritRate - Def.AntiSuperCritRate);
        if (FMath::FRand() < EffSuperRate)
        {
            const float EffSuperMult = FMath::Max(1.f, Atk->SuperCritDmgMult - Def.AntiSuperCritDmgReduction);
            Base *= EffSuperMult;
        }
    }
    return Base;
}

// ── 公開方法 ─────────────────────────────────────────────────────────────────

// 物理傷害管線對應 FCharacterStats::ResolvePhysicalDmg（H-1 已集中公式）
// DamageTakenBonus 放大進攻方傷害（等效提高 PhysAtk）；
// DefensePenalty 縮減 PhysicalDefense（讓防禦減法算出更高傷害）——
// 兩者都在 ResolvePhysicalDmg 之前套，確保閃避/暴擊公式看到正確的基礎值。
// 攻擊者的攻擊力懲罰倍率：(1 - 懲罰)，夾在 [0,1]
static float AttackPenaltyMult(const FAttackerInfo* Info)
{
    return Info ? (1.f - FMath::Clamp(Info->AttackPenalty, 0.f, 1.f)) : 1.f;
}

FAttackerInfo FCombatResolver::MakeAttackerInfo(const ICombatant& Attacker)
{
    FAttackerInfo Info;
    Info.AttackPenalty = Attacker.GetStatusAttackPenalty();
    if (const UElementalAuraComponent* Aura = Attacker.GetAuraComp())
        Aura->GetElementSet(Info.Elements);
    return Info;
}

void FCombatResolver::DealImpactDamage(ICombatant& Target, float Dmg)
{
    if (Dmg <= 0.f || !Target.IsAlive() || Target.IsInvincible()) return;
    Target.ApplyFinalDamage(Dmg * (1.f + Target.GetStatusDamageTakenBonus()));
}

void FCombatResolver::ResolveCollision(ICombatant& A, ICombatant* B, float RelativeSpeedTilesPerSec)
{
    const float MassB = B ? B->GetStats().Mass : 0.f;       // nullptr＝牆（無限重）
    const ImpactDamage::FCollisionDamage R =
        ImpactDamage::Collision(A.GetStats().Mass, MassB, RelativeSpeedTilesPerSec);
    DealImpactDamage(A, R.DamageA);
    if (B) DealImpactDamage(*B, R.DamageB);
}

void FCombatResolver::ResolveItemCollision(ICombatant& Victim, float ItemMass, float RelativeSpeedTilesPerSec)
{
    const ImpactDamage::FCollisionDamage R =
        ImpactDamage::Collision(Victim.GetStats().Mass, ItemMass, RelativeSpeedTilesPerSec);
    DealImpactDamage(Victim, R.DamageA);
}

float FCombatResolver::ApplyKnockback(ICombatant& Target, const FKnockbackSpec& Spec, float Falloff)
{
    if (!Target.IsAlive() || Target.IsSuperArmored()) return 0.f;
    const FCharacterStats& S = Target.GetStats();
    const float P = Spec.ForceLevel * FMath::Clamp(Falloff, 0.f, 1.f);
    const float D = Knockback::Distance(P, S.Mass, S.KnockbackResistance);
    if (D < Knockback::MinDistanceTiles) return 0.f;
    Target.ApplyKnockbackMotion(Spec.Dir, D, Knockback::Duration(D), Spec.UpwardCoef * D);
    return D;
}

void FCombatResolver::ApplyGroupKnockback(const TArray<ICombatant*>& Targets, FGridPos Center,
                                          float RadiusTiles, const FKnockbackSpec& Spec)
{
    for (ICombatant* T : Targets)
    {
        if (!T || !T->IsAlive()) continue;
        const FGridPos P = T->GetPosition();
        const float Dx = static_cast<float>(P.X - Center.X);
        const float Dy = static_cast<float>(P.Y - Center.Y);
        const float Dz = static_cast<float>(P.Z - Center.Z);
        const float Dist = FMath::Sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
        const float Falloff = Knockback::Falloff(Dist, RadiusTiles);
        if (Falloff <= 0.f) continue;
        FKnockbackSpec S = Spec;
        const FVector2D Out(Dx, Dz);                       // 由爆心向外（水平）
        if (!Out.IsNearlyZero()) S.Dir = Out;
        ApplyKnockback(*T, S, Falloff);
    }
}

void FCombatResolver::DealSpellDamage(ICombatant& Target, float Dmg, ESkillElementType Elem,
                                      FName ManaTypeKey, const ICombatant* Caster)
{
    FAttackerInfo Info;
    const FAttackerInfo* InfoPtr = nullptr;
    const FCharacterStats* Atk   = nullptr;
    if (Caster)
    {
        Info    = MakeAttackerInfo(*Caster);
        InfoPtr = &Info;
        Atk     = &Caster->GetStats();
    }
    if (Elem != ESkillElementType::None)
        Target.TakeElementalDamage(Dmg, Elem, /*bEnergyDefenseApplies=*/true, Atk, InfoPtr);
    else
        Target.TakeEnergyDamage(Dmg, ManaTypeKey, Atk, InfoPtr);

    // 風元素命中 → 擊退（擊退力 P＝8 格；沿「施法者→目標」的水平方向；docs/設定-擊退.md）
    if (Elem == ESkillElementType::Wind && Target.IsAlive())
    {
        FKnockbackSpec Spec;
        Spec.ForceLevel = Knockback::WindForceLevel;
        if (Caster)
        {
            const FGridPos A = Caster->GetPosition();
            const FGridPos B = Target.GetPosition();
            const FVector2D Away(static_cast<double>(B.X - A.X), static_cast<double>(B.Z - A.Z));
            if (!Away.IsNearlyZero()) Spec.Dir = Away;
        }
        ApplyKnockback(Target, Spec);
    }
}

bool FCombatResolver::TakePhysicalDamage(ICombatant& Target, float Dmg, const FCharacterStats* Atk,
                                         const FAttackerInfo* AttackerInfo)
{
    // Phase C-4：無敵期間所有傷害歸零（ApplyFinalDamage(0) 跳過 ActionBus 等副作用）
    if (Target.IsInvincible()) return false;
    const float DmgBonus = Target.GetStatusDamageTakenBonus();
    const float DefPen   = Target.GetStatusDefensePenalty();

    // 攻擊者的攻擊力懲罰（虛弱、恐懼…）：2026-12-24 起由 AttackerInfo 傳入
    const float AdjDmg = Dmg * (1.f + DmgBonus) * AttackPenaltyMult(AttackerInfo);

    FCharacterStats DefCopy = Target.GetStats();
    DefCopy.PhysicalDefense       *= (1.f - DefPen);
    DefCopy.PhysicalDamageReduction *= (1.f - DefPen);

    const float Final = FCharacterStats::ResolvePhysicalDmg(AdjDmg, DefCopy, Atk);
    if (Final < 0.f) return false;  // miss / dodge
    Target.ApplyFinalDamage(Final);
    return true;
}

// 能量傷害：命中/閃避 → 4步防禦 → 暴擊
// 對應 ABeastCharacter::TakeEnergyDamage + ASkillCreatorCharacter::TakeEnergyDamage（邏輯完全一致）
void FCombatResolver::TakeEnergyDamage(ICombatant& Target, float Dmg, FName ManaTypeKey, const FCharacterStats* Atk,
                                       const FAttackerInfo* AttackerInfo)
{
    if (Target.IsInvincible()) return;  // Phase C-4
    const FCharacterStats& Def = Target.GetStats();
    if (!CheckHitDodge(Def, Atk)) return;

    Dmg *= (1.f + Target.GetStatusDamageTakenBonus()) * AttackPenaltyMult(AttackerInfo);
    const float EffEnergyDef = Def.EnergyDefense * (1.f - FMath::Clamp(Target.GetStatusEnergyDefensePenalty(), 0.f, 1.f));

    float Step1 = FMath::Max(0.f, Dmg    - Def.GetMpDefense(ManaTypeKey));
    float Step2 = FMath::Max(0.f, Step1  - EffEnergyDef);
    float Step3 = FMath::Max(0.f, Step2  - Def.GetMpDamageReduction(ManaTypeKey));
    float Final = FMath::Max(0.f, Step3  - Def.EnergyDamageReduction);
    Final = ApplyCrit(Final, Def, Atk);
    Target.ApplyFinalDamage(Final);
}

// 元素傷害：命中/閃避 → 元素抗性比例減傷 → 可選能量防禦 → 暴擊
// 對應 ABeastCharacter/ANPCCharacter/ASkillCreatorCharacter::TakeElementalDamage（邏輯完全一致）
void FCombatResolver::TakeElementalDamage(ICombatant& Target, float Dmg, ESkillElementType Elem,
                                          bool bEnergyDefenseApplies, const FCharacterStats* Atk,
                                          const FAttackerInfo* AttackerInfo)
{
    if (Target.IsInvincible()) return;  // Phase C-4
    const FCharacterStats& Def = Target.GetStats();
    if (!CheckHitDodge(Def, Atk)) return;

    Dmg *= (1.f + Target.GetStatusDamageTakenBonus()) * AttackPenaltyMult(AttackerInfo);
    const float EffEnergyDef = Def.EnergyDefense * (1.f - FMath::Clamp(Target.GetStatusEnergyDefensePenalty(), 0.f, 1.f));

    // 元素克制（docs/設定-元素作用與克制.md §四）：用「被打前」的元素集合。
    // 攻方元素＝攻擊者實體身上的元素（AttackerInfo；沒有就空）＋這次傷害帶的元素。
    // 乘區在元素抗性之前；抗性、能量防禦、暴擊照原順序疊後面。
    if (Elem != ESkillElementType::None)
    {
        TArray<ESkillElementType> AtkSet;
        if (AttackerInfo) AtkSet = AttackerInfo->Elements;
        AtkSet.AddUnique(Elem);
        TArray<ESkillElementType> DefSet;
        if (const UElementalAuraComponent* Aura = Target.GetAuraComp())
            Aura->GetElementSet(DefSet);
        Dmg *= ElementCounter::DamageMultiplier(AtkSet, DefSet);
    }
    // 身在水中受到的任何雷元素傷害 ×2（已定：通則，不限超載）
    if (Elem == ESkillElementType::Thunder && IsTargetInWater(Target))
        Dmg *= 2.f;

    float Final;
    if (Target.HasBasicElemResistance())
    {
        // Phase C-4 基礎元素抵抗：先套能量防禦層，再套元素抗性（高抗性 build）
        float After = FMath::Max(0.f, Dmg - EffEnergyDef);
        After       = FMath::Max(0.f, After - Def.EnergyDamageReduction);
        const float Resistance = FMath::Clamp(Def.GetElemResistance(Elem), 0.f, 1.f);
        Final = After * (1.f - Resistance);
    }
    else
    {
        const float Resistance = FMath::Clamp(Def.GetElemResistance(Elem), 0.f, 1.f);
        float Step1 = Dmg * (1.f - Resistance);
        Final = Step1;
        if (bEnergyDefenseApplies)
        {
            Final = FMath::Max(0.f, Step1 - EffEnergyDef);
            Final = FMath::Max(0.f, Final - Def.EnergyDamageReduction);
        }
    }
    Final = FMath::Max(0.f, Final);
    Final = ApplyCrit(Final, Def, Atk);
    Target.ApplyFinalDamage(Final);
}
