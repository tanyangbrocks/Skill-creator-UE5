#pragma once
// 情緒系統資料表與側寫（docs/設定-情緒系統.md）。全部用 FName Id；名稱與句子走資料，演算法不寫死任何字串。
// 數值都是「我補的」，待實測調整。純 C++，無遊戲依賴。
#include "CoreMinimal.h"
#include "EmotionModel.h"

namespace Emotion
{
    // 1 遊戲日有多長（秒）：念頭持續時間用【我補的，待對照時間系統】
    constexpr float GameDaySeconds = 1200.f;

    // ── 情緒類型（81 種）與矛盾標籤 ──
    struct FTypeDef { int32 Key = 40; FName Id; FString Names[3]; FString Gloss; int32 Axes = 0; };
    SKILLCREATORCORE_API const FTypeDef& TypeByKey(int32 Key);
    SKILLCREATORCORE_API FString TypeName(const FClassification& C);   // 含強度（淡／中／濃）
    SKILLCREATORCORE_API FString PairName(int32 Pair);                 // 親／悅／振／火
    SKILLCREATORCORE_API FString ValueName(int32 Value);               // 喜 厭 樂 哀 興 懼 怒 漠
    SKILLCREATORCORE_API FString ConflictName(int32 Pair, int32 Tier);
    SKILLCREATORCORE_API FString ConflictGloss(int32 Pair);
    SKILLCREATORCORE_API FString MultiConflictName(int32 Count);       // 2 組＝五味雜陳、3 組以上＝心緒大亂；少於 2 回空字串

    // ── 事件、念頭、壓力源、人格 ──
    struct FThoughtDef { FName Id; float Offset[NumValues] = { 0, 0, 0, 0, 0, 0, 0, 0 }; float DurationDays = 1.f; FString Reason; };
    struct FEventDef { FName Id; FDelta Delta; FName ThoughtId; FString Reason; };
    struct FStressorDef { FName Id; float Offset[NumValues] = { 0, 0, 0, 0, 0, 0, 0, 0 }; FString Reason; };
    struct FTraitDef { FName Id; FString Name; FParams Params; };
    SKILLCREATORCORE_API const FEventDef* FindEvent(FName Id);
    SKILLCREATORCORE_API const FThoughtDef* FindThought(FName Id);
    SKILLCREATORCORE_API const FStressorDef* FindStressor(FName Id);
    SKILLCREATORCORE_API const FTraitDef* FindTrait(FName Id);
    SKILLCREATORCORE_API const TArray<FTraitDef>& AllTraits();
    SKILLCREATORCORE_API const TArray<FEventDef>& AllEvents();
    SKILLCREATORCORE_API const TArray<FStressorDef>& AllStressors();
    SKILLCREATORCORE_API FParams BuildParams(const TArray<FName>& TraitIds);   // 疊加人格特質

    // ── 效果（被動修飾）與失控 ──
    struct FModifiers
    {
        float AttackMul = 1.f, DefenseMul = 1.f, MoveMul = 1.f, HitMul = 1.f, CritAdd = 0.f;
        float MpRegenMul = 1.f, HpRegenMul = 1.f, CastStabilityMul = 1.f, CooldownMul = 1.f, MpCostMul = 1.f;
        float CastWindupMul = 1.f, TradeMul = 1.f, KnockbackResistAdd = 0.f, AwarenessMul = 1.f;
        bool  bCannotChant = false;
        void Combine(const FModifiers& O);
    };
    enum class EEffectKind : uint8 { Type, Conflict, Multi };
    struct FEffectDef { EEffectKind Kind = EEffectKind::Type; FName TypeId; int32 Pair = 0; int32 MinTier = 2; int32 MaxTier = 3; FModifiers Mods; FString Note; };   // Multi：Pair 欄位放「最少矛盾組數」
    SKILLCREATORCORE_API FModifiers ComputeModifiers(const FClassification& C);

    struct FBreakDef { FName Id; int32 Value = 6; float MinValue = 75.f; float DurationSec = 20.f; FString Name; FString Desc; bool bPlayerShorter = true; };
    SKILLCREATORCORE_API const TArray<FBreakDef>& AllBreaks();
    // 依目前八項值挑失控行為：最大的值夠大才算；回傳 nullptr＝沒有適用的
    SKILLCREATORCORE_API const FBreakDef* PickBreak(const FModel& M);
    constexpr float PlayerBreakMul = 0.6f;   // 玩家主角失控時間較短（有緩衝）

    // ── 側寫 ──
    struct FCause { FName Id; FString Reason; int32 Kind = 0; /*0 念頭 1 壓力源 2 近期事件*/ float V[NumValues] = { 0, 0, 0, 0, 0, 0, 0, 0 }; };
    struct FProfile { FString Headline; TArray<FString> Reasons; /* 最多 2 句 */ FString TypeLabel; /* 例：幸福·中（悲喜交集·淡）*/ };
    SKILLCREATORCORE_API FProfile BuildProfile(const FClassification& C, const FModel& M, const FString& Name, const TArray<FCause>& Causes, bool bShowReasons = true);
}
