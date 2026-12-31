#include "UEmotionComponent.h"
#include "ICombatant.h"
#include "UCharacterStateComponent.h"
#include "USpecialStatusComponent.h"
#include "AbnormalStatusEffects.h"
#include "ASkillCreatorCharacter.h"
#include "GameFramework/Actor.h"
#include "UCombatantRegistrySubsystem.h"

using namespace Emotion;

ICombatant* UEmotionComponent::FindCombatant() const
{
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;   // 專案不開 RTTI：經登記表由 Actor 找 ICombatant
    return Reg && GetOwner() ? Reg->FindByActor(GetOwner()) : nullptr;
}

UEmotionComponent::UEmotionComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = 0.25f;   // 情緒變化緩慢，4 次／秒就夠
}

void UEmotionComponent::BeginPlay()
{
    Super::BeginPlay();
    RebuildParams();
}

void UEmotionComponent::SetTraits(const TArray<FName>& Ids) { TraitIds = Ids; RebuildParams(); }
void UEmotionComponent::RebuildParams() { Model.Params = BuildParams(TraitIds); }

void UEmotionComponent::OnEvent(FName EventId, float Scale)
{
    const FEventDef* E = FindEvent(EventId);
    if (!E) return;
    FDelta D = E->Delta;
    const float S = FMath::Max(0.f, Scale);
    for (int32 i = 0; i < NumValues; ++i) D.V[i] *= S;
    Model.ApplyImpulse(D);
    if (!E->ThoughtId.IsNone())
        if (const FThoughtDef* T = FindThought(E->ThoughtId))
        {
            FThought Th; Th.Id = T->Id; Th.Remaining = T->DurationDays * GameDaySeconds;
            for (int32 i = 0; i < NumValues; ++i) Th.Offset[i] = T->Offset[i];
            Model.AddThought(Th);
        }
    FRecent R; R.Id = EventId; R.Reason = E->Reason;
    for (int32 i = 0; i < NumValues; ++i) R.V[i] = D.V[i];
    Recent.Add(R);
    if (Recent.Num() > 24) Recent.RemoveAt(0);
}

void UEmotionComponent::EvaluateStressors()
{
    ActiveStressors.Reset();
    AActor* Own = GetOwner();
    if (!Own) return;
    if (const UCharacterStateComponent* St = Own->FindComponentByClass<UCharacterStateComponent>())
    {
        if (St->IsHungry()) ActiveStressors.Add(TEXT("hungry"));
    }
    if (const ICombatant* C = FindCombatant())
        if (C->GetMaxHp() > 0.f && C->GetHp() / C->GetMaxHp() < 0.30f) ActiveStressors.Add(TEXT("badly_hurt"));
    // 睡眠不足、孤獨、黑暗、天氣：等對應的資料來源（睡眠時數、附近友好者、光照、天氣）接上後再加；資料表已有 sleepless／lonely／dark／fine_weather
    for (int32 i = 0; i < NumValues; ++i) Model.Stress[i] = 0.f;
    for (FName Id : ActiveStressors)
        if (const FStressorDef* S = FindStressor(Id))
            for (int32 i = 0; i < NumValues; ++i) Model.Stress[i] += S->Offset[i];
}

void UEmotionComponent::StartBreak(const FBreakDef& B)
{
    ActiveBreak = &B;
    BreakLeft = B.DurationSec * (bPlayerControlled ? PlayerBreakMul : 1.f);
    if (AActor* Own = GetOwner())
        if (ICombatant* C = FindCombatant())
            if (USpecialStatusComponent* SS = C->GetSpecialStatusComp())
            {
                IElementalTarget* T = C->AsElementalTarget();
                // 能直接對應的失控行為用既有異常狀態（暈眩＝無法行動與施法）；狂暴、逃跑等需要 AI／輸入接口，先只發 OnBreakStart 通知
                if (B.Id == TEXT("sob") || B.Id == TEXT("numb")) SS->ApplyStatus(MakeUnique<FDizzyStatus>(BreakLeft), T);
                else if (B.Id == TEXT("panic")) SS->ApplyStatus(MakeUnique<FFearStatus>(BreakLeft), T);
            }
    OnBreakStart.Broadcast(B.Id, BreakLeft);
}

void UEmotionComponent::EndBreak()
{
    if (ActiveBreak)
    {
        // 宣洩：失控的那一組兩側大幅回落
        Model.Vent(ActiveBreak->Value / 2, 0.4f);
    }
    ActiveBreak = nullptr;
    BreakLeft = 0.f;
    BreakCooldown = 30.f;   // 失控後 30 秒內不會再次失控【我補的】
}

void UEmotionComponent::TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Fn)
{
    Super::TickComponent(Dt, Type, Fn);
    const bool bSleeping = [this]() { const ASkillCreatorCharacter* P = Cast<ASkillCreatorCharacter>(GetOwner()); return P && P->bSleeping; }();
    EvaluateStressors();
    Model.Tick(Dt, bSleeping);
    const FClassification& C = Model.Classify();
    Mods = ComputeModifiers(C);
    for (int32 i = Recent.Num() - 1; i >= 0; --i) { Recent[i].Age += Dt; if (Recent[i].Age > 120.f) Recent.RemoveAt(i); }

    if (BreakCooldown > 0.f) BreakCooldown -= Dt;
    if (ActiveBreak)
    {
        BreakLeft -= Dt;
        if (BreakLeft <= 0.f) EndBreak();
    }
    else if (BreakCooldown <= 0.f && !bSleeping)
    {
        // 「心緒大亂」（3 組以上矛盾）視為已達承受上限的一半（文件第八節）
        const float Eff = C.Total + (C.ConflictCount >= 3 ? Model.Params.BreakLimit * 0.5f : 0.f);
        if (Eff >= Model.Params.BreakLimit)
            if (const FBreakDef* B = PickBreak(Model)) StartBreak(*B);
    }
}

FProfile UEmotionComponent::GetProfile(const FString& Name, bool bShowReasons) const
{
    TArray<FCause> Causes;
    for (const FThought& T : Model.Thoughts)
    {
        FCause C; C.Id = T.Id; C.Kind = 0;
        if (const FThoughtDef* D = FindThought(T.Id)) C.Reason = D->Reason;
        for (int32 i = 0; i < NumValues; ++i) C.V[i] = T.Offset[i];
        Causes.Add(C);
    }
    for (FName Id : ActiveStressors)
        if (const FStressorDef* S = FindStressor(Id))
        {
            FCause C; C.Id = Id; C.Kind = 1; C.Reason = S->Reason;
            for (int32 i = 0; i < NumValues; ++i) C.V[i] = S->Offset[i];
            Causes.Add(C);
        }
    for (const FRecent& R : Recent)
    {
        FCause C; C.Id = R.Id; C.Kind = 2; C.Reason = R.Reason;
        const float Fade = FMath::Clamp(1.f - R.Age / 120.f, 0.f, 1.f);
        for (int32 i = 0; i < NumValues; ++i) C.V[i] = R.V[i] * Fade;
        Causes.Add(C);
    }
    // 念頭和事件常常是同一件事（事件留下念頭）：理由相同的只留一條
    TSet<FString> Seen; TArray<FCause> Unique;
    for (const FCause& C : Causes) { if (C.Reason.IsEmpty() || Seen.Contains(C.Reason)) continue; Seen.Add(C.Reason); Unique.Add(C); }
    return BuildProfile(Model.Last(), Model, Name, Unique, bShowReasons);
}
