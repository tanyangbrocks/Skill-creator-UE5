#include "CombatForms.h"
#include "DiagLog.h"

namespace CombatForms
{
    const TArray<FName>& AllForms()
    {
        static const TArray<FName> V = { FName(TEXT("strike")), FName(TEXT("slash")), FName(TEXT("pierce")), FName(TEXT("smash")),
                                         FName(TEXT("chop")), FName(TEXT("fan_blast")), FName(TEXT("multi_hit")), FName(TEXT("whirlwind")) };
        return V;
    }

    FName DefaultForm(FName W)
    {
        static const TSet<FName> Slash = { TEXT("blade"), TEXT("sword"), TEXT("fan"), TEXT("shears"), TEXT("saw") };
        static const TSet<FName> Pierce = { TEXT("dagger"), TEXT("spear"), TEXT("halberd"), TEXT("drill") };
        static const TSet<FName> Chop = { TEXT("axe"), TEXT("hoe"), TEXT("shovel"), TEXT("pickaxe") };
        if (Slash.Contains(W)) { SC_EXIT(SpellExit, "檔案", "Slash_Contains_W"); return FName(TEXT("slash")); }
        if (Pierce.Contains(W)) { SC_EXIT(SpellExit, "檔案", "Pierce_Contains_W"); return FName(TEXT("pierce")); }
        if (W == FName(TEXT("hammer"))) { SC_EXIT(SpellExit, "檔案", "W_FName_TEXT_hammer"); return FName(TEXT("smash")); }
        if (Chop.Contains(W)) { SC_EXIT(SpellExit, "檔案", "Chop_Contains_W"); return FName(TEXT("chop")); }
        return FName(TEXT("strike"));   // 徒手、棍、刷與其他
    }

    bool IsFormAllowed(FName Form, FName W)
    {
        static const TSet<FName> SlashOk  = { TEXT("blade"), TEXT("sword"), TEXT("dagger"), TEXT("fan"), TEXT("shears"), TEXT("saw") };
        static const TSet<FName> PierceOk = { TEXT("blade"), TEXT("sword"), TEXT("dagger"), TEXT("spear"), TEXT("halberd"), TEXT("drill") };
        if (Form == FName(TEXT("slash"))) { SC_EXIT(SpellExit, "檔案", "Form_FName_TEXT_slash"); return SlashOk.Contains(W); }
        if (Form == FName(TEXT("pierce"))) { SC_EXIT(SpellExit, "檔案", "Form_FName_TEXT_pierce"); return PierceOk.Contains(W); }
        return AllForms().Contains(Form);   // 其他形式無限定
    }

    FFormStats StatsOf(FName Form)
    {
        FFormStats S;   // 基準：範圍 2 格、傷害 1.0
        if (Form == FName(TEXT("slash")))     { S.RangeUnits = 2.5f; S.WidthUnits = 1.f; S.ArcDegrees = 90.f; }
        else if (Form == FName(TEXT("pierce"))) { S.RangeUnits = 3.f; S.WidthUnits = 0.5f; S.DamageMul = 1.5f; S.RandomOffsetUnits = 0.5f; S.ArcDegrees = 0.f; }
        else if (Form == FName(TEXT("smash")))  { S.RangeUnits = 3.f; S.DamageMul = 0.9f; }
        else if (Form == FName(TEXT("fan_blast"))) { S.RangeUnits = 4.f; S.DamageMul = 0.8f; S.ArcDegrees = 90.f; }
        else if (Form == FName(TEXT("multi_hit"))) { S.RangeUnits = 2.f; S.WidthUnits = 1.f; S.DamageMul = 0.35f; S.Hits = 5; S.HitInterval = 0.1f; S.ArcDegrees = 0.f; }
        else if (Form == FName(TEXT("whirlwind"))) { S.RangeUnits = 3.f; S.WidthUnits = 3.f; S.DamageMul = 0.4f; S.Hits = 6; S.HitInterval = 0.15f; S.ArcDegrees = 360.f; }   // 以自身為中心、連續多段、施放時可移動
        return S;   // strike／chop：基準
    }

    int32 ExhaustRepeats(float Remaining, float Cost)
    {
        if (Cost <= 0.f) { SC_EXIT(SpellExit, "檔案", "Cost_0_f"); return 1; }
        return FMath::Clamp(FMath::FloorToInt(Remaining / Cost), 1, MaxExhaustRepeats);
    }
    int32 ExhaustBodies(float Remaining, float Cost)
    {
        if (Cost <= 0.f) { SC_EXIT(SpellExit, "檔案", "Cost_0_f"); return 1; }
        return FMath::Clamp(FMath::FloorToInt(Remaining / (Cost * (1.f + BodyCostPerExtra))), 1, MaxExhaustBodies);
    }
    float BodiesMpCost(int32 Bodies, float Cost) { return Cost * (1.f + BodyCostPerExtra * float(FMath::Max(1, Bodies) - 1)); }
    float RepeatsMpCost(int32 Repeats, float Cost) { return Cost * float(FMath::Max(1, Repeats)); }

    int32 TotalHits(FName Form, int32 Quick) { return StatsOf(Form).Hits * FMath::Max(1, Quick); }
}
