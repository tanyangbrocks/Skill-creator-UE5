#pragma once
#include "CoreMinimal.h"

// 勢力關係表（施法器解耦 步驟 3；docs/plan-spellcaster-decouple.md「敵對關係」）。
// 牽扯使用者世界觀，之後會大幅調整：勢力一律用 FName Id，演算法不認得任何具體勢力；表是資料，現在是空表。
// 關係對稱（SetRelation(A,B) 同時設 B,A）。表中沒有明列的組合 GetRelation 回傳未設定，由 ICombatant::IsHostileTo 走預設規則。
enum class EFactionRelation : uint8
{
    Hostile,    // 敵對
    Neutral,    // 中立（明列為中立，會蓋過「玩家與敵對對象互相敵對」的預設）
    Friendly,   // 友好
};

class SKILLCREATORCORE_API FFactionRelationRegistry
{
public:
    static FFactionRelationRegistry& Get();

    void Clear() { Relations.Reset(); }
    void SetRelation(FName A, FName B, EFactionRelation Relation);
    TOptional<EFactionRelation> GetRelation(FName A, FName B) const;

private:
    TMap<FName, TMap<FName, EFactionRelation>> Relations;
};
