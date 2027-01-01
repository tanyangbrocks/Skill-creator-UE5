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

    // 活動紀錄（給玩家看的那層）開關；預設關，設定存在 GameUserSettings.ini 的 [SkillCreator.Activity]
    SKILLCREATORRUNTIME_API bool IsHistoryEnabled();
    SKILLCREATORRUNTIME_API void SetHistoryEnabled(bool bEnabled);

    // 顯示名稱：玩家＝「你」、NPC／敵人用 GetDisplayLabel，其他用 Actor 名稱
    SKILLCREATORRUNTIME_API FString LabelOf(const AActor* Actor);

    // 目前世界秒數（沒有世界回 0）；給符文端查詢時當 Now
    SKILLCREATORRUNTIME_API double NowSeconds(const UWorld* World);
}
