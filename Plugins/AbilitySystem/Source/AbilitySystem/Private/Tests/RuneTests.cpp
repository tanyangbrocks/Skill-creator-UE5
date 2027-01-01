#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engraving.h"
#include "ExecutionContext.h"
#include "ExecutionLoop.h"
#include "SpellCompiler.h"

// 技能符文（docs/plan-技能符文.md R1、R2；設定見 docs/設定-技能符文.md）

namespace
{
    FName RN(const TCHAR* S) { return FName(S); }

    bool HasIssue(const TArray<FEngraveIssue>& Issues, EEngraveIssueCode Code)
    {
        for (const FEngraveIssue& I : Issues) if (I.Code == Code) return true;
        return false;
    }

    // 新增符文 Id，並設定選單／文字
    int32 AddRune(FEngraveExpr& E, const TCHAR* Id, std::initializer_list<TPair<const TCHAR*, const TCHAR*>> Opts = {})
    {
        const int32 I = E.Add(RN(Id));
        for (const auto& P : Opts) E.SetText(I, RN(P.Key), RN(P.Value));
        return I;
    }
    // 新增「比較」：左邊塞入 Left，運算符 Op，右邊直接輸入 Right
    int32 AddCmp(FEngraveExpr& E, int32 Left, const TCHAR* Op, float Right)
    {
        const int32 C = E.Add(RN(TEXT("cmp")));
        E.SetChild(C, RN(TEXT("left")), Left);
        E.SetText(C, RN(TEXT("op")), RN(Op));
        E.SetNumber(C, RN(TEXT("right")), Right);
        return C;
    }
    FCondExpr MustLower(FAutomationTestBase& T, const FEngraveExpr& E)
    {
        FCondExpr Out; TArray<FEngraveIssue> Issues;
        const bool bOk = FEngraveLowering::LowerCondition(E, TEXT("t"), Out, Issues);
        T.TestTrue(TEXT("降階成功"), bOk);
        for (const FEngraveIssue& I : Issues) T.AddError(I.Message);
        return Out;
    }
    bool Run(const FCondExpr& Expr, TFunction<void(FExecutionContext&)> Setup)
    {
        FExecutionContext Ctx(FSpellCompiler::CompileGuard(Expr));
        Setup(Ctx);
        return FExecutionLoop::EvaluateGuard(Ctx);
    }
    FEntityInfo Ent(int32 Id, float Hp, float Mp = 0.f, FVector Pos = FVector::ZeroVector)
    {
        FEntityInfo E; E.Id = Id; E.Hp = Hp; E.MaxHp = 100.f; E.Mp = Mp; E.Position = Pos; return E;
    }
}

// ── 登記表：符文的規則 ───────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuneTest_Registry, "AbilitySystem.Rune.Registry",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FRuneTest_Registry::RunTest(const FString&)
{
    int32 Count = 0;
    for (const FEngraveDef& D : FEngraveRegistry::All())
    {
        if (D.Role != EEngraveRole::Rune) continue;
        ++Count;
        for (const FEngraveSlotDef& S : D.Slots)
            TestTrue(*FString::Printf(TEXT("符文 %s 的插槽 %s 不是 Typed"), *D.Id.ToString(), *S.Name.ToString()), S.Kind != ESlotKind::Typed);
        TestFalse(*FString::Printf(TEXT("符文 %s 不是舊刻印"), *D.Id.ToString()), D.bLegacy);
    }
    TestEqual(TEXT("符文共 40 個（原型 5＋新增 28＋連擊節拍 3＋天氣 2＋地下深度 2）"), Count, 40);
    for (const TCHAR* Old : { TEXT("self_entity"), TEXT("nearest_enemy"), TEXT("entity_prop"), TEXT("near_count"), TEXT("near_projectile_count"), TEXT("status_event") })
    {
        const FEngraveDef* D = FEngraveRegistry::Find(RN(Old));
        TestNotNull(*FString::Printf(TEXT("舊刻印 %s 仍然存在（存檔相容）"), Old), D);
        if (D) TestTrue(*FString::Printf(TEXT("舊刻印 %s 標為 legacy"), Old), D->bLegacy);
    }
    TestTrue(TEXT("rune_attr 選位置時輸出座標"), [] {
        FEngraveExpr E; const int32 I = E.Add(RN(TEXT("rune_attr"))); E.SetText(I, RN(TEXT("attr")), RN(TEXT("pos")));
        ESlotType T = ESlotType::Number; return FEngraveTypes::Resolve(E, I, T) && T == ESlotType::Vector; }());
    TestTrue(TEXT("rune_attr 選血量時輸出數值"), [] {
        FEngraveExpr E; const int32 I = E.Add(RN(TEXT("rune_attr"))); E.SetText(I, RN(TEXT("attr")), RN(TEXT("hp")));
        ESlotType T = ESlotType::Vector; return FEngraveTypes::Resolve(E, I, T) && T == ESlotType::Number; }());
    return true;
}

// ── 驗證：符文只能放插槽、多值對象只能用在條件裡 ─────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuneTest_Validate, "AbilitySystem.Rune.Validate",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FRuneTest_Validate::RunTest(const FString&)
{
    {   // 符文放進比較：合法
        FEngraveExpr E; const int32 R = AddRune(E, TEXT("rune_emotion"), { {TEXT("emotion"), TEXT("anger")} });
        E.Root = AddCmp(E, R, TEXT(">"), 50.f);
        TestEqual(TEXT("情緒值 > 50 合法"), FEngraveValidator::Validate(E, ESlotType::Condition).Num(), 0);
    }
    {   // 符文單獨當條件運算式的根：合法（條件插槽裡直接放符文）
        FEngraveExpr E; E.Root = AddRune(E, TEXT("rune_flag"), { {TEXT("flag"), TEXT("air")} });
        TestEqual(TEXT("狀態旗標當條件合法"), FEngraveValidator::Validate(E, ESlotType::Condition).Num(), 0);
    }
    {   // 符文不能當動作樹的根
        FEngraveExpr E; E.Root = AddRune(E, TEXT("rune_combo"));
        TestTrue(TEXT("符文當動作根被擋"), HasIssue(FEngraveValidator::ValidateAction(E), EEngraveIssueCode::BadRootType));
    }
    {   // 字面數字欄不能放刻印
        FEngraveExpr E; const int32 R = AddRune(E, TEXT("rune_random"));
        const int32 Inner = AddRune(E, TEXT("rune_combo"));
        E.SetChild(R, RN(TEXT("max")), Inner);
        E.Root = AddCmp(E, R, TEXT(">"), 0.5f);
        TestTrue(TEXT("數字欄放刻印被擋"), FEngraveValidator::Validate(E, ESlotType::Condition).Num() > 0);
    }
    {   // 多值對象放進比較：合法
        FEngraveExpr E; const int32 R = AddRune(E, TEXT("rune_attr"), { {TEXT("subject"), TEXT("enemy")}, {TEXT("attr"), TEXT("hp")} });
        E.Root = AddCmp(E, R, TEXT("<"), 50.f);
        TestEqual(TEXT("敵方.血量 < 50 合法"), FEngraveValidator::Validate(E, ESlotType::Condition).Num(), 0);
    }
    {   // 多值對象放進數值位置：被擋
        FEngraveExpr E; E.Root = AddRune(E, TEXT("rune_attr"), { {TEXT("subject"), TEXT("enemy")}, {TEXT("attr"), TEXT("hp")} });
        TestTrue(TEXT("數值位置放敵方被擋"), HasIssue(FEngraveValidator::Validate(E, ESlotType::Number), EEngraveIssueCode::MultiSubjectOutsideCondition));
    }
    {   // 多值對象直接放在且／或的條件插槽（沒有比較）：被擋
        FEngraveExpr E; const int32 R = AddRune(E, TEXT("rune_attr"), { {TEXT("subject"), TEXT("any")}, {TEXT("attr"), TEXT("hp")} });
        const int32 A = E.Add(RN(TEXT("and"))); E.SetChild(A, RN(TEXT("a")), R); E.Root = A;
        TestTrue(TEXT("且的插槽直接放任意.血量被擋"), HasIssue(FEngraveValidator::Validate(E, ESlotType::Condition), EEngraveIssueCode::MultiSubjectOutsideCondition));
    }
    {   // 同一個條件裡混用友方與敵方：被擋
        FEngraveExpr E;
        const int32 R1 = AddRune(E, TEXT("rune_attr"), { {TEXT("subject"), TEXT("enemy")}, {TEXT("attr"), TEXT("hp")} });
        const int32 R2 = AddRune(E, TEXT("rune_attr"), { {TEXT("subject"), TEXT("ally")}, {TEXT("attr"), TEXT("hp")} });
        const int32 M = E.Add(RN(TEXT("math"))); E.SetChild(M, RN(TEXT("a")), R1); E.SetChild(M, RN(TEXT("b")), R2);
        E.Root = AddCmp(E, M, TEXT(">"), 0.f);
        TestTrue(TEXT("混用友方與敵方被擋"), HasIssue(FEngraveValidator::Validate(E, ESlotType::Condition), EEngraveIssueCode::MixedMultiSubject));
    }
    {   // 且的兩邊各有各的多值對象：合法（各自獨立）
        FEngraveExpr E;
        const int32 R1 = AddRune(E, TEXT("rune_attr"), { {TEXT("subject"), TEXT("enemy")}, {TEXT("attr"), TEXT("hp")} });
        const int32 R2 = AddRune(E, TEXT("rune_attr"), { {TEXT("subject"), TEXT("ally")}, {TEXT("attr"), TEXT("hp")} });
        const int32 C1 = AddCmp(E, R1, TEXT("<"), 50.f), C2 = AddCmp(E, R2, TEXT("<"), 50.f);
        const int32 A = E.Add(RN(TEXT("and"))); E.SetChild(A, RN(TEXT("a")), C1); E.SetChild(A, RN(TEXT("b")), C2); E.Root = A;
        TestEqual(TEXT("且的兩邊各自量化合法"), FEngraveValidator::Validate(E, ESlotType::Condition).Num(), 0);
    }
    return true;
}

// ── 降階與執行：一般符文（問提供者）、自己／最近敵人（實體變數）──────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuneTest_Vm, "AbilitySystem.Rune.Vm",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FRuneTest_Vm::RunTest(const FString&)
{
    {   // 情緒值 > 50：提供者回 60 → 成立；回 40 → 不成立；沒有提供者 → 讀 0 → 不成立
        FEngraveExpr E; const int32 R = AddRune(E, TEXT("rune_emotion"), { {TEXT("emotion"), TEXT("anger")} });
        E.Root = AddCmp(E, R, TEXT(">"), 50.f);
        const FCondExpr C = MustLower(*this, E);
        FName SeenRune, SeenArg;
        auto Provider = [&](float V) { return [&SeenRune, &SeenArg, V](FExecutionContext& Ctx) {
            Ctx.RuneQueryFn = [&SeenRune, &SeenArg, V](const FRuneQuery& Q) { SeenRune = Q.RuneId; SeenArg = Q.Arg1; return FRuneValue::Num(V); }; }; };
        TestTrue(TEXT("60 > 50 成立"), Run(C, Provider(60.f)));
        TestEqual(TEXT("提供者收到符文 Id"), SeenRune, RN(TEXT("rune_emotion")));
        TestEqual(TEXT("提供者收到選單參數 anger"), SeenArg, RN(TEXT("anger")));
        TestFalse(TEXT("40 > 50 不成立"), Run(C, Provider(40.f)));
        TestFalse(TEXT("沒有提供者讀 0，不成立"), Run(C, [](FExecutionContext&) {}));
    }
    {   // 條件型符文：持有武器類別（對象＝自己）→ 提供者收到自己的實體 Id
        FEngraveExpr E; E.Root = AddRune(E, TEXT("rune_weapon"), { {TEXT("subject"), TEXT("self")}, {TEXT("weapon_class"), TEXT("sword")} });
        const FCondExpr C = MustLower(*this, E);
        int32 SeenEntity = -99; FName SeenArg;
        const bool bOk = Run(C, [&](FExecutionContext& Ctx) {
            Ctx.SelfEntityIdFn = []() { return 7; };
            Ctx.EntityByIdFn = [](int32 Id) { return TOptional<FEntityInfo>(Ent(Id, 100.f)); };
            Ctx.RuneQueryFn = [&](const FRuneQuery& Q) { SeenEntity = Q.EntityId; SeenArg = Q.Arg1; return FRuneValue::Bool(true); };
        });
        TestTrue(TEXT("提供者回 true → 成立"), bOk);
        TestEqual(TEXT("對象＝自己的實體 Id"), SeenEntity, 7);
        TestEqual(TEXT("武器類別參數"), SeenArg, RN(TEXT("sword")));
    }
    {   // 實體屬性（自己.血量）> 50
        FEngraveExpr E; const int32 R = AddRune(E, TEXT("rune_attr"), { {TEXT("subject"), TEXT("self")}, {TEXT("attr"), TEXT("hp")} });
        E.Root = AddCmp(E, R, TEXT(">"), 50.f);
        const FCondExpr C = MustLower(*this, E);
        auto Setup = [](float Hp) { return [Hp](FExecutionContext& Ctx) {
            Ctx.SelfEntityIdFn = []() { return 1; };
            Ctx.EntityByIdFn = [Hp](int32 Id) { return TOptional<FEntityInfo>(Ent(Id, Hp)); }; }; };
        TestTrue(TEXT("自己血量 80 > 50"), Run(C, Setup(80.f)));
        TestFalse(TEXT("自己血量 20 > 50 不成立"), Run(C, Setup(20.f)));
    }
    return true;
}

// ── 「任意」：存在任何一個符合的實體 ────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuneTest_Any, "AbilitySystem.Rune.Any",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FRuneTest_Any::RunTest(const FString&)
{
    // 敵方.血量 < 50：只要有一個敵人血量低於 50 就成立
    FEngraveExpr E; const int32 R = AddRune(E, TEXT("rune_attr"), { {TEXT("subject"), TEXT("enemy")}, {TEXT("attr"), TEXT("hp")} });
    E.Root = AddCmp(E, R, TEXT("<"), 50.f);
    const FCondExpr C = MustLower(*this, E);

    uint8 SeenFilter = 99;
    auto World = [&](TArray<FEntityInfo> List) { return [&SeenFilter, List](FExecutionContext& Ctx) {
        Ctx.EntityCandidatesFn = [&SeenFilter, List](uint8 F) { SeenFilter = F; return List; };
        Ctx.EntityByIdFn = [List](int32 Id) { for (const FEntityInfo& X : List) if (X.Id == Id) return TOptional<FEntityInfo>(X); return TOptional<FEntityInfo>(); }; }; };

    TestTrue(TEXT("其中一個敵人 30 血 → 成立"), Run(C, World({ Ent(1, 80.f), Ent(2, 30.f) })));
    TestEqual(TEXT("篩選＝敵方（2）"), (int32)SeenFilter, 2);
    TestFalse(TEXT("全是 80 血 → 不成立"), Run(C, World({ Ent(1, 80.f), Ent(2, 90.f) })));
    TestFalse(TEXT("沒有候選 → 不成立"), Run(C, World({})));
    TestFalse(TEXT("沒有注入候選函式 → 不成立"), Run(C, [](FExecutionContext&) {}));

    // 任意實體距離座標 (0,0,0) < 5：有人進入該座標
    {
        FEngraveExpr D;
        const int32 Any = AddRune(D, TEXT("rune_any"), { {TEXT("filter"), TEXT("any")} });
        const int32 Origin = D.Add(RN(TEXT("coord")));   // x、y、z 沒填＝0
        const int32 Dist = D.Add(RN(TEXT("dist")));
        D.SetChild(Dist, RN(TEXT("a")), Any); D.SetChild(Dist, RN(TEXT("b")), Origin);
        D.Root = AddCmp(D, Dist, TEXT("<"), 5.f);
        TestEqual(TEXT("任意.距離 合法"), FEngraveValidator::Validate(D, ESlotType::Condition).Num(), 0);
        const FCondExpr DC = MustLower(*this, D);
        TestTrue(TEXT("有人在 3 格外 → 成立"), Run(DC, World({ Ent(1, 100.f, 0.f, FVector(30.f, 0.f, 0.f)), Ent(2, 100.f, 0.f, FVector(3.f, 0.f, 0.f)) })));
        TestEqual(TEXT("篩選＝任意（0）"), (int32)SeenFilter, 0);
        TestFalse(TEXT("都在 30 格外 → 不成立"), Run(DC, World({ Ent(1, 100.f, 0.f, FVector(30.f, 0.f, 0.f)) })));
    }

    // 且的兩邊各自量化：敵方.血量<50 且 敵方.魔力<10，可以是不同的敵人
    {
        FEngraveExpr B;
        const int32 R1 = AddRune(B, TEXT("rune_attr"), { {TEXT("subject"), TEXT("enemy")}, {TEXT("attr"), TEXT("hp")} });
        const int32 R2 = AddRune(B, TEXT("rune_attr"), { {TEXT("subject"), TEXT("enemy")}, {TEXT("attr"), TEXT("mp")} });
        const int32 C1 = AddCmp(B, R1, TEXT("<"), 50.f), C2 = AddCmp(B, R2, TEXT("<"), 10.f);
        const int32 A = B.Add(RN(TEXT("and"))); B.SetChild(A, RN(TEXT("a")), C1); B.SetChild(A, RN(TEXT("b")), C2); B.Root = A;
        const FCondExpr BC = MustLower(*this, B);
        TestTrue(TEXT("甲 30 血、乙 5 魔 → 各自成立"), Run(BC, World({ Ent(1, 30.f, 100.f), Ent(2, 80.f, 5.f) })));
        TestFalse(TEXT("沒有人魔力 < 10 → 不成立"), Run(BC, World({ Ent(1, 30.f, 100.f), Ent(2, 80.f, 50.f) })));
    }

    // 同一個比較裡兩個敵方共用同一個實體：敵方.血量 > 敵方.魔力（同一個敵人）
    {
        FEngraveExpr S;
        const int32 Hp = AddRune(S, TEXT("rune_attr"), { {TEXT("subject"), TEXT("enemy")}, {TEXT("attr"), TEXT("hp")} });
        const int32 Mp = AddRune(S, TEXT("rune_attr"), { {TEXT("subject"), TEXT("enemy")}, {TEXT("attr"), TEXT("mp")} });
        const int32 Cm = S.Add(RN(TEXT("cmp")));
        S.SetChild(Cm, RN(TEXT("left")), Hp); S.SetChild(Cm, RN(TEXT("right")), Mp); S.SetText(Cm, RN(TEXT("op")), RN(TEXT(">"))); S.Root = Cm;
        const FCondExpr SC = MustLower(*this, S);
        TestTrue(TEXT("乙 hp80 > mp5 → 成立"), Run(SC, World({ Ent(1, 10.f, 100.f), Ent(2, 80.f, 5.f) })));
        TestFalse(TEXT("甲 hp10<mp100、乙 hp20<mp90：沒有同一個敵人滿足 → 不成立（不會拿甲的血量比乙的魔力）"), Run(SC, World({ Ent(1, 10.f, 100.f), Ent(2, 20.f, 90.f) })));
    }
    return true;
}

#endif
