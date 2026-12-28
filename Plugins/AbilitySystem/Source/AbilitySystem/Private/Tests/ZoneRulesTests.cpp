#include "Misc/AutomationTest.h"
#include "ZoneRules.h"
#include "TotemLibrary.h"

#if WITH_DEV_AUTOMATION_TESTS

// 領域規則（docs/plan-zone-container.md P2）：設定讀取、進入／離開差集、每隔 N 秒累積、壽命、輪流上限

namespace
{
    FZoneState MakeState(EZoneWhen When, float Interval, float Seconds = 10.f)
    {
        FZoneConfig C; C.When = When; C.Interval = Interval; C.Seconds = Seconds;
        FZoneState S; S.Init(C);
        return S;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZoneRulesConfigTest, "AbilitySystem.Zone.Config",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FZoneRulesConfigTest::RunTest(const FString&)
{
    const FZoneConfig D = FZoneConfig::FromEngravings({});
    TestTrue(TEXT("預設：半徑 8、限時 10 秒、敵人、每 1 秒、固定在放置處、不封鎖"),
        FMath::IsNearlyEqual(D.RadiusUnits, 8.f) && D.Life == EZoneLife::Timed && FMath::IsNearlyEqual(D.Seconds, 10.f) && D.Targets == EZoneTargets::Enemy
        && D.When == EZoneWhen::Tick && FMath::IsNearlyEqual(D.Interval, 1.f) && D.Anchor == EZoneAnchor::Place && D.BlockKey.IsNone());

    TArray<FEngraveData> E;
    FEngraveData R = *FTotemLibrary::FindEngraving(TEXT("zone_range")); R.Params.Add(TEXT("radius"), TEXT("12")); E.Add(R);
    FEngraveData L = *FTotemLibrary::FindEngraving(TEXT("zone_lifetime")); L.Params.Add(TEXT("mode"), TEXT("toggle")); E.Add(L);
    FEngraveData T = *FTotemLibrary::FindEngraving(TEXT("zone_trigger")); T.Params.Add(TEXT("when"), TEXT("enter")); E.Add(T);
    FEngraveData G = *FTotemLibrary::FindEngraving(TEXT("zone_target")); G.Params.Add(TEXT("target"), TEXT("ally")); E.Add(G);
    FEngraveData A = *FTotemLibrary::FindEngraving(TEXT("zone_anchor")); A.Params.Add(TEXT("anchor"), TEXT("caster")); E.Add(A);
    FEngraveData B = *FTotemLibrary::FindEngraving(TEXT("zone_block")); B.Points = 3; E.Add(B);
    const FZoneConfig C = FZoneConfig::FromEngravings(E);
    TestTrue(TEXT("讀回：半徑 12、開關、進入時、友方、跟著施放者"),
        FMath::IsNearlyEqual(C.RadiusUnits, 12.f) && C.Life == EZoneLife::Toggle && C.When == EZoneWhen::Enter && C.Targets == EZoneTargets::Ally && C.Anchor == EZoneAnchor::Caster);
    TestTrue(TEXT("持續封鎖：預設封鎖所有技能、優先級加成 3"), C.BlockKey == FName(TEXT("all")) && C.PriorityBonus == 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZoneRulesStepTest, "AbilitySystem.Zone.Step",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FZoneRulesStepTest::RunTest(const FString&)
{
    {   // 進入時／離開時：只報差集
        FZoneState S = MakeState(EZoneWhen::Enter, 1.f);
        FZoneEvents Ev;
        FZoneRules::Step(S, 0.1f, { 1, 2 }, Ev);
        TestEqual(TEXT("第一幀 2 人進入"), Ev.Enter.Num(), 2);
        Ev = FZoneEvents(); FZoneRules::Step(S, 0.1f, { 1, 2, 3 }, Ev);
        TestTrue(TEXT("只有新來的 3 進入"), Ev.Enter.Num() == 1 && Ev.Enter[0] == 3);
        Ev = FZoneEvents(); FZoneRules::Step(S, 0.1f, { 1, 2, 3 }, Ev);
        TestEqual(TEXT("沒變化不報"), Ev.Enter.Num(), 0);
        FZoneState X = MakeState(EZoneWhen::Exit, 1.f);
        Ev = FZoneEvents(); FZoneRules::Step(X, 0.1f, { 1, 2 }, Ev);
        TestEqual(TEXT("離開模式：進入不報"), Ev.Exit.Num() + Ev.Enter.Num(), 0);
        Ev = FZoneEvents(); FZoneRules::Step(X, 0.1f, { 2 }, Ev);
        TestTrue(TEXT("1 離開"), Ev.Exit.Num() == 1 && Ev.Exit[0] == 1);
    }
    {   // 每隔 N 秒：累積、跨多個間隔
        FZoneState S = MakeState(EZoneWhen::Tick, 1.f);
        FZoneEvents Ev;
        FZoneRules::Step(S, 0.6f, { 1, 2 }, Ev);
        TestEqual(TEXT("0.6 秒還沒到"), Ev.Tick.Num(), 0);
        FZoneRules::Step(S, 0.5f, { 1, 2 }, Ev);
        TestEqual(TEXT("累積到 1.1 秒：2 人各一次"), Ev.Tick.Num(), 2);
        Ev = FZoneEvents(); FZoneRules::Step(S, 2.5f, { 1 }, Ev);
        TestEqual(TEXT("一幀 2.5 秒＋剩 0.1：跨 2 個間隔，1 人各一次"), Ev.Tick.Num(), 2);
        Ev = FZoneEvents(); FZoneRules::Step(S, 100.f, { 1 }, Ev);
        TestEqual(TEXT("一幀補跑上限 4 次"), Ev.Tick.Num(), FZoneRules::MaxTickRunsPerStep);
    }
    {   // 上限 20、輪流
        FZoneState S = MakeState(EZoneWhen::Tick, 1.f);
        TArray<int32> Many; for (int32 i = 0; i < 30; ++i) Many.Add(i);
        FZoneEvents Ev; FZoneRules::Step(S, 1.f, Many, Ev);
        TestEqual(TEXT("一次最多 20 個目標"), Ev.Tick.Num(), FZoneRules::MaxTargetsPerTrigger);
        TestTrue(TEXT("第一輪從 0 開始"), Ev.Tick[0] == 0 && Ev.Tick.Last() == 19);
        Ev = FZoneEvents(); FZoneRules::Step(S, 1.f, Many, Ev);
        TestTrue(TEXT("第二輪接著 20，繞回 0～9"), Ev.Tick[0] == 20 && Ev.Tick[10] == 0 && Ev.Tick.Last() == 9);
    }
    {   // 壽命
        FZoneState S = MakeState(EZoneWhen::Tick, 1.f, 3.f);
        FZoneEvents Ev;
        TestTrue(TEXT("2 秒還活著"), FZoneRules::Step(S, 2.f, {}, Ev));
        TestFalse(TEXT("再 1.5 秒到期"), FZoneRules::Step(S, 1.5f, {}, Ev));
        FZoneConfig C; C.Life = EZoneLife::Toggle; C.Seconds = 1.f;
        FZoneState T; T.Init(C);
        TestTrue(TEXT("開關式不會自己到期"), FZoneRules::Step(T, 99.f, {}, Ev));
    }
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
