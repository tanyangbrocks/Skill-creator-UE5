#include "Misc/AutomationTest.h"
#include "ChainStack.h"

#if WITH_DEV_AUTOMATION_TESTS

// 連鎖堆疊（docs/plan-ability-system.md §11）：LIFO 結算、窗口重新計時、無效化、優先級壓制、深度上限、打斷、結算中不可再宣告

namespace
{
    FChainLayer MakeLayer(uint64 Owner, int32 Priority, float Window, TArray<FString>& Log, const FString& Name,
                          FChainStack::ENegateScope Negate = FChainStack::ENegateScope::None)
    {
        FChainLayer L;
        L.OwnerKey = Owner; L.Priority = Priority; L.WindowSec = Window; L.Label = Name;
        L.Resolve = [&Log, Name, Owner, Negate](FChainStack& S, int32 Index)
        {
            Log.Add(Name);
            if (Negate != FChainStack::ENegateScope::None) S.NegateBelow(Index, Owner, Negate);
        };
        L.OnCancelled = [&Log, Name](bool bSuppressed) { Log.Add(Name + (bSuppressed ? TEXT("(壓制)") : TEXT("(無效)"))); };
        return L;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChainStackBasicTest, "AbilitySystem.Chain.Basic",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FChainStackBasicTest::RunTest(const FString&)
{
    TArray<FString> Log;
    FChainStack S;
    TestFalse(TEXT("一開始沒開"), S.IsOpen());
    TestTrue(TEXT("可以宣告"), S.CanDeclare());
    TestTrue(TEXT("宣告成功"), S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("A"))) != INDEX_NONE);
    TestTrue(TEXT("開著"), S.IsOpen());
    S.Tick(0.3f);
    TestTrue(TEXT("0.3 秒還沒到期"), S.IsOpen() && Log.Num() == 0);
    S.Declare(MakeLayer(2, 0, 0.5f, Log, TEXT("B")));      // 新層加入，窗口重新計時
    S.Tick(0.3f);
    TestTrue(TEXT("重新計時：又過 0.3 秒仍開著"), S.IsOpen());
    S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("C")));
    S.Tick(0.6f);
    TestFalse(TEXT("窗口到期就結算並關閉"), S.IsOpen());
    TestTrue(TEXT("後發動先結算（LIFO）：C、B、A"), Log.Num() == 3 && Log[0] == TEXT("C") && Log[1] == TEXT("B") && Log[2] == TEXT("A"));
    return true;
}

// 連鎖 UI 用的結果回報：每一層最後是結算、被無效或被壓制，都要通知一次
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChainStackOutcomeTest, "AbilitySystem.Chain.Outcome",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FChainStackOutcomeTest::RunTest(const FString&)
{
    TArray<FString> Log, Out;
    FChainStack S;
    S.OnLayerFinished = [&Out](const FChainLayer& L, EChainOutcome O)
    {
        Out.Add(L.Label + (O == EChainOutcome::Resolved ? TEXT(":結算") : (O == EChainOutcome::Negated ? TEXT(":無效") : TEXT(":壓制"))));
    };
    S.Declare(MakeLayer(1, 1, 0.5f, Log, TEXT("低")));
    S.Declare(MakeLayer(2, 5, 0.8f, Log, TEXT("高")));
    TestTrue(TEXT("窗口總長是最後宣告那一層的"), FMath::IsNearlyEqual(S.WindowTotal(), 0.8f));
    S.Tick(0.3f);
    TestTrue(TEXT("剩餘窗口"), FMath::IsNearlyEqual(S.WindowRemaining(), 0.5f, 0.001f));
    S.CloseAndResolve();
    TestTrue(TEXT("低被壓制、高結算，各通知一次"), Out.Num() == 2 && Out.Contains(TEXT("低:壓制")) && Out.Contains(TEXT("高:結算")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChainStackNegateTest, "AbilitySystem.Chain.Negate",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FChainStackNegateTest::RunTest(const FString&)
{
    using ES = FChainStack::ENegateScope;
    {   // 設計稿 §11.2 範例：A 封印、B 無效 A、A 再無效 B 的無效 → A 的封印生效
        TArray<FString> Log; FChainStack S;
        S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("封印")));
        S.Declare(MakeLayer(2, 0, 0.5f, Log, TEXT("無效封印"), ES::Top));
        S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("無效的無效"), ES::Top));
        S.CloseAndResolve();
        // 層 3 結算並無效層 2；層 2 跳過；層 1 結算
        TestTrue(TEXT("結算順序與結果"), Log.Num() == 3 && Log[0] == TEXT("無效的無效") && Log[1] == TEXT("無效封印(無效)") && Log[2] == TEXT("封印"));
        TestEqual(TEXT("被無效的層沒有結算"), Log.Contains(TEXT("無效封印")) ? 1 : 0, 0);
    }
    {   // 全部無效：對方的所有層
        TArray<FString> Log; FChainStack S;
        S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("A1")));
        S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("A2")));
        S.Declare(MakeLayer(2, 0, 0.5f, Log, TEXT("B全無效"), ES::AllOpponent));
        S.CloseAndResolve();
        TestTrue(TEXT("對方兩層都被無效，只有自己的結算"), Log.Contains(TEXT("B全無效")) && !Log.Contains(TEXT("A1")) && !Log.Contains(TEXT("A2")));
    }
    {   // 自己的層不會被自己的無效化波及
        TArray<FString> Log; FChainStack S;
        S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("自己的底層")));
        S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("自己的上層"), ES::AllOpponent));
        S.CloseAndResolve();
        TestTrue(TEXT("同一個人的層不互相無效"), Log.Contains(TEXT("自己的底層")) && Log.Contains(TEXT("自己的上層")));
    }
    {   // 緊鄰的一層：上一層是自己的，就沒有作用，不往更下面找（2026-12-28 你定案）
        TArray<FString> Log; FChainStack S;
        S.Declare(MakeLayer(2, 0, 0.5f, Log, TEXT("敵人底層")));
        S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("自己中層")));
        S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("自己頂層"), ES::Top));
        S.CloseAndResolve();
        TestTrue(TEXT("緊鄰的是自己的層：沒有無效任何層，敵人底層照常結算"), Log.Contains(TEXT("敵人底層")) && Log.Contains(TEXT("自己中層")) && !Log.Contains(TEXT("敵人底層(無效)")));
    }
    {   // 緊鄰的一層已經被無效：不往下找
        TArray<FString> Log; FChainStack S;
        S.Declare(MakeLayer(2, 0, 0.5f, Log, TEXT("敵人底層")));
        S.Declare(MakeLayer(2, 0, 0.5f, Log, TEXT("敵人上層")));
        const int32 N1 = S.NegateBelow(S.Depth(), 1, ES::Top);
        const int32 N2 = S.NegateBelow(S.Depth(), 1, ES::Top);
        TestTrue(TEXT("第一次無效緊鄰的上層，第二次它已經無效，不往下找"), N1 == 1 && N2 == 0);
    }
    {   // 即時型：沒有層，直接用 Depth 當 AboveIndex 無效化頂端
        TArray<FString> Log; FChainStack S;
        S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("A")));
        const int32 N = S.NegateBelow(S.Depth(), 2, ES::Top);
        S.CloseAndResolve();
        TestTrue(TEXT("即時型無效化頂端：A 沒結算"), N == 1 && !Log.Contains(TEXT("A")));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChainStackRulesTest, "AbilitySystem.Chain.Rules",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FChainStackRulesTest::RunTest(const FString&)
{
    {   // 深度上限
        TArray<FString> Log; FChainStack S;
        for (int32 i = 0; i < FChainStack::MaxDepth; ++i) TestTrue(TEXT("上限內可宣告"), S.Declare(MakeLayer(i % 2, 0, 0.5f, Log, TEXT("x"))) != INDEX_NONE);
        TestFalse(TEXT("滿了不能再宣告"), S.CanDeclare());
        TestEqual(TEXT("滿了宣告被拒"), S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("y"))), (int32)INDEX_NONE);
    }
    {   // 優先級壓制：別人的更高優先級壓制這一層；同一個人不互相壓制
        TArray<FString> Log; FChainStack S;
        S.Declare(MakeLayer(1, 1, 0.5f, Log, TEXT("火")));
        S.Declare(MakeLayer(2, 5, 0.5f, Log, TEXT("時間法則")));
        S.Declare(MakeLayer(2, 1, 0.5f, Log, TEXT("同級")));
        S.CloseAndResolve();
        TestTrue(TEXT("低優先級的火被壓制"), Log.Contains(TEXT("火(壓制)")) && !Log.Contains(TEXT("火")));
        TestTrue(TEXT("同一個人的層不被自己的法則壓制，也不被同級的別人壓制"), Log.Contains(TEXT("同級")) && Log.Contains(TEXT("時間法則")));
    }
    {   // 結算中不可再宣告
        FChainStack S; bool bRefused = false; TArray<FString> Log;
        FChainLayer L = MakeLayer(1, 0, 0.5f, Log, TEXT("A"));
        L.Resolve = [&bRefused](FChainStack& St, int32) { bRefused = !St.CanDeclare() && St.IsResolving(); };
        S.Declare(L);
        S.CloseAndResolve();
        TestTrue(TEXT("結算中不可再宣告"), bRefused);
        TestFalse(TEXT("結算後關閉"), S.IsOpen());
    }
    {   // 被打斷：擁有者的層被取消、其他人的不受影響
        TArray<FString> Log; FChainStack S;
        S.Declare(MakeLayer(1, 0, 0.5f, Log, TEXT("A")));
        S.Declare(MakeLayer(2, 0, 0.5f, Log, TEXT("B")));
        TestTrue(TEXT("A 有待結算的層"), S.HasPendingFor(1));
        TestEqual(TEXT("取消 A 的層"), S.CancelOwner(1), 1);
        TestFalse(TEXT("A 沒有待結算的層了"), S.HasPendingFor(1));
        S.CloseAndResolve();
        TestTrue(TEXT("B 照常結算、A 沒結算"), Log.Contains(TEXT("B")) && !Log.Contains(TEXT("A")));
    }
    TestEqual(TEXT("優先級：根源法則 8"), ChainPriority::LawTier(TEXT("create")), 8);
    TestEqual(TEXT("優先級：基軸法則 5"), ChainPriority::LawTier(TEXT("time")), 5);
    TestEqual(TEXT("優先級：不是法則 0"), ChainPriority::LawTier(TEXT("fire")), 0);
    TestEqual(TEXT("優先級：沒刻印 0"), ChainPriority::FromEngraveIds({}), 0);
    TestEqual(TEXT("優先級：單一屬性 1"), ChainPriority::FromEngraveIds({ TEXT("elem_fire") }), 1);
    TestEqual(TEXT("優先級：兩種屬性 2"), ChainPriority::FromEngraveIds({ TEXT("elem_fire"), TEXT("elem_metal") }), 2);
    TestEqual(TEXT("優先級：法則勝過屬性"), ChainPriority::FromEngraveIds({ TEXT("elem_fire"), TEXT("law_time") }), 5);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChainPriorityComposeTest, "AbilitySystem.Chain.PriorityCompose",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FChainPriorityComposeTest::RunTest(const FString&)
{
    using namespace ChainPriority;
    const TArray<FName> Time = { FName(TEXT("law_time")), FName(TEXT("elem_fire")) };
    const TArray<FName> Create = { FName(TEXT("law_create")) };
    const TArray<FName> Plain = { FName(TEXT("elem_fire")), FName(TEXT("elem_ice")) };
    TestEqual(TEXT("法則等級取最高；元素不管有沒有法則都算"), LawTierOf(Time), 5);
    TestTrue(TEXT("有元素 1；兩種以上也是 1（不大於一種）；沒有 0"), ElementTierOf(Plain) == 1 && ElementTierOf(Time) == 1 && ElementTierOf(Create) == 0);
    // 有法則就大過所有能量層次：最低 MP 的基軸法則技能 > 最高 MP（第 7 層）的無法則技能
    TestTrue(TEXT("基軸法則（MP 1）＞ 沒法則（MP 7）"), Compose(5, 1, 0) > Compose(0, 7, 1));
    TestTrue(TEXT("根源法則（MP 1）＞ 基軸法則（MP 7）"), Compose(LawTierOf(Create), 1, 0) > Compose(LawTierOf(Time), 7, 1));
    TestTrue(TEXT("同階法則：MP 層次高的大"), Compose(5, 3, 0) > Compose(5, 2, 1));
    TestTrue(TEXT("都沒法則：MP 層次高的大，屬性只在 MP 同層時才比"), Compose(0, 3, 0) > Compose(0, 2, 1) && Compose(0, 2, 1) > Compose(0, 2, 0));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
