#pragma once
#include "CoreMinimal.h"

class ASkillCreatorCharacter;

// 施法器解耦 步驟 0 的「改前改後比對」工具（docs/plan-spellcaster-decouple.md、docs/給電腦端-施法解耦驗證清單.md）。
// 對玩家依序施放一批固定技能，每個案例輸出一行 `[SpellBaseline] case=… cast=… mpDelta=… …`，
// 改前跑一次、改後跑一次，兩份 log 逐行比對。不改變任何施法行為（只是呼叫既有的 TryCast）。
// 執行：Standalone 開著遊戲、附近有野獸時，主控台輸入 `SpellBaseline`（或啟動參數 -ExecCmds="SpellBaseline"）。
namespace SpellBaseline
{
    SKILLCREATORRUNTIME_API void Run(ASkillCreatorCharacter* Player);
}
