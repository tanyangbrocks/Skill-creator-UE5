#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "NodeContent.h"
#include "TotemLibrary.h"
#include "SpellCompiler.h"
#include "ExecutionContext.h"
#include "ExecutionLoop.h"

// P2b：動作與修飾刻印降階；圖騰節點持有刻印內容（docs/plan-skill-node-graph.md）

using namespace SpellGraphPorts;

namespace
{
    FName Nm(const TCHAR* S) { return FName(S); }

    // set_var(name, value 為字面數字)
    FActionEntry SetVarAction(const TCHAR* Name, float Value)
    {
        FActionEntry A;
        const int32 I = A.Expr.Add(Nm(TEXT("set_var")));
        A.Expr.SetText(I, Nm(TEXT("name")), Nm(Name));
        A.Expr.SetNumber(I, Nm(TEXT("value")), Value);
        A.Expr.Root = I;
        return A;
    }

    FActionEntry LegacyAction(const TCHAR* ActId)
    {
        FActionEntry A; A.LegacyActionId = Nm(ActId);
        return A;
    }

    FModifierEntry Mod(const TCHAR* Id, float Points, const TCHAR* Option = TEXT(""))
    {
        FModifierEntry M; M.Id = Nm(Id); M.Points = Points; M.Option = Nm(Option);
        return M;
    }

    // 能量 → 執行（內容為 Actions）
    int32 MakeExec(FSpellGraph& G, FSpellGraphContents& C, const TArray<FActionEntry>& Actions)
    {
        const int32 E = G.AddEnergy();
        const int32 X = G.AddStructure(EStructureKind::Execute);
        G.Connect(E, Out(), X);
        C.FindOrAdd(X).Actions = Actions;
        return X;
    }

    bool HasBadParam(const TArray<FGraphIssue>& Issues)
    {
        return Issues.ContainsByPredicate([](const FGraphIssue& I) { return I.Code == EGraphIssueCode::BadParameter; });
    }
}

// ── 動作刻印的型別規則 ────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNodeContentTest_ActionValidate,
    "AbilitySystem.NodeContent.ActionValidate",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNodeContentTest_ActionValidate::RunTest(const FString&)
{
    // 動作刻印是 Action 角色，其餘是 Value
    TestTrue(TEXT("設定變數是動作"), FEngraveRegistry::Find(Nm(TEXT("set_var")))->Role == EEngraveRole::Action);
    TestTrue(TEXT("比較是值"), FEngraveRegistry::Find(Nm(TEXT("cmp")))->Role == EEngraveRole::Value);

    FActionEntry A = SetVarAction(TEXT("x"), 1.f);
    TestEqual(TEXT("合法的動作沒有問題"), FEngraveValidator::ValidateAction(A.Expr).Num(), 0);

    // 值刻印不能當動作的根
    FEngraveExpr V; V.Root = V.Add(Nm(TEXT("took_damage")));
    TestTrue(TEXT("條件刻印當動作根：不合法"), FEngraveValidator::ValidateAction(V).Num() > 0);

    // 動作刻印不能放進數值插槽，也不能當條件／數值樹的根
    FEngraveExpr E;
    const int32 Act = E.Add(Nm(TEXT("terminate")));
    const int32 M = E.Add(Nm(TEXT("math")));
    E.SetChild(M, Nm(TEXT("a")), Act);
    E.Root = M;
    TestTrue(TEXT("動作塞進數值插槽：不合法"), FEngraveValidator::Validate(E, ESlotType::Number).Num() > 0);
    FEngraveExpr R; R.Root = R.Add(Nm(TEXT("terminate")));
    TestTrue(TEXT("動作當數值根：不合法"), FEngraveValidator::Validate(R, ESlotType::Number).Num() > 0);

    // 缺文字插槽
    FEngraveExpr B; B.Root = B.Add(Nm(TEXT("broadcast")));
    TestTrue(TEXT("廣播沒填訊號名：不合法"), FEngraveValidator::ValidateAction(B).Num() > 0);
    return true;
}

// ── 新動作刻印降階成指令 ──────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNodeContentTest_LowerAction,
    "AbilitySystem.NodeContent.LowerAction",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNodeContentTest_LowerAction::RunTest(const FString&)
{
    {   // 設定變數：值是 (hp + 10)，步驟 ＝ 讀 hp、加、設變數
        FEngraveExpr E;
        const int32 Hp = E.Add(Nm(TEXT("player_stat"))); E.SetText(Hp, Nm(TEXT("stat")), Nm(TEXT("hp")));
        const int32 Add = E.Add(Nm(TEXT("math")));
        E.SetChild(Add, Nm(TEXT("a")), Hp); E.SetText(Add, Nm(TEXT("op")), Nm(TEXT("+"))); E.SetNumber(Add, Nm(TEXT("b")), 10.f);
        const int32 Set = E.Add(Nm(TEXT("set_var")));
        E.SetText(Set, Nm(TEXT("name")), Nm(TEXT("out"))); E.SetChild(Set, Nm(TEXT("value")), Add);
        E.Root = Set;
        TArray<FInstruction> Steps; TArray<FEngraveIssue> Issues;
        TestTrue(TEXT("降階成功"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
        TestEqual(TEXT("3 個指令"), Steps.Num(), 3);
        if (Steps.Num() == 3)
        {
            TestTrue(TEXT("最後是 SetVar"), Steps[2].OpCode == EOpCode::SetVar);
            const FSetVarArgs* A = Steps[2].Payload.GetPtr<FSetVarArgs>();
            TestTrue(TEXT("寫入 out、值取自運算結果變數"), A && A->VarName == Nm(TEXT("out")) && !A->Value.Var.IsNone());
        }
    }
    {   // 施加狀態：等級放刻印樹會被拒絕；target 選單
        FEngraveExpr E;
        const int32 S = E.Add(Nm(TEXT("apply_status")));
        E.SetText(S, Nm(TEXT("status")), Nm(TEXT("Burn"))); E.SetText(S, Nm(TEXT("target")), Nm(TEXT("current"))); E.SetNumber(S, Nm(TEXT("level")), 3.f);
        E.Root = S;
        TArray<FInstruction> Steps; TArray<FEngraveIssue> Issues;
        TestTrue(TEXT("施加狀態降階成功"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
        const FApplyGasEffectArgs* A = Steps.Num() == 1 ? Steps[0].Payload.GetPtr<FApplyGasEffectArgs>() : nullptr;
        TestTrue(TEXT("Burn、等級 3、對目前實體"), A && A->StatusTagLeaf == Nm(TEXT("Burn")) && A->Level == 3.f && !A->bSelf);

        const int32 Lv = E.Add(Nm(TEXT("player_stat")));
        E.SetText(Lv, Nm(TEXT("stat")), Nm(TEXT("hp")));
        E.SetChild(S, Nm(TEXT("level")), Lv);
        Steps.Reset();
        TestFalse(TEXT("等級放刻印樹：拒絕"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
    }
    {   // 移動到最近的敵人：讀實體 → 取座標 → 移動
        FEngraveExpr E;
        const int32 Near = E.Add(Nm(TEXT("nearest_enemy")));
        const int32 Mv = E.Add(Nm(TEXT("move_to_entity")));
        E.SetChild(Mv, Nm(TEXT("entity")), Near);
        E.Root = Mv;
        TArray<FInstruction> Steps; TArray<FEngraveIssue> Issues;
        TestTrue(TEXT("移動降階成功"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
        TestEqual(TEXT("3 個指令"), Steps.Num(), 3);
        if (Steps.Num() == 3)
            TestTrue(TEXT("順序：取最近、取座標、移動"),
                Steps[0].OpCode == EOpCode::EntityNearest && Steps[1].OpCode == EOpCode::VecFromEntityVar && Steps[2].OpCode == EOpCode::MoveSelfTo);
    }
    return true;
}

// ── 修飾刻印：合併刻印換回舊編號、已移除的刻印被拒 ─────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNodeContentTest_Modifiers,
    "AbilitySystem.NodeContent.Modifiers",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNodeContentTest_Modifiers::RunTest(const FString&)
{
    FName Id; FString Err;
    TestTrue(TEXT("傷害增幅"), FNodeContentLowering::ResolveModifier(Mod(TEXT("white_dmg"), 1), Id, Err) && Id == Nm(TEXT("white_dmg")));
    TestTrue(TEXT("附加異常狀態 Stun → red_stun"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 1, TEXT("Stun")), Id, Err) && Id == Nm(TEXT("red_stun")));
    TestTrue(TEXT("附加異常狀態 Frozen → orange_freeze"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 1, TEXT("Frozen")), Id, Err) && Id == Nm(TEXT("orange_freeze")));
    TestTrue(TEXT("附加元素 fire → elem_fire"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_element"), 1, TEXT("fire")), Id, Err) && Id == Nm(TEXT("elem_fire")));
    TestTrue(TEXT("附加法則 time → law_time"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_law"), 1, TEXT("time")), Id, Err) && Id == Nm(TEXT("law_time")));
    TestFalse(TEXT("狀態不在選單"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 1, TEXT("Nope")), Id, Err));
    TestFalse(TEXT("條件觸發已移除"), FNodeContentLowering::ResolveModifier(Mod(TEXT("blue_condition_trigger"), 1), Id, Err));
    TestFalse(TEXT("性質改造已移除"), FNodeContentLowering::ResolveModifier(Mod(TEXT("orange_prop_change"), 1), Id, Err));
    TestFalse(TEXT("使用條件改為結構圖騰"), FNodeContentLowering::ResolveModifier(Mod(TEXT("yellow_use_condition"), 1), Id, Err));
    TestFalse(TEXT("選擇型效果改為結構圖騰"), FNodeContentLowering::ResolveModifier(Mod(TEXT("purple_discover"), 1), Id, Err));
    TestFalse(TEXT("動作刻印不能當修飾"), FNodeContentLowering::ResolveModifier(Mod(TEXT("act_area_fan"), 1), Id, Err));
    TestFalse(TEXT("不存在"), FNodeContentLowering::ResolveModifier(Mod(TEXT("nope"), 1), Id, Err));

    // 選單裡每一個選項都要能換成存在的舊刻印
    for (const FName& S : FNodeContentLowering::StatusOptions())
        TestTrue(*FString::Printf(TEXT("狀態 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 1, *S.ToString()), Id, Err));
    for (const FName& S : FNodeContentLowering::ElementOptions())
        TestTrue(*FString::Printf(TEXT("元素 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_element"), 1, *S.ToString()), Id, Err));
    for (const FName& S : FNodeContentLowering::LawOptions())
        TestTrue(*FString::Printf(TEXT("法則 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_law"), 1, *S.ToString()), Id, Err));
    return true;
}

// ── 整張圖：執行節點的內容 → 積木樹 ───────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNodeContentTest_LowerExecute,
    "AbilitySystem.NodeContent.LowerExecute",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNodeContentTest_LowerExecute::RunTest(const FString&)
{
    FSpellGraph G; FSpellGraphContents C;
    FActionEntry Legacy = LegacyAction(TEXT("act_area_fan"));
    Legacy.Mods.Add(Mod(TEXT("white_dmg"), 3));
    Legacy.Mods.Add(Mod(TEXT("attach_status"), 2, TEXT("Stun")));
    MakeExec(G, C, { SetVarAction(TEXT("a"), 1.f), Legacy });

    FLowerResult R = FNodeContentLowering::LowerEntry(G, C);
    TestTrue(TEXT("沒有問題"), R.Ok() && R.Issues.Num() == 0);
    // SetVar、Totem、Engraving(act_area_fan)、Engraving(white_dmg)、Engraving(red_stun)
    TestEqual(TEXT("5 個積木"), R.Blocks.Num(), 5);
    if (R.Blocks.Num() == 5)
    {
        TestTrue(TEXT("SetVar"), R.Blocks[0]->Type == EBlockType::SetVar);
        TestTrue(TEXT("Totem"), R.Blocks[1]->Type == EBlockType::Totem);
        const FInstancedStruct* TS = R.Blocks[1]->Params.Find(Nm(TEXT("args")));
        const FTotemBlockArgs* TA = TS ? TS->GetPtr<FTotemBlockArgs>() : nullptr;
        TestTrue(TEXT("圖騰是扇形衝擊"), TA && TA->TotemId == Nm(TEXT("area_fan")));
        for (int32 i = 2; i < 5; ++i) TestTrue(TEXT("刻印積木"), R.Blocks[i]->Type == EBlockType::Engraving);
        const FInstancedStruct* ES = R.Blocks[4]->Params.Find(Nm(TEXT("args")));
        const FEngravingBlockArgs* EA = ES ? ES->GetPtr<FEngravingBlockArgs>() : nullptr;
        TestTrue(TEXT("最後一個是 red_stun、2 點"), EA && EA->EngraveId == Nm(TEXT("red_stun")) && EA->Points == 2.f);
    }

    // 有問題的動作整個不輸出，其他動作照常
    FSpellGraph G2; FSpellGraphContents C2;
    FActionEntry BadAct = LegacyAction(TEXT("act_area_fan"));
    BadAct.Mods.Add(Mod(TEXT("blue_condition_trigger"), 1));
    MakeExec(G2, C2, { SetVarAction(TEXT("a"), 1.f), BadAct, LegacyAction(TEXT("act_nope")) });
    FLowerResult R2 = FNodeContentLowering::LowerEntry(G2, C2);
    TestFalse(TEXT("有錯誤"), R2.Ok());
    TestTrue(TEXT("是 BadParameter"), HasBadParam(R2.Issues));
    TestEqual(TEXT("兩個壞動作被丟掉，只剩設定變數"), R2.Blocks.Num(), 1);
    return true;
}

// ── 條件、次數：由刻印提供 ────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNodeContentTest_CondAndCount,
    "AbilitySystem.NodeContent.CondAndCount",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNodeContentTest_CondAndCount::RunTest(const FString&)
{
    {   // 如果：條件刻印（hp < 50）
        FSpellGraph G; FSpellGraphContents C;
        const int32 E = G.AddEnergy();
        const int32 If = G.AddStructure(EStructureKind::If);
        const int32 X = G.AddStructure(EStructureKind::Execute);
        G.Connect(E, Out(), If); G.Connect(If, Then(), X);
        C.FindOrAdd(X).Actions.Add(SetVarAction(TEXT("a"), 1.f));

        FLowerResult R0 = FNodeContentLowering::LowerEntry(G, C);
        TestTrue(TEXT("沒放條件：BadParameter"), HasBadParam(R0.Issues));

        FEngraveExpr& Cond = C.FindOrAdd(If).Cond;
        const int32 Hp = Cond.Add(Nm(TEXT("player_stat"))); Cond.SetText(Hp, Nm(TEXT("stat")), Nm(TEXT("hp")));
        const int32 Cmp = Cond.Add(Nm(TEXT("cmp")));
        Cond.SetChild(Cmp, Nm(TEXT("left")), Hp); Cond.SetText(Cmp, Nm(TEXT("op")), Nm(TEXT("<"))); Cond.SetNumber(Cmp, Nm(TEXT("right")), 50.f);
        Cond.Root = Cmp;
        FLowerResult R = FNodeContentLowering::LowerEntry(G, C);
        TestTrue(TEXT("放了條件：沒問題"), R.Ok());
        TestTrue(TEXT("輸出一個 If，帶條件運算式"),
            R.Blocks.Num() == 1 && R.Blocks[0]->Type == EBlockType::If && R.Blocks[0]->Params.Contains(Nm(TEXT("condExpr"))));
    }
    {   // 重複：次數來自變數；需要計算的次數被拒絕
        FSpellGraph G; FSpellGraphContents C;
        const int32 E = G.AddEnergy();
        const int32 Rp = G.AddStructure(EStructureKind::Repeat);
        const int32 X = G.AddStructure(EStructureKind::Execute);
        G.Connect(E, Out(), Rp); G.Connect(Rp, Body(), X);
        C.FindOrAdd(X).Actions.Add(SetVarAction(TEXT("a"), 1.f));
        FEngraveExpr& Cnt = C.FindOrAdd(Rp).Count;
        Cnt.Root = Cnt.Add(Nm(TEXT("var"))); Cnt.SetText(Cnt.Root, Nm(TEXT("name")), Nm(TEXT("n")));
        FLowerResult R = FNodeContentLowering::LowerEntry(G, C);
        TestTrue(TEXT("變數次數：沒問題"), R.Ok());
        const FInstancedStruct* IS = R.Blocks.Num() == 1 ? R.Blocks[0]->Params.Find(Nm(TEXT("args"))) : nullptr;
        const FRepeatPushArgs* RA = IS ? IS->GetPtr<FRepeatPushArgs>() : nullptr;
        TestTrue(TEXT("次數指向變數 n"), RA && RA->Count.Var == Nm(TEXT("n")));

        FEngraveExpr& Cnt2 = C.FindOrAdd(Rp).Count;
        Cnt2 = FEngraveExpr();
        const int32 Hp = Cnt2.Add(Nm(TEXT("player_stat"))); Cnt2.SetText(Hp, Nm(TEXT("stat")), Nm(TEXT("hp")));
        Cnt2.Root = Hp;
        FLowerResult R2 = FNodeContentLowering::LowerEntry(G, C);
        TestTrue(TEXT("需要先計算的次數：BadParameter"), HasBadParam(R2.Issues));
    }
    {   // 數字運算的次數也需要先計算
        FSpellGraph G; FSpellGraphContents C;
        const int32 E = G.AddEnergy();
        const int32 Rp = G.AddStructure(EStructureKind::Repeat);
        const int32 X = G.AddStructure(EStructureKind::Execute);
        G.Connect(E, Out(), Rp); G.Connect(Rp, Body(), X);
        C.FindOrAdd(X).Actions.Add(SetVarAction(TEXT("a"), 1.f));
        FEngraveExpr& Cnt = C.FindOrAdd(Rp).Count;
        Cnt.Root = Cnt.Add(Nm(TEXT("math")));
        Cnt.SetNumber(Cnt.Root, Nm(TEXT("a")), 2.f); Cnt.SetText(Cnt.Root, Nm(TEXT("op")), Nm(TEXT("*"))); Cnt.SetNumber(Cnt.Root, Nm(TEXT("b")), 2.f);
        FLowerResult R = FNodeContentLowering::LowerEntry(G, C);
        TestTrue(TEXT("數字運算要先計算：不接受"), HasBadParam(R.Issues));
    }
    return true;
}

// ── 能力點：與舊資料庫一致 ────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNodeContentTest_Points,
    "AbilitySystem.NodeContent.Points",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNodeContentTest_Points::RunTest(const FString&)
{
    const FEngraveData* Dmg = FTotemLibrary::FindEngraving(Nm(TEXT("white_dmg")));
    const FTotemData*   Fan = FTotemLibrary::FindTotem(Nm(TEXT("area_fan")));
    const FEngraveData* Cost = FTotemLibrary::FindEngraving(Nm(TEXT("yellow_hp_cost")));
    if (!Dmg || !Fan || !Cost) { AddError(TEXT("缺少舊資料庫條目")); return false; }

    FActionEntry A = LegacyAction(TEXT("act_area_fan"));
    A.Mods.Add(Mod(TEXT("white_dmg"), 3));
    const int32 Expected = Fan->BaseAbilityPointCost + (Dmg->BaseCost + 3);
    TestEqual(TEXT("扇形衝擊＋傷害增幅 3 點"), FNodeContentLowering::ActionPoints(A), Expected);

    // 限制型：點數為負（回收）
    FActionEntry B = LegacyAction(TEXT("act_area_fan"));
    B.Mods.Add(Mod(TEXT("yellow_hp_cost"), 2));
    TestEqual(TEXT("限制型刻印回收點數"), FNodeContentLowering::ActionPoints(B), Fan->BaseAbilityPointCost - (Cost->BaseCost + 2));

    // 合併刻印的點數與舊編號一致
    FActionEntry C1 = LegacyAction(TEXT("act_area_fan"));
    C1.Mods.Add(Mod(TEXT("attach_status"), 2, TEXT("Stun")));
    FActionEntry C2 = LegacyAction(TEXT("act_area_fan"));
    C2.Mods.Add(Mod(TEXT("red_stun"), 2));
    TestEqual(TEXT("附加異常狀態 Stun ＝ 舊 red_stun"), FNodeContentLowering::ActionPoints(C1), FNodeContentLowering::ActionPoints(C2));

    // 新動作刻印本批 0 點
    TestEqual(TEXT("新動作刻印 0 點"), FNodeContentLowering::ActionPoints(SetVarAction(TEXT("a"), 1.f)), 0);

    FSpellGraphContents Cs;
    Cs.FindOrAdd(1).Actions = { A, B };
    TestEqual(TEXT("總點數是各動作相加"), FNodeContentLowering::TotalPoints(Cs),
        FNodeContentLowering::ActionPoints(A) + FNodeContentLowering::ActionPoints(B));
    return true;
}

// ── 端到端：刻印內容 → 積木樹 → 指令 → 執行 ───────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNodeContentTest_EndToEnd,
    "AbilitySystem.NodeContent.EndToEnd",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNodeContentTest_EndToEnd::RunTest(const FString&)
{
    // 如果 hp < 50 → 設 out = 3 * 4
    FSpellGraph G; FSpellGraphContents C;
    const int32 E = G.AddEnergy();
    const int32 If = G.AddStructure(EStructureKind::If);
    const int32 X = G.AddStructure(EStructureKind::Execute);
    G.Connect(E, Out(), If); G.Connect(If, Then(), X);

    FEngraveExpr& Cond = C.FindOrAdd(If).Cond;
    const int32 Hp = Cond.Add(Nm(TEXT("player_stat"))); Cond.SetText(Hp, Nm(TEXT("stat")), Nm(TEXT("hp")));
    const int32 Cmp = Cond.Add(Nm(TEXT("cmp")));
    Cond.SetChild(Cmp, Nm(TEXT("left")), Hp); Cond.SetText(Cmp, Nm(TEXT("op")), Nm(TEXT("<"))); Cond.SetNumber(Cmp, Nm(TEXT("right")), 50.f);
    Cond.Root = Cmp;

    FActionEntry A;
    const int32 Mul = A.Expr.Add(Nm(TEXT("math")));
    A.Expr.SetNumber(Mul, Nm(TEXT("a")), 3.f); A.Expr.SetText(Mul, Nm(TEXT("op")), Nm(TEXT("*"))); A.Expr.SetNumber(Mul, Nm(TEXT("b")), 4.f);
    const int32 Set = A.Expr.Add(Nm(TEXT("set_var")));
    A.Expr.SetText(Set, Nm(TEXT("name")), Nm(TEXT("out"))); A.Expr.SetChild(Set, Nm(TEXT("value")), Mul);
    A.Expr.Root = Set;
    C.FindOrAdd(X).Actions.Add(A);

    FLowerResult R = FNodeContentLowering::LowerEntry(G, C);
    if (!R.Ok()) { AddError(TEXT("降階失敗")); return false; }
    const TArray<FInstruction> Code = FSpellCompiler::Compile(R.Blocks);

    auto Run = [&](float HpVal)
    {
        FExecutionContext Ctx(Code);
        Ctx.PlayerStatsQuery = [HpVal](FName Stat) -> float { return Stat == FName(TEXT("hp")) ? HpVal : 0.f; };
        FExecutionLoop Loop;
        for (int32 i = 0; i < 5; ++i) { Loop.ResetTick(); Loop.Step(Ctx, 0.016f); }
        return Ctx.InstanceVars.FindRef(FName(TEXT("out")));
    };
    TestEqual(TEXT("hp=30 → 條件成立 → out = 12"), (int32)Run(30.f), 12);
    TestEqual(TEXT("hp=80 → 條件不成立 → out 沒被設定"), (int32)Run(80.f), 0);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
