#include "USpecialStatusComponent.h"
#include "DiagLog.h"
#include "UEffectPlayer.h"
#include "EffectIds.h"
#include "EmotionHooks.h"
#include "USpellCaster.h"
#include "UElementalAuraComponent.h"
#include "AbnormalStatusEffects.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "WorldScale.h"

// GAS-5: map C++ StatusId → GAS loose tag
// Handles naming mismatches between FAbnormalStatusEffect::GetStatusId() and GE asset leaf names.
static FGameplayTag ResolveLooseTag(FName StatusId, EAbnormalPolarity Polarity)
{
    static const TMap<FName, FName> LeafOverrides
    {
        {TEXT("Frostbite"),       TEXT("Frost")},
        {TEXT("Petrification"),   TEXT("Petrify")},
        {TEXT("Dizzy"),           TEXT("Stun")},
        {TEXT("ExtremeFear"),     TEXT("Terror")},
        {TEXT("BadLuck"),         TEXT("Misfortune")},
        {TEXT("Ethereal"),        TEXT("Phase")},
        {TEXT("BasicElemResist"), TEXT("ElemResBasic")},
        {TEXT("AdvElemResist"),   TEXT("ElemResAdvanced")},
    };
    const FName* Override = LeafOverrides.Find(StatusId);
    const FName  Leaf     = Override ? *Override : StatusId;
    const FString FullTag = (Polarity == EAbnormalPolarity::Positive)
        ? FString(TEXT("Status.Buff."))   + Leaf.ToString()
        : FString(TEXT("Status.Debuff.")) + Leaf.ToString();
    return FGameplayTag::RequestGameplayTag(FName(*FullTag), /*bErrorIfNotFound=*/false);
}

static UAbilitySystemComponent* FindASC(AActor* Owner)
{
    if (!Owner) { SC_EXIT(RuntimeExit, "FindASC", "Owner"); return nullptr; }
    IAbilitySystemInterface* ASCOwner = Cast<IAbilitySystemInterface>(Owner);
    return ASCOwner ? ASCOwner->GetAbilitySystemComponent() : nullptr;
}

USpecialStatusComponent::USpecialStatusComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
}

void USpecialStatusComponent::BeginPlay()
{
    Super::BeginPlay();
    ElementalAura = GetOwner()
        ? GetOwner()->FindComponentByClass<UElementalAuraComponent>()
        : nullptr;
    // CachedTarget 由 Owner 在其 BeginPlay 呼叫 SetOwnerTarget(this) 設定
}

void USpecialStatusComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                            FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    FrostbiteToFrozenCooldown -= DeltaTime;
    Injury.Tick(DeltaTime);
    ProcessEffects(DeltaTime);
    ProcessOnFire(DeltaTime);
    if (HasStatus(AbnormalStatusId::Dust) && HasStatus(AbnormalStatusId::Wet))   // 被潮濕：沙塵立即解除
        RemoveStatus(AbnormalStatusId::Dust, CachedTarget);
    CheckChainTriggers();
    RecalcAggregates();
}

// ── 異常狀態 API ──────────────────────────────────────────────────────────────

void USpecialStatusComponent::ApplyStatus(TUniquePtr<FAbnormalStatusEffect> Effect,
                                          IElementalTarget* Target)
{
    if (!Effect) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::ApplyStatus", "Effect"); return; }
    // 免疫異常狀態（2026-12-28）：身上有對應類別的免疫，這個負面狀態就加不上去
    {
        const uint8 Need = AbnormalStatusClass::MaskOf(AbnormalStatusClass::Of(Effect->GetStatusId(), Effect->GetPolarity() == EAbnormalPolarity::Negative));
        if (Need != 0)
        {
            uint8 Have = 0;
            for (const auto& E : ActiveEffects) Have |= E->GetImmunityMask();
            if ((Have & Need) != 0) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::ApplyStatus", "Have_Need_0"); return; }
        }
    }
    IElementalTarget* T  = Target ? Target : CachedTarget;
    const FName Id       = Effect->GetStatusId();
    // 特效：異常狀態附上時在擁有者身上播一次（變體 status_abnormal.<狀態 Id 小寫>，找不到退回 status_abnormal；沒素材靜默略過）
    if (AActor* FxOwner = GetOwner())
    {
        // 同一個擁有者同一種狀態 1.5 秒內只播一次（疊層、持續傷害會反覆呼叫）
        static TMap<uint64, double> LastFx;
        const uint64 Key = (reinterpret_cast<uint64>(FxOwner) * 1000003ull) ^ static_cast<uint64>(GetTypeHash(Id));
        const double Now = FPlatformTime::Seconds();
        double& Last = LastFx.FindOrAdd(Key);
        if (Now - Last > 1.5)
        {
            Last = Now;
            UEffectPlayer::PlayAttached(this, FName(*(FString(EffectId::StatusAbnormal) + TEXT(".") + Id.ToString().ToLower())), FxOwner->GetRootComponent());
        }
    }
    const bool bStack    = Effect->IsStackable();
    const int32 MaxStack = Effect->GetMaxStacks();

    if (!bStack)
    {
        for (auto& E : ActiveEffects)
        {
            if (E->GetStatusId() == Id)
            {
                E->RemainingDuration = Effect->RemainingDuration;
                RecalcAggregates();
                SC_EXIT(RuntimeExit, "USpecialStatusComponent::ApplyStatus", "E_GetStatusId_Id");
                return;
            }
        }
    }
    else
    {
        int32 Count = 0;
        for (const auto& E : ActiveEffects)
            if (E->GetStatusId() == Id) ++Count;
        if (Count >= MaxStack) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::ApplyStatus", "Count_MaxStack"); return; }
    }

    const EAbnormalPolarity Polarity = Effect->GetPolarity();

    Effect->OnApply(T);
    // RemainingDuration <= 0 means the effect is instant (e.g. FInstantDeathStatus);
    // damage/side effects already happened in OnApply, no need to track it.
    if (Effect->RemainingDuration <= 0.f) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::ApplyStatus", "Effect_RemainingDuration_0_f"); return; }

    // GAS-5: add loose tag only on the first persistent stack (0→1 transition).
    // Checked AFTER the instant-effect early return so we never add a tag that can't be removed.
    // For stackable statuses: each stack calls ApplyStatus, but GetStackCount(Id) is still 0
    // the first time (effect not yet in ActiveEffects), so AddLooseGameplayTag fires exactly once.
    if (GetStackCount(Id) == 0)
    {
        FGameplayTag LooseTag = ResolveLooseTag(Id, Polarity);
        if (UAbilitySystemComponent* ASC = FindASC(GetOwner()))
            if (LooseTag.IsValid()) ASC->AddLooseGameplayTag(LooseTag);
    }
    // 會封鎖技能的控制類狀態（暈眩、結凍、石化…）加上去時，打斷施放中的技能（2026-12-28：擊退與重攻擊不再打斷，這類與蓄力攻擊仍會）；霸體與〔不可打斷〕擋得住（NotifyInterrupted 會判斷）
    const bool bInterrupts = Effect->GetCannotCastSkills() && !bHasSuperArmor && Id != AbnormalStatusId::Stagger;   // 硬直是被擊退時附加的，擊退不打斷技能，所以硬直也不打斷
    if (Id == AbnormalStatusId::Fear || Id == AbnormalStatusId::ExtremeFear) EmotionHooks::Send(GetOwner(), TEXT("fear_applied"));   // 情緒：被施加恐懼
    if (GetStackCount(Id) == 0) StatusAppliedFrame.Add(Id, GFrameCounter);   // 符文「剛施加」：第一層加上去那幀
    ActiveEffects.Add(MoveTemp(Effect));
    RecalcAggregates();
    if (bInterrupts)
        if (AActor* Own = GetOwner())
            if (USpellCaster* Caster = Own->FindComponentByClass<USpellCaster>()) Caster->NotifyInterrupted();
}

void USpecialStatusComponent::RemoveStatus(FName StatusId, IElementalTarget* Target)
{
    IElementalTarget* T = Target ? Target : CachedTarget;

    // GAS-5: determine polarity before removing (any surviving stack tells us)
    EAbnormalPolarity Polarity = EAbnormalPolarity::Negative;
    for (const auto& E : ActiveEffects)
        if (E->GetStatusId() == StatusId) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::RemoveStatus", "E_GetStatusId_StatusId"); Polarity = E->GetPolarity(); break; }

    if (HasStatus(StatusId)) StatusRemovedFrame.Add(StatusId, GFrameCounter);   // 符文「剛解除」
    for (int32 i = ActiveEffects.Num() - 1; i >= 0; --i)
    {
        if (ActiveEffects[i]->GetStatusId() == StatusId)
        {
            ActiveEffects[i]->OnRemove(T);
            ActiveEffects.RemoveAt(i);
        }
    }

    // GAS-5: remove loose tag from ASC (only if no stacks remain)
    if (!HasStatus(StatusId))
    {
        FGameplayTag LooseTag = ResolveLooseTag(StatusId, Polarity);
        if (UAbilitySystemComponent* ASC = FindASC(GetOwner()))
            if (LooseTag.IsValid()) ASC->RemoveLooseGameplayTag(LooseTag);
    }

    RecalcAggregates();
}

bool USpecialStatusComponent::HasStatus(FName StatusId) const
{
    for (const auto& E : ActiveEffects)
        if (E->GetStatusId() == StatusId) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::HasStatus", "E_GetStatusId_StatusId"); return true; }
    return false;
}

bool USpecialStatusComponent::StatusEventRecently(FName StatusId, bool bApplied) const
{
    const uint64* F = (bApplied ? StatusAppliedFrame : StatusRemovedFrame).Find(StatusId);
    // 施法器與狀態元件的 Tick 順序不固定，所以「本幀」放寬成「本幀或上一幀」
    return F && GFrameCounter - *F <= 1;
}

int32 USpecialStatusComponent::GetStackCount(FName StatusId) const
{
    int32 Count = 0;
    for (const auto& E : ActiveEffects)
        if (E->GetStatusId() == StatusId) ++Count;
    return Count;
}

// ── 清除 API ──────────────────────────────────────────────────────────────────

void USpecialStatusComponent::ClearAll(IElementalTarget* Target)
{
    IElementalTarget* T = Target ? Target : CachedTarget;
    // GAS-5: remove all loose tags (deduplicated by StatusId) before wiping effects
    if (UAbilitySystemComponent* ASC = FindASC(GetOwner()))
    {
        TSet<FName> Seen;
        for (const auto& E : ActiveEffects)
        {
            bool bAlreadyIn = false;
            Seen.Add(E->GetStatusId(), &bAlreadyIn);
            if (!bAlreadyIn)
            {
                FGameplayTag LooseTag = ResolveLooseTag(E->GetStatusId(), E->GetPolarity());
                if (LooseTag.IsValid()) ASC->RemoveLooseGameplayTag(LooseTag);
            }
        }
    }
    for (auto& E : ActiveEffects) { StatusRemovedFrame.Add(E->GetStatusId(), GFrameCounter); E->OnRemove(T); }
    ActiveEffects.Reset();
    RecalcAggregates();
}

void USpecialStatusComponent::ClearCategory(ESpecialStatusCategory Category, IElementalTarget* Target)
{
    IElementalTarget* T = Target ? Target : CachedTarget;
    UAbilitySystemComponent* ASC = FindASC(GetOwner());
    for (int32 i = ActiveEffects.Num() - 1; i >= 0; --i)
    {
        if (ActiveEffects[i]->GetCategory() == Category)
        {
            const FName ClearedId      = ActiveEffects[i]->GetStatusId();
            const EAbnormalPolarity Pol = ActiveEffects[i]->GetPolarity();
            ActiveEffects[i]->OnRemove(T);
            ActiveEffects.RemoveAt(i);
            if (!HasStatus(ClearedId)) StatusRemovedFrame.Add(ClearedId, GFrameCounter);   // 符文「剛解除」：最後一層清掉
            // GAS-5: remove loose tag only when last stack of this category's effect is gone
            if (ASC && !HasStatus(ClearedId))
            {
                FGameplayTag LooseTag = ResolveLooseTag(ClearedId, Pol);
                if (LooseTag.IsValid()) ASC->RemoveLooseGameplayTag(LooseTag);
            }
        }
    }
    RecalcAggregates();
}

void USpecialStatusComponent::ClearOutOfCombat(IElementalTarget* Target)
{
    // TODO: 待 FAbnormalStatusEffect 加上 bClearOnExitCombat 旗標後實作
}

// ── 私有 ──────────────────────────────────────────────────────────────────────

void USpecialStatusComponent::ProcessEffects(float DeltaTime)
{
    bool bAnyRemoved = false;
    UAbilitySystemComponent* ASC = FindASC(GetOwner());
    for (int32 i = ActiveEffects.Num() - 1; i >= 0; --i)
    {
        // 加速時流：自己身上其他狀態的計時流速 ×(1＋加成)；加速時流自己照真實時間
        const float EffDt = ActiveEffects[i]->GetTimeFlowBonus() > 0.f ? DeltaTime : DeltaTime * (1.f + TimeFlowBonus);
        ActiveEffects[i]->OnProcess(EffDt, CachedTarget);
        ActiveEffects[i]->RemainingDuration -= EffDt;
        if (ActiveEffects[i]->RemainingDuration <= 0.f)
        {
            const FName ExpiredId       = ActiveEffects[i]->GetStatusId();
            const EAbnormalPolarity Pol = ActiveEffects[i]->GetPolarity();
            ActiveEffects[i]->OnRemove(CachedTarget);
            ActiveEffects.RemoveAt(i);
            if (!HasStatus(ExpiredId)) StatusRemovedFrame.Add(ExpiredId, GFrameCounter);   // 符文「剛解除」：最後一層到期
            // GAS-5: remove loose tag only when the last stack of this status expires
            if (ASC && !HasStatus(ExpiredId))
            {
                FGameplayTag LooseTag = ResolveLooseTag(ExpiredId, Pol);
                if (LooseTag.IsValid()) ASC->RemoveLooseGameplayTag(LooseTag);
            }
            bAnyRemoved = true;
        }
    }
    if (bAnyRemoved) RecalcAggregates();
}

// 著火（設定：docs/設定-元素作用與克制.md §二-1）
// 每 1 秒：+1 層燒傷、10 點火元素傷害（HP<=5% 時不再扣血，與燒傷一致）；
// 身上有潮濕或結凍時立即熄滅。傳染、光源、環境溫度尚未接線。
void USpecialStatusComponent::ProcessOnFire(float DeltaTime)
{
    if (!HasStatus(AbnormalStatusId::OnFire))
    {
        OnFireTickTimer = 0.f;
        SC_EXIT(RuntimeExit, "USpecialStatusComponent::ProcessOnFire", "HasStatus_AbnormalStatusId_OnFire");
        return;
    }
    if (HasStatus(AbnormalStatusId::Wet) || HasStatus(AbnormalStatusId::Frozen))
    {
        RemoveStatus(AbnormalStatusId::OnFire, CachedTarget);
        OnFireTickTimer = 0.f;
        SC_EXIT(RuntimeExit, "USpecialStatusComponent::ProcessOnFire", "HasStatus_AbnormalStatusId_Wet_HasStatus_AbnormalStatusI");
        return;
    }
    OnFireTickTimer += DeltaTime;
    while (OnFireTickTimer >= FOnFireStatus::TickInterval)
    {
        OnFireTickTimer -= FOnFireStatus::TickInterval;
        ApplyStatus(MakeUnique<FBurnStatus>(), CachedTarget);
        if (CachedTarget && (bNoNearDeathProtection || CachedTarget->GetHp() > CachedTarget->GetMaxHp() * 0.05f))
            CachedTarget->TakeElementalDamage(FOnFireStatus::DamagePerTick, ESkillElementType::Fire);
    }
}

// 蒸氣暴露（沸騰反應的實體效果：每 2 秒 +1 層燒傷；碰到蒸氣附加霧）
void USpecialStatusComponent::TickSteamExposure(bool bInSteam, float DeltaTime)
{
    constexpr float FogRefreshInterval = 0.25f;
    constexpr float BurnInterval       = 2.f;
    if (!bInSteam)
    {
        SteamBurnTimer = 0.f;
        SteamFogTimer  = 0.f;
        SC_EXIT(RuntimeExit, "USpecialStatusComponent::TickSteamExposure", "bInSteam");
        return;
    }
    SteamFogTimer -= DeltaTime;
    if (SteamFogTimer <= 0.f)
    {
        SteamFogTimer = FogRefreshInterval;
        ApplyStatus(MakeUnique<FVisionFogStatus>(), CachedTarget);
    }
    SteamBurnTimer += DeltaTime;
    while (SteamBurnTimer >= BurnInterval)
    {
        SteamBurnTimer -= BurnInterval;
        ApplyStatus(MakeUnique<FBurnStatus>(), CachedTarget);
    }
}

void USpecialStatusComponent::CheckChainTriggers()
{
    // 視線遮蔽：黑 疊滿 → 失明，並清掉所有黑層（失明是獨立狀態，其他來源也能直接施加）
    if (HasStatus(AbnormalStatusId::VisionBlack)
        && GetStackCount(AbnormalStatusId::VisionBlack) >= GetMaxStacksForStatus(AbnormalStatusId::VisionBlack))
    {
        RemoveStatus(AbnormalStatusId::VisionBlack, CachedTarget);
        ApplyStatus(MakeUnique<FBlindStatus>(), CachedTarget);
    }

    // 凍傷 → 結凍（疊滿觸發，5s 免疫冷卻）
    if (HasStatus(AbnormalStatusId::Frostbite))
    {
        int32 FbCount = GetStackCount(AbnormalStatusId::Frostbite);
        int32 FbMax   = GetMaxStacksForStatus(AbnormalStatusId::Frostbite);
        if (FbCount >= FbMax && FrostbiteToFrozenCooldown <= 0.f && !HasStatus(AbnormalStatusId::Frozen))
        {
            ApplyStatus(MakeUnique<FFrozenStatus>(2.f), CachedTarget);
            FrostbiteToFrozenCooldown = 5.f;
        }
    }

    // 恐懼 → 極度恐懼（疊滿觸發；非最大層時移除）
    if (HasStatus(AbnormalStatusId::Fear))
    {
        int32 FearCount = GetStackCount(AbnormalStatusId::Fear);
        int32 FearMax   = GetMaxStacksForStatus(AbnormalStatusId::Fear);
        if (FearCount >= FearMax && !HasStatus(AbnormalStatusId::ExtremeFear))
            ApplyStatus(MakeUnique<FExtremeFearStatus>(), CachedTarget);
        else if (FearCount < FearMax && HasStatus(AbnormalStatusId::ExtremeFear))
            RemoveStatus(AbnormalStatusId::ExtremeFear, CachedTarget);
    }
    else if (HasStatus(AbnormalStatusId::ExtremeFear))
    {
        RemoveStatus(AbnormalStatusId::ExtremeFear, CachedTarget);
    }
}

int32 USpecialStatusComponent::GetMaxStacksForStatus(FName StatusId) const
{
    for (const auto& E : ActiveEffects)
        if (E->GetStatusId() == StatusId) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::GetMaxStacksForStatus", "E_GetStatusId_StatusId"); return E->GetMaxStacks(); }
    return 1;
}

void USpecialStatusComponent::RecalcAggregates()
{
    float Spd = 0.f, DmgBonus = 0.f, DefPen = 0.f, EnDefPen = 0.f;
    float AtkBonus = 0.f, DefBonus = 0.f;
    float AtkPen = 0.f, AtkSpdPen = 0.f, LuckPen = 0.f, MinePen = 0.f, HitPen = 0.f;
    bool bImmob = false, bNoSkills = false, bNoMP = false;
    bool bSuperArmor = false, bEthereal = false, bInvinc = false;
    bool bBasicRes = false, bAdvRes = false, bNoNear = false, bNoHeal = false;
    float JumpPen = 0.f, ThrowPen = 0.f, MaxHpPen = 0.f, HealPen = 0.f;
    bool bNoSprintRoll = false, bNoGuard = false;
    bool bDeflect = false, bStealth = false, bFlight = false, bFocus = false, bReflProj = false, bReflTech = false;
    float Flow = 0.f, Thorns = 0.f, Steal = 0.f, Absorb[3] = { 0.f, 0.f, 0.f };

    if (ElementalAura)
    {
        Spd     += ElementalAura->SpeedPenalty;
        DmgBonus+= ElementalAura->DamageTakenBonus;
        DefPen  += ElementalAura->DefensePenalty;
        bImmob  |= ElementalAura->bIsImmobilized;
    }

    for (const auto& E : ActiveEffects)
    {
        Spd      += E->GetSpeedPenalty();
        DmgBonus += E->GetDamageTakenBonus();
        DefPen   += E->GetDefensePenalty();
        EnDefPen += E->GetEnergyDefensePenalty();
        AtkBonus += E->GetAttackBonus();
        DefBonus += E->GetDefenseBonus();
        AtkPen   += E->GetAttackPenalty();
        AtkSpdPen+= E->GetAttackSpeedPenalty();
        LuckPen  += E->GetLuckPenalty();
        MinePen  += E->GetMiningSpeedPenalty();
        HitPen   += E->GetHitRatePenalty();
        bImmob   |= E->GetImmobilizes();
        bNoSkills|= E->GetCannotCastSkills();
        bNoMP    |= E->GetCannotUseMP();
        bSuperArmor |= E->GetHasSuperArmor();
        bEthereal   |= E->GetIsEthereal();
        bInvinc     |= E->GetIsInvincible();
        bBasicRes   |= E->GetHasBasicElemResistance();
        bAdvRes     |= E->GetHasAdvancedElemResistance();
        bNoNear     |= E->GetRemovesNearDeathProtection();
        bNoHeal     |= E->GetBlocksHealing();
        JumpPen     += E->GetJumpPenalty();
        ThrowPen    += E->GetThrowPenalty();
        MaxHpPen    += E->GetMaxHpPenalty();
        HealPen     += E->GetHealingPenalty();
        bNoSprintRoll |= E->GetBlocksSprintRoll();
        bNoGuard      |= E->GetBlocksGuard();
        bDeflect |= E->GetDeflects();
        bStealth |= E->GetStealthed();
        bFlight  |= E->GetGrantsFlight();
        bFocus   |= E->GetProtectsCasting();
        bReflProj |= E->GetReflectsProjectiles();
        bReflTech |= E->GetReflectsTechniques();
        Flow     += E->GetTimeFlowBonus();
        Thorns   += E->GetThornsRatio();
        Steal    += E->GetLifestealRatio();
        for (uint8 m = 0; m < 3; ++m) Absorb[m] += E->GetAbsorbRatio(m);
    }

    // 霸體覆蓋所有行動/技能封鎖
    if (bSuperArmor)
    {
        bImmob    = false;
        bNoSkills = false;
    }

    bDeflects      = bDeflect;
    bStealthed     = bStealth;
    bGrantsFlight  = bFlight;
    bProtectsCasting = bFocus;
    bReflectsProjectiles = bReflProj;
    bReflectsTechniques  = bReflTech;
    TimeFlowBonus  = Flow;
    ThornsRatio    = FMath::Min(1.f, Thorns);
    LifestealRatio = FMath::Min(1.f, Steal);
    for (uint8 m = 0; m < 3; ++m) AbsorbRatio[m] = FMath::Min(1.f, Absorb[m]);
    TotalSpeedPenalty       = Spd;
    TotalDamageTakenBonus   = DmgBonus;
    TotalDefensePenalty     = FMath::Min(1.f, DefPen);
    TotalEnergyDefensePenalty = FMath::Min(1.f, EnDefPen);
    TotalAttackBonus        = AtkBonus;
    TotalDefenseBonus       = DefBonus;
    TotalAttackPenalty      = AtkPen;
    TotalAttackSpeedPenalty = AtkSpdPen;
    TotalLuckPenalty        = LuckPen;
    TotalMiningSpeedPenalty = FMath::Min(0.9f, MinePen);
    bIsImmobilized          = bImmob;
    bCannotCastSkills       = bNoSkills;
    bCannotUseMP            = bNoMP;
    bHasSuperArmor          = bSuperArmor;
    bIsEthereal             = bEthereal;
    bIsInvincible           = bInvinc;
    bHasBasicElemResistance = bBasicRes;
    bHasAdvElemResistance   = bAdvRes;
    bVisionFog              = HasStatus(AbnormalStatusId::VisionFog);
    VisionBlackLayers       = GetStackCount(AbnormalStatusId::VisionBlack);
    bBlind                  = HasStatus(AbnormalStatusId::Blind);
    bNoNearDeathProtection  = bNoNear;
    bBlocksHealing          = bNoHeal;
    TotalJumpPenalty        = FMath::Clamp(JumpPen, 0.f, 1.f);
    TotalThrowPenalty       = FMath::Clamp(ThrowPen, 0.f, 1.f);
    TotalMaxHpPenalty       = FMath::Clamp(MaxHpPen, 0.f, 0.9f);
    TotalHealingPenalty     = FMath::Clamp(HealPen, 0.f, 1.f);
    bBlocksSprintRoll       = bNoSprintRoll;
    bBlocksGuard            = bNoGuard;
    {
        const bool bNewGlow = HasStatus(AbnormalStatusId::Glowing);
        if (bNewGlow != bGlowing) { bGlowing = bNewGlow; UpdateGlowVisual(bGlowing); }
    }
    TotalHitRatePenalty     = FMath::Clamp(HitPen, 0.f, 1.f);
}

void USpecialStatusComponent::GetStatusSnapshots(TArray<FStatusDisplaySnapshot>& Out) const
{
    Out.Reset();
    TMap<FName, int32> IdxMap; // StatusId → Out index
    for (const auto& E : ActiveEffects)
    {
        if (!E || E->RemainingDuration <= 0.f) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::GetStatusSnapshots", "E_E_RemainingDuration_0_f"); continue; }
        const FName Id = E->GetStatusId();
        if (int32* Existing = IdxMap.Find(Id))
        {
            Out[*Existing].StackCount++;
            Out[*Existing].RemainingDuration =
                FMath::Max(Out[*Existing].RemainingDuration, E->RemainingDuration);
        }
        else
        {
            FStatusDisplaySnapshot S;
            S.StatusId          = Id;
            S.StatusTag         = ResolveLooseTag(Id, E->GetPolarity());  // GAS-5
            S.DisplayName       = E->GetDisplayName();
            S.Polarity          = E->GetPolarity();
            S.RemainingDuration = E->RemainingDuration;
            S.StackCount        = 1;
            IdxMap.Add(Id, Out.Add(S));
        }
    }
}

// 霧氣接觸：身在霧氣每 0.25 秒把「視線遮蔽：霧」刷新為 3 秒；離開後重新起算
void USpecialStatusComponent::TickFogContact(bool bInFog, float DeltaTime)
{
    if (!bInFog) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::TickFogContact", "bInFog"); FogContactTimer = 0.f; return; }
    FogContactTimer -= DeltaTime;
    if (FogContactTimer <= 0.f)
    {
        FogContactTimer = 0.25f;
        ApplyStatus(MakeUnique<FVisionFogStatus>(3.f), CachedTarget);
    }
}

// 發光的視覺（2026-12-25）：亮度 8 的點光源＋自訂深度（模板值 250，後製描邊或透視材質用；後製資產還沒有）
void USpecialStatusComponent::UpdateGlowVisual(bool bOn)
{
    AActor* Owner = GetOwner();
    if (!Owner) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::UpdateGlowVisual", "Owner"); return; }
    if (bOn)
    {
        if (!GlowLight)
        {
            GlowLight = NewObject<UPointLightComponent>(Owner, TEXT("GlowLight"));
            GlowLight->SetupAttachment(Owner->GetRootComponent());
            GlowLight->SetIntensity(5000.f * 8.f / 15.f);                       // 亮度等級 8／15
            GlowLight->SetAttenuationRadius(WorldScale::GeCm(1.5f));     // 1.5 格（原 24 tile）
            GlowLight->SetLightColor(FLinearColor(0.85f, 0.92f, 1.f));
            GlowLight->SetCastShadows(false);
            GlowLight->RegisterComponent();
        }
        GlowLight->SetVisibility(true);
    }
    else if (GlowLight)
    {
        GlowLight->SetVisibility(false);
    }
    TArray<UPrimitiveComponent*> Prims;
    Owner->GetComponents<UPrimitiveComponent>(Prims);
    for (UPrimitiveComponent* PC : Prims)
    {
        if (!PC) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::UpdateGlowVisual", "PC"); continue; }
        PC->SetRenderCustomDepth(bOn);
        if (bOn) PC->SetCustomDepthStencilValue(250);
    }
}


// ── 部位受傷 → 暫時重傷（2026-12-26）──────────────────────────────────────────
void USpecialStatusComponent::OnPartDamaged(const FBodyPartDef& Part, float FinalDamage, float MaxHp)
{
    if (Part.InjuryStatusId.IsNone() || FinalDamage <= 0.f || MaxHp <= 0.f || bIsInvincible) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::OnPartDamaged", "Part_InjuryStatusId_IsNone_FinalDamage_0_f_MaxHp_0_f_bIs"); return; }
    if (!Injury.AddDamage(Part.Id, FinalDamage / MaxHp, Part.InjuryHitRatio)) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::OnPartDamaged", "Injury_AddDamage_Part_Id_FinalDamage_MaxHp_Part_InjuryHi"); return; }

    // 重傷：依狀態 Id 套用對應狀態（資料欄位 FBodyPartDef::InjuryStatusId；60 秒）
    if (Part.InjuryStatusId == AbnormalStatusId::Limp)                ApplyStatus(MakeUnique<FLimpStatus>(), CachedTarget);
    else if (Part.InjuryStatusId == AbnormalStatusId::HandInjury)     ApplyStatus(MakeUnique<FHandInjuryStatus>(), CachedTarget);
    else if (Part.InjuryStatusId == AbnormalStatusId::InternalInjury) ApplyStatus(MakeUnique<FInternalInjuryStatus>(), CachedTarget);
    else if (Part.InjuryStatusId == AbnormalStatusId::Concussion)
    {
        ApplyStatus(MakeUnique<FConcussionStatus>(), CachedTarget);
        ApplyStatus(MakeUnique<FDizzyStatus>(3.f), CachedTarget);        // 立刻暈眩 3 秒（霸體會擋）
        ApplyStatus(MakeUnique<FVisionFogStatus>(30.f), CachedTarget);   // 之後 30 秒視野模糊（沿用視線遮蔽：霧）
    }
}

bool USpecialStatusComponent::TryElementHit(ESkillElementType Elem)
{
    const UWorld* W = GetWorld();
    if (!W) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::TryElementHit", "W"); return true; }
    const double Now = W->GetTimeSeconds();
    double& Last = ElemHitLastTime.FindOrAdd(static_cast<uint8>(Elem), -1000.0);
    if (Now - Last < 1.0) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::TryElementHit", "Now_Last_1_0"); return false; }
    Last = Now;
    return true;
}

bool USpecialStatusComponent::IsImmuneToDamageType(FName Type, int32 Level) const
{
    for (const auto& E : ActiveEffects)
        if (E->GetDamageImmunityType() == Type && E->GetImmunityLevel() >= Level) { SC_EXIT(RuntimeExit, "USpecialStatusComponent::IsImmuneToDamageType", "E_GetDamageImmunityType_Type_E_GetImmunityLevel_Level"); return true; }
    return false;
}
