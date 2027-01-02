#pragma once
// 實體行為事件的接線小工具（docs/plan-實體行為事件.md A2，2026-12-31）：其他系統只呼叫 Emit，不依賴紀錄庫細節。
// 紀錄庫本體在 SkillCreatorCore（Activity::FEntityActionLog）；這裡負責：把 AActor 轉成事件、取玩家位置當觀察者、
// 活動紀錄開關（存在使用者設定檔）、console 指令（Activity.Log／Activity.Dump／Activity.Radius）。
#include "CoreMinimal.h"
#include "EntityActionLog.h"

class AActor;
class UWorld;

namespace ActivityHooks
{
    // Who 做了 Action（動作 Id）；Target＝對誰（可為空）；Param＝例如技能名。沒有世界或玩家時什麼都不做。
    SKILLCREATORRUNTIME_API void Emit(const AActor* Who, FName Action, const AActor* Target = nullptr, FName Param = NAME_None);

    // 聊天（2027-01-01）：Who 說了一段話（玩家在聊天室輸入框打的字）；記成 action＝chat 的事件，Text 放在事件上。
    // 聊天室要靠活動紀錄保存歷史，所以呼叫端應確保活動紀錄是開的。
    SKILLCREATORRUNTIME_API void EmitChat(const AActor* Who, const FString& Text);

    // 移動事件（2027-01-01）：每幀呼叫一次，偵測「開始移動」(move_start)與「停下來」(move_stop)。
    // 水平速度超過門檻才算在動；停下要持續 0.4 秒才記 move_stop（避免走走停停洗版）。不逐格記。
    SKILLCREATORRUNTIME_API void TrackMovement(const AActor* Who, float DeltaSeconds);

    // 播報訊息（系統提示／世界事件；2027-01-02）：不受活動紀錄開關與範圍限制；檔案 log 有開就寫。由 BroadcastHooks::Send 呼叫。
    SKILLCREATORRUNTIME_API void RecordMessage(const Activity::FEvent& E);

    // 活動紀錄（給玩家看的那層）開關；預設關，設定存在 GameUserSettings.ini 的 [SkillCreator.Activity]
    SKILLCREATORRUNTIME_API bool IsHistoryEnabled();
    SKILLCREATORRUNTIME_API void SetHistoryEnabled(bool bEnabled);

    // 同時寫入檔案（不佔記憶體，玩家要覆盤長時間的紀錄用）：Saved/ActivityLogs/<開機時間>.tsv，每行一筆，欄位以 Tab 分隔。預設關。
    // 只有「活動紀錄」開著時才會記錄（名稱要在開著時才組）；檔案每 3 秒與結束遊戲時寫出。
    SKILLCREATORRUNTIME_API bool IsFileLogEnabled();
    SKILLCREATORRUNTIME_API void SetFileLogEnabled(bool bEnabled);
    SKILLCREATORRUNTIME_API FString CurrentLogFile();   // 這次開機的檔案路徑（還沒寫過回空字串）
    // 從檔案讀出「時間早於 BeforeTime」的最後 MaxCount 筆（由舊到新），給畫面「載入更早的」。實體鍵不寫進檔案，讀回來是 0。
    SKILLCREATORRUNTIME_API bool LoadArchive(double BeforeTime, int32 MaxCount, TArray<Activity::FEvent>& Out);

    // 顯示名稱：玩家＝「你」、NPC／敵人用 GetDisplayLabel，其他用 Actor 名稱
    SKILLCREATORRUNTIME_API FString LabelOf(const AActor* Actor);

    // 目前世界秒數（沒有世界回 0）；給符文端查詢時當 Now
    SKILLCREATORRUNTIME_API double NowSeconds(const UWorld* World);
}
