#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engraving.h"
#include "ExecutionContext.h"
#include "ExecutionLoop.h"
#include "SpellCompiler.h"

// P2a：條件／數值刻印與插槽型別（docs/plan-skill-node-graph.md）

namespace
{
    FName N(const TCHAR* S) { return FName(S); }

    // 新增「比較」：左邊塞入 Left（INDEX_NONE＝不塞），運算符 Op，右邊直接輸入 Right
    int32 Cmp(FEngraveExpr& E, int32 Left, const TCHAR* Op, float Right)
    {
        const int32 C = E.Add(N(TEXT("cmp")));
        if (Left != INDEX_NONE) E.SetChild(C, N(TEXT("left")), Left);
        E.SetText(C, N(TEXT("op")), N(Op));
        E.SetNumber(C, N(TEXT("right")), Right);
        return C;
    }
    int32 PlayerStat(FEngraveExpr& E, const TCHAR* Stat)
    {
        const int32 I = E.Add(N(TEXT("player_stat")));
        E.SetText(I, N(TEXT("stat")), N(Stat));
        return I;
    }

    bool RunGuard(const FCondExpr& Expr, TFunction<void(FExecutionContext&)> Setup)
    {
        FExecutionContext Ctx(FSpellCompiler::CompileGuard(Expr));
        Setup(Ctx);
        return FExecutionLoop::EvaluateGuard(Ctx);
    }

    bool HasCode(const TArray<FEngraveIssue>& Issues, EEngraveIssueCode Code)
    {
        for (const FEngraveIssue& I : Issues) if (I.Code == Code) return true;
        return false;
    }

    FCondExpr MustLowerCond(FAutomationTestBase& T, const FEngraveExpr& E, const TCHAR* Prefix)
    {
        FCondExpr Out; TArray<FEngraveIssue> Issues;
        const bool bOk = FEngraveLowering::LowerCondition(E, Prefix, Out, Issues);
        T.TestTrue(TEXT("降階成功"), bOk);
        T.TestTrue(TEXT("降階後的運算式合法"), Out.IsValid());
        return Out;
    }
}

// ── 定義表本身要自洽 ───────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEngraveTest_Registry,
    "AbilitySystem.Engrave.Registry",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FEngraveTest_Registry::RunTest(const FString&)
{
    const TArray<FEngraveDef>& All = FEngraveRegistry::All();
    TestTrue(TEXT("有刻印定義"), All.Num() >= 11);
    TSet<FName> Ids;
    for (const FEngraveDef& D : All)
    {
        TestFalse(*FString::Printf(TEXT("%s 的 Id 不重複"), *D.Id.ToString()), Ids.Contains(D.Id));
        Ids.Add(D.Id);
        TestTrue(*FString::Printf(TEXT("%s 有中文名稱"), *D.Id.ToString()), !D.DisplayName.IsEmpty());
        TSet<FName> SlotNames;
        for (const FEngraveSlotDef& S : D.Slots)
        {
            TestFalse(*FString::Printf(TEXT("%s 的插槽 %s 不重複"), *D.Id.ToString(), *S.Name.ToString()), SlotNames.Contains(S.Name));
            SlotNames.Add(S.Name);
            if (S.Kind == ESlotKind::Option)
            {
                TestTrue(*FString::Printf(TEXT("%s.%s 有選項"), *D.Id.ToString(), *S.Name.ToString()), S.Options.Num() > 0);
                TestTrue(*FString::Printf(TEXT("%s.%s 預設選項在選單內"), *D.Id.ToString(), *S.Name.ToString()), S.Options.Contains(S.DefaultOption));
            }
        }
    }
    TestNotNull(TEXT("Find cmp"), FEngraveRegistry::Find(N(TEXT("cmp"))));
    TestNull(TEXT("Find 不存在"), FEngraveRegistry::Find(N(TEXT("nope"))));
    TestTrue(TEXT("比較輸出條件"), FEngraveRegistry::Find(N(TEXT("cmp")))->Output == ESlotType::Condition);
    TestTrue(TEXT("玩家屬性輸出數值"), FEngraveRegistry::Find(N(TEXT("player_stat")))->Output == ESlotType::Number);
    TestTrue(TEXT("最近敵人輸出實體"), FEngraveRegistry::Find(N(TEXT("nearest_enemy")))->Output == ESlotType::Entity);
    TestTrue(TEXT("座標輸出座標"), FEngraveRegistry::Find(N(TEXT("coord")))->Output == ESlotType::Vector);
    TestTrue(TEXT("實體位置輸出座標"), FEngraveRegistry::Find(N(TEXT("entity_pos")))->Output == ESlotType::Vector);
    TestTrue(TEXT("向量運算輸出座標"), FEngraveRegistry::Find(N(TEXT("vec_op")))->Output == ESlotType::Vector);
    return true;
}

// ── 插槽型別規則 ───────────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEngraveTest_Validate,
    "AbilitySystem.Engrave.Validate",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FEngraveTest_Validate::RunTest(const FString&)
{
    // 正確的：玩家 hp > 100
    {
        FEngraveExpr E; const int32 P = PlayerStat(E, TEXT("hp")); E.Root = Cmp(E, P, TEXT(">"), 100.f);
        TestEqual(TEXT("合法運算式沒有問題"), FEngraveValidator::Validate(E, ESlotType::Condition).Num(), 0);
    }
    // 沒有根
    {
        FEngraveExpr E;
        TestTrue(TEXT("沒有根"), HasCode(FEngraveValidator::Validate(E, ESlotType::Condition), EEngraveIssueCode::NoRoot));
    }
    // 根的型別：數值刻印當條件現在合法（自動轉型：不等於 0 成立，使用者 2026-12-24 決定）；座標刻印當條件仍然不符
    {
        FEngraveExpr E; E.Root = PlayerStat(E, TEXT("hp"));
        TestEqual(TEXT("數值當條件：合法（自動轉型）"), FEngraveValidator::Validate(E, ESlotType::Condition).Num(), 0);
        TestEqual(TEXT("同一棵樹當數值也合法"), FEngraveValidator::Validate(E, ESlotType::Number).Num(), 0);
        FEngraveExpr V; V.Root = V.Add(N(TEXT("coord")));
        V.SetNumber(V.Root, N(TEXT("x")), 1.f); V.SetNumber(V.Root, N(TEXT("y")), 1.f); V.SetNumber(V.Root, N(TEXT("z")), 1.f);
        TestTrue(TEXT("座標當條件：根型別不符"), HasCode(FEngraveValidator::Validate(V, ESlotType::Condition), EEngraveIssueCode::BadRootType));
    }
    // 型別：「且」的插槽放數值刻印合法（自動轉型）；放座標刻印被拒絕
    {
        FEngraveExpr E;
        const int32 P = PlayerStat(E, TEXT("hp"));
        const int32 A = E.Add(N(TEXT("and")));
        E.SetChild(A, N(TEXT("a")), P);
        E.SetChild(A, N(TEXT("b")), Cmp(E, INDEX_NONE, TEXT("<"), 1.f));
        E.Root = A;
        TestEqual(TEXT("數值放進條件插槽：合法（自動轉型）"), FEngraveValidator::Validate(E, ESlotType::Condition).Num(), 0);
        FEngraveExpr V;
        const int32 Co = V.Add(N(TEXT("coord")));
        V.SetNumber(Co, N(TEXT("x")), 1.f); V.SetNumber(Co, N(TEXT("y")), 1.f); V.SetNumber(Co, N(TEXT("z")), 1.f);
        const int32 A2 = V.Add(N(TEXT("and")));
        V.SetChild(A2, N(TEXT("a")), Co);
        V.SetChild(A2, N(TEXT("b")), Cmp(V, INDEX_NONE, TEXT("<"), 1.f));
        V.Root = A2;
        TestTrue(TEXT("座標放進條件插槽被拒絕"), HasCode(FEngraveValidator::Validate(V, ESlotType::Condition), EEngraveIssueCode::SlotTypeMismatch));
    }
    // 條件插槽不可留空
    {
        FEngraveExpr E; const int32 A = E.Add(N(TEXT("not"))); E.Root = A;
        TestTrue(TEXT("條件插槽留空"), HasCode(FEngraveValidator::Validate(E, ESlotType::Condition), EEngraveIssueCode::EmptySlot));
    }
    // 數值插槽可以留空（用預設字面值）
    {
        FEngraveExpr E; const int32 C = E.Add(N(TEXT("cmp"))); E.Root = C;
        TestEqual(TEXT("數值插槽沒填：用預設值，合法"), FEngraveValidator::Validate(E, ESlotType::Condition).Num(), 0);
    }
    // 選單的值不在選項內
    {
        FEngraveExpr E; const int32 C = Cmp(E, INDEX_NONE, TEXT("≈"), 1.f); E.Root = C;
        TestTrue(TEXT("運算符不在選單內"), HasCode(FEngraveValidator::Validate(E, ESlotType::Condition), EEngraveIssueCode::InvalidOption));
    }
    // 文字插槽不可為空（取變數）
    {
        FEngraveExpr E; E.Root = E.Add(N(TEXT("var")));
        TestTrue(TEXT("變數名稱空白"), HasCode(FEngraveValidator::Validate(E, ESlotType::Number), EEngraveIssueCode::EmptySlot));
    }
    // 未知刻印、未知插槽、子索引超出
    {
        FEngraveExpr E; E.Root = E.Add(N(TEXT("zzz")));
        TestTrue(TEXT("未知刻印"), HasCode(FEngraveValidator::Validate(E, ESlotType::Condition), EEngraveIssueCode::UnknownEngraving));
        FEngraveExpr E2; const int32 C = Cmp(E2, INDEX_NONE, TEXT("<"), 1.f); E2.SetNumber(C, N(TEXT("bogus")), 1.f); E2.Root = C;
        TestTrue(TEXT("未知插槽"), HasCode(FEngraveValidator::Validate(E2, ESlotType::Condition), EEngraveIssueCode::UnknownSlot));
        FEngraveExpr E3; const int32 C3 = Cmp(E3, 99, TEXT("<"), 1.f); E3.Root = C3;
        TestTrue(TEXT("子索引超出"), HasCode(FEngraveValidator::Validate(E3, ESlotType::Condition), EEngraveIssueCode::BadChildIndex));
    }
    // 環與共用
    {
        FEngraveExpr E; const int32 A = E.Add(N(TEXT("not"))); E.SetChild(A, N(TEXT("a")), A); E.Root = A;
        TestTrue(TEXT("自己放進自己"), HasCode(FEngraveValidator::Validate(E, ESlotType::Condition), EEngraveIssueCode::Cycle));
        FEngraveExpr S; const int32 Leaf = Cmp(S, INDEX_NONE, TEXT("<"), 1.f);
        const int32 And = S.Add(N(TEXT("and"))); S.SetChild(And, N(TEXT("a")), Leaf); S.SetChild(And, N(TEXT("b")), Leaf); S.Root = And;
        TestTrue(TEXT("同一刻印放兩處"), HasCode(FEngraveValidator::Validate(S, ESlotType::Condition), EEngraveIssueCode::SharedChild));
    }
    // 巢狀太深
    {
        FEngraveExpr E; int32 Cur = Cmp(E, INDEX_NONE, TEXT("<"), 1.f);
        for (int32 i = 0; i < FEngraveExpr::MaxDepth + 2; ++i) { const int32 Nt = E.Add(N(TEXT("not"))); E.SetChild(Nt, N(TEXT("a")), Cur); Cur = Nt; }
        E.Root = Cur;
        TestTrue(TEXT("巢狀超過上限"), HasCode(FEngraveValidator::Validate(E, ESlotType::Condition), EEngraveIssueCode::TooDeep));
    }
    // 降階遇到不合法的樹：回傳 false 並帶問題
    {
        // 數值刻印當條件已合法（自動轉型，2026-12-24 決定），改用座標刻印當條件根（仍然型別不符）
        FEngraveExpr E; E.Root = E.Add(N(TEXT("coord")));
        E.SetNumber(E.Root, N(TEXT("x")), 1.f); E.SetNumber(E.Root, N(TEXT("y")), 1.f); E.SetNumber(E.Root, N(TEXT("z")), 1.f);
        FCondExpr Out; TArray<FEngraveIssue> Issues;
        TestFalse(TEXT("不合法不降階"), FEngraveLowering::LowerCondition(E, TEXT("t"), Out, Issues));
        TestTrue(TEXT("帶有問題說明"), Issues.Num() > 0);
    }
    return true;
}

// ── 條件降階：玩家 hp > 100 且 非（本幀受傷） ───────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEngraveTest_LowerCondition,
    "AbilitySystem.Engrave.LowerCondition",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FEngraveTest_LowerCondition::RunTest(const FString&)
{
    FEngraveExpr E;
    const int32 Hp  = PlayerStat(E, TEXT("hp"));
    const int32 Big = Cmp(E, Hp, TEXT(">"), 100.f);
    const int32 Hit = E.Add(N(TEXT("took_damage")));
    const int32 Not = E.Add(N(TEXT("not"))); E.SetChild(Not, N(TEXT("a")), Hit);
    const int32 And = E.Add(N(TEXT("and"))); E.SetChild(And, N(TEXT("a")), Big); E.SetChild(And, N(TEXT("b")), Not);
    E.Root = And;
    const FCondExpr C = MustLowerCond(*this, E, TEXT("g"));

    auto Run = [&](float HpVal, bool bHurt)
    {
        return RunGuard(C, [&](FExecutionContext& Ctx)
        {
            Ctx.PlayerStatsQuery      = [HpVal](FName Key) { return Key == TEXT("hp") ? HpVal : 0.f; };
            Ctx.TookDamageThisTickFn  = [bHurt]() { return bHurt; };
        });
    };
    TestTrue (TEXT("hp=150、沒受傷 → 通過"), Run(150.f, false));
    TestFalse(TEXT("hp=50 → 不通過"), Run(50.f, false));
    TestFalse(TEXT("hp=150 但受傷 → 不通過"), Run(150.f, true));

    // 「或」：hp > 100 或 受傷
    FEngraveExpr O;
    const int32 Hp2  = PlayerStat(O, TEXT("hp"));
    const int32 Big2 = Cmp(O, Hp2, TEXT(">"), 100.f);
    const int32 Hit2 = O.Add(N(TEXT("took_damage")));
    const int32 Or   = O.Add(N(TEXT("or"))); O.SetChild(Or, N(TEXT("a")), Big2); O.SetChild(Or, N(TEXT("b")), Hit2);
    O.Root = Or;
    const FCondExpr CO = MustLowerCond(*this, O, TEXT("o"));
    auto RunOr = [&](float HpVal, bool bHurt)
    {
        return RunGuard(CO, [&](FExecutionContext& Ctx)
        {
            Ctx.PlayerStatsQuery     = [HpVal](FName Key) { return Key == TEXT("hp") ? HpVal : 0.f; };
            Ctx.TookDamageThisTickFn = [bHurt]() { return bHurt; };
        });
    };
    TestTrue (TEXT("或：hp 高"), RunOr(150.f, false));
    TestTrue (TEXT("或：受傷"), RunOr(10.f, true));
    TestFalse(TEXT("或：都不成立"), RunOr(10.f, false));
    return true;
}

// ── 數值降階：(hp + 10) × 2 > 200 ──────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEngraveTest_LowerMath,
    "AbilitySystem.Engrave.LowerMath",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FEngraveTest_LowerMath::RunTest(const FString&)
{
    FEngraveExpr E;
    const int32 Hp  = PlayerStat(E, TEXT("hp"));
    const int32 Add = E.Add(N(TEXT("math")));
    E.SetChild(Add, N(TEXT("a")), Hp); E.SetText(Add, N(TEXT("op")), N(TEXT("+"))); E.SetNumber(Add, N(TEXT("b")), 10.f);
    const int32 Mul = E.Add(N(TEXT("math")));
    E.SetChild(Mul, N(TEXT("a")), Add); E.SetText(Mul, N(TEXT("op")), N(TEXT("*"))); E.SetNumber(Mul, N(TEXT("b")), 2.f);
    E.Root = Cmp(E, Mul, TEXT(">"), 200.f);
    const FCondExpr C = MustLowerCond(*this, E, TEXT("m"));
    auto Run = [&](float HpVal)
    {
        return RunGuard(C, [HpVal](FExecutionContext& Ctx)
        {
            Ctx.PlayerStatsQuery = [HpVal](FName Key) { return Key == TEXT("hp") ? HpVal : 0.f; };
        });
    };
    TestTrue (TEXT("hp=95 → (105)×2=210 > 200"), Run(95.f));
    TestFalse(TEXT("hp=90 → 200 > 200 不成立"), Run(90.f));

    // 單獨的數值刻印：取變數與字面值不產生步驟，運算產生步驟
    FEngraveExpr V; V.Root = V.Add(N(TEXT("var"))); V.SetText(V.Root, N(TEXT("name")), N(TEXT("x")));
    TArray<FInstruction> Steps; FNumRef R; TArray<FEngraveIssue> Issues;
    TestTrue(TEXT("取變數降階"), FEngraveLowering::LowerNumber(V, TEXT("v"), Steps, R, Issues));
    TestEqual(TEXT("取變數沒有步驟"), Steps.Num(), 0);
    TestTrue(TEXT("結果引用該變數"), R.Var == N(TEXT("x")));

    FEngraveExpr X = E; X.Root = Mul;   // 同一棵樹，改取「(hp+10)*2」這個數值刻印當根
    TArray<FInstruction> Steps2; FNumRef R2;
    TestTrue(TEXT("運算降階"), FEngraveLowering::LowerNumber(X, TEXT("w"), Steps2, R2, Issues));
    TestEqual(TEXT("(hp+10)*2 產生 3 個步驟：讀 hp、加、乘"), Steps2.Num(), 3);
    return true;
}

// ── 實體：第 N 近的敵人屬性、附近敵人數量 ───────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEngraveTest_LowerEntity,
    "AbilitySystem.Engrave.LowerEntity",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FEngraveTest_LowerEntity::RunTest(const FString&)
{
    TArray<FEntityInfo> World;
    World.Add({ 1, FVector(2, 0, 0), 30.f, 50.f, 5.f, 10.f });
    World.Add({ 2, FVector(5, 0, 0), 40.f, 50.f, 0.f, 0.f });
    World.Add({ 3, FVector(9, 0, 0), 50.f, 50.f, 7.f, 7.f });
    auto Bind = [&World](FExecutionContext& Ctx)
    {
        Ctx.EntityQuery = [&World](float R)
        {
            TArray<FEntityInfo> Out;
            for (const FEntityInfo& E : World) if (E.Position.X <= R) Out.Add(E);
            return Out;
        };
        Ctx.EntityByIdFn = [&World](int32 Id) -> TOptional<FEntityInfo>
        {
            for (const FEntityInfo& E : World) if (E.Id == Id) return E;
            return TOptional<FEntityInfo>();
        };
    };

    // 第 N 近的敵人 hp < 45
    auto Make = [](float Index)
    {
        FEngraveExpr E;
        const int32 Near = E.Add(FName(TEXT("nearest_enemy")));
        E.SetNumber(Near, FName(TEXT("radius")), 100.f); E.SetNumber(Near, FName(TEXT("index")), Index);
        const int32 Prop = E.Add(FName(TEXT("entity_prop")));
        E.SetChild(Prop, FName(TEXT("entity")), Near); E.SetText(Prop, FName(TEXT("prop")), FName(TEXT("hp")));
        E.Root = Cmp(E, Prop, TEXT("<"), 45.f);
        return E;
    };
    TArray<TPair<float, bool>> Cases;
    Cases.Add(TPair<float, bool>(0.f, true));    // hp 30
    Cases.Add(TPair<float, bool>(1.f, true));    // hp 40
    Cases.Add(TPair<float, bool>(2.f, false));   // hp 50
    Cases.Add(TPair<float, bool>(9.f, true));    // 沒有那麼多敵人：讀 0
    for (const TPair<float, bool>& Case : Cases)
    {
        const FEngraveExpr E = Make(Case.Key);
        const FCondExpr C = MustLowerCond(*this, E, TEXT("e"));
        const bool bGot = RunGuard(C, Bind);
        TestTrue(*FString::Printf(TEXT("第 %.0f 近：hp<45"), Case.Key), bGot == Case.Value);
    }
    // 也能讀敵人的能量
    {
        FEngraveExpr E;
        const int32 Near = E.Add(FName(TEXT("nearest_enemy")));
        E.SetNumber(Near, FName(TEXT("radius")), 100.f); E.SetNumber(Near, FName(TEXT("index")), 0.f);
        const int32 Prop = E.Add(FName(TEXT("entity_prop")));
        E.SetChild(Prop, FName(TEXT("entity")), Near); E.SetText(Prop, FName(TEXT("prop")), FName(TEXT("mp")));
        E.Root = Cmp(E, Prop, TEXT("=="), 5.f);
        const FCondExpr C = MustLowerCond(*this, E, TEXT("mp"));
        TestTrue(TEXT("最近的敵人 mp == 5"), RunGuard(C, Bind));
    }
    // 附近敵人數量 > 0（敵人進入範圍）
    auto MakeNear = [](float Radius)
    {
        FEngraveExpr E;
        const int32 Cnt = E.Add(FName(TEXT("near_count")));
        E.SetNumber(Cnt, FName(TEXT("radius")), Radius);
        E.Root = Cmp(E, Cnt, TEXT(">"), 0.f);
        return E;
    };
    {
        const FCondExpr C1 = MustLowerCond(*this, MakeNear(1.f), TEXT("n1"));
        TestFalse(TEXT("半徑 1：沒有敵人"), RunGuard(C1, Bind));
        const FCondExpr C5 = MustLowerCond(*this, MakeNear(5.f), TEXT("n5"));
        TestTrue(TEXT("半徑 5：有敵人"), RunGuard(C5, Bind));
    }
    return true;
}

// ── 放在重複條件裡：每一圈都要重新讀取 ─────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEngraveTest_RereadInLoop,
    "AbilitySystem.Engrave.RereadInLoop",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FEngraveTest_RereadInLoop::RunTest(const FString&)
{
    FEngraveExpr E;
    const int32 Hp = PlayerStat(E, TEXT("hp"));
    E.Root = Cmp(E, Hp, TEXT("<"), 3.f);
    const FCondExpr C = MustLowerCond(*this, E, TEXT("lp"));

    TArray<TUniquePtr<FBlockNode>> Root;
    TUniquePtr<FBlockNode> While = MakeUnique<FBlockNode>();
    While->Type = EBlockType::RepeatWhile;
    While->Params.Add("condExpr", FInstancedStruct::Make<FCondExpr>(C));
    Root.Add(MoveTemp(While));

    FExecutionContext Ctx(FSpellCompiler::Compile(Root));
    int32 Calls = 0;
    Ctx.PlayerStatsQuery = [&Calls](FName) { ++Calls; return (float)Calls; };   // 第 1 次讀到 1、第 2 次讀到 2…
    FExecutionLoop Loop;
    for (int32 i = 0; i < 60 && !Ctx.IsFinished(); ++i) { Loop.ResetTick(); Loop.Step(Ctx, 0.016f); }
    TestTrue(TEXT("迴圈結束"), Ctx.IsFinished());
    TestEqual(TEXT("條件被評估 3 次（1<3、2<3、3<3 不成立）"), Calls, 3);
    return true;
}

#endif
