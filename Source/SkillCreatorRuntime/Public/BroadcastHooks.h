// 事件播報的接線小工具（2027-01-02；docs/plan-事件播報系統.md）：其他系統只呼叫這裡，不依賴紀錄庫細節。
// 規則與訊息表在 SkillCreatorCore 的 Broadcast::（BroadcastModel.h）；訊息存進 Activity::FEntityActionLog（頻道欄位），
// 聊天室（UActivityFeedWidget）與世界事件橫幅（UWorldBannerWidget）負責顯示。
#pragma once
#include "CoreMinimal.h"
#include "BroadcastModel.h"

class UObject;

namespace BroadcastHooks
{
    // 發一則訊息：Id 查訊息表（系統提示／附近／世界由訊息表決定頻道）；Args＝樣板參數，例如 { {"why", TEXT("…")} }。
    // 同一個 Id 在冷卻時間內不重複；沒有世界或查不到 Id 時什麼都不做。回傳有沒有真的發出去。
    SKILLCREATORRUNTIME_API bool Send(const UObject* WorldContext, FName Id, const TMap<FString, FString>& Args = TMap<FString, FString>());

    // 方便用：只有一個參數
    SKILLCREATORRUNTIME_API bool Send1(const UObject* WorldContext, FName Id, const TCHAR* Key, const FString& Value);
}
