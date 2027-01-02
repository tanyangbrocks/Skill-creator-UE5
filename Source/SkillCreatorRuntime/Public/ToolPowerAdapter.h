// 工具力的 UE 轉接層（2027-01-02；docs/plan-生物捕捉系統.md §二）：把玩家當下的天氣、異常狀態、時段、裝備標籤餵給
// 純 C++ 的 ToolPower::（ToolPower.h），算出「基礎值＋修飾」後的力。鎬力、斧力、鑽力、捕捉力、網力共用同一個入口。
#pragma once
#include "CoreMinimal.h"

class AActor;

namespace ToolPowerAdapter
{
    // PowerId：pick／axe／drill／capture／net；Base＝工具（或捕捉道具）提供的基礎值；Who＝使用者（玩家）。Base ≤ 0 原樣回傳。
    SKILLCREATORRUNTIME_API float Get(const AActor* Who, FName PowerId, float Base);
}
