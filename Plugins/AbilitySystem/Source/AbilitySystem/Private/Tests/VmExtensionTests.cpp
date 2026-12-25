#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "ExecutionContext.h"
#include "ExecutionLoop.h"
#include "SpellCompiler.h"
#include "CondExpr.h"
#include "NumExpr.h"
#include "SpellGraph.h"
#include "SpellGraphLowering.h"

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

// ── 四則運算：MathOp 與巢狀運算式展開 ──────────────────────────────────
namespace
{
    TUniquePtr<FBlockNode> MathBlock(const FMathOpArgs& A)
    {
        TUniquePtr<FBlockNode> B = Blk(EBlockType::MathOp);
        B->Params.Add("args", FInstancedStruct::Make<FMathOpArgs>(A));
        return B;
    }

    // 把運算式展開、存進變數 out，回傳 out 的值
    float EvalExpr(const FNumExpr& E, const TMap<FName, float>& Vars)
    {
        TArray<FMathOpArgs> Steps; FNumRef Res;
        if (!E.Flatten(Steps, Res, TEXT("_t"))) return -12345.f;
        TArray<TUniquePtr<FBlockNode>> Root;
        for (const FMathOpArgs& S : Steps) Root.Add(MathBlock(S));
        TUniquePtr<FBlockNode> Set = Blk(EBlockType::SetVar);
        FSetVarArgs SA; SA.VarName = "out"; SA.Value = Res;
        Set->Params.Add("args", FInstancedStruct::Make<FSetVarArgs>(SA));
        Root.Add(MoveTemp(Set));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        for (const TPair<FName, float>& KV : Vars) Ctx.InstanceVars.Add(KV.Key, KV.Value);
        RunToEnd(Ctx);
        return Ctx.InstanceVars.FindRef("out");
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_MathOp,
    "AbilitySystem.VM.MathOp",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_MathOp::RunTest(const FString&)
{
    auto Run1 = [](uint8 Op, float L, float R)
    {
        FMathOpArgs A; A.Op = Op; A.A = FNumRef::Lit(L); A.B = FNumRef::Lit(R); A.ResultVar = "r";
        TArray<TUniquePtr<FBlockNode>> Root; Root.Add(MathBlock(A));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        RunToEnd(Ctx);
        return Ctx.InstanceVars.FindRef("r");
    };
    TestEqual(TEXT("7 + 3"), Run1(MathOpKind::Add, 7.f, 3.f), 10.f);
    TestEqual(TEXT("7 - 3"), Run1(MathOpKind::Sub, 7.f, 3.f), 4.f);
    TestEqual(TEXT("7 * 3"), Run1(MathOpKind::Mul, 7.f, 3.f), 21.f);
    TestEqual(TEXT("6 / 3"), Run1(MathOpKind::Div, 6.f, 3.f), 2.f);
    TestEqual(TEXT("除以 0 → 0"), Run1(MathOpKind::Div, 6.f, 0.f), 0.f);
    TestEqual(TEXT("未知運算 → 0"), Run1(9, 6.f, 3.f), 0.f);

    // 變數作為運算元，且結果可被後面引用
    FMathOpArgs A; A.Op = MathOpKind::Add; A.A = FNumRef::Ref("x"); A.B = FNumRef::Lit(1.f); A.ResultVar = "x";
    TArray<TUniquePtr<FBlockNode>> Root; Root.Add(MathBlock(A)); Root.Add(MathBlock(A));
    FExecutionContext Ctx(FSpellCompiler::Compile(Root));
    Ctx.InstanceVars.Add("x", 5.f);
    RunToEnd(Ctx);
    TestEqual(TEXT("x = x + 1 做兩次"), Ctx.InstanceVars.FindRef("x"), 7.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_NumExprFlatten,
    "AbilitySystem.VM.NumExprFlatten",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_NumExprFlatten::RunTest(const FString&)
{
    // (hp + 10) * 2 - 6 / 3，hp = 40 → (50)*2 - 2 = 98
    FNumExpr E;
    const int32 hp = E.AddVar("hp"), ten = E.AddConst(10.f);
    const int32 sum = E.AddBinary(MathOpKind::Add, hp, ten);
    const int32 two = E.AddConst(2.f);
    const int32 prod = E.AddBinary(MathOpKind::Mul, sum, two);
    const int32 six = E.AddConst(6.f), three = E.AddConst(3.f);
    const int32 quo = E.AddBinary(MathOpKind::Div, six, three);
    E.AddBinary(MathOpKind::Sub, prod, quo);
    TMap<FName, float> V; V.Add("hp", 40.f);
    TestTrue(TEXT("合法"), E.IsValid());
    TestEqual(TEXT("(hp+10)*2 - 6/3"), EvalExpr(E, V), 98.f);

    // 單純常數／變數：不產生步驟
    FNumExpr C; C.AddConst(5.f);
    TArray<FMathOpArgs> Steps; FNumRef Res;
    TestTrue(TEXT("常數可展開"), C.Flatten(Steps, Res, TEXT("_t")));
    TestEqual(TEXT("常數沒有步驟"), Steps.Num(), 0);
    TestEqual(TEXT("結果是常數 5"), Res.Val, 5.f);

    // 不合法：子節點索引不小於自己、運算種類未知、根無效
    FNumExpr Bad; Bad.AddConst(1.f); Bad.AddBinary(MathOpKind::Add, 0, 5);
    TestFalse(TEXT("索引超出不合法"), Bad.IsValid());
    TArray<FMathOpArgs> S2; FNumRef R2;
    TestFalse(TEXT("不合法不展開"), Bad.Flatten(S2, R2, TEXT("_t")));
    TestEqual(TEXT("不合法不留步驟"), S2.Num(), 0);
    FNumExpr Op; Op.AddConst(1.f); Op.AddConst(2.f); Op.AddBinary(7, 0, 1);
    TestFalse(TEXT("未知運算不合法"), Op.IsValid());
    return true;
}

// 條件葉節點的前置運算：(hp+10)*2 > 100，每次評估都重算（放在迴圈條件裡）
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_CondLeafWithMath,
    "AbilitySystem.VM.CondLeafWithMath",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_CondLeafWithMath::RunTest(const FString&)
{
    FNumExpr N;
    const int32 hp = N.AddVar("hp"), ten = N.AddConst(10.f);
    const int32 sum = N.AddBinary(MathOpKind::Add, hp, ten);
    const int32 two = N.AddConst(2.f);
    N.AddBinary(MathOpKind::Mul, sum, two);
    FCondExprNode Leaf;
    FNumRef Res;
    TestTrue(TEXT("展開"), N.Flatten(Leaf.Pre, Res, TEXT("_c")));
    Leaf.Kind = CondExprKind::Leaf;
    Leaf.Leaf.Type = EConditionType::Compare; Leaf.Leaf.Left = Res; Leaf.Leaf.Right = FNumRef::Lit(100.f); Leaf.Leaf.Op = ">";
    FCondExpr E; E.Nodes.Add(Leaf); E.Root = 0;

    auto RunWith = [&](float Hp)
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        TUniquePtr<FBlockNode> If = Blk(EBlockType::If);
        If->Params.Add("condExpr", FInstancedStruct::Make<FCondExpr>(E));
        If->ThenBranch.Add(SetVarBlock(TEXT("r"), 1.f));
        If->ElseBranch.Add(SetVarBlock(TEXT("r"), 2.f));
        Root.Add(MoveTemp(If));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        Ctx.InstanceVars.Add("hp", Hp);
        RunToEnd(Ctx);
        return Ctx.InstanceVars.FindRef("r");
    };
    TestEqual(TEXT("hp=50：(60)*2=120 > 100 → 成立"), RunWith(50.f), 1.f);
    TestEqual(TEXT("hp=40：(50)*2=100 > 100 不成立"), RunWith(40.f), 2.f);

    // 放在 RepeatWhile 裡：每圈都要重算
    TArray<TUniquePtr<FBlockNode>> Root;
    TUniquePtr<FBlockNode> W = Blk(EBlockType::RepeatWhile);
    W->Params.Add("condExpr", FInstancedStruct::Make<FCondExpr>(E));
    FMathOpArgs Dec; Dec.Op = MathOpKind::Sub; Dec.A = FNumRef::Ref("hp"); Dec.B = FNumRef::Lit(10.f); Dec.ResultVar = "hp";
    W->LoopBody.Add(MathBlock(Dec));
    FMathOpArgs Cnt; Cnt.Op = MathOpKind::Add; Cnt.A = FNumRef::Ref("n"); Cnt.B = FNumRef::Lit(1.f); Cnt.ResultVar = "n";
    W->LoopBody.Add(MathBlock(Cnt));
    Root.Add(MoveTemp(W));
    FExecutionContext Ctx(FSpellCompiler::Compile(Root));
    Ctx.InstanceVars.Add("hp", 70.f);   // 70→60→50→40：前三圈成立（(80)(70)(60)... 見下）
    RunToEnd(Ctx);
    // hp=70:160>100 ✓ →60:140 ✓ →50:120 ✓ →40:100 ✗ ，共 3 圈
    TestEqual(TEXT("迴圈共跑 3 圈（條件每圈重算）"), Ctx.InstanceVars.FindRef("n"), 3.f);
    return true;
}

// ── MoveSelfTo：把向量變數的座標交給注入函式 ──────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_MoveSelfTo,
    "AbilitySystem.VM.MoveSelfTo",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_MoveSelfTo::RunTest(const FString&)
{
    auto Build = [](bool bGlobal)
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        TUniquePtr<FBlockNode> Mk = Blk(EBlockType::VecMake);
        FVecMakeArgs M; M.ResultName = "p"; M.X = FNumRef::Lit(3.f); M.Y = FNumRef::Lit(4.f); M.Z = FNumRef::Lit(5.f); M.bGlobal = bGlobal;
        Mk->Params.Add("args", FInstancedStruct::Make<FVecMakeArgs>(M));
        Root.Add(MoveTemp(Mk));
        TUniquePtr<FBlockNode> Mv = Blk(EBlockType::MoveSelfTo);
        FMoveSelfToArgs A; A.Vec = "p"; A.bGlobal = bGlobal;
        Mv->Params.Add("args", FInstancedStruct::Make<FMoveSelfToArgs>(A));
        Root.Add(MoveTemp(Mv));
        return FSpellCompiler::Compile(Root);
    };
    for (bool bGlobal : { false, true })
    {
        FExecutionContext Ctx(Build(bGlobal));
        int32 Calls = 0; FVector Got = FVector::ZeroVector;
        Ctx.MoveSelfToFn = [&](FVector T) { ++Calls; Got = T; };
        RunToEnd(Ctx);
        TestEqual(TEXT("呼叫一次"), Calls, 1);
        TestEqual(TEXT("座標 X"), (float)Got.X, 3.f);
        TestEqual(TEXT("座標 Y"), (float)Got.Y, 4.f);
        TestEqual(TEXT("座標 Z"), (float)Got.Z, 5.f);
    }
    {   // 沒有注入：不當掉，後面的指令照常執行
        FExecutionContext Ctx(Build(false));
        RunToEnd(Ctx);
        TestTrue(TEXT("沒有注入也能跑完"), true);
    }
    return true;
}

// ── 實體變數：存起來、跨迴圈使用、死亡後讀 0／動作忽略 ─────────────────
namespace
{
    // 假世界：三隻敵人，依與原點的距離排序（Id 1 最近）
    struct FFakeWorld
    {
        TArray<FEntityInfo> Enemies;
        FFakeWorld()
        {
            Enemies.Add({ 1, FVector(2, 0, 0), 30.f, 50.f, 5.f, 10.f });
            Enemies.Add({ 2, FVector(5, 0, 0), 40.f, 50.f, 0.f, 0.f });
            Enemies.Add({ 3, FVector(9, 0, 0), 50.f, 50.f, 7.f, 7.f });
        }
        void Bind(FExecutionContext& Ctx)
        {
            Ctx.EntityQuery = [this](float R)
            {
                TArray<FEntityInfo> Out;
                for (const FEntityInfo& E : Enemies) if (E.Position.X <= R) Out.Add(E);
                return Out;
            };
            Ctx.EntityByIdFn = [this](int32 Id) -> TOptional<FEntityInfo>
            {
                for (const FEntityInfo& E : Enemies) if (E.Id == Id) return E;
                return TOptional<FEntityInfo>();
            };
        }
    };

    TUniquePtr<FBlockNode> EntBlock(EBlockType T, const FEntityVarArgs& A)
    {
        TUniquePtr<FBlockNode> B = Blk(T);
        B->Params.Add("args", FInstancedStruct::Make<FEntityVarArgs>(A));
        return B;
    }
    FEntityVarArgs EvA(const TCHAR* Var, const TCHAR* Prop = TEXT(""), const TCHAR* Res = TEXT(""))
    {
        FEntityVarArgs A; A.EntityVar = FName(Var); A.PropName = FName(Prop); A.ResultVar = FName(Res);
        return A;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_EntityVariables,
    "AbilitySystem.VM.EntityVariables",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_EntityVariables::RunTest(const FString&)
{
    // 1) 取第 N 近存進變數，之後讀屬性（含 mp、maxmp）
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        FEntityVarArgs Near = EvA(TEXT("e")); Near.Radius = FNumRef::Lit(100.f); Near.Index = FNumRef::Lit(1.f);   // 第 2 近＝Id 2
        Root.Add(EntBlock(EBlockType::EntityNearest, Near));
        Root.Add(EntBlock(EBlockType::GetEntityPropOf, EvA(TEXT("e"), TEXT("hp"), TEXT("hp"))));
        Root.Add(EntBlock(EBlockType::GetEntityPropOf, EvA(TEXT("e"), TEXT("x"),  TEXT("x"))));
        FFakeWorld W;
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        W.Bind(Ctx);
        RunToEnd(Ctx);
        TestEqual(TEXT("第 2 近的 hp"), Ctx.InstanceVars.FindRef("hp"), 40.f);
        TestEqual(TEXT("第 2 近的 x"), Ctx.InstanceVars.FindRef("x"), 5.f);
    }
    // 2) 最近的 mp／maxmp
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        FEntityVarArgs Near = EvA(TEXT("e")); Near.Radius = FNumRef::Lit(100.f); Near.Index = FNumRef::Lit(0.f);
        Root.Add(EntBlock(EBlockType::EntityNearest, Near));
        Root.Add(EntBlock(EBlockType::GetEntityPropOf, EvA(TEXT("e"), TEXT("mp"),    TEXT("mp"))));
        Root.Add(EntBlock(EBlockType::GetEntityPropOf, EvA(TEXT("e"), TEXT("maxmp"), TEXT("maxmp"))));
        FFakeWorld W;
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        W.Bind(Ctx);
        RunToEnd(Ctx);
        TestEqual(TEXT("mp"), Ctx.InstanceVars.FindRef("mp"), 5.f);
        TestEqual(TEXT("maxmp"), Ctx.InstanceVars.FindRef("maxmp"), 10.f);
    }
    // 3) 第 N 近超出範圍＝沒有實體：讀 0、位置向量為 0、動作忽略
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        FEntityVarArgs Near = EvA(TEXT("e")); Near.Radius = FNumRef::Lit(100.f); Near.Index = FNumRef::Lit(9.f);
        Root.Add(EntBlock(EBlockType::EntityNearest, Near));
        Root.Add(EntBlock(EBlockType::GetEntityPropOf, EvA(TEXT("e"), TEXT("hp"), TEXT("hp"))));
        FEntityVarArgs St = EvA(TEXT("e"), TEXT("hp")); St.Value = FNumRef::Lit(10.f);
        Root.Add(EntBlock(EBlockType::StoreEntityPropOf, St));
        FFakeWorld W;
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        W.Bind(Ctx);
        RunToEnd(Ctx);
        TestEqual(TEXT("沒有實體：hp 讀 0"), Ctx.InstanceVars.FindRef("hp"), 0.f);
        TestEqual(TEXT("沒有實體：傷害被忽略"), Ctx.PendingEntityDamageId, -1);
    }
    // 4) 存起來之後該實體死亡：讀 0、動作忽略、不當掉；沒死時傷害與移動會送出
    {
        FFakeWorld W;
        TArray<TUniquePtr<FBlockNode>> Root;
        FEntityVarArgs Near = EvA(TEXT("e")); Near.Radius = FNumRef::Lit(100.f); Near.Index = FNumRef::Lit(0.f);
        Root.Add(EntBlock(EBlockType::EntityNearest, Near));
        FEntityVarArgs St = EvA(TEXT("e"), TEXT("hp")); St.Value = FNumRef::Lit(10.f);
        Root.Add(EntBlock(EBlockType::StoreEntityPropOf, St));
        FEntityVarArgs Mv = EvA(TEXT("e"), TEXT("x")); Mv.Value = FNumRef::Lit(20.f);
        Root.Add(EntBlock(EBlockType::StoreEntityPropOf, Mv));
        FEntityVarArgs Vc = EvA(TEXT("e"), TEXT(""), TEXT("v"));
        Root.Add(EntBlock(EBlockType::VecFromEntityVar, Vc));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        W.Bind(Ctx);
        RunToEnd(Ctx);
        TestEqual(TEXT("活著：傷害對象是 Id 1"), Ctx.PendingEntityDamageId, 1);
        TestEqual(TEXT("活著：傷害量"), Ctx.PendingEntityDamageAmount, 10.f);
        TestEqual(TEXT("活著：移動對象是 Id 1"), Ctx.PendingEntityMoveId, 1);
        TestEqual(TEXT("活著：移動後 x"), (float)Ctx.PendingEntityMovePos.X, 20.f);
        TestEqual(TEXT("座標向量 x"), Ctx.InstanceVars.FindRef("v.x"), 2.f);

        // 實體存起來後死亡：變數內容是 Id+1，這裡存 Id 1（＝2），再讓 Id 1 從世界消失
        W.Enemies.RemoveAt(0);
        TArray<TUniquePtr<FBlockNode>> Root2;
        Root2.Add(EntBlock(EBlockType::GetEntityPropOf, EvA(TEXT("e"), TEXT("hp"), TEXT("hp"))));
        Root2.Add(EntBlock(EBlockType::StoreEntityPropOf, St));
        Root2.Add(EntBlock(EBlockType::VecFromEntityVar, Vc));
        FExecutionContext Ctx3(FSpellCompiler::Compile(Root2));
        W.Bind(Ctx3);
        Ctx3.InstanceVars.Add("e", 2.f);          // Id 1 已不在世界裡
        Ctx3.InstanceVars.Add("hp", 99.f);
        RunToEnd(Ctx3);
        TestEqual(TEXT("已死亡：hp 讀 0"), Ctx3.InstanceVars.FindRef("hp"), 0.f);
        TestEqual(TEXT("已死亡：傷害被忽略"), Ctx3.PendingEntityDamageId, -1);
        TestEqual(TEXT("已死亡：座標向量為 0"), Ctx3.InstanceVars.FindRef("v.x"), 0.f);
    }
    // 5) 迴圈中存起來，迴圈結束後仍可用（跨迴圈）
    {
        FFakeWorld W;
        TArray<TUniquePtr<FBlockNode>> Root;
        TUniquePtr<FBlockNode> Each = Blk(EBlockType::ForEachNearby);
        FQueryArgs Q; Q.Radius = FNumRef::Lit(100.f);
        Each->Params.Add("args", FInstancedStruct::Make<FQueryArgs>(Q));
        Each->LoopBody.Add(EntBlock(EBlockType::EntityStore, EvA(TEXT("last"))));   // 每圈覆寫；最後留下最遠的
        Root.Add(MoveTemp(Each));
        Root.Add(EntBlock(EBlockType::GetEntityPropOf, EvA(TEXT("last"), TEXT("hp"), TEXT("hp"))));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        W.Bind(Ctx);
        RunToEnd(Ctx);
        TestEqual(TEXT("迴圈後仍可讀到最後存的實體（Id 3，hp 50）"), Ctx.InstanceVars.FindRef("hp"), 50.f);
    }
    // 6) 沒有注入 EntityByIdFn：讀 0，不當掉
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        Root.Add(EntBlock(EBlockType::GetEntityPropOf, EvA(TEXT("e"), TEXT("hp"), TEXT("hp"))));
        FExecutionContext Ctx(FSpellCompiler::Compile(Root));
        Ctx.InstanceVars.Add("e", 2.f);
        RunToEnd(Ctx);
        TestEqual(TEXT("沒注入：讀 0"), Ctx.InstanceVars.FindRef("hp"), 0.f);
    }
    return true;
}

// ── 使用條件片段：編成獨立程式、在扣 MP 之前評估 ───────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_EvaluateGuard,
    "AbilitySystem.VM.EvaluateGuard",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_EvaluateGuard::RunTest(const FString&)
{
    // 條件：玩家 hp > 100 且 非（本幀受傷）
    FCondExpr E;
    FConditionArgs HpOk;
    HpOk.Type = EConditionType::Compare; HpOk.Left = FNumRef::Ref("hp"); HpOk.Right = FNumRef::Lit(100.f); HpOk.Op = ">";
    const int32 A = E.AddLeaf(HpOk);
    FConditionArgs Hit;
    Hit.Type = EConditionType::Compare; Hit.Left = FNumRef::Ref("hit"); Hit.Right = FNumRef::Lit(0.5f); Hit.Op = ">";
    const int32 H = E.AddLeaf(Hit);
    const int32 NH = E.AddNot(H);
    E.AddAnd(A, NH);

    auto Run = [&](float Hp, float Hurt)
    {
        FExecutionContext Ctx(FSpellCompiler::CompileGuard(E));
        Ctx.InstanceVars.Add("hp", Hp);
        Ctx.InstanceVars.Add("hit", Hurt);
        return FExecutionLoop::EvaluateGuard(Ctx);
    };
    TestTrue(TEXT("hp=150、沒受傷 → 通過"), Run(150.f, 0.f));
    TestFalse(TEXT("hp=50 → 不通過"), Run(50.f, 0.f));
    TestFalse(TEXT("hp=150 但受傷 → 不通過"), Run(150.f, 1.f));

    // 不合法的運算式：保守視為不通過
    FCondExpr Bad; Bad.Root = 5;
    FExecutionContext Ctx(FSpellCompiler::CompileGuard(Bad));
    TestFalse(TEXT("不合法運算式不通過"), FExecutionLoop::EvaluateGuard(Ctx));
    return true;
}

// ── 〔選擇〕：暫停等玩家選、選定後走那一支、沒有介面時走第 1 支 ──────────
namespace
{
    TArray<FInstruction> BuildChoice(int32 ArmCount)
    {
        TArray<TUniquePtr<FBlockNode>> Root;
        TUniquePtr<FBlockNode> C = Blk(EBlockType::ChoiceGate);
        C->Arms.SetNum(ArmCount);
        for (int32 i = 0; i < ArmCount; ++i) C->Arms[i].Add(SetVarBlock(TEXT("pick"), (float)(i + 1)));
        Root.Add(MoveTemp(C));
        Root.Add(SetVarBlock(TEXT("after"), 1.f));
        return FSpellCompiler::Compile(Root);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_Choice,
    "AbilitySystem.VM.Choice",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_Choice::RunTest(const FString&)
{
    // 1) 執行到〔選擇〕就暫停並要求介面；選第 3 支後只走第 3 支，之後的積木照常執行
    {
        FExecutionContext Ctx(BuildChoice(3));
        int32 Requested = 0;
        Ctx.RequestChoiceFn = [&](int32 Count) { Requested = Count; };
        RunToEnd(Ctx);
        TestTrue(TEXT("進入等待選擇"), Ctx.State == EExecutionState::WaitingChoice);
        TestEqual(TEXT("要求介面時帶支數"), Requested, 3);
        TestEqual(TEXT("暫停期間任何一支都還沒走"), Ctx.InstanceVars.FindRef("pick"), 0.f);
        TestEqual(TEXT("暫停期間後面的積木還沒走"), Ctx.InstanceVars.FindRef("after"), 0.f);
        RunToEnd(Ctx);
        TestTrue(TEXT("再多跑幾幀仍在等待（不會自己前進）"), Ctx.State == EExecutionState::WaitingChoice);

        TestTrue(TEXT("選擇成功"), Ctx.ResolveChoice(2));
        RunToEnd(Ctx);
        TestEqual(TEXT("只走第 3 支"), Ctx.InstanceVars.FindRef("pick"), 3.f);
        TestEqual(TEXT("之後的積木照常執行"), Ctx.InstanceVars.FindRef("after"), 1.f);
        TestTrue(TEXT("結束"), Ctx.IsFinished());
        TestFalse(TEXT("不在等待時 ResolveChoice 無效"), Ctx.ResolveChoice(0));
    }
    // 2) 超出範圍的選擇：視為最後一支；負數視為第 1 支
    {
        FExecutionContext Ctx(BuildChoice(2));
        Ctx.RequestChoiceFn = [](int32) {};
        RunToEnd(Ctx);
        Ctx.ResolveChoice(99);
        RunToEnd(Ctx);
        TestEqual(TEXT("99 → 最後一支"), Ctx.InstanceVars.FindRef("pick"), 2.f);
    }
    {
        FExecutionContext Ctx(BuildChoice(2));
        Ctx.RequestChoiceFn = [](int32) {};
        RunToEnd(Ctx);
        Ctx.ResolveChoice(-5);
        RunToEnd(Ctx);
        TestEqual(TEXT("-5 → 第 1 支"), Ctx.InstanceVars.FindRef("pick"), 1.f);
    }
    // 3) 沒有選擇介面：不卡住，走第 1 支
    {
        FExecutionContext Ctx(BuildChoice(3));
        RunToEnd(Ctx);
        TestEqual(TEXT("沒有介面走第 1 支"), Ctx.InstanceVars.FindRef("pick"), 1.f);
        TestEqual(TEXT("並繼續執行"), Ctx.InstanceVars.FindRef("after"), 1.f);
    }
    return true;
}

// 節點圖：〔選擇〕圖騰降階成 ChoiceGate，各支對應各埠
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_ChoiceFromGraph,
    "AbilitySystem.Graph.Lower.Choice",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_ChoiceFromGraph::RunTest(const FString&)
{
    FSpellGraph G; FSpellGraphPayloads P;
    const int32 E  = G.AddEnergy();
    const int32 Ch = G.AddStructure(EStructureKind::Choice);
    G.Find(Ch)->BranchArms = 2;
    G.Connect(E, SpellGraphPorts::Out(), Ch);
    const int32 X0 = G.AddStructure(EStructureKind::Execute);
    const int32 X1 = G.AddStructure(EStructureKind::Execute);
    G.Connect(Ch, SpellGraphPorts::Arm(0), X0);
    G.Connect(Ch, SpellGraphPorts::Arm(1), X1);
    FGraphBlock B0; B0.Type = EBlockType::SetVar;
    FSetVarArgs A0; A0.VarName = "pick"; A0.Value = FNumRef::Lit(10.f);
    B0.Params.Add("args", FInstancedStruct::Make<FSetVarArgs>(A0));
    FGraphBlock B1 = B0;
    FSetVarArgs A1 = A0; A1.Value = FNumRef::Lit(20.f);
    B1.Params.Add("args", FInstancedStruct::Make<FSetVarArgs>(A1));
    P.FindOrAdd(X0).Blocks.Add(B0);
    P.FindOrAdd(X1).Blocks.Add(B1);

    FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
    TestTrue(TEXT("降階無問題"), R.Ok());
    TestEqual(TEXT("一個積木"), R.Blocks.Num(), 1);
    if (R.Blocks.Num() != 1) return true;
    TestTrue(TEXT("是 ChoiceGate"), R.Blocks[0]->Type == EBlockType::ChoiceGate);
    TestEqual(TEXT("兩支"), R.Blocks[0]->Arms.Num(), 2);

    FExecutionContext Ctx(FSpellCompiler::Compile(R.Blocks));
    Ctx.RequestChoiceFn = [](int32) {};
    RunToEnd(Ctx);
    TestTrue(TEXT("等待選擇"), Ctx.State == EExecutionState::WaitingChoice);
    Ctx.ResolveChoice(1);
    RunToEnd(Ctx);
    TestEqual(TEXT("選第 2 支 → 執行第 2 個執行圖騰"), Ctx.InstanceVars.FindRef("pick"), 20.f);
    return true;
}

// ── 邊緣判斷（剛成立／剛結束／第一次成立）與被動形態 ─────────────────────
namespace
{
    // 每幀一個 Tick（ResetTick + Step），中途可改變變數
    void TickOnce(FExecutionContext& Ctx)
    {
        FExecutionLoop Loop;
        Loop.ResetTick();
        Loop.Step(Ctx, 0.016f);
    }

    // 圖：被動形態，能量 → 如果(trigger: x > 0.5) → 執行：n = n + 1（MpCost 可設）
    TArray<FInstruction> BuildPassive(EIfTrigger Trigger, float MpCost)
    {
        FSpellGraph G; G.Form = ESpellForm::Passive;
        FSpellGraphPayloads P;
        const int32 E  = G.AddEnergy();
        const int32 If = G.AddStructure(EStructureKind::If);
        G.Find(If)->IfTrigger = Trigger;
        const int32 X  = G.AddStructure(EStructureKind::Execute);
        G.Connect(E, SpellGraphPorts::Out(), If);
        G.Connect(If, SpellGraphPorts::Then(), X);
        FConditionArgs C;
        C.Type = EConditionType::Compare; C.Left = FNumRef::Ref("x"); C.Right = FNumRef::Lit(0.5f); C.Op = ">";
        P.FindOrAdd(If).Cond = C;
        FGraphBlock GB; GB.Type = EBlockType::MathOp;
        FMathOpArgs M; M.Op = MathOpKind::Add; M.A = FNumRef::Ref("n"); M.B = FNumRef::Lit(1.f); M.ResultVar = "n";
        GB.Params.Add("args", FInstancedStruct::Make<FMathOpArgs>(M));
        P.FindOrAdd(X).Blocks.Add(GB);
        P.FindOrAdd(X).MpCost = MpCost;
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        return FSpellCompiler::Compile(R.Blocks);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_PassiveEdges,
    "AbilitySystem.VM.PassiveEdges",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_PassiveEdges::RunTest(const FString&)
{
    // x 的逐幀序列：0 0 1 1 0 0 1 0
    const float Seq[] = { 0, 0, 1, 1, 0, 0, 1, 0 };

    auto Count = [&](EIfTrigger Trig, float StartX)
    {
        FExecutionContext Ctx(BuildPassive(Trig, 0.f));
        Ctx.InstanceVars.Add("x", StartX);
        for (float V : Seq) { Ctx.InstanceVars.FindOrAdd("x") = V; TickOnce(Ctx); }
        return (int32)Ctx.InstanceVars.FindRef("n");
    };
    // 每個 x 值給一個 Tick：被動每幀（睡 1 幀）評估一次
    TestEqual(TEXT("剛成立：序列中有 2 次由假變真"), Count(EIfTrigger::RisingEdge, 0.f), 2);
    TestEqual(TEXT("剛結束：序列中有 2 次由真變假"), Count(EIfTrigger::FallingEdge, 0.f), 2);
    TestEqual(TEXT("第一次成立：只觸發一次"), Count(EIfTrigger::FirstTrue, 0.f), 1);

    // 一開始就成立：算「剛成立」（啟動前的狀態視為假）
    {
        FExecutionContext Ctx(BuildPassive(EIfTrigger::RisingEdge, 0.f));
        Ctx.InstanceVars.Add("x", 1.f);
        for (int32 i = 0; i < 6; ++i) TickOnce(Ctx);
        TestEqual(TEXT("一開始就成立 → 觸發一次，之後維持為真不再觸發"), Ctx.InstanceVars.FindRef("n"), 1.f);
        TestFalse(TEXT("被動不會自己結束"), Ctx.IsFinished());
    }
    // 成立時（WhileTrue）：每圈都執行
    {
        FExecutionContext Ctx(BuildPassive(EIfTrigger::WhileTrue, 0.f));
        Ctx.InstanceVars.Add("x", 1.f);
        for (int32 i = 0; i < 8; ++i) TickOnce(Ctx);
        TestTrue(TEXT("成立期間持續執行，次數大於 1"), Ctx.InstanceVars.FindRef("n") > 1.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVmTest_PassiveSpendMp,
    "AbilitySystem.VM.PassiveSpendMp",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FVmTest_PassiveSpendMp::RunTest(const FString&)
{
    // 每次執行到效果扣 5 MP；總共只有 12 MP → 前兩次成功，第三次 MP 不足、被動關閉
    FExecutionContext Ctx(BuildPassive(EIfTrigger::WhileTrue, 5.f));
    Ctx.InstanceVars.Add("x", 1.f);
    float Pool = 12.f; int32 Spent = 0;
    Ctx.SpendMpFn = [&](float Cost) { if (Pool < Cost) return false; Pool -= Cost; ++Spent; return true; };
    for (int32 i = 0; i < 20 && !Ctx.IsFinished(); ++i) TickOnce(Ctx);
    TestEqual(TEXT("扣了 2 次"), Spent, 2);
    TestEqual(TEXT("效果只執行了 2 次"), Ctx.InstanceVars.FindRef("n"), 2.f);
    TestTrue(TEXT("MP 不足後被動失敗結束"), Ctx.State == EExecutionState::Fizzled);

    // 條件不成立的幀不扣 MP
    FExecutionContext Idle(BuildPassive(EIfTrigger::WhileTrue, 5.f));
    Idle.InstanceVars.Add("x", 0.f);
    int32 IdleSpent = 0;
    Idle.SpendMpFn = [&](float) { ++IdleSpent; return true; };
    for (int32 i = 0; i < 10; ++i) TickOnce(Idle);
    TestEqual(TEXT("條件不成立：不扣 MP、被動持續待命"), IdleSpent, 0);
    TestFalse(TEXT("仍在待命"), Idle.IsFinished());

    // 非被動形態：不插入 SpendMp（MP 由施放端一次扣完）
    FSpellGraph G; FSpellGraphPayloads P;
    const int32 E = G.AddEnergy();
    const int32 X = G.AddStructure(EStructureKind::Execute);
    G.Connect(E, SpellGraphPorts::Out(), X);
    FGraphBlock GB; GB.Type = EBlockType::Die;
    P.FindOrAdd(X).Blocks.Add(GB); P.FindOrAdd(X).MpCost = 5.f;
    FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
    TestEqual(TEXT("即時形態：只有 1 個積木、沒有 SpendMp"), R.Blocks.Num(), 1);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
