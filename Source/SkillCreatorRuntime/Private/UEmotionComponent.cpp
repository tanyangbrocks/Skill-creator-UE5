#include "UEmotionComponent.h"
#include "DiagLog.h"
#include "ICombatant.h"
#include "UCharacterStateComponent.h"
#include "USpecialStatusComponent.h"
#include "AbnormalStatusEffects.h"
#include "ASkillCreatorCharacter.h"
#include "GameFramework/Actor.h"
#include "UCombatantRegistrySubsystem.h"
#include "UGameClockSubsystem.h"
#include "UWeatherSubsystem.h"
#include "CelestialFx.h"
#include "WorldScale.h"
#include "Engine/GameInstance.h"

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
    if (!E) { SC_EXIT(RuntimeExit, "UEmotionComponent::OnEvent", "E"); return; }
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
    if (!Own) { SC_EXIT(RuntimeExit, "UEmotionComponent::EvaluateStressors", "Own"); return; }
    if (const UCharacterStateComponent* St = Own->FindComponentByClass<UCharacterStateComponent>())
    {
        if (St->IsHungry()) ActiveStressors.Add(TEXT("hungry"));
    }
    if (const ICombatant* C = FindCombatant())
        if (C->GetMaxHp() > 0.f && C->GetHp() / C->GetMaxHp() < 0.30f) ActiveStressors.Add(TEXT("badly_hurt"));
    // 睡眠不足（玩家：連續清醒超過 1.5 遊戲日）、孤獨（玩家：附近 30 格沒有友好者連續 2 分鐘）、黑暗（膽小者在夜晚；沒有光照資料，先用夜晚代替）；天氣：還沒有天氣系統
    if (bPlayerControlled && AwakeSeconds > 1.5f * GameDaySeconds) ActiveStressors.Add(TEXT("sleepless"));
    if (bPlayerControlled && LonelyTimer >= 120.f) ActiveStressors.Add(TEXT("lonely"));
    if (TraitIds.Contains(FName(TEXT("timid"))))
        if (UWorld* W = GetWorld())
            if (UGameInstance* GI = W->GetGameInstance())
                if (const UGameClockSubsystem* Clk = GI->GetSubsystem<UGameClockSubsystem>())
                    if (!Clk->IsDay()) ActiveStressors.Add(TEXT("dark"));
    if (bPlayerControlled && CelestialFx::Night(this, TEXT("emotion_calm")) > 0.f) ActiveStressors.Add(TEXT("calm_night"));   // 星恩：安寧之夜（2027-01-01）
    // 天氣壓力源（2027-01-01，docs/plan-天氣系統.md W4）：只在暴露於天空下才受影響（玩家看自己腳下是否有遮蔽；NPC 暫時共用玩家處的天氣）
    if (UWorld* WW = GetWorld())
        if (const UWeatherSubsystem* WS = WW->GetSubsystem<UWeatherSubsystem>())
        {
            const Weather::FSample& S = WS->GetCurrent();
            if (!bPlayerControlled || WS->IsPlayerExposed())
            {
                if ((S.PrecipKind != 0) && S.PrecipIntensity > 0.3f) ActiveStressors.Add(TEXT("foul_weather"));
                else if (S.bIsDay && S.EventIdx < 0 && S.TemperatureC >= 10.f && S.TemperatureC <= 32.f && S.Aqi < 100.f && S.WindSpeed < 9.f) ActiveStressors.Add(TEXT("fine_weather"));
                if (S.TemperatureC > 35.f) ActiveStressors.Add(TEXT("harsh_heat"));
                if (S.TemperatureC < -5.f) ActiveStressors.Add(TEXT("bitter_cold"));
            }
        }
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
    // 睡眠記錄：睡滿 20 秒再醒來＝睡好一覺
    if (bSleeping) { SleptSeconds += Dt; AwakeSeconds = 0.f; }
    else
    {
        if (bWasSleeping && SleptSeconds >= 20.f) OnEvent(TEXT("slept_well"));
        if (bWasSleeping) SleptSeconds = 0.f;
        AwakeSeconds += Dt;
    }
    bWasSleeping = bSleeping;
    // 孤獨：每秒掃一次附近有沒有友好者（只有玩家需要，避免 NPC 全體互掃）
    LonelyCheckT += Dt;
    if (bPlayerControlled && LonelyCheckT >= 1.f)
    {
        const float Elapsed = LonelyCheckT; LonelyCheckT = 0.f;
        bool bFriend = false;
        if (ICombatant* Me = FindCombatant())
            if (UWorld* W = GetWorld())
                if (UCombatantRegistrySubsystem* Reg = W->GetSubsystem<UCombatantRegistrySubsystem>())
                {
                    const float Near = WorldScale::Units(30.f);
                    for (ICombatant* O : Reg->GetAllAlive())
                    {
                        if (!O || O == Me || Me->IsHostileTo(*O)) { SC_EXIT(RuntimeExit, "UEmotionComponent::TickComponent", "O_O_Me_Me_IsHostileTo_O"); continue; }
                        const float Dx = float(O->GetPosition().X - Me->GetPosition().X), Dz = float(O->GetPosition().Z - Me->GetPosition().Z);
                        if (Dx * Dx + Dz * Dz <= Near * Near) { SC_EXIT(RuntimeExit, "UEmotionComponent::TickComponent", "Dx_Dx_Dz_Dz_Near_Near"); bFriend = true; break; }
                    }
                }
        LonelyTimer = bFriend ? 0.f : LonelyTimer + Elapsed;
    }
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
