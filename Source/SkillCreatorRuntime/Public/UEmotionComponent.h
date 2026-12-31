#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EmotionModel.h"
#include "EmotionData.h"
#include "UEmotionComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnEmotionBreak, FName /*BreakId*/, float /*DurationSec*/);

// 情緒元件（主角與 NPC 共用；docs/設定-情緒系統.md，2026-12-31，未編譯未實測）
// 持有純規則模型 Emotion::FModel；負責：事件入口 OnEvent、壓力源（飢餓、睡眠、重傷、孤獨、黑暗、好天氣）、
// 失控（總強度超過承受上限）、被動修飾（GetModifiers）、側寫（GetProfile）。
// 其他系統只呼叫 OnEvent(事件 Id)，不反過來依賴戰鬥等系統。
UCLASS(ClassGroup=SkillCreator, meta=(BlueprintSpawnableComponent))
class SKILLCREATORRUNTIME_API UEmotionComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UEmotionComponent();

    // 人格特質 Id（Emotion::FTraitDef 的 Id）；設定後重新疊加參數
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Emotion")
    TArray<FName> TraitIds;

    void SetTraits(const TArray<FName>& Ids);
    // 事件入口：Scale＝強度倍率（例如傷害比例）。事件 Id 見 Emotion::AllEvents()
    void OnEvent(FName EventId, float Scale = 1.f);
    // 外部直接推情緒（技能刻印、食物等）
    void ApplyImpulse(const Emotion::FDelta& D) { Model.ApplyImpulse(D); }

    const Emotion::FModel& GetModel() const { return Model; }
    const Emotion::FClassification& GetClassification() const { return Model.Last(); }
    Emotion::FModifiers GetModifiers() const { return Mods; }
    Emotion::FProfile GetProfile(const FString& Name, bool bShowReasons = true) const;
    float Value(int32 I) const { return Model.P[I]; }

    // 失控
    bool IsBreaking() const { return ActiveBreak != nullptr; }
    const Emotion::FBreakDef* GetBreak() const { return ActiveBreak; }
    float BreakRemaining() const { return BreakLeft; }
    FOnEmotionBreak OnBreakStart;
    bool bPlayerControlled = false;   // 玩家主角：失控時間較短（Emotion::PlayerBreakMul）；由擁有者在 BeginPlay 前後設定

    virtual void BeginPlay() override;
    virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Fn) override;

private:
    struct FRecent { FName Id; FString Reason; float Age = 0.f; float V[Emotion::NumValues] = { 0, 0, 0, 0, 0, 0, 0, 0 }; };
    Emotion::FModel Model;
    Emotion::FModifiers Mods;
    TArray<FRecent> Recent;                       // 近期事件（供側寫理由；120 秒後忘掉）
    TArray<FName> ActiveStressors;
    const Emotion::FBreakDef* ActiveBreak = nullptr;
    float BreakLeft = 0.f, BreakCooldown = 0.f;
    float StressTimer = 0.f;
    float AwakeSeconds = 0.f, SleptSeconds = 0.f, LonelyTimer = 0.f, LonelyCheckT = 0.f;
    bool bWasSleeping = false;
    class ICombatant* FindCombatant() const;
    void RebuildParams();
    void EvaluateStressors();
    void StartBreak(const Emotion::FBreakDef& B);
    void EndBreak();
};
