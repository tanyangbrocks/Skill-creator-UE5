#include "ICombatant.h"
#include "FactionRelation.h"

bool ICombatant::IsHostileTo(const ICombatant& Other) const
{
    if (&Other == this) return false;

    // ① 勢力關係表（資料驅動；現在是空表，之後由使用者設定）
    const FName A = GetFactionId();
    const FName B = Other.GetFactionId();
    if (!A.IsNone() && !B.IsNone())
    {
        const TOptional<EFactionRelation> R = FFactionRelationRegistry::Get().GetRelation(A, B);
        if (R.IsSet()) return R.GetValue() == EFactionRelation::Hostile;
    }

    // ② 預設：一方是玩家 → 另一方的 IsHostile()；兩邊都不是玩家 → false（NPC 之間預設中立）
    if (GetCreatureKind() == ECreatureKind::Player)       return Other.IsHostile();
    if (Other.GetCreatureKind() == ECreatureKind::Player) return IsHostile();
    return false;
}
