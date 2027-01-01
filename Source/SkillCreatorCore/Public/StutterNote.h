// 卡頓診斷用的「事件標記」與「載入里程碑」（2027-01-01）。
// 任何模組（VoxelWorld、Runtime…）都能呼叫；UStutterDiagSubsystem（Runtime）每個統計窗讀取，
// 卡頓幀的 log 會附上「前 1.5 秒發生了什麼事」，才能把卡頓歸因到挖掘、施法、換區塊、開窗等動作。
// 只記事件名稱與時間，不做任何耗時的事；可在任何執行緒呼叫。
#pragma once

#include "CoreMinimal.h"

namespace StutterNote
{
    // 遊戲事件（例如 TEXT("挖掘")、TEXT("施法")、TEXT("換MC")）。
    SKILLCREATORCORE_API void Event(const TCHAR* Name);

    // 載入里程碑：寫一行 [LoadTimeline]，並推進階段（啟動／載入世界／進世界初期／穩定運行）。
    // 特殊名稱：TEXT("進入世界") 會把「距進入世界秒數」歸零；TEXT("解除玩家凍結") 進入「進世界初期」階段。
    SKILLCREATORCORE_API void Milestone(const TCHAR* Name);

    // 近 WithinSec 秒內的事件摘要，例如「挖掘×3 施法×1」；沒有事件回傳空字串。
    SKILLCREATORCORE_API FString RecentSummary(double WithinSec);

    // 取出並清空「自上次呼叫以來」每種事件的次數（給統計窗用）。
    SKILLCREATORCORE_API void DrainWindowCounts(TMap<FName, int32>& Out);

    // 目前階段：0＝啟動或選單、1＝載入世界、2＝進世界後 20 秒內、3＝穩定運行。
    SKILLCREATORCORE_API int32 GetPhase();
    SKILLCREATORCORE_API const TCHAR* PhaseName(int32 Phase);

    // 距「進入世界」的秒數；還沒進世界回傳 -1。
    SKILLCREATORCORE_API double SecondsSinceWorldEnter();
}
