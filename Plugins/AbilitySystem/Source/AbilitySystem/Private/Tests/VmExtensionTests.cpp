#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "ExecutionContext.h"
#include "ExecutionLoop.h"
#include "SpellCompiler.h"
#include "CondExpr.h"

// P1.5 引擎補強（docs/plan-skill-node-graph.md 第十三節）的 VM 測試

namespace
{
    TUniquePtr<FBlockNode> Blk(EBlockType T)
    {
        TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
        B->Type = T;
        return B;
    }

    TUniquePtr<FBlockNode> ReadStat(EBlockType T, const TCHAR* Stat, const TCHAR* Var)
    {
        TUniquePtr<FBlockNode> B = Blk(T);
        FReadStatArgs A; A.StatName = FName(Stat); A.ResultVar = FName(Var);
        B->Params.Add("args", FInstancedStruct::Make<FReadStatArgs>(A));
        return B;
    }

    TUniquePtr<FBlockNode> SetVarBlock(const TCHAR* Var, float V)
    {
        TUniquePtr<FBlockNode> B = Blk(EBlockType::SetVar);
        FSetVarArgs A; A.VarName = FName(Var); A.Value = FNumRef::Lit(V);
        B->Params.Add("args", FInstancedStruct::Make<FSetVarArgs>(A));
        return B;
    }

    void RunToEnd(FExecutionContext& Ctx)
    {
        FExecutionLoop Loop;
        for (int32 i = 0; i < 5; ++i) { Loop.ResetTick(); Loop.Step(Ctx, 0.016f); }
    }
}

// ── ReadPlayerStat：讀玩家屬性進變數，並能與數值比較（含「大於」）─────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_ReadPlayerStat,
    "AbilitySystem.VM.ReadPlayerStat",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_ReadPlayerStat::RunTest(const FString&)
{
    // 程式：讀 hp → h；如果 h > 100 則 big = 1，否則 big = 2
    auto Build = []()
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        Root.Add(ReadStat(EBlockType::ReadPlayerStat, TEXT("hp"), TEXT("h")));
        TUniquePtr<FBlockNode> If = Blk(EBlockType::If);
        FConditionArgs C;
        C.Type = EConditionType::Compare; C.Left = FNumRef::Ref("h"); C.Right = FNumRef::Lit(100.f); C.Op = ">";
        If->Params.Add("cond", FInstancedStruct::Make<FConditionArgs>(C));
        If->ThenBranch.Add(SetVarBlock(TEXT("big"), 1.f));
        If->ElseBranch.Add(SetVarBlock(TEXT("big"), 2.f));
        Root.Add(MoveTemp(If));
        return FSpellCompiler::Compile(Root);
    };

    {
        FExecutionContext Ctx(Build());
        Ctx.PlayerStatsQuery = [](FName Key) { return Key == "hp" ? 150.f : 0.f; };
        RunToEnd(Ctx);
        TestEqual(TEXT("hp 讀進變數"), Ctx.InstanceVars.FindRef("h"), 150.f);
        TestEqual(TEXT("hp=150 > 100 → 走成立分支"), Ctx.InstanceVars.FindRef("big"), 1.f);
    }
    {
        FExecutionContext Ctx(Build());
        Ctx.PlayerStatsQuery = [](FName Key) { return Key == "hp" ? 80.f : 0.f; };
        RunToEnd(Ctx);
        TestEqual(TEXT("hp=80 → 走不成立分支"), Ctx.InstanceVars.FindRef("big"), 2.f);
    }
    {   // 沒有注入查詢函式：讀 0，不當掉
        FExecutionContext Ctx(Build());
        RunToEnd(Ctx);
        TestEqual(TEXT("沒有注入：讀 0"), Ctx.InstanceVars.FindRef("h"), 0.f);
        TestEqual(TEXT("沒有注入：0 > 100 不成立"), Ctx.InstanceVars.FindRef("big"), 2.f);
    }
    {   // 百分比屬性與其他屬性名
        TArray<TUniquePtr<FBlockNode>> Root;
        Root.Add(ReadStat(EBlockType::ReadPlayerStat, TEXT("mpPct"), TEXT("m")));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        Ctx.PlayerStatsQuery = [](FName Key) { return Key == "mpPct" ? 0.25f : -1.f; };
        RunToEnd(Ctx);
        TestEqual(TEXT("mpPct 讀進變數"), Ctx.InstanceVars.FindRef("m"), 0.25f);
    }
    return true;
}

// ── ReadTookDamage：本幀是否受傷（0／1）進變數 ─────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_ReadTookDamage,
    "AbilitySystem.VM.ReadTookDamage",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_ReadTookDamage::RunTest(const FString&)
{
    auto Build = []()
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        Root.Add(ReadStat(EBlockType::ReadTookDamage, TEXT(""), TEXT("hit")));
        return FSpellCompiler::Compile(Root);
    };
    {
        FExecutionContext Ctx(Build());
        Ctx.TookDamageThisTickFn = []() { return true; };
        RunToEnd(Ctx);
        TestEqual(TEXT("受傷 → 1"), Ctx.InstanceVars.FindRef("hit"), 1.f);
    }
    {
        FExecutionContext Ctx(Build());
        Ctx.TookDamageThisTickFn = []() { return false; };
        RunToEnd(Ctx);
        TestEqual(TEXT("沒受傷 → 0"), Ctx.InstanceVars.FindRef("hit"), 0.f);
    }
    {
        FExecutionContext Ctx(Build());
        RunToEnd(Ctx);
        TestEqual(TEXT("沒有注入 → 0"), Ctx.InstanceVars.FindRef("hit"), 0.f);
    }
    return true;
}

// ── 條件運算式（且／或／非）：真值表 ───────────────────────────────────
namespace
{
    FConditionArgs VarTrue(const TCHAR* Var)   // 變數 > 0.5 視為真
    {
        FConditionArgs C;
        C.Type = EConditionType::Compare; C.Left = FNumRef::Ref(FName(Var)); C.Right = FNumRef::Lit(0.5f); C.Op = ">";
        return C;
    }

    // 參考實作：直接遞迴求值
    bool RefEval(const FCondExpr& E, int32 Idx, bool a, bool b, bool c)
    {
        if (!E.Nodes.IsValidIndex(Idx)) return false;
        const FCondExprNode& N = E.Nodes[Idx];
        switch (N.Kind)
        {
        case CondExprKind::Leaf:
            if (N.Leaf.Left.Var == "a") return a;
            if (N.Leaf.Left.Var == "b") return b;
            return c;
        case CondExprKind::And: return RefEval(E, N.A, a, b, c) && RefEval(E, N.B, a, b, c);
        case CondExprKind::Or:  return RefEval(E, N.A, a, b, c) || RefEval(E, N.B, a, b, c);
        default:                return !RefEval(E, N.A, a, b, c);
        }
    }

    FCondExpr MakeExpr(int32 Shape)
    {
        FCondExpr E;
        auto A = [&]{ return E.AddLeaf(VarTrue(TEXT("a"))); };
        auto B = [&]{ return E.AddLeaf(VarTrue(TEXT("b"))); };
        auto C = [&]{ return E.AddLeaf(VarTrue(TEXT("c"))); };
        switch (Shape)
        {
        case 0: { int32 a=A(), b=B(); E.AddAnd(a,b); break; }                                         // A且B
        case 1: { int32 a=A(), b=B(); E.AddOr(a,b); break; }                                          // A或B
        case 2: { int32 a=A(); E.AddNot(a); break; }                                                  // 非A
        case 3: { int32 a=A(), b=B(); int32 ab=E.AddAnd(a,b); int32 c=C(); int32 nc=E.AddNot(c); E.AddOr(ab,nc); break; }  // (A且B)或非C
        case 4: { int32 a=A(), b=B(); int32 o=E.AddOr(a,b); int32 no=E.AddNot(o); int32 c=C(); E.AddAnd(no,c); break; }   // 非(A或B)且C
        case 5: { int32 a=A(), b=B(); int32 ab=E.AddAnd(a,b); E.AddNot(ab); break; }                  // 非(A且B)
        case 6: { int32 a=A(); int32 b=B(); int32 c=C(); int32 bc=E.AddAnd(b,c); E.AddOr(a,bc); break; }                  // A或(B且C)
        case 7: { int32 a=A(), b=B(); int32 o1=E.AddOr(a,b); int32 b2=B(); int32 c=C(); int32 nc=E.AddNot(c); int32 o2=E.AddOr(b2,nc); E.AddAnd(o1,o2); break; } // (A或B)且(B或非C)
        case 8: { int32 a=A(); int32 n1=E.AddNot(a); E.AddNot(n1); break; }                           // 非非A
        default: break;
        }
        return E;
    }

    float RunIf(const FCondExpr& E, bool a, bool b, bool c)
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        TUniquePtr<FBlockNode> If = Blk(EBlockType::If);
        If->Params.Add("condExpr", FInstancedStruct::Make<FCondExpr>(E));
        If->ThenBranch.Add(SetVarBlock(TEXT("r"), 1.f));
        If->ElseBranch.Add(SetVarBlock(TEXT("r"), 2.f));
        Root.Add(MoveTemp(If));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        Ctx.InstanceVars.Add("a", a ? 1.f : 0.f);
        Ctx.InstanceVars.Add("b", b ? 1.f : 0.f);
        Ctx.InstanceVars.Add("c", c ? 1.f : 0.f);
        RunToEnd(Ctx);
        return Ctx.InstanceVars.FindRef("r");
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_CondExprTruthTable,
    "AbilitySystem.VM.CondExprTruthTable",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_CondExprTruthTable::RunTest(const FString&)
{
    int32 Failures = 0;
    for (int32 Shape = 0; Shape <= 8; ++Shape)
    {
        const FCondExpr E = MakeExpr(Shape);
        TestTrue(*FString::Printf(TEXT("形狀 %d 合法"), Shape), E.IsValid());
        for (int32 Bits = 0; Bits < 8; ++Bits)
        {
            const bool a = Bits & 1, b = Bits & 2, c = Bits & 4;
            const float Expected = RefEval(E, E.Root, a, b, c) ? 1.f : 2.f;
            const float Got = RunIf(E, a, b, c);
            if (Got != Expected)
            {
                ++Failures;
                AddError(FString::Printf(TEXT("形狀 %d，a=%d b=%d c=%d：預期 %.0f 實際 %.0f"), Shape, a, b, c, Expected, Got));
            }
        }
    }
    TestEqual(TEXT("9 種形狀 × 8 組輸入全部與參考實作一致"), Failures, 0);

    // 不合法的運算式（根索引超出）：視為恆為假 → 走不成立分支
    FCondExpr Bad = MakeExpr(0);
    Bad.Root = 99;
    TestEqual(TEXT("不合法運算式視為假"), RunIf(Bad, true, true, true), 2.f);
    // 有環／子節點索引不小於自己：不合法
    FCondExpr Cyc = MakeExpr(0);
    Cyc.Nodes[Cyc.Root].A = Cyc.Root;
    TestFalse(TEXT("自我參照不合法"), Cyc.IsValid());
    TestEqual(TEXT("自我參照視為假、且不會無窮迴圈"), RunIf(Cyc, true, true, true), 2.f);
    return true;
}

// 短路：A 為假時不評估 B（B 的讀取不應有副作用；這裡用「B 讀到的變數沒被改」間接確認不會多走）
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_CondExprEvaluateAndWhile,
    "AbilitySystem.VM.CondExprEvaluateAndWhile",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_CondExprEvaluateAndWhile::RunTest(const FString&)
{
    FCondExpr E = MakeExpr(0);   // a 且 b

    auto RunEvaluate = [&](bool a, bool b)
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        TUniquePtr<FBlockNode> Ev = Blk(EBlockType::Evaluate);
        Ev->Params.Add("condExpr", FInstancedStruct::Make<FCondExpr>(E));
        Ev->ThenBranch.Add(SetVarBlock(TEXT("r"), 1.f));
        Root.Add(MoveTemp(Ev));
        Root.Add(SetVarBlock(TEXT("after"), 1.f));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        Ctx.InstanceVars.Add("a", a ? 1.f : 0.f);
        Ctx.InstanceVars.Add("b", b ? 1.f : 0.f);
        RunToEnd(Ctx);
        return TPair<float, float>(Ctx.InstanceVars.FindRef("r"), Ctx.InstanceVars.FindRef("after"));
    };
    TestEqual(TEXT("Evaluate：a且b 為真 → 執行"), RunEvaluate(true, true).Key, 1.f);
    TestEqual(TEXT("Evaluate：a且b 為假 → 不執行"), RunEvaluate(true, false).Key, 0.f);
    TestEqual(TEXT("Evaluate：不論真假，之後的積木都會執行"), RunEvaluate(false, false).Value, 1.f);

    auto RunWhile = [&](bool a, bool b)
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        TUniquePtr<FBlockNode> W = Blk(EBlockType::RepeatWhile);
        W->Params.Add("condExpr", FInstancedStruct::Make<FCondExpr>(E));
        W->LoopBody.Add(SetVarBlock(TEXT("ran"), 1.f));
        W->LoopBody.Add(SetVarBlock(TEXT("a"), 0.f));   // 第一圈後讓條件變假，迴圈結束
        Root.Add(MoveTemp(W));
        Root.Add(SetVarBlock(TEXT("after"), 1.f));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        Ctx.InstanceVars.Add("a", a ? 1.f : 0.f);
        Ctx.InstanceVars.Add("b", b ? 1.f : 0.f);
        RunToEnd(Ctx);
        return TPair<float, float>(Ctx.InstanceVars.FindRef("ran"), Ctx.InstanceVars.FindRef("after"));
    };
    TestEqual(TEXT("RepeatWhile：條件為真 → 迴圈體執行並結束"), RunWhile(true, true).Key, 1.f);
    TestEqual(TEXT("RepeatWhile：結束後繼續往下"), RunWhile(true, true).Value, 1.f);
    TestEqual(TEXT("RepeatWhile：條件一開始為假 → 迴圈體不執行"), RunWhile(true, false).Key, 0.f);
    TestEqual(TEXT("RepeatWhile：一開始為假也會繼續往下"), RunWhile(false, true).Value, 1.f);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
