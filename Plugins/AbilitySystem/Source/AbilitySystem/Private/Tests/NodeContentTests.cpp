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
    FName NcNm(const TCHAR* S) { return FName(S); }

    // set_var(name, value 為字面數字)
    FActionEntry SetVarAction(const TCHAR* Name, float Value)
    {
        FActionEntry A;
        const int32 I = A.Expr.Add(NcNm(TEXT("set_var")));
        A.Expr.SetText(I, NcNm(TEXT("name")), NcNm(Name));
        A.Expr.SetNumber(I, NcNm(TEXT("value")), Value);
        A.Expr.Root = I;
        return A;
    }

    FActionEntry LegacyAction(const TCHAR* ActId)
    {
        FActionEntry A; A.LegacyActionId = NcNm(ActId);
        return A;
    }

    FModifierEntry Mod(const TCHAR* Id, float Points, const TCHAR* Option = TEXT(""))
    {
        FModifierEntry M; M.Id = NcNm(Id); M.Points = Points; M.Option = NcNm(Option);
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
    // 設定變數、等待是流程角色；移動到實體是動作；比較是值
    TestTrue(TEXT("設定變數是流程"), FEngraveRegistry::Find(NcNm(TEXT("set_var")))->Role == EEngraveRole::Flow);
    TestTrue(TEXT("等待是流程"), FEngraveRegistry::Find(NcNm(TEXT("wait")))->Role == EEngraveRole::Flow);
    TestTrue(TEXT("移動到實體是動作"), FEngraveRegistry::Find(NcNm(TEXT("move_to_entity")))->Role == EEngraveRole::Action);
    TestTrue(TEXT("比較是值"), FEngraveRegistry::Find(NcNm(TEXT("cmp")))->Role == EEngraveRole::Value);

    FActionEntry A = SetVarAction(TEXT("x"), 1.f);
    TestEqual(TEXT("合法的動作沒有問題"), FEngraveValidator::ValidateAction(A.Expr).Num(), 0);

    // 值刻印不能當動作的根
    FEngraveExpr V; V.Root = V.Add(NcNm(TEXT("took_damage")));
    TestTrue(TEXT("條件刻印當動作根：不合法"), FEngraveValidator::ValidateAction(V).Num() > 0);

    // 動作刻印不能放進數值插槽，也不能當條件／數值樹的根
    FEngraveExpr E;
    const int32 Act = E.Add(NcNm(TEXT("terminate")));
    const int32 M = E.Add(NcNm(TEXT("math")));
    E.SetChild(M, NcNm(TEXT("a")), Act);
    E.Root = M;
    TestTrue(TEXT("動作塞進數值插槽：不合法"), FEngraveValidator::Validate(E, ESlotType::Number).Num() > 0);
    FEngraveExpr R; R.Root = R.Add(NcNm(TEXT("terminate")));
    TestTrue(TEXT("動作當數值根：不合法"), FEngraveValidator::Validate(R, ESlotType::Number).Num() > 0);

    // 缺文字插槽
    FEngraveExpr B; B.Root = B.Add(NcNm(TEXT("broadcast")));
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
        const int32 Hp = E.Add(NcNm(TEXT("player_stat"))); E.SetText(Hp, NcNm(TEXT("stat")), NcNm(TEXT("hp")));
        const int32 Add = E.Add(NcNm(TEXT("math")));
        E.SetChild(Add, NcNm(TEXT("a")), Hp); E.SetText(Add, NcNm(TEXT("op")), NcNm(TEXT("+"))); E.SetNumber(Add, NcNm(TEXT("b")), 10.f);
        const int32 Set = E.Add(NcNm(TEXT("set_var")));
        E.SetText(Set, NcNm(TEXT("name")), NcNm(TEXT("out"))); E.SetChild(Set, NcNm(TEXT("value")), Add);
        E.Root = Set;
        TArray<FInstruction> Steps; TArray<FEngraveIssue> Issues;
        TestTrue(TEXT("降階成功"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
        TestEqual(TEXT("3 個指令"), Steps.Num(), 3);
        if (Steps.Num() == 3)
        {
            TestTrue(TEXT("最後是 SetVar"), Steps[2].OpCode == EOpCode::SetVar);
            const FSetVarArgs* A = Steps[2].Payload.GetPtr<FSetVarArgs>();
            TestTrue(TEXT("寫入 out、值取自運算結果變數"), A && A->VarName == NcNm(TEXT("out")) && !A->Value.Var.IsNone());
        }
    }
    {   // 施加狀態：等級放刻印樹會被拒絕；target 選單
        FEngraveExpr E;
        const int32 S = E.Add(NcNm(TEXT("apply_status")));
        E.SetText(S, NcNm(TEXT("status")), NcNm(TEXT("Burn"))); E.SetText(S, NcNm(TEXT("target")), NcNm(TEXT("current"))); E.SetNumber(S, NcNm(TEXT("level")), 3.f);
        E.Root = S;
        TArray<FInstruction> Steps; TArray<FEngraveIssue> Issues;
        TestTrue(TEXT("施加狀態降階成功"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
        const FApplyGasEffectArgs* A = Steps.Num() == 1 ? Steps[0].Payload.GetPtr<FApplyGasEffectArgs>() : nullptr;
        TestTrue(TEXT("Burn、等級 3、對目前實體"), A && A->StatusTagLeaf == NcNm(TEXT("Burn")) && A->Level == 3.f && !A->bSelf);

        const int32 Lv = E.Add(NcNm(TEXT("player_stat")));
        E.SetText(Lv, NcNm(TEXT("stat")), NcNm(TEXT("hp")));
        E.SetChild(S, NcNm(TEXT("level")), Lv);
        Steps.Reset();
        TestFalse(TEXT("等級放刻印樹：拒絕"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
    }
    {   // 移動到最近的敵人：讀實體 → 取座標 → 移動
        FEngraveExpr E;
        const int32 Near = E.Add(NcNm(TEXT("nearest_enemy")));
        const int32 Mv = E.Add(NcNm(TEXT("move_to_entity")));
        E.SetChild(Mv, NcNm(TEXT("entity")), Near);
        E.Root = Mv;
        TArray<FInstruction> Steps; TArray<FEngraveIssue> Issues;
        TestTrue(TEXT("移動降階成功"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
        TestEqual(TEXT("3 個指令"), Steps.Num(), 3);
        if (Steps.Num() == 3)
            TestTrue(TEXT("順序：取最近、取座標、移動"),
                Steps[0].OpCode == EOpCode::EntityNearest && Steps[1].OpCode == EOpCode::VecFromEntityVar && Steps[2].OpCode == EOpCode::MoveSelfTo);
    }
    {   // 瞬移到座標：座標(自己的 hp, 0, 5) + 最近敵人的位置 → 取 hp、組座標、取實體、取座標、相加、瞬移
        FEngraveExpr E;
        const int32 Hp = E.Add(NcNm(TEXT("player_stat"))); E.SetText(Hp, NcNm(TEXT("stat")), NcNm(TEXT("hp")));
        const int32 Co = E.Add(NcNm(TEXT("coord")));
        E.SetChild(Co, NcNm(TEXT("x")), Hp); E.SetNumber(Co, NcNm(TEXT("y")), 0.f); E.SetNumber(Co, NcNm(TEXT("z")), 5.f);
        const int32 Near = E.Add(NcNm(TEXT("nearest_enemy")));
        const int32 Pos = E.Add(NcNm(TEXT("entity_pos"))); E.SetChild(Pos, NcNm(TEXT("entity")), Near);
        const int32 Sum = E.Add(NcNm(TEXT("vec_op")));
        E.SetChild(Sum, NcNm(TEXT("a")), Co); E.SetText(Sum, NcNm(TEXT("op")), NcNm(TEXT("+"))); E.SetChild(Sum, NcNm(TEXT("b")), Pos);
        const int32 Tp = E.Add(NcNm(TEXT("teleport_to"))); E.SetChild(Tp, NcNm(TEXT("dest")), Sum);
        E.Root = Tp;
        TArray<FInstruction> Steps; TArray<FEngraveIssue> Issues;
        TestTrue(TEXT("瞬移到座標降階成功"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
        TestEqual(TEXT("6 個指令"), Steps.Num(), 6);
        if (Steps.Num() == 6)
        {
            TestTrue(TEXT("順序：讀 hp、組座標、取最近、取位置、相加、瞬移"),
                Steps[0].OpCode == EOpCode::ReadPlayerStat && Steps[1].OpCode == EOpCode::VecMake && Steps[2].OpCode == EOpCode::EntityNearest
                && Steps[3].OpCode == EOpCode::VecFromEntityVar && Steps[4].OpCode == EOpCode::VecAdd && Steps[5].OpCode == EOpCode::MoveSelfTo);
            const FVecBinopArgs* B = Steps[4].Payload.GetPtr<FVecBinopArgs>();
            const FMoveSelfToArgs* M = Steps[5].Payload.GetPtr<FMoveSelfToArgs>();
            TestTrue(TEXT("瞬移用的是相加的結果"), B && M && M->Vec == B->Result && !B->VecA.IsNone() && !B->VecB.IsNone());
        }
        // 目的地沒放座標：驗證不過
        FEngraveExpr E2; const int32 T2 = E2.Add(NcNm(TEXT("teleport_to"))); E2.Root = T2;
        TestFalse(TEXT("目的地空著：拒絕"), FEngraveLowering::LowerAction(E2, TEXT("t"), Steps, Issues));
        // 目的地放數值：型別不符
        FEngraveExpr E3; const int32 T3 = E3.Add(NcNm(TEXT("teleport_to"))); const int32 H3 = E3.Add(NcNm(TEXT("player_stat")));
        E3.SetChild(T3, NcNm(TEXT("dest")), H3); E3.Root = T3;
        TestFalse(TEXT("目的地放數值：拒絕"), FEngraveLowering::LowerAction(E3, TEXT("t"), Steps, Issues));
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
    TestTrue(TEXT("傷害增幅"), FNodeContentLowering::ResolveModifier(Mod(TEXT("white_dmg"), 1), Id, Err) && Id == NcNm(TEXT("white_dmg")));
    TestTrue(TEXT("附加異常狀態 Stun → red_stun"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 1, TEXT("Stun")), Id, Err) && Id == NcNm(TEXT("red_stun")));
    TestTrue(TEXT("附加異常狀態 Frozen → orange_freeze"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 1, TEXT("Frozen")), Id, Err) && Id == NcNm(TEXT("orange_freeze")));
    TestTrue(TEXT("附加元素 fire → elem_fire"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_element"), 1, TEXT("fire")), Id, Err) && Id == NcNm(TEXT("elem_fire")));
    TestTrue(TEXT("附加法則 time → law_time"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_law"), 1, TEXT("time")), Id, Err) && Id == NcNm(TEXT("law_time")));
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

    // 2026-12-27 白色傷害刻印的選單：每個選項都要換成存在的刻印；不在選單內或沒選單值要失敗
    for (const FName& S : FNodeContentLowering::IgnoreDefOptions())
        TestTrue(*FString::Printf(TEXT("無視防禦 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("white_ignore_def"), 1, *S.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id));
    for (const FName& S : FNodeContentLowering::IgnoreResOptions())
        TestTrue(*FString::Printf(TEXT("無視抗性 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("white_ignore_res"), 1, *S.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id));
    for (const FName& S : FNodeContentLowering::ChainPowerOptions())
        TestTrue(*FString::Printf(TEXT("連續傷害強度 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("white_chain_power"), 1, *S.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id));
    for (const FName& S : FNodeContentLowering::RedDotDurationOptions())
        TestTrue(*FString::Printf(TEXT("持續傷害 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("red_dot"), 1, *S.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id));
    for (const FName& S : FNodeContentLowering::RedDotRateOptions())
        TestTrue(*FString::Printf(TEXT("持續傷害頻率 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("red_dot_rate"), 1, *S.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id));
    for (const FName& S : FNodeContentLowering::SkillTransferOptions())
        TestTrue(*FString::Printf(TEXT("技能 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("red_skill"), 10, *S.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id));
    for (const FName& S : FNodeContentLowering::NegativeCostOptions())
        TestTrue(*FString::Printf(TEXT("負面代價 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("yellow_negative_cost"), 3, *S.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id));
    TestTrue(TEXT("負面代價選單與異常狀態數量一致"), FNodeContentLowering::NegativeCostOptions().Num() == FTotemLibrary::NegativeCostStatuses().Num());
    TestFalse(TEXT("舊能力奪取編號已不能直接用"), FNodeContentLowering::ResolveModifier(Mod(TEXT("red_ability_steal"), 1), Id, Err));
    for (const FName& S : FTotemLibrary::ChantModeOptions())
        TestTrue(*FString::Printf(TEXT("詠唱 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("yellow_chant"), 1, *S.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id));
    TestFalse(TEXT("能力封印已移除"), FNodeContentLowering::ResolveModifier(Mod(TEXT("red_ability_seal"), 1), Id, Err));
    // 2026-12-28：回復合成一個多參數刻印 green_heal（模式、種類、數量＝點數、持續秒數、頻率）
    {
        const FEngraveParamSet* PS = FEngraveParams::Find(TEXT("green_heal"));
        TestTrue(TEXT("回復有宣告參數"), PS != nullptr);
        if (PS)
        {
            TestEqual(TEXT("回復種類九項"), PS->FindDef(TEXT("kind")) ? PS->FindDef(TEXT("kind"))->Options.Num() : 0, 9);
            TMap<FName, FString> P;
            TestTrue(TEXT("預設是單次回復"), FEngraveParams::GetMenu(*PS, P, TEXT("mode")) == FName(TEXT("once")));
            TestEqual(TEXT("單次：額外成本 0"), FEngraveParams::ExtraCost(TEXT("green_heal"), P), 0);
            const FEngraveParamDef* Dur = PS->FindDef(TEXT("duration"));
            TestTrue(TEXT("單次時持續秒數不生效"), Dur && !FEngraveParams::IsActive(*PS, *Dur, P));
            P.Add(TEXT("mode"), TEXT("hot"));
            TestTrue(TEXT("持續時持續秒數生效"), Dur && FEngraveParams::IsActive(*PS, *Dur, P));
            TestEqual(TEXT("持續：額外成本 3"), FEngraveParams::ExtraCost(TEXT("green_heal"), P), 3);
            TestTrue(TEXT("預設持續 5 秒"), FMath::IsNearlyEqual(FEngraveParams::GetNumber(*PS, P, TEXT("duration")), 5.f));
            P.Add(TEXT("duration"), TEXT("999"));
            TestTrue(TEXT("持續秒數超過 60 夾在 60"), FMath::IsNearlyEqual(FEngraveParams::GetNumber(*PS, P, TEXT("duration")), 60.f));
            FString VErr;
            TestFalse(TEXT("持續秒數超過範圍：驗證失敗"), FEngraveParams::Validate(TEXT("green_heal"), P, 10.f, VErr));
            P.Add(TEXT("duration"), TEXT("8"));
            P.Add(TEXT("kind"), TEXT("nope"));
            TestFalse(TEXT("種類不在選單：驗證失敗"), FEngraveParams::Validate(TEXT("green_heal"), P, 10.f, VErr));
            P.Add(TEXT("kind"), TEXT("lost_hp"));
            TestTrue(TEXT("合法的持續回復：驗證通過"), FEngraveParams::Validate(TEXT("green_heal"), P, 10.f, VErr));
            FModifierEntry HM = Mod(TEXT("green_heal"), 10.f); HM.Params = P;
            TestTrue(TEXT("回復可解析"), FNodeContentLowering::ResolveModifier(HM, Id, Err) && Id == FName(TEXT("green_heal")));
            FEngraveData HD = *FTotemLibrary::FindEngraving(TEXT("green_heal")); HD.Points = 10; HD.Params = P;
            TestEqual(TEXT("持續回復 10 點的能力點＝基礎 2＋點數 10＋額外 3"), HD.TotalAbilityPointCost(), 15);
            HD.Params.Empty();
            TestEqual(TEXT("單次回復 10 點＝2＋10"), HD.TotalAbilityPointCost(), 12);
        }
        TestFalse(TEXT("持續回復舊編號已不能用"), FNodeContentLowering::ResolveModifier(Mod(TEXT("green_hot"), 1.f), Id, Err));
    }
    TestFalse(TEXT("效果劫奪已移除"), FNodeContentLowering::ResolveModifier(Mod(TEXT("red_effect_steal"), 1), Id, Err));
    TestFalse(TEXT("舊回復效果已移除"), FNodeContentLowering::ResolveModifier(Mod(TEXT("green_heal"), 1), Id, Err));
    TestTrue(TEXT("打斷／反彈／追蹤"), FNodeContentLowering::ResolveModifier(Mod(TEXT("red_combo_break"), 1), Id, Err)
        && FNodeContentLowering::ResolveModifier(Mod(TEXT("green_reflect"), 2), Id, Err) && FNodeContentLowering::ResolveModifier(Mod(TEXT("green_tracking"), 2), Id, Err));
    if (const FEngraveData* R = FTotemLibrary::FindEngraving(TEXT("green_reflect"))) TestTrue(TEXT("反彈歸投射物修飾"), R->Color == EEngraveColor::Projectile);
    if (const FEngraveData* T = FTotemLibrary::FindEngraving(TEXT("green_tracking"))) TestTrue(TEXT("追蹤歸投射物修飾"), T->Color == EEngraveColor::Projectile);
    for (const FName& S : FNodeContentLowering::DotIntervalOptions())
        TestTrue(*FString::Printf(TEXT("持續傷害 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("white_chain"), 1, *S.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id));
    TestTrue(TEXT("無視抗性：火 → white_ignore_res_fire"), FNodeContentLowering::ResolveModifier(Mod(TEXT("white_ignore_res"), 1, TEXT("fire")), Id, Err) && Id == FName(TEXT("white_ignore_res_fire")));
    TestFalse(TEXT("無視防禦沒選單值"), FNodeContentLowering::ResolveModifier(Mod(TEXT("white_ignore_def"), 1), Id, Err));
    TestFalse(TEXT("持續傷害選單值不在選單內"), FNodeContentLowering::ResolveModifier(Mod(TEXT("white_chain"), 1, TEXT("i99")), Id, Err));
    TestTrue(TEXT("真實傷害／多段攻擊／固定傷害存在"), FTotemLibrary::FindEngraving(TEXT("white_true")) && FTotemLibrary::FindEngraving(TEXT("white_segments")) && FTotemLibrary::FindEngraving(TEXT("white_fixed")));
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
        const FInstancedStruct* TS = R.Blocks[1]->Params.Find(NcNm(TEXT("args")));
        const FTotemBlockArgs* TA = TS ? TS->GetPtr<FTotemBlockArgs>() : nullptr;
        TestTrue(TEXT("圖騰是扇形衝擊"), TA && TA->TotemId == NcNm(TEXT("area_fan")));
        for (int32 i = 2; i < 5; ++i) TestTrue(TEXT("刻印積木"), R.Blocks[i]->Type == EBlockType::Engraving);
        const FInstancedStruct* ES = R.Blocks[4]->Params.Find(NcNm(TEXT("args")));
        const FEngravingBlockArgs* EA = ES ? ES->GetPtr<FEngravingBlockArgs>() : nullptr;
        TestTrue(TEXT("最後一個是 red_stun、2 點"), EA && EA->EngraveId == NcNm(TEXT("red_stun")) && EA->Points == 2.f);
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
        const int32 Hp = Cond.Add(NcNm(TEXT("player_stat"))); Cond.SetText(Hp, NcNm(TEXT("stat")), NcNm(TEXT("hp")));
        const int32 Cmp = Cond.Add(NcNm(TEXT("cmp")));
        Cond.SetChild(Cmp, NcNm(TEXT("left")), Hp); Cond.SetText(Cmp, NcNm(TEXT("op")), NcNm(TEXT("<"))); Cond.SetNumber(Cmp, NcNm(TEXT("right")), 50.f);
        Cond.Root = Cmp;
        FLowerResult R = FNodeContentLowering::LowerEntry(G, C);
        TestTrue(TEXT("放了條件：沒問題"), R.Ok());
        TestTrue(TEXT("輸出一個 If，帶條件運算式"),
            R.Blocks.Num() == 1 && R.Blocks[0]->Type == EBlockType::If && R.Blocks[0]->Params.Contains(NcNm(TEXT("condExpr"))));
    }
    {   // 重複：次數來自變數；需要計算的次數被拒絕
        FSpellGraph G; FSpellGraphContents C;
        const int32 E = G.AddEnergy();
        const int32 Rp = G.AddStructure(EStructureKind::Repeat);
        const int32 X = G.AddStructure(EStructureKind::Execute);
        G.Connect(E, Out(), Rp); G.Connect(Rp, Body(), X);
        C.FindOrAdd(X).Actions.Add(SetVarAction(TEXT("a"), 1.f));
        FEngraveExpr& Cnt = C.FindOrAdd(Rp).Count;
        Cnt.Root = Cnt.Add(NcNm(TEXT("var"))); Cnt.SetText(Cnt.Root, NcNm(TEXT("name")), NcNm(TEXT("n")));
        FLowerResult R = FNodeContentLowering::LowerEntry(G, C);
        TestTrue(TEXT("變數次數：沒問題"), R.Ok());
        const FInstancedStruct* IS = R.Blocks.Num() == 1 ? R.Blocks[0]->Params.Find(NcNm(TEXT("args"))) : nullptr;
        const FRepeatPushArgs* RA = IS ? IS->GetPtr<FRepeatPushArgs>() : nullptr;
        TestTrue(TEXT("次數指向變數 n"), RA && RA->Count.Var == NcNm(TEXT("n")));

        FEngraveExpr& Cnt2 = C.FindOrAdd(Rp).Count;
        Cnt2 = FEngraveExpr();
        const int32 Hp = Cnt2.Add(NcNm(TEXT("player_stat"))); Cnt2.SetText(Hp, NcNm(TEXT("stat")), NcNm(TEXT("hp")));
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
        Cnt.Root = Cnt.Add(NcNm(TEXT("math")));
        Cnt.SetNumber(Cnt.Root, NcNm(TEXT("a")), 2.f); Cnt.SetText(Cnt.Root, NcNm(TEXT("op")), NcNm(TEXT("*"))); Cnt.SetNumber(Cnt.Root, NcNm(TEXT("b")), 2.f);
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
    const FEngraveData* Dmg = FTotemLibrary::FindEngraving(NcNm(TEXT("white_dmg")));
    const FTotemData*   Fan = FTotemLibrary::FindTotem(NcNm(TEXT("area_fan")));
    const FEngraveData* Cost = FTotemLibrary::FindEngraving(NcNm(TEXT("yellow_hp_cost")));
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

// ── 能力點只算接得到的節點（使用者決定 2026-12-24） ────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNodeContentTest_ActivePointsOnly,
    "AbilitySystem.NodeContent.ActivePointsOnly",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNodeContentTest_ActivePointsOnly::RunTest(const FString&)
{
    FSpellGraph G;
    const int32 E = G.AddEnergy();
    const int32 Linked = G.AddStructure(EStructureKind::Execute);
    const int32 Loose = G.AddStructure(EStructureKind::Execute);
    TestEqual(TEXT("接上能量的輸出埠"), (int32)G.Connect(E, SpellGraphPorts::Out(), Linked), (int32)EGraphConnectResult::Ok);
    FSpellGraphContents Cs;
    Cs.FindOrAdd(Linked).Actions = { LegacyAction(TEXT("act_area_fan")) };
    Cs.FindOrAdd(Loose).Actions = { LegacyAction(TEXT("act_area_fan")) };
    const int32 One = FNodeContentLowering::ActionPoints(LegacyAction(TEXT("act_area_fan")));
    TestEqual(TEXT("不帶圖的版本加總全部"), FNodeContentLowering::TotalPoints(Cs), One * 2);
    TestEqual(TEXT("帶圖的版本只算接得到的節點"), FNodeContentLowering::TotalPointsActive(G, Cs), One);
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
    const int32 Hp = Cond.Add(NcNm(TEXT("player_stat"))); Cond.SetText(Hp, NcNm(TEXT("stat")), NcNm(TEXT("hp")));
    const int32 Cmp = Cond.Add(NcNm(TEXT("cmp")));
    Cond.SetChild(Cmp, NcNm(TEXT("left")), Hp); Cond.SetText(Cmp, NcNm(TEXT("op")), NcNm(TEXT("<"))); Cond.SetNumber(Cmp, NcNm(TEXT("right")), 50.f);
    Cond.Root = Cmp;

    FActionEntry A;
    const int32 Mul = A.Expr.Add(NcNm(TEXT("math")));
    A.Expr.SetNumber(Mul, NcNm(TEXT("a")), 3.f); A.Expr.SetText(Mul, NcNm(TEXT("op")), NcNm(TEXT("*"))); A.Expr.SetNumber(Mul, NcNm(TEXT("b")), 4.f);
    const int32 Set = A.Expr.Add(NcNm(TEXT("set_var")));
    A.Expr.SetText(Set, NcNm(TEXT("name")), NcNm(TEXT("out"))); A.Expr.SetChild(Set, NcNm(TEXT("value")), Mul);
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

// ── 合併後的動作刻印：選單換了，能力點與 MP 跟著換 ─────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNodeContentTest_MergedActions,
    "AbilitySystem.NodeContent.MergedActions",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNodeContentTest_MergedActions::RunTest(const FString&)
{
    auto Merged = [](const TCHAR* Id, const TCHAR* Opt)
    {
        FActionEntry A; A.MergedId = FName(Id); A.Option = FName(Opt);
        return A;
    };

    // 解析：合併形式 → 舊動作刻印編號
    FName Id; FString Err;
    TestTrue(TEXT("召喚·建築可解析"), FNodeContentLowering::ResolveAction(Merged(TEXT("act_summon"), TEXT("building")), Id, Err));
    TestTrue(TEXT("對應 act_summon_building"), Id == FName(TEXT("act_summon_building")));
    TestTrue(TEXT("範圍·射線可解析"), FNodeContentLowering::ResolveAction(Merged(TEXT("act_area"), TEXT("beam")), Id, Err));
    TestTrue(TEXT("對應 act_area_beam"), Id == FName(TEXT("act_area_beam")));
    TestTrue(TEXT("投射物·實物可解析"), FNodeContentLowering::ResolveAction(Merged(TEXT("act_projectile"), TEXT("physical")), Id, Err));
    TestFalse(TEXT("選單值不在清單內：失敗"), FNodeContentLowering::ResolveAction(Merged(TEXT("act_summon"), TEXT("nope")), Id, Err));
    TestFalse(TEXT("不存在的家族：失敗"), FNodeContentLowering::ResolveAction(Merged(TEXT("act_nope"), TEXT("x")), Id, Err));
    TestTrue(TEXT("舊式編號仍可用"), FNodeContentLowering::ResolveAction(LegacyAction(TEXT("act_dash")), Id, Err));

    // 每個選單項都能解析成存在的動作刻印，而且都有圖騰基礎點
    for (const FName& O : FNodeContentLowering::SummonOptions())
        TestTrue(*FString::Printf(TEXT("召喚 %s 有對應動作刻印"), *O.ToString()),
            FNodeContentLowering::ResolveAction(Merged(TEXT("act_summon"), *O.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id) != nullptr);
    for (const FName& O : FNodeContentLowering::AreaOptions())
        TestTrue(*FString::Printf(TEXT("範圍 %s 有對應動作刻印"), *O.ToString()),
            FNodeContentLowering::ResolveAction(Merged(TEXT("act_area"), *O.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id) != nullptr);
    for (const FName& O : FNodeContentLowering::ProjectileOptions())
        TestTrue(*FString::Printf(TEXT("投射物 %s 有對應動作刻印"), *O.ToString()),
            FNodeContentLowering::ResolveAction(Merged(TEXT("act_projectile"), *O.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id) != nullptr);

    for (const FName& O : FNodeContentLowering::TechniqueOptions())
        TestTrue(*FString::Printf(TEXT("戰技發動 %s 有對應動作刻印"), *O.ToString()),
            FNodeContentLowering::ResolveAction(Merged(TEXT("act_technique"), *O.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id) != nullptr);
    TestTrue(TEXT("打擊（punch）換回舊編號"),
        FNodeContentLowering::ResolveAction(Merged(TEXT("act_technique"), TEXT("punch")), Id, Err) && Id == FName(TEXT("act_technique_punch")));

    // 能力點跟著選單變：與舊式編號相同，且不同選單項不同（召喚精靈 15、召喚建築 22）
    const int32 Minion = FNodeContentLowering::ActionPoints(Merged(TEXT("act_summon"), TEXT("minion")));
    const int32 Building = FNodeContentLowering::ActionPoints(Merged(TEXT("act_summon"), TEXT("building")));
    TestEqual(TEXT("合併形式與舊式編號點數相同"), Minion, FNodeContentLowering::ActionPoints(LegacyAction(TEXT("act_summon_minion"))));
    TestTrue(TEXT("換選單，能力點跟著變"), Minion != Building);

    // MP 跟著選單變（數值由遊戲端登錄；沒登錄＝0）
    TestEqual(TEXT("沒登錄的 MP 是 0"), FNodeContentLowering::ActionMp(Merged(TEXT("act_summon"), TEXT("turret"))), 0.f);
    FNodeContentLowering::RegisterActionMp(NcNm(TEXT("act_summon_minion")), 3.f);
    FNodeContentLowering::RegisterActionMp(NcNm(TEXT("act_summon_building")), 9.f);
    TestEqual(TEXT("召喚精靈 MP"), FNodeContentLowering::ActionMp(Merged(TEXT("act_summon"), TEXT("minion"))), 3.f);
    TestEqual(TEXT("召喚建築 MP"), FNodeContentLowering::ActionMp(Merged(TEXT("act_summon"), TEXT("building"))), 9.f);
    FSpellGraphContents C;
    C.FindOrAdd(1).Actions = { Merged(TEXT("act_summon"), TEXT("minion")), Merged(TEXT("act_summon"), TEXT("building")) };
    TestEqual(TEXT("總 MP＝各動作加總"), FNodeContentLowering::TotalMp(C), 12.f);
    FNodeContentLowering::RegisterActionMp(NcNm(TEXT("act_summon_minion")), 0.f);     // 還原，避免影響其他測試
    FNodeContentLowering::RegisterActionMp(NcNm(TEXT("act_summon_building")), 0.f);

    // 降階：合併形式降成舊的圖騰積木與刻印積木，編號是換算後的舊編號
    FSpellGraph G; FSpellGraphContents GC;
    const int32 X = MakeExec(G, GC, { Merged(TEXT("act_area"), TEXT("fan")) });
    FLowerResult Low = FNodeContentLowering::LowerEntry(G, GC);
    TestTrue(TEXT("降階成功"), Low.Ok());
    if (TestTrue(TEXT("有兩個積木（圖騰＋刻印）"), Low.Blocks.Num() >= 2))
    {
        const FInstancedStruct* IS = Low.Blocks[1]->Params.Find(FName(TEXT("args")));
        const FEngravingBlockArgs* EA = IS ? IS->GetPtr<FEngravingBlockArgs>() : nullptr;
        TestTrue(TEXT("刻印積木是 act_area_fan"), EA && EA->EngraveId == FName(TEXT("act_area_fan")));
    }
    (void)X;

    // 選單值不合法 → BadParameter，該動作不輸出
    FSpellGraph G2; FSpellGraphContents GC2;
    MakeExec(G2, GC2, { Merged(TEXT("act_area"), TEXT("nope")) });
    TestTrue(TEXT("選單值不合法：回報錯誤"), HasBadParam(FNodeContentLowering::LowerEntry(G2, GC2).Issues));
    return true;
}

// ── 〔附加狀態〕：加入霸體、無敵 ───────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNodeContentTest_AttachState,
    "AbilitySystem.NodeContent.AttachState",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNodeContentTest_AttachState::RunTest(const FString&)
{
    TestEqual(TEXT("選單共 11 項（2026-12-28 加入減速）"), FNodeContentLowering::StatusOptions().Num(), 11);
    FName Id; FString Err;
    TestTrue(TEXT("霸體可解析"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 2.f, TEXT("SuperArmor")), Id, Err));
    TestTrue(TEXT("霸體 → green_super_armor"), Id == FName(TEXT("green_super_armor")));
    TestTrue(TEXT("無敵可解析"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 2.f, TEXT("Invincible")), Id, Err));
    TestTrue(TEXT("無敵 → green_invincible"), Id == FName(TEXT("green_invincible")));
    TestFalse(TEXT("不在選單的值：失敗"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 2.f, TEXT("Nope")), Id, Err));
    TestTrue(TEXT("減速 → red_slow"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 3.f, TEXT("Slow")), Id, Err) && Id == FName(TEXT("red_slow")));
    for (const FName& S : FNodeContentLowering::DeclareWindowOptions())
        TestTrue(*FString::Printf(TEXT("宣告窗口 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("blue_declare_window"), 2.f, *S.ToString()), Id, Err) && SkillModify::IsModifyEngraveId(Id));
    for (const FName& S : FNodeContentLowering::ToggleOptions())
        TestTrue(*FString::Printf(TEXT("開關切換 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("blue_toggle"), 1.f, *S.ToString()), Id, Err) && SkillModify::IsModifyEngraveId(Id));
    {
        FEngraveData Short = *FTotemLibrary::FindEngraving(TEXT("blue_declare_window_short")); Short.Points = 4;
        FEngraveData Long  = *FTotemLibrary::FindEngraving(TEXT("blue_declare_window_long"));  Long.Points = 5;
        TestTrue(TEXT("縮短 4 點＝0.3 秒"), FMath::IsNearlyEqual(Short.CalculateEffect(), 0.3f, 0.001f));
        TestTrue(TEXT("拉長 5 點＝1.0 秒，且是返還點數"), FMath::IsNearlyEqual(Long.CalculateEffect(), 1.0f, 0.001f) && Long.TotalAbilityPointCost() < 0);
    }
    for (const TCHAR* RId : { TEXT("blue_chargeable"), TEXT("blue_no_interrupt"), TEXT("blue_quick_cancel"), TEXT("blue_multi_w3"), TEXT("blue_declare_window_short"), TEXT("blue_declare_window_long"), TEXT("blue_toggle_on"), TEXT("blue_toggle_off") })
    {
        const FEngraveData* RD = FTotemLibrary::FindEngraving(RId);
        TestTrue(*FString::Printf(TEXT("%s 是改造類刻印（獨立一類）"), RId), RD && RD->Category == EEngraveCategory::Remodel && SkillModify::IsModifyEngraveId(RD->EngraveId));
    }
    TestFalse(TEXT("舊減速刻印已移除"), FNodeContentLowering::ResolveModifier(Mod(TEXT("orange_slow"), 1.f), Id, Err));
    TestEqual(TEXT("附加狀態持續時間選單 10 項（不含即死）"), FNodeContentLowering::StatusTimeOptions().Num(), 10);
    for (const FName& S : FNodeContentLowering::StatusTimeOptions())
    {
        TestTrue(*FString::Printf(TEXT("附加狀態持續時間 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status_time"), 4.f, *S.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id));
        TestTrue(*FString::Printf(TEXT("狀態 %s 在附加狀態選單內"), *S.ToString()), FNodeContentLowering::StatusOptions().Contains(S));
    }
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
