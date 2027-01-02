#include "ICombatant.h"
#include "DiagLog.h"
#include "FactionRelation.h"

bool ICombatant::IsHostileTo(const ICombatant& Other) const
{
    if (&Other == this) { SC_EXIT(RuntimeExit, "ICombatant::IsHostileTo", "Other_this"); return false; }

    // ① 勢力關係表（資料驅動；現在是空表，之後由使用者設定）
    const FName A = GetFactionId();
    const FName B = Other.GetFactionId();
    if (!A.IsNone() && !B.IsNone())
    {
        const TOptional<EFactionRelation> R = FFactionRelationRegistry::Get().GetRelation(A, B);
        if (R.IsSet()) { SC_EXIT(RuntimeExit, "ICombatant::IsHostileTo", "R_IsSet"); return R.GetValue() == EFactionRelation::Hostile; }
    }

    // ② 預設：一方是玩家 → 另一方的 IsHostile()；兩邊都不是玩家 → false（NPC 之間預設中立）
    if (GetCreatureKind() == ECreatureKind::Player) { SC_EXIT(RuntimeExit, "ICombatant::IsHostileTo", "GetCreatureKind_ECreatureKind_Player"); return Other.IsHostile(); }
    if (Other.GetCreatureKind() == ECreatureKind::Player) { SC_EXIT(RuntimeExit, "ICombatant::IsHostileTo", "Other_GetCreatureKind_ECreatureKind_Player"); return IsHostile(); }
    return false;
}
