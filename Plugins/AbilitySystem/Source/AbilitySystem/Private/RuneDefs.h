#pragma once
// 技能符文定義表（docs/plan-技能符文.md R1；設定見 docs/設定-技能符文.md）。只給 Engraving.cpp 內部使用。
#include "CoreMinimal.h"
#include "Engraving.h"

namespace RuneDefs
{
    // 把符文加進刻印登記表（Role＝Rune；舊刻印 var／took_damage／player_stat 的角色由呼叫端改成 Rune）
    void Append(TArray<FEngraveDef>& Defs);
    // 符文的屬性選單（實體屬性）：輸出座標的屬性
    bool IsVectorAttr(FName Attr);
}
