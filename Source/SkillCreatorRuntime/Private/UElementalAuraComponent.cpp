#include "UElementalAuraComponent.h"
#include "ElementalReactionTable.h"
#include "USpecialStatusComponent.h"
#include "AbnormalStatusEffects.h"
#include "ReactionEffects.h"
#include "DiagLog.h"

UElementalAuraComponent::UElementalAuraComponent()
{
    PrimaryComponentTick.bCanEverTick = true;  // Bug 1 fix: 自帶 tick，任何持有本元件的 Actor 均自動更新
}

void UElementalAuraComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                            FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    Process(DeltaTime);
}

// ── 主要 API ──────────────────────────────────────────────────────────────

bool UElementalAuraComponent::Apply(ESkillElementType Element, float Duration, IElementalTarget* Target)
{
    if (float* Cd = CdLeft.Find(Element); Cd && *Cd > 0.f) { SC_DECISION_CHANGE(BlastExit, "UElementalAuraComponent::Apply", false, "float_Cd_CdLeft_Find_Element_Cd_Cd_0_f", TEXT("")); return false; }
    CdLeft.Add(Element, ApplicationCooldownSec);
    ApplyInternal(Element, Duration, Target);
    return true;
}

void UElementalAuraComponent::ApplyImmediate(ESkillElementType Element, float Duration, IElementalTarget* Target)
{
    ApplyInternal(Element, Duration, Target);
}

void UElementalAuraComponent::ApplyFreeze(float Duration, IElementalTarget* Target)
{
    auto Fx = MakeUnique<FFrozenEffect>();
    Fx->RemainingDuration = Duration;
    AddEffect(MoveTemp(Fx), Target);
}

void UElementalAuraComponent::ApplySlow(float Duration, IElementalTarget* Target)
{
    auto Fx = MakeUnique<FGrowthSlowEffect>();
    Fx->RemainingDuration = Duration;
    AddEffect(MoveTemp(Fx), Target);
}

// ── 每幀更新 ──────────────────────────────────────────────────────────────

void UElementalAuraComponent::Process(float DeltaTime)
{
    // 1. 應用冷卻計時
    for (auto It = CdLeft.CreateIterator(); It; ++It)
    {
        It.Value() -= DeltaTime;
        if (It.Value() <= 0.f) It.RemoveCurrent();
    }

    // 2. Aura 存在計時（倒計時到 0 自動移除）
    for (int32 i = Auras.Num() - 1; i >= 0; --i)
    {
        Auras[i].Duration -= DeltaTime;
        if (Auras[i].Duration <= 0.f) Auras.RemoveAt(i);
    }

    // 3. 效果計時 + 每幀 tick
    for (int32 i = ActiveEffects.Num() - 1; i >= 0; --i)
    {
        ActiveEffects[i]->OnProcess(DeltaTime);
        ActiveEffects[i]->RemainingDuration -= DeltaTime;
        if (ActiveEffects[i]->RemainingDuration <= 0.f)
            ActiveEffects.RemoveAt(i);
    }

    RecalcAggregates();
}

void UElementalAuraComponent::Reset()
{
    Auras.Reset();
    ActiveEffects.Reset();
    CdLeft.Reset();
    RecalcAggregates();
}

// ── 內部輔助 ──────────────────────────────────────────────────────────────

void UElementalAuraComponent::GetElementSet(TArray<ESkillElementType>& Out) const
{
    Out.Reset();
    if (NativeElement != ESkillElementType::None) Out.AddUnique(NativeElement);
    for (const FAuraEntry& A : Auras)
        if (A.Element != ESkillElementType::None && A.Duration > 0.f) Out.AddUnique(A.Element);
}

bool UElementalAuraComponent::IsFrozenEntity(const USpecialStatusComponent* SS) const
{
    if (SS && SS->HasStatus(AbnormalStatusId::Frozen)) { SC_DECISION_CHANGE(BlastExit, "UElementalAuraComponent::IsFrozenEntity", false, "SS_SS_HasStatus_AbnormalStatusId_Frozen", TEXT("")); return true; }
    for (const TUniquePtr<FElementalStatusEffect>& E : ActiveEffects)
        if (E && E->GetEffectType() == FName(TEXT("Frozen"))) { SC_DECISION_CHANGE(BlastExit, "UElementalAuraComponent::IsFrozenEntity", false, "E_E_GetEffectType_FName_TEXT_Frozen", TEXT("")); return true; }
    return false;
}

void UElementalAuraComponent::MeltEntity(USpecialStatusComponent* SS, IElementalTarget* Target)
{
    if (!SS) { SC_DECISION_CHANGE(BlastExit, "UElementalAuraComponent::MeltEntity", false, "SS", TEXT("")); return; }
    // 元素效果的結凍（水＋冰反應產生）
    for (int32 i = ActiveEffects.Num() - 1; i >= 0; --i)
        if (ActiveEffects[i] && ActiveEffects[i]->GetEffectType() == FName(TEXT("Frozen")))
            ActiveEffects.RemoveAt(i);
    RecalcAggregates();
    // 異常狀態的結凍與所有凍傷，然後 +1 層虛弱（設定：docs/設定-元素作用與克制.md R4）
    SS->RemoveStatus(AbnormalStatusId::Frozen, Target);
    SS->RemoveStatus(AbnormalStatusId::Frostbite, Target);
    SS->ApplyStatus(MakeUnique<FWeaknessStatus>(), Target);
}

void UElementalAuraComponent::ApplyReactionEntityEffects(const FString& ReactionName, IElementalTarget* Target)
{
    USpecialStatusComponent* SS = GetOwner() ? GetOwner()->FindComponentByClass<USpecialStatusComponent>() : nullptr;
    if (!SS) { SC_DECISION_CHANGE(BlastExit, "UElementalAuraComponent::ApplyReactionEntityEffects", false, "SS", TEXT("")); return; }
    if (ReactionName == TEXT("燃燒"))
    {
        SS->ApplyStatus(MakeUnique<FOnFireStatus>(), Target);   // 已著火＝刷新為 5 秒
    }
    else if (ReactionName == TEXT("融化"))
    {
        MeltEntity(SS, Target);
    }
    else if (ReactionName == TEXT("超載"))
    {
        // 目標元素集合含金（反應能成立就代表含金）：額外 40 點雷傷＋麻痺 2 層（數值待確認）
        if (Target) Target->TakeElementalDamage(40.f, ESkillElementType::Thunder);
        SS->ApplyStatus(MakeUnique<FParalysisStatus>(), Target);
        SS->ApplyStatus(MakeUnique<FParalysisStatus>(), Target);
    }
    else if (FReactionEffects::Handles(ReactionName))
    {
        // 2026-12-25：33 條「我填的」反應＋雷爆、濃霧、超導、閃耀、調和、腐化、凋零（世界效果＋實體效果）
        FReactionEffects::Trigger(ReactionName, GetOwner());
    }

    // 上面已有實體效果的反應，世界效果由 FReactionEffects 另外補（燃燒、融化、超載；沸騰沒有實體效果，已由上面的 Handles 分支處理）
    if (ReactionName == TEXT("燃燒") || ReactionName == TEXT("融化") || ReactionName == TEXT("超載"))
        FReactionEffects::Trigger(ReactionName, GetOwner());
}

void UElementalAuraComponent::ApplyInternal(ESkillElementType Element, float Duration, IElementalTarget* Target)
{
    // 融化的另一個觸發條件：火元素打到「身上有結凍狀態」的實體（不需要冰元素）
    bool bMelted = false;
    if (Element == ESkillElementType::Fire)
    {
        USpecialStatusComponent* SS = GetOwner() ? GetOwner()->FindComponentByClass<USpecialStatusComponent>() : nullptr;
        if (SS && IsFrozenEntity(SS))
        {
            MeltEntity(SS, Target);
            bMelted = true;
        }
    }

    // 掃描現有 Aura，找第一個可配對的反應
    for (int32 i = 0; i < Auras.Num(); ++i)
    {
        ESkillElementType Existing = Auras[i].Element;
        const FReactionDef* Def = FElementalReactionTable::Lookup(Element, Existing);
        if (!Def) { SC_EXIT(BlastExit, "UElementalAuraComponent::ApplyInternal", "Def"); continue; }

        // 找到反應：消耗現有 Aura
        Auras.RemoveAt(i);
        SC_DIAG(Elemental, Info, TEXT("%d + %d → %s"),
               (int32)Existing, (int32)Element, *Def->Name);

        // 套用元素狀態效果（若有）
        if (Def->MakeStatusEffect)
            AddEffect(Def->MakeStatusEffect(), Target);
        if (!(bMelted && Def->Name == TEXT("融化")))
            ApplyReactionEntityEffects(Def->Name, Target);

        // incoming element 已用於反應，不加入 Aura 清單
        return;
    }

    // 與 NativeElement 配對（NativeElement 永久存在，不被消耗）
    if (NativeElement != ESkillElementType::None)
    {
        const FReactionDef* Def = FElementalReactionTable::Lookup(Element, NativeElement);
        if (Def)
        {
            SC_DIAG(Elemental, Info, TEXT("NativeElem %d + incoming %d => %s"),
                   (int32)NativeElement, (int32)Element, *Def->Name);
            if (Def->MakeStatusEffect)
                AddEffect(Def->MakeStatusEffect(), Target);
            if (!(bMelted && Def->Name == TEXT("融化")))
                ApplyReactionEntityEffects(Def->Name, Target);
            SC_EXIT(BlastExit, "UElementalAuraComponent::ApplyInternal", "Def");
            return;  // incoming element 已被 NativeElement 消耗，不入 aura 池
        }
    }

    // 無反應：加入 Aura 清單，等待未來配對
    Auras.Add({ Element, Duration });
}

void UElementalAuraComponent::AddEffect(TUniquePtr<FElementalStatusEffect> Fx, IElementalTarget* Target)
{
    const FName TypeId    = Fx->GetEffectType();
    const int32 MaxStacks = Fx->GetMaxStacks();

    int32 Count = 0;
    for (const TUniquePtr<FElementalStatusEffect>& E : ActiveEffects)
        if (E->GetEffectType() == TypeId) ++Count;

    if (Count >= MaxStacks) { SC_DECISION_CHANGE(BlastExit, "UElementalAuraComponent::AddEffect", false, "Count_MaxStacks", TEXT("")); return; }

    Fx->OnApply(Target);
    ActiveEffects.Add(MoveTemp(Fx));
    RecalcAggregates();
}

// ── 快照 API ──────────────────────────────────────────────────────────────

FAuraSnapshot UElementalAuraComponent::TakeAuraSnapshot() const
{
    FAuraSnapshot Snap;
    for (const FAuraEntry& A : Auras)
    {
        FAuraEntryData D;
        D.Element  = A.Element;
        D.Duration = A.Duration;
        Snap.Entries.Add(D);
    }
    for (const TUniquePtr<FElementalStatusEffect>& Fx : ActiveEffects)
    {
        FAuraEffectData D;
        D.EffectType        = Fx->GetEffectType();
        D.RemainingDuration = Fx->RemainingDuration;
        D.AccumulatedState  = Fx->GetAccumulatedState();
        Snap.Effects.Add(D);
    }
    return Snap;
}

void UElementalAuraComponent::RestoreAuraSnapshot(const FAuraSnapshot& Snap)
{
    Reset();
    for (const FAuraEntryData& D : Snap.Entries)
        Auras.Add({ D.Element, D.Duration });
    for (const FAuraEffectData& D : Snap.Effects)
    {
        if (TUniquePtr<FElementalStatusEffect> Fx = CreateEffect(D))
            ActiveEffects.Add(MoveTemp(Fx));
    }
    RecalcAggregates();
}

TUniquePtr<FElementalStatusEffect> UElementalAuraComponent::CreateEffect(const FAuraEffectData& Data)
{
    TUniquePtr<FElementalStatusEffect> Fx;
    if      (Data.EffectType == "Rust")          Fx = MakeUnique<FRustEffect>();
    else if (Data.EffectType == "GrowthSlow")    Fx = MakeUnique<FGrowthSlowEffect>();
    else if (Data.EffectType == "Quicksand")     Fx = MakeUnique<FQuicksandSlowEffect>();
    else if (Data.EffectType == "Electrocution") Fx = MakeUnique<FElectrocutionEffect>();
    else if (Data.EffectType == "Frozen")        Fx = MakeUnique<FFrozenEffect>();
    if (Fx)
    {
        Fx->RemainingDuration = Data.RemainingDuration;
        Fx->RestoreAccumulatedState(Data.AccumulatedState);
    }
    return Fx;
}

void UElementalAuraComponent::RecalcAggregates()
{
    float Spd = 0.f, DmgBonus = 0.f, DefPen = 0.f, TempShift = 0.f;
    bool bImmob = false;

    for (const TUniquePtr<FElementalStatusEffect>& E : ActiveEffects)
    {
        Spd      += E->GetSpeedPenalty();
        DmgBonus += E->GetDamageTakenBonus();
        DefPen   += E->GetDefensePenalty();
        bImmob   |= E->GetImmobilizes();
    }

    for (const FAuraEntry& A : Auras)
    {
        switch (A.Element)
        {
            case ESkillElementType::Fire:  TempShift += FireAuraTempShift;  break;
            case ESkillElementType::Ice:   TempShift += IceAuraTempShift;   break;
            case ESkillElementType::Water: TempShift += WaterAuraTempShift; break;
            default: break;
        }
    }

    SpeedPenalty         = Spd;
    DamageTakenBonus     = DmgBonus;
    DefensePenalty       = FMath::Min(1.f, DefPen);
    bIsImmobilized       = bImmob;
    AuraTemperatureShift = FMath::Clamp(TempShift, -AuraTempShiftMax, AuraTempShiftMax);
}
