#pragma once
// 情緒系統的接線小工具（2026-12-31）：其他系統只呼叫這裡，不直接依賴情緒元件的細節。沒有情緒元件的角色一律當作沒反應。
#include "CoreMinimal.h"
#include "EmotionData.h"

class AActor;

namespace EmotionHooks
{
    // 對某個角色送出情緒事件（事件 Id 見 Emotion::AllEvents()）；Scale＝強度倍率
    SKILLCREATORRUNTIME_API void Send(const AActor* Actor, FName EventId, float Scale = 1.f);
    // 目前情緒帶來的被動修飾；沒有元件回預設（全部 1.0／0）
    SKILLCREATORRUNTIME_API Emotion::FModifiers Mods(const AActor* Actor);
}
