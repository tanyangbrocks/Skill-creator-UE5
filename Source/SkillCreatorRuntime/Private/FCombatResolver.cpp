#include "FCombatResolver.h"
#include "DiagLog.h"
#include "UEffectPlayer.h"
#include "EffectIds.h"
#include "ActionBus.h"
#include "UCombatStateSubsystem.h"
#include "Engine/GameInstance.h"
#include "MaterialRegistry.h"
#include "ICombatant.h"
#include "ElementCounter.h"
#include "ImpactDamage.h"
#include "UElementalAuraComponent.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Knockback.h"
#include "UCombatantRegistrySubsystem.h"
#include "USpellCaster.h"
#include "ISpellCasterHost.h"
#include "USpecialStatusComponent.h"
#include "UEmotionComponent.h"
#include "EmotionHooks.h"
#include "CelestialFx.h"
#include "AbnormalStatusEffects.h"
#include "Phenomenon.h"

// 受擊者身體所在格是否為水（Water 材質）。用於「身在水中受到的雷傷 ×2」。
// 以 actor 座標換算 tile（與 ASkillCreatorCharacter::ApplyEnvironmentalDamage 相同的取法）。
static bool IsTargetInWater(ICombatant& Target)
{
    AActor* A = Target.AsActor();
    if (!A) { SC_DECISION_CHANGE(CombatExit, "IsTargetInWater", false, "A", TEXT("")); return false; }
    UWorld* W = A->GetWorld();
    if (!W) { SC_DECISION_CHANGE(CombatExit, "IsTargetInWater", false, "W", TEXT("")); return false; }
    FTileWorld3D* TW = nullptr;
    for (TActorIterator<AVoxelWorldActor> It(W); It; ++It)
    {
        TW = It->GetTileWorld();
        break;
    }
    if (!TW) { SC_DECISION_CHANGE(CombatExit, "IsTargetInWater", false, "TW", TEXT("")); return false; }
    const FGridPos P = WorldScale::WorldToTile(A->GetActorLocation(), TW->Height);
    return FMaterialRegistry::IsWater(TW->GetTile(P.X, P.Y, P.Z));
}

// 受傷後通知（2026-12-25）：紮根（Rooted）被火元素傷害或單次傷害 ≥ 最大生命 20% 解除
// 2026-12-28 增益：隱匿受傷解除；吸收（受到傷害的一部分轉成護盾／生命／MP）；反傷（反彈給攻擊者）；攻擊者的吸血（造成傷害轉成生命）。
// SourceActor＝攻擊者（沒有資料傳 nullptr，反傷與吸血就不會觸發）
static void NotifyDamageTaken(ICombatant& T, float Final, ESkillElementType Elem, AActor* SourceActor = nullptr)
{
    if (Final <= 0.f) { SC_DECISION_CHANGE(CombatExit, "NotifyDamageTaken", false, "Final_0_f", TEXT("")); return; }
    UWorld* W = T.AsActor() ? T.AsActor()->GetWorld() : nullptr;
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    // 特效：受擊火花（有元素＝元素命中，變體 elem_hit.<元素小寫>，找不到退回 elem_hit，再沒有就不播）；沒素材時靜默略過
    if (AActor* HitActor = T.AsActor())
    {
        const FVector HitPos = HitActor->GetActorLocation();
        if (Elem != ESkillElementType::None)
            UEffectPlayer::PlayAt(HitActor, FName(*(FString(EffectId::ElemHit) + TEXT(".") + SkillElement::ToId(Elem).ToString().ToLower())), HitPos);
        else
            UEffectPlayer::PlayAt(HitActor, FName(EffectId::HitSpark), HitPos);
    }
    // 連擊（2027-01-01，docs/plan-連擊系統.md）：受害者被打中斷連擊；攻擊者（已知且與受害者敵對）登記一次打擊
    if (W) if (UGameInstance* CGI = W->GetGameInstance()) if (UCombatStateSubsystem* Cs = CGI->GetSubsystem<UCombatStateSubsystem>())
    {
        if (IElementalTarget* TT = T.AsElementalTarget()) Cs->RegisterComboHurt(TT->GetEntityId());
        if (SourceActor && Reg)
            if (ICombatant* Src = Reg->FindByActor(SourceActor))
                if (Src != &T && Src->IsHostileTo(T))
                    if (IElementalTarget* ST = Src->AsElementalTarget()) Cs->RegisterComboHit(ST->GetEntityId());
    }
    // 情緒事件（2026-12-31，docs/設定-情緒系統.md）：受傷（依占最大生命的比例分一般／重擊）、死亡時附近同伴難過、擊殺者高興
    if (AActor* TA = T.AsActor())
        if (UEmotionComponent* Em = TA->FindComponentByClass<UEmotionComponent>())
        {
            const float Ratio = T.GetMaxHp() > 0.f ? Final / T.GetMaxHp() : 0.f;
            if (Ratio >= 0.30f) Em->OnEvent(TEXT("heavy_hit_taken"));
            else if (Ratio >= 0.10f) Em->OnEvent(TEXT("hit_taken"));
        }
    if (SourceActor && Reg)   // 被不敵對的人（同伴、友軍）打到＝被背叛
        if (ICombatant* Src = Reg->FindByActor(SourceActor))
            if (Src != &T && !Src->IsHostileTo(T) && Src->IsAlive())
                if (AActor* TA2 = T.AsActor()) if (UEmotionComponent* Em2 = TA2->FindComponentByClass<UEmotionComponent>()) Em2->OnEvent(TEXT("betrayed"), FMath::Clamp(Final / FMath::Max(1.f, T.GetMaxHp()) * 4.f, 0.3f, 1.f));
    if (!T.IsAlive() && Reg)
    {
        const FGridPos DeadPos = T.GetPosition();
        const float NearTiles = WorldScale::Units(20.f);   // 20 格內的同伴看得到
        for (ICombatant* Other : Reg->GetAllAlive())
        {
            if (!Other || Other == &T || Other->IsHostileTo(T)) { SC_EXIT(CombatExit, "NotifyDamageTaken", "Other_Other_T_Other_IsHostileTo_T"); continue; }
            const float Dx = float(Other->GetPosition().X - DeadPos.X), Dz = float(Other->GetPosition().Z - DeadPos.Z);
            if (Dx * Dx + Dz * Dz > NearTiles * NearTiles) { SC_EXIT(CombatExit, "NotifyDamageTaken", "Dx_Dx_Dz_Dz_NearTiles_NearTiles"); continue; }
            if (AActor* OA = Other->AsActor()) if (UEmotionComponent* Em = OA->FindComponentByClass<UEmotionComponent>()) Em->OnEvent(TEXT("ally_died"));
        }
        if (SourceActor)
            if (UEmotionComponent* KillerEm = SourceActor->FindComponentByClass<UEmotionComponent>())
            {
                ICombatant* Killer = Reg->FindByActor(SourceActor);
                const bool bStrong = Killer && T.GetMaxHp() >= Killer->GetMaxHp() * 1.5f;
                KillerEm->OnEvent(bStrong ? FName(TEXT("kill_strong")) : FName(TEXT("kill_normal")));
            }
    }
    if (USpecialStatusComponent* SS = T.GetSpecialStatusComp())
    {
        if (SS->bStealthed) SS->RemoveStatus(AbnormalStatusId::Stealth, T.AsElementalTarget());   // 隱匿：受傷解除
        // 吸收：0 護盾（沿用 ActionBus 的 DamageShield 濾鏡）、1 生命、2 MP
        if (AActor* Own = T.AsActor())
        {
            if (SS->AbsorbRatio[1] > 0.f) T.RestoreHp(Final * SS->AbsorbRatio[1]);
            if (SS->AbsorbRatio[0] > 0.f || SS->AbsorbRatio[2] > 0.f)
                if (USpellCaster* SC = Own->FindComponentByClass<USpellCaster>())
                    if (ISpellCasterHost* Host = SC->GetHost())
                    {
                        if (SS->AbsorbRatio[2] > 0.f) Host->HostRefundMana(Final * SS->AbsorbRatio[2]);
                        if (SS->AbsorbRatio[0] > 0.f) Host->HostActionBus().RegisterFilter("DamageShield", "Cancel", false, Final * SS->AbsorbRatio[0], 0.f);
                    }
        }
        // 反傷：反彈給攻擊者（真實傷害；反彈的傷害不帶攻擊者，所以不會再被反傷、吸血）
        if (SS->ThornsRatio > 0.f && SourceActor && Reg)
            if (ICombatant* Src = Reg->FindByActor(SourceActor))
                if (Src != &T && Src->IsAlive()) FCombatResolver::DealTrueDamage(*Src, Final * SS->ThornsRatio);
        if (SS->HasStatus(AbnormalStatusId::Rooted) && (Elem == ESkillElementType::Fire || Final >= T.GetMaxHp() * Phenomenon::RootBreakHpRatio))
            SS->RemoveStatus(AbnormalStatusId::Rooted, T.AsElementalTarget());
    }
    // 攻擊者的吸血：造成傷害的一部分轉成自己的生命
    if (SourceActor && Reg)
        if (ICombatant* Src = Reg->FindByActor(SourceActor))
            if (Src != &T && Src->IsAlive())
                if (USpecialStatusComponent* SrcSS = Src->GetSpecialStatusComp())
                    if (SrcSS->LifestealRatio > 0.f) Src->RestoreHp(Final * SrcSS->LifestealRatio);
}

// ── 身體部位（2026-12-26；docs/設定-身體部位.md）─────────────────────────────
// 命中位置換成部位：點→單一部位（落在身體外就夾進方盒，取最近的部位）；球形範圍→範圍攻擊規則（碰軀幹算軀幹、只碰頭算頭…）
struct FPartHit { const FBodyPartDef* Part = nullptr; float YFrac = 0.5f; };

static FPartHit ResolvePartHit(ICombatant& T, const FAttackerInfo* Info)
{
    FPartHit R;
    if (!Info || !Info->Hit.IsValid()) { SC_DECISION_CHANGE(CombatExit, "ResolvePartHit", false, "Info_Info_Hit_IsValid", TEXT("")); return R; }
    const FBodyBoxTile B = T.GetBodyBoxTile();
    if (!B.bValid) { SC_DECISION_CHANGE(CombatExit, "ResolvePartHit", false, "B_bValid", TEXT("")); return R; }
    const FBodyPartTable& Tab = T.GetBodyPartTable();
    // 全部換成「格」（連續座標）再判：部位表直接用格寫（做法 A）
    const float G = static_cast<float>(WorldScale::GrainCurrent);
    const FVector2D FeetXZ(B.FeetTile.X / G, B.FeetTile.Z / G);
    const FVector2D HitXZ(Info->Hit.Center.X / G, Info->Hit.Center.Z / G);
    float X = 0.f, Y = 0.f, Z = 0.f;
    BodyParts::ProjectHitUnits3(FeetXZ, HitXZ, B.FacingXZ, static_cast<float>((B.FeetTile.Y - Info->Hit.Center.Y) / G), X, Y, Z);
    const FBodyPartDef* Part;
    if (Info->Hit.Kind == FDamageHitLocation::EKind::Area)
    {
        const float Rad = Info->Hit.RadiusTiles / G;
        Part = Tab.ResolveArea(X - Rad, X + Rad, Y - Rad, Y + Rad, Z - Rad, Z + Rad);
    }
    else
    {
        Part = Tab.FindByPointClamped(X, Y, Z);   // 沒打在身體方盒內（投射物 tile 與方盒邊緣有出入）就夾進方盒取最近的部位
    }
    if (!Part) { SC_DECISION_CHANGE(CombatExit, "ResolvePartHit", false, "Part", TEXT("")); return R; }
    R.Part = Part;
    R.YFrac = Part->AlongFromFoot(Y, Z);   // 命中點沿部位長軸離腳端的比例（站、蹲沿 Y；滑鏟的腿沿 Z）
    return R;
}

// 實際扣血後累計該部位傷勢（暫時重傷）；真實傷害與撞擊傷害不走這裡
static void RecordInjury(ICombatant& T, const FPartHit& P, float Final)
{
    if (!P.Part || Final <= 0.f) { SC_DECISION_CHANGE(CombatExit, "RecordInjury", false, "P_Part_Final_0_f", TEXT("")); return; }
    if (USpecialStatusComponent* SS = T.GetSpecialStatusComp()) SS->OnPartDamaged(*P.Part, Final, T.GetMaxHp());
}

// 元素命中效果（2026-12-26；docs/設定-元素作用與克制.md §九）：只在「元素命中事件」觸發（持續傷害每次跳傷不算），同一目標同一元素 1 秒內最多一次。
//   風：吹散（移除視線遮蔽：霧、沙塵；擊退另外在 DealSpellDamage）。
//   光：發光 5 秒（醒目標記）、驅暗（移除所有層視線遮蔽：黑）。
//   暗：加 1 層視線遮蔽：黑、1 層暗蝕；滅光（移除發光）。
//   毒：加 1 層中毒（自然回復 ×0.5 由角色的回血處理）。
static void ApplyElementHitEffects(ICombatant& Target, ESkillElementType Elem)
{
    if (Elem != ESkillElementType::Wind && Elem != ESkillElementType::Light && Elem != ESkillElementType::Dark && Elem != ESkillElementType::Poison) { SC_DECISION_CHANGE(CombatExit, "ApplyElementHitEffects", false, "Elem_ESkillElementType_Wind_Elem_ESkillElementType_Light", TEXT("")); return; }
    USpecialStatusComponent* SS = Target.GetSpecialStatusComp();
    if (!SS || !Target.IsAlive() || !SS->TryElementHit(Elem)) { SC_DECISION_CHANGE(CombatExit, "ApplyElementHitEffects", false, "SS_Target_IsAlive_SS_TryElementHit_Elem", TEXT("")); return; }
    IElementalTarget* ET = Target.AsElementalTarget();
    switch (Elem)
    {
    case ESkillElementType::Wind:
        SS->RemoveStatus(AbnormalStatusId::VisionFog, ET);
        SS->RemoveStatus(AbnormalStatusId::Dust, ET);
        break;
    case ESkillElementType::Light:
        SS->ApplyStatus(MakeUnique<FGlowingStatus>(), ET);
        SS->RemoveStatus(AbnormalStatusId::VisionBlack, ET);
        break;
    case ESkillElementType::Dark:
        SS->ApplyStatus(MakeUnique<FVisionBlackStatus>(), ET);
        SS->ApplyStatus(MakeUnique<FDarkErosionStatus>(), ET);
        SS->RemoveStatus(AbnormalStatusId::Glowing, ET);
        break;
    case ESkillElementType::Poison:
        SS->ApplyStatus(MakeUnique<FPoisonStatus>(), ET);
        break;
    default: break;
    }
}

// ── 私有輔助 ────────────────────────────────────────────────────────────────

bool FCombatResolver::CheckHitDodge(const FCharacterStats& Def, const FCharacterStats* Atk)
{
    if (!Atk) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::CheckHitDodge", false, "Atk", TEXT("")); return true; }
    if (Atk->HitRate < 1.f && FMath::FRand() > Atk->HitRate) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::CheckHitDodge", false, "Atk_HitRate_1_f_FMath_FRand_Atk_HitRate", TEXT("")); return false; }
    const float ExcessHit = FMath::Max(0.f, Atk->HitRate - 1.f);
    const float EffDodge  = FMath::Max(0.f, Def.DodgeRate - ExcessHit);
    if (FMath::FRand() < EffDodge) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::CheckHitDodge", false, "FMath_FRand_EffDodge", TEXT("")); return false; }
    return true;
}

// 情緒的防禦修飾（2026-12-31）：DefenseMul<1（憤怒、亢奮）＝多受傷、>1＝少受傷；夾在 0.5～1.5
static float EmotionDefended(ICombatant& T, float Final)
{
    AActor* A = T.AsActor();
    if (A && CelestialFx::IsLocalPlayer(A)) Final *= CelestialFx::MonsterPowerMul(A);   // 魔神夜：玩家受到的傷害 ×1.2（怪物強度；2027-01-01）
    return A ? Final / FMath::Clamp(EmotionHooks::Mods(A).DefenseMul, 0.5f, 1.5f) : Final;
}

static FName GDamageSourceTag = NAME_None;
FDamageSourceScope::FDamageSourceScope(FName Tag) : Prev(GDamageSourceTag) { GDamageSourceTag = Tag; }
FDamageSourceScope::~FDamageSourceScope() { GDamageSourceTag = Prev; }
FName FDamageSourceScope::Current() { return GDamageSourceTag; }

// 〔免疫傷害〕（2026-12-31）：依來源標記與元素判斷。爆炸另外由 UPhenomenonSubsystem::Explode 依爆炸等級判斷，這裡不重複擋。
static bool IsDamageTypeImmune(ICombatant& Target, ESkillElementType Elem, bool bPhysical)
{
    USpecialStatusComponent* SS = Target.GetSpecialStatusComp();
    if (!SS) { SC_DECISION_CHANGE(CombatExit, "IsDamageTypeImmune", false, "SS", TEXT("")); return false; }
    FName Tag = FDamageSourceScope::Current();
    if (Tag.IsNone() && bPhysical) Tag = FName(TEXT("basic"));   // 沒標記的物理傷害＝基礎攻擊
    if (!Tag.IsNone() && Tag != FName(TEXT("explosion")) && SS->IsImmuneToDamageType(Tag)) { SC_DECISION_CHANGE(CombatExit, "IsDamageTypeImmune", false, "Tag_IsNone_Tag_FName_TEXT_explosion_SS_IsImmuneToDamageT", TEXT("")); return true; }
    const TCHAR* El = nullptr;
    switch (Elem)
    {
    case ESkillElementType::Metal: El = TEXT("metal"); break;   case ESkillElementType::Wood: El = TEXT("wood"); break;
    case ESkillElementType::Water: El = TEXT("water"); break;   case ESkillElementType::Fire: El = TEXT("fire"); break;
    case ESkillElementType::Earth: El = TEXT("earth"); break;   case ESkillElementType::Ice: El = TEXT("ice"); break;
    case ESkillElementType::Wind: El = TEXT("wind"); break;     case ESkillElementType::Light: El = TEXT("light"); break;
    case ESkillElementType::Dark: El = TEXT("dark"); break;     case ESkillElementType::Thunder: El = TEXT("thunder"); break;
    case ESkillElementType::Poison: El = TEXT("poison"); break; default: break;
    }
    return El && SS->IsImmuneToDamageType(FName(El));
}

float FCombatResolver::ApplyCrit(float Base, const FCharacterStats& Def, const FCharacterStats* Atk, float ExtraCritRate)
{
    if (Base <= 0.f) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ApplyCrit", false, "Base_0_f", TEXT("")); return Base; }
    // 沒有攻擊者數值時，只有刻印的額外暴擊率才會觸發暴擊（倍率用預設值）
    static const FCharacterStats DefaultAtk;
    if (!Atk)
    {
        if (ExtraCritRate <= 0.f) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ApplyCrit", false, "ExtraCritRate_0_f", TEXT("")); return Base; }
        Atk = &DefaultAtk;
    }
    const float EffCritRate = FMath::Max(0.f, Atk->CritRate + ExtraCritRate - Def.AntiCrit);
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
    Info.HitRatePenalty = Attacker.GetStatusHitRatePenalty();
    Info.SourceActor = const_cast<ICombatant&>(Attacker).AsActor();
    if (const UElementalAuraComponent* Aura = Attacker.GetAuraComp())
        Aura->GetElementSet(Info.Elements);
    return Info;
}

void FCombatResolver::DealImpactDamage(ICombatant& Target, float Dmg)
{
    if (Dmg <= 0.f || !Target.IsAlive() || Target.IsInvincible()) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::DealImpactDamage", false, "Dmg_0_f_Target_IsAlive_Target_IsInvincible", TEXT("")); return; }
    // 2026-12-25：撞擊傷害只吃物理防禦與物理減傷（不閃避、不暴擊、不吃元素抗性）
    const float DefPen = Target.GetStatusDefensePenalty();
    const FCharacterStats& S = Target.GetStats();
    const float Step1 = FMath::Max(0.f, Dmg * (1.f + Target.GetStatusDamageTakenBonus()) - (S.PhysicalDefense + Target.GetEquipmentPhysicalDefense()) * (1.f - DefPen));
    const float Final = FMath::Max(0.f, Step1 - S.PhysicalDamageReduction * (1.f - DefPen));
    if (Final > 0.f) { Target.ApplyFinalDamage(Final); NotifyDamageTaken(Target, Final, ESkillElementType::None); }
}

void FCombatResolver::DealTrueDamage(ICombatant& Target, float Dmg)
{
    if (Dmg <= 0.f || !Target.IsAlive() || Target.IsInvincible()) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::DealTrueDamage", false, "Dmg_0_f_Target_IsAlive_Target_IsInvincible", TEXT("")); return; }
    Target.ApplyFinalDamage(Dmg);
    NotifyDamageTaken(Target, Dmg, ESkillElementType::None);
}

void FCombatResolver::ResolveCollision(ICombatant& A, ICombatant* B, float RelativeSpeedTilesPerSec)
{
    const float MassB = B ? B->GetEffectiveMass() : 0.f;       // nullptr＝牆（無限重）
    const ImpactDamage::FCollisionDamage R =
        ImpactDamage::Collision(A.GetEffectiveMass(), MassB, RelativeSpeedTilesPerSec);
    DealImpactDamage(A, R.DamageA);
    if (B) DealImpactDamage(*B, R.DamageB);
}

void FCombatResolver::ResolveItemCollision(ICombatant& Victim, float ItemMass, float RelativeSpeedTilesPerSec)
{
    const ImpactDamage::FCollisionDamage R =
        ImpactDamage::Collision(Victim.GetEffectiveMass(), ItemMass, RelativeSpeedTilesPerSec);
    DealImpactDamage(Victim, R.DamageA);
}

float FCombatResolver::ResolveCollisionMomentum(ICombatant& A, ICombatant* B, float ASpeedAlongDir, FVector2D Dir)
{
    if (!B) { SC_EXIT(CombatExit, "FCombatResolver::ResolveCollisionMomentum", "B"); ResolveCollision(A, nullptr, ASpeedAlongDir); return 0.f; }
    Dir = Dir.GetSafeNormal();
    const float VB  = static_cast<float>(FVector2D::DotProduct(B->GetKnockbackVelocity(), Dir));
    const float Rel = ASpeedAlongDir - VB;
    if (Rel <= 0.f) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ResolveCollisionMomentum", false, "Rel_0_f", TEXT("")); return 0.f; }
    const float MA = A.GetEffectiveMass(), MB = B->GetEffectiveMass();
    const ImpactDamage::FCollisionDamage Dmg = ImpactDamage::Collision(MA, MB, Rel);
    DealImpactDamage(A, Dmg.DamageA);
    DealImpactDamage(*B, Dmg.DamageB);
    if (MB <= 0.f || Dir.IsNearlyZero() || !B->IsAlive() || B->IsSuperArmored()) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ResolveCollisionMomentum", false, "MB_0_f_Dir_IsNearlyZero_B_IsAlive_B_IsSuperArmored", TEXT("")); return 0.f; }
    float V = Knockback::CommonVelocity(MA, ASpeedAlongDir, MB, VB) * (1.f - FMath::Clamp(B->GetStats().KnockbackResistance, 0.f, 1.f));
    if (V < Knockback::MinTransferSpeed) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ResolveCollisionMomentum", false, "V_Knockback_MinTransferSpeed", TEXT("")); return 0.f; }
    const float D = Knockback::DistanceForInitialSpeed(V);
    if (D < Knockback::MinDistanceTiles) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ResolveCollisionMomentum", false, "D_Knockback_MinDistanceTiles", TEXT("")); return 0.f; }
    B->CancelKnockbackMotion();
    B->ApplyKnockbackMotion(Dir, D, Knockback::Duration(D), 0.f);
    return V;
}

float FCombatResolver::ResolveFlyingBodyCollision(ICombatant& Victim, float BodyMass, float BodySpeedTiles, FVector2D Dir)
{
    Dir = Dir.GetSafeNormal();
    const FVector2D VV = Victim.GetKnockbackVelocity();
    const float VAlong = static_cast<float>(FVector2D::DotProduct(VV, Dir));
    const float Rel = BodySpeedTiles - VAlong;
    if (Rel <= 0.f) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ResolveFlyingBodyCollision", false, "Rel_0_f", TEXT("")); return BodySpeedTiles; }
    const float MV = Victim.GetEffectiveMass();
    const ImpactDamage::FCollisionDamage R = ImpactDamage::Collision(MV, BodyMass, Rel);
    DealImpactDamage(Victim, R.DamageA);
    if (MV <= 0.f || Dir.IsNearlyZero() || !Victim.IsAlive()) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ResolveFlyingBodyCollision", false, "MV_0_f_Dir_IsNearlyZero_Victim_IsAlive", TEXT("")); return BodySpeedTiles; }
    const float Common = Knockback::CommonVelocity(BodyMass, BodySpeedTiles, MV, VAlong);
    if (!Victim.IsSuperArmored())
    {
        const float V = Common * (1.f - FMath::Clamp(Victim.GetStats().KnockbackResistance, 0.f, 1.f));
        const float D = Knockback::DistanceForInitialSpeed(V);
        if (V >= Knockback::MinTransferSpeed && D >= Knockback::MinDistanceTiles)
        {
            Victim.CancelKnockbackMotion();
            Victim.ApplyKnockbackMotion(Dir, D, Knockback::Duration(D), 0.f);
        }
    }
    return FMath::Max(0.f, Common);
}

bool FCombatResolver::ProbeFlyingBodyImpact(UWorld* World, FTileWorld3D& TW, const FVector& Now, const FVector& Delta,
                                            float DeltaTime, float BodyMass, AActor* IgnoreActor, float& OutPostSpeedRatio)
{
    OutPostSpeedRatio = 1.f;
    if (!World || DeltaTime <= KINDA_SMALL_NUMBER) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ProbeFlyingBodyImpact", false, "World_DeltaTime_KINDA_SMALL_NUMBER", TEXT("")); return false; }
    const float MinImpactSpeedTiles = WorldScale::Units(8.f);   // 8 遊戲單位/秒
    const float SpeedTiles = (Delta.Size() / DeltaTime) / WorldScale::TileSizeCm;
    if (SpeedTiles < MinImpactSpeedTiles) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ProbeFlyingBodyImpact", false, "SpeedTiles_MinImpactSpeedTiles", TEXT("")); return false; }
    UCombatantRegistrySubsystem* Reg = World->GetSubsystem<UCombatantRegistrySubsystem>();
    if (!Reg) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ProbeFlyingBodyImpact", false, "Reg", TEXT("")); return false; }
    const int32 Samples = FMath::Max(1, FMath::CeilToInt(Delta.Size() / WorldScale::TileSizeCm * 2.f));
    for (int32 i = 1; i <= Samples; ++i)
    {
        const FVector Loc = FMath::Lerp(Now - Delta, Now, static_cast<float>(i) / Samples);
        ICombatant* Hit = Reg->FindAnyAt(WorldScale::WorldToTile(Loc, TW.Height));
        if (!Hit) { SC_EXIT(CombatExit, "FCombatResolver::ProbeFlyingBodyImpact", "Hit"); continue; }
        if (IgnoreActor && Hit->AsActor() == IgnoreActor) { SC_EXIT(CombatExit, "FCombatResolver::ProbeFlyingBodyImpact", "IgnoreActor_Hit_AsActor_IgnoreActor"); continue; }
        const float Post = ResolveFlyingBodyCollision(*Hit, BodyMass, SpeedTiles, FVector2D(Delta.X, Delta.Y));
        OutPostSpeedRatio = SpeedTiles > 0.f ? FMath::Clamp(Post / SpeedTiles, 0.f, 1.f) : 0.f;
        return true;
    }
    return false;
}

float FCombatResolver::ApplyKnockback(ICombatant& Target, const FKnockbackSpec& Spec, float Falloff)
{
    if (!Target.IsAlive() || Target.IsSuperArmored()) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ApplyKnockback", false, "Target_IsAlive_Target_IsSuperArmored", TEXT("")); return 0.f; }
    // 「改造」圖騰的〔不可打斷〕：技能施放中等於霸體，擊退與硬直都打斷不了；被擊退只有「蓄力攻擊」會打斷施放（2026-12-28 起重攻擊與一般擊退不會；不退 MP）
    USpellCaster* Caster = Target.AsActor() ? Target.AsActor()->FindComponentByClass<USpellCaster>() : nullptr;
    if (Caster && Caster->IsCastingNoInterrupt()) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ApplyKnockback", false, "Caster_Caster_IsCastingNoInterrupt", TEXT("")); return 0.f; }
    const FCharacterStats& S = Target.GetStats();
    const float P = Spec.ForceLevel * FMath::Clamp(Falloff, 0.f, 1.f);
    const float D = Knockback::Distance(P, Target.GetEffectiveMass(), S.KnockbackResistance + (Target.AsActor() ? EmotionHooks::Mods(Target.AsActor()).KnockbackResistAdd : 0.f));   // 情緒的擊退抗性修飾
    if (D < Knockback::MinDistanceTiles) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::ApplyKnockback", false, "D_Knockback_MinDistanceTiles", TEXT("")); return 0.f; }
    Target.ApplyKnockbackMotion(Spec.Dir, D, Knockback::Duration(D), Spec.UpwardCoef * D);
    if (Caster && Spec.bInterruptsCasting) Caster->NotifyInterrupted(/*bFromDamage=*/true);   // 重攻擊與一般擊退不再打斷技能；蓄力攻擊與會封鎖技能的控制類狀態仍會
    return D;
}

void FCombatResolver::ApplyGroupKnockback(const TArray<ICombatant*>& Targets, FGridPos Center,
                                          float RadiusTiles, const FKnockbackSpec& Spec)
{
    for (ICombatant* T : Targets)
    {
        if (!T || !T->IsAlive()) { SC_EXIT(CombatExit, "FCombatResolver::ApplyGroupKnockback", "T_T_IsAlive"); continue; }
        const FGridPos P = T->GetPosition();
        const float Dx = static_cast<float>(P.X - Center.X);
        const float Dy = static_cast<float>(P.Y - Center.Y);
        const float Dz = static_cast<float>(P.Z - Center.Z);
        const float Dist = FMath::Sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
        const float Falloff = Knockback::Falloff(Dist, RadiusTiles);
        if (Falloff <= 0.f) { SC_EXIT(CombatExit, "FCombatResolver::ApplyGroupKnockback", "Falloff_0_f"); continue; }
        FKnockbackSpec S = Spec;
        const FVector2D Out(Dx, Dz);                       // 由爆心向外（水平）
        if (!Out.IsNearlyZero()) S.Dir = Out;
        ApplyKnockback(*T, S, Falloff);
    }
}

void FCombatResolver::DealSpellDamage(ICombatant& Target, float Dmg, ESkillElementType Elem,
                                      FName ManaTypeKey, const ICombatant* Caster, const FDamageHitLocation* Hit,
                                      const FSpellDamageMods* Mods)
{
    if (IsDamageTypeImmune(Target, Elem, false)) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::DealSpellDamage", false, "IsDamageTypeImmune_Target_Elem_false", TEXT("")); return; }
    FAttackerInfo Info;
    const FAttackerInfo* InfoPtr = nullptr;
    const FCharacterStats* Atk   = nullptr;
    FCharacterStats AtkCopy;   // 套了情緒修飾的攻擊者數值副本
    if (Caster)
    {
        Info    = MakeAttackerInfo(*Caster);
        InfoPtr = &Info;
        Atk     = &Caster->GetStats();
        // 情緒的命中修飾（2026-12-31）：畏縮、驚恐、麻木命中下降
        if (const AActor* CA = const_cast<ICombatant*>(Caster)->AsActor())
        {
            const float HitMul = EmotionHooks::Mods(CA).HitMul;
            if (!FMath::IsNearlyEqual(HitMul, 1.f)) { AtkCopy = *Atk; AtkCopy.HitRate *= HitMul; Atk = &AtkCopy; }
        }
    }
    if (Hit && Hit->IsValid())
    {
        Info.Hit = *Hit;      // 沒有施法者時 Info 是預設值（效果等同傳 nullptr）
        InfoPtr  = &Info;
    }
    if (Mods && !Mods->IsEmpty())
    {
        Info.Mods = *Mods;    // 技能刻印的傷害修正（2026-12-27）
        InfoPtr   = &Info;
    }
    if (Elem != ESkillElementType::None)
        Target.TakeElementalDamage(Dmg, Elem, /*bEnergyDefenseApplies=*/true, Atk, InfoPtr);
    else
        Target.TakeEnergyDamage(Dmg, ManaTypeKey, Atk, InfoPtr);
    ApplyElementHitEffects(Target, Elem);   // 風吹散、光發光與驅暗、暗加黑與暗蝕與滅光、毒加中毒（2026-12-26）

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

void FCombatResolver::DealFixedDamage(ICombatant& Target, float Amount, ESkillElementType Elem,
                                      const ICombatant* Caster, const FSpellDamageMods* Mods)
{
    if (Amount <= 0.f || !Target.IsAlive() || Target.IsInvincible() || IsDamageTypeImmune(Target, Elem, false)) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::DealFixedDamage", false, "Amount_0_f_Target_IsAlive_Target_IsInvincible_IsDamageTy", TEXT("")); return; }
    const FCharacterStats& Def = Target.GetStats();
    if (!CheckHitDodge(Def, Caster ? &Caster->GetStats() : nullptr)) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::DealFixedDamage", false, "CheckHitDodge_Def_Caster_Caster_GetStats_nullptr", TEXT("")); return; }
    float Resistance = 0.f;
    if (Elem != ESkillElementType::None)
    {
        const float IgnoreRes = Mods ? Mods->GetIgnoreRes(SkillElement::ToId(Elem)) : 0.f;
        Resistance = FMath::Clamp(Def.GetElemResistance(Elem), 0.f, 1.f) * (1.f - IgnoreRes);
    }
    const float Final = Amount * (1.f - Resistance);
    if (Final <= 0.f) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::DealFixedDamage", false, "Final_0_f", TEXT("")); return; }
    Target.ApplyFinalDamage(Final);
    NotifyDamageTaken(Target, Final, Elem, Caster ? const_cast<ICombatant*>(Caster)->AsActor() : nullptr);
}

bool FCombatResolver::TakePhysicalDamage(ICombatant& Target, float Dmg, const FCharacterStats* Atk,
                                         const FAttackerInfo* AttackerInfo)
{
    // Phase C-4：無敵期間所有傷害歸零（ApplyFinalDamage(0) 跳過 ActionBus 等副作用）
    if (Target.IsInvincible() || IsDamageTypeImmune(Target, ESkillElementType::None, true)) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::TakePhysicalDamage", false, "Target_IsInvincible_IsDamageTypeImmune_Target_ESkillElem", TEXT("")); return false; }
    const float DmgBonus = Target.GetStatusDamageTakenBonus();
    const float DefPen   = Target.GetStatusDefensePenalty();

    // 攻擊者的攻擊力懲罰（虛弱、恐懼…）：2026-12-24 起由 AttackerInfo 傳入
    float AdjDmg = Dmg * (1.f + DmgBonus) * AttackPenaltyMult(AttackerInfo);

    // 命中部位（2026-12-26）：傷害倍率（頭 ×1.5…）與分部位防具；沒有命中位置就不分部位（用面積加權的平均防禦）
    const FPartHit PH = ResolvePartHit(Target, AttackerInfo);
    if (PH.Part) AdjDmg *= PH.Part->DamageMult;

    FCharacterStats DefCopy = Target.GetStats();
    DefCopy.PhysicalDefense       += PH.Part ? Target.GetEquipmentPhysicalDefenseForPart(PH.Part->Id, PH.YFrac)
                                             : Target.GetEquipmentPhysicalDefense();   // 裝備防禦（直接加、不乘係數；2026-12-26）
    DefCopy.PhysicalDefense       *= (1.f - DefPen);
    DefCopy.PhysicalDamageReduction *= (1.f - DefPen);
    // 刻印〔無視防禦：物理〕：只削防禦（含裝備），物理減傷不變
    if (AttackerInfo) DefCopy.PhysicalDefense *= (1.f - FMath::Clamp(AttackerInfo->Mods.IgnorePhysDef, 0.f, 1.f));

    // 沙塵：攻擊者命中率懲罰（直接減，下限 0）
    FCharacterStats AtkAdj;
    const FCharacterStats* AtkUse = Atk;
    if (Atk && AttackerInfo && (AttackerInfo->HitRatePenalty > 0.f || AttackerInfo->Mods.CritRateBonus > 0.f))
    {
        AtkAdj = *Atk;
        AtkAdj.HitRate = FMath::Max(0.f, AtkAdj.HitRate - AttackerInfo->HitRatePenalty);
        AtkAdj.CritRate += AttackerInfo->Mods.CritRateBonus;   // 刻印〔暴擊機率〕：加在攻擊者暴擊率上
        AtkUse = &AtkAdj;
    }
    float Final = FCharacterStats::ResolvePhysicalDmg(AdjDmg, DefCopy, AtkUse);
    if (Final < 0.f) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::TakePhysicalDamage", false, "Final_0_f", TEXT("")); return false; }
    Final = EmotionDefended(Target, Final);
    Target.ApplyFinalDamage(Final);
    NotifyDamageTaken(Target, Final, ESkillElementType::None, AttackerInfo ? AttackerInfo->SourceActor.Get() : nullptr);
    RecordInjury(Target, PH, Final);
    return true;
}

// 能量傷害：命中/閃避 → 4步防禦 → 暴擊
// 對應 ABeastCharacter::TakeEnergyDamage + ASkillCreatorCharacter::TakeEnergyDamage（邏輯完全一致）
void FCombatResolver::TakeEnergyDamage(ICombatant& Target, float Dmg, FName ManaTypeKey, const FCharacterStats* Atk,
                                       const FAttackerInfo* AttackerInfo)
{
    if (Target.IsInvincible() || IsDamageTypeImmune(Target, ESkillElementType::None, false)) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::TakeEnergyDamage", false, "Target_IsInvincible_IsDamageTypeImmune_Target_ESkillElem", TEXT("")); return; }
    const FCharacterStats& Def = Target.GetStats();
    if (!CheckHitDodge(Def, Atk)) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::TakeEnergyDamage", false, "CheckHitDodge_Def_Atk", TEXT("")); return; }

    Dmg *= (1.f + Target.GetStatusDamageTakenBonus()) * AttackPenaltyMult(AttackerInfo);
    const FPartHit PH = ResolvePartHit(Target, AttackerInfo);   // 命中部位倍率（2026-12-26）
    if (PH.Part) Dmg *= PH.Part->DamageMult;
    // 刻印〔無視防禦：能量〕：能量防禦與 MP 類型專屬防禦乘上 (1 - 比例)，減傷不變
    const float IgnoreEDef = AttackerInfo ? FMath::Clamp(AttackerInfo->Mods.IgnoreEnergyDef, 0.f, 1.f) : 0.f;
    const float ExtraCrit  = (AttackerInfo ? AttackerInfo->Mods.CritRateBonus : 0.f) + (AttackerInfo && CelestialFx::IsLocalPlayer(AttackerInfo->SourceActor.Get()) ? CelestialFx::Night(AttackerInfo->SourceActor.Get(), TEXT("luck")) * 0.5f : 0.f);   // 星恩：幸運骰子 暴擊 +5%
    const float EffEnergyDef = Def.EnergyDefense * (1.f - FMath::Clamp(Target.GetStatusEnergyDefensePenalty(), 0.f, 1.f)) * (1.f - IgnoreEDef);

    float Step1 = FMath::Max(0.f, Dmg    - Def.GetMpDefense(ManaTypeKey) * (1.f - IgnoreEDef));
    float Step2 = FMath::Max(0.f, Step1  - EffEnergyDef);
    float Step3 = FMath::Max(0.f, Step2  - Def.GetMpDamageReduction(ManaTypeKey));
    float Final = FMath::Max(0.f, Step3  - Def.EnergyDamageReduction);
    Final = ApplyCrit(Final, Def, Atk, ExtraCrit);
    Final = EmotionDefended(Target, Final);
    Target.ApplyFinalDamage(Final);
    NotifyDamageTaken(Target, Final, ESkillElementType::None, AttackerInfo ? AttackerInfo->SourceActor.Get() : nullptr);
    RecordInjury(Target, PH, Final);
}

// 元素傷害：命中/閃避 → 元素抗性比例減傷 → 可選能量防禦 → 暴擊
// 對應 ABeastCharacter/ANPCCharacter/ASkillCreatorCharacter::TakeElementalDamage（邏輯完全一致）
void FCombatResolver::TakeElementalDamage(ICombatant& Target, float Dmg, ESkillElementType Elem,
                                          bool bEnergyDefenseApplies, const FCharacterStats* Atk,
                                          const FAttackerInfo* AttackerInfo)
{
    if (Target.IsInvincible() || IsDamageTypeImmune(Target, Elem, false)) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::TakeElementalDamage", false, "Target_IsInvincible_IsDamageTypeImmune_Target_Elem_false", TEXT("")); return; }
    const FCharacterStats& Def = Target.GetStats();
    if (!CheckHitDodge(Def, Atk)) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::TakeElementalDamage", false, "CheckHitDodge_Def_Atk", TEXT("")); return; }

    Dmg *= (1.f + Target.GetStatusDamageTakenBonus()) * AttackPenaltyMult(AttackerInfo);
    const FPartHit PH = ResolvePartHit(Target, AttackerInfo);   // 命中部位倍率（2026-12-26）
    if (PH.Part) Dmg *= PH.Part->DamageMult;
    const float IgnoreEDef = AttackerInfo ? FMath::Clamp(AttackerInfo->Mods.IgnoreEnergyDef, 0.f, 1.f) : 0.f;
    const float ExtraCrit  = (AttackerInfo ? AttackerInfo->Mods.CritRateBonus : 0.f) + (AttackerInfo && CelestialFx::IsLocalPlayer(AttackerInfo->SourceActor.Get()) ? CelestialFx::Night(AttackerInfo->SourceActor.Get(), TEXT("luck")) * 0.5f : 0.f);   // 星恩：幸運骰子 暴擊 +5%
    // 刻印〔無視抗性〕：該元素的抗性乘上 (1 - 比例)
    const float IgnoreRes  = (AttackerInfo && Elem != ESkillElementType::None) ? AttackerInfo->Mods.GetIgnoreRes(SkillElement::ToId(Elem)) : 0.f;
    const float EffEnergyDef = Def.EnergyDefense * (1.f - FMath::Clamp(Target.GetStatusEnergyDefensePenalty(), 0.f, 1.f)) * (1.f - IgnoreEDef);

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
        const float Resistance = FMath::Clamp(Def.GetElemResistance(Elem), 0.f, 1.f) * (1.f - IgnoreRes);
        Final = After * (1.f - Resistance);
    }
    else
    {
        const float Resistance = FMath::Clamp(Def.GetElemResistance(Elem), 0.f, 1.f) * (1.f - IgnoreRes);
        float Step1 = Dmg * (1.f - Resistance);
        Final = Step1;
        if (bEnergyDefenseApplies)
        {
            Final = FMath::Max(0.f, Step1 - EffEnergyDef);
            Final = FMath::Max(0.f, Final - Def.EnergyDamageReduction);
        }
    }
    Final = FMath::Max(0.f, Final);
    Final = ApplyCrit(Final, Def, Atk, ExtraCrit);
    Final = EmotionDefended(Target, Final);
    Target.ApplyFinalDamage(Final);
    NotifyDamageTaken(Target, Final, Elem, AttackerInfo ? AttackerInfo->SourceActor.Get() : nullptr);
    RecordInjury(Target, PH, Final);
}

FDamageHitLocation FCombatResolver::MakeMeleeHitAtPoint(const ICombatant& Attacker, const ICombatant& Target, const FVector& WorldPoint, float AttackerFeetWorldZ)
{
    const FBodyBoxTile A = Attacker.GetBodyBoxTile();
    const FBodyBoxTile T = Target.GetBodyBoxTile();
    if (!A.bValid || !T.bValid) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::MakeMeleeHitAtPoint", false, "A_bValid_T_bValid", TEXT("")); return FDamageHitLocation(); }
    // 接觸點高於攻擊者腳底多少 tile（這裡直接用 tile 是因為部位表的高度單位就是 tile；TileSizeCm 隨 Grain 變）
    const float HeightAboveAttackerFeet = (WorldPoint.Z - AttackerFeetWorldZ) / WorldScale::TileSizeCm;
    // tile 空間 Y 向下：目標腳底較低（Y 較大）時，同一個世界高度在目標身上較高
    const float HitHeightOnTarget = FMath::Clamp(HeightAboveAttackerFeet + static_cast<float>(T.FeetTile.Y - A.FeetTile.Y), 0.f, T.HeightTiles);
    return FDamageHitLocation::AtPoint(FVector(T.FeetTile.X, T.FeetTile.Y - HitHeightOnTarget, T.FeetTile.Z));
}

FDamageHitLocation FCombatResolver::MakeMeleeHit(const ICombatant& Attacker, const ICombatant& Target, float PitchUpRad)
{
    const FBodyBoxTile A = Attacker.GetBodyBoxTile();
    const FBodyBoxTile T = Target.GetBodyBoxTile();
    if (!A.bValid || !T.bValid) { SC_DECISION_CHANGE(CombatExit, "FCombatResolver::MakeMeleeHit", false, "A_bValid_T_bValid", TEXT("")); return FDamageHitLocation(); }
    // 水平位置＝目標身體中心；高度（tile 空間 Y 向下）
    const float DX = static_cast<float>(T.FeetTile.X - A.FeetTile.X), DZ = static_cast<float>(T.FeetTile.Z - A.FeetTile.Z);
    const float Dist = FMath::Sqrt(DX * DX + DZ * DZ);
    float HeightAboveFeet;
    if (FMath::IsNearlyZero(PitchUpRad)) HeightAboveFeet = A.HeightTiles * 0.55f;                          // 一般攻擊者：胸口高度
    else HeightAboveFeet = A.HeightTiles * 0.85f + FMath::Tan(FMath::Clamp(PitchUpRad, -1.2f, 1.2f)) * Dist;   // 玩家：眼睛高度＋仰角
    // 換成「目標腳底以上的高度」（兩者腳底不一定同高；tile 空間 Y 向下，高度＝腳底 Y − 點的 Y），並夾在目標身高內
    const float HitHeightOnTarget = FMath::Clamp(HeightAboveFeet + static_cast<float>(T.FeetTile.Y - A.FeetTile.Y), 0.f, T.HeightTiles);
    return FDamageHitLocation::AtPoint(FVector(T.FeetTile.X, T.FeetTile.Y - HitHeightOnTarget, T.FeetTile.Z));
}
