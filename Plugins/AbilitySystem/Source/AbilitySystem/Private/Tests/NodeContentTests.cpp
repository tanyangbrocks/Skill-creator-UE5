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

    // 2026-12-28 步驟 2：連續傷害、持續傷害、無視防禦／抗性、技能奪取／複製、負面代價改成多參數刻印——
    // 預設值與每個選單選項都要能解析、參數值不在範圍內要失敗
    for (const TCHAR* PId : { TEXT("white_chain"), TEXT("red_dot"), TEXT("white_ignore_def"), TEXT("white_ignore_res"), TEXT("red_skill"), TEXT("yellow_negative_cost") })
    {
        const FEngraveParamSet* PS = FEngraveParams::Find(PId);
        TestTrue(*FString::Printf(TEXT("%s 有宣告參數"), PId), PS != nullptr);
        TestTrue(*FString::Printf(TEXT("%s 預設值可解析"), PId), FNodeContentLowering::ResolveModifier(Mod(PId, 3), Id, Err) && Id == FName(PId) && FTotemLibrary::FindEngraving(Id));
        if (!PS) continue;
        for (const FEngraveParamDef& D : PS->Defs)
        {
            if (D.Kind != EEngraveParamKind::Menu) continue;
            for (const FEngraveParamOption& O : D.Options)
            {
                FModifierEntry E = Mod(PId, 3); E.Params.Add(D.Key, O.Id.ToString());
                TestTrue(*FString::Printf(TEXT("%s／%s＝%s"), PId, *D.Key.ToString(), *O.Id.ToString()), FNodeContentLowering::ResolveModifier(E, Id, Err));
            }
            FModifierEntry Bad = Mod(PId, 3); Bad.Params.Add(D.Key, TEXT("nope_nope"));
            TestFalse(*FString::Printf(TEXT("%s／%s 選單值不在選項內：失敗"), PId, *D.Key.ToString()), FNodeContentLowering::ResolveModifier(Bad, Id, Err));
        }
    }
    TestEqual(TEXT("無視防禦：物理、能量"), FEngraveParams::Find(TEXT("white_ignore_def"))->FindDef(TEXT("target"))->Options.Num(), 2);
    TestEqual(TEXT("無視抗性：11 元素＋14 法則"), FEngraveParams::Find(TEXT("white_ignore_res"))->FindDef(TEXT("target"))->Options.Num(), 25);
    TestEqual(TEXT("負面代價選單與異常狀態數量一致"), FEngraveParams::Find(TEXT("yellow_negative_cost"))->FindDef(TEXT("status"))->Options.Num(), FTotemLibrary::NegativeCostStatuses().Num());
    {
        FModifierEntry Skill = Mod(TEXT("red_skill"), 10); Skill.Params.Add(TEXT("mode"), TEXT("steal"));
        FEngraveData SD = *FTotemLibrary::FindEngraving(TEXT("red_skill")); SD.Points = 10; SD.Params = Skill.Params;
        TestEqual(TEXT("奪取＝基礎 8＋2＋點數 10"), SD.TotalAbilityPointCost(), 20);
        SD.Params.Add(TEXT("mode"), TEXT("copy"));
        TestEqual(TEXT("複製＝基礎 8＋點數 10"), SD.TotalAbilityPointCost(), 18);
        TestTrue(TEXT("奪取 10 點＝成功機率 10%"), FMath::IsNearlyEqual(SD.CalculateEffect(), 0.1f, 0.001f));
        TestFalse(TEXT("成功機率超過 100：驗證失敗"), FNodeContentLowering::ResolveModifier(Mod(TEXT("red_skill"), 101), Id, Err));
    }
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
    {   // 附加增益（2026-12-28）：霸體、無敵從附加狀態的選單移過來；舊存檔的 attach_status＋霸體／無敵仍可解析
        TestFalse(TEXT("附加狀態選單沒有霸體"), FNodeContentLowering::StatusOptions().Contains(FName(TEXT("SuperArmor"))));
        TestFalse(TEXT("附加狀態選單沒有無敵"), FNodeContentLowering::StatusOptions().Contains(FName(TEXT("Invincible"))));
        TestEqual(TEXT("增益選單 2 項"), FNodeContentLowering::BuffOptions().Num(), 2);
        TestTrue(TEXT("增益：霸體 → green_super_armor"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_buff"), 2.f, TEXT("SuperArmor")), Id, Err) && Id == FName(TEXT("green_super_armor")));
        TestTrue(TEXT("增益：無敵 → green_invincible"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_buff"), 2.f, TEXT("Invincible")), Id, Err) && Id == FName(TEXT("green_invincible")));
        TestTrue(TEXT("附加爆炸：小 → blast_small"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_explosion"), 0.f, TEXT("Small")), Id, Err) && Id == FName(TEXT("blast_small")));
        TestTrue(TEXT("附加爆炸：超大 → blast_huge"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_explosion"), 0.f, TEXT("Huge")), Id, Err) && Id == FName(TEXT("blast_huge")));
        TestFalse(TEXT("附加爆炸：不在選單的值失敗"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_explosion"), 0.f, TEXT("Tiny")), Id, Err));
        TestTrue(TEXT("可破壞地形：固定 6 點、無參數"), FTotemLibrary::FindEngraving(FName(TEXT("green_destroy_terrain"))) && FTotemLibrary::FindEngraving(FName(TEXT("green_destroy_terrain")))->BaseCost == 6);
        TestTrue(TEXT("附加爆炸成本：小 4／大 8／超大 14"), FTotemLibrary::FindEngraving(FName(TEXT("blast_small")))->BaseCost == 4 && FTotemLibrary::FindEngraving(FName(TEXT("blast_large")))->BaseCost == 8 && FTotemLibrary::FindEngraving(FName(TEXT("blast_huge")))->BaseCost == 14);
        TestFalse(TEXT("增益：不在選單的值失敗（狀態不能放進增益）"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_buff"), 2.f, TEXT("Stun")), Id, Err));
        FModifierEntry Tg = Mod(TEXT("attach_buff"), 0.f, TEXT("Flight")); Tg.Params.Add(TEXT("target"), TEXT("self_allies")); Tg.Params.Add(TEXT("radius"), TEXT("12"));
        TestTrue(TEXT("增益對象選「自己與周圍非敵對實體」、範圍 12 格可解析"), FNodeContentLowering::ResolveModifier(Tg, Id, Err));
        Tg.Params.Add(TEXT("target"), TEXT("enemies"));
        TestFalse(TEXT("增益對象不能選敵人"), FNodeContentLowering::ResolveModifier(Tg, Id, Err));
        Tg.Params.Add(TEXT("target"), TEXT("allies")); Tg.Params.Add(TEXT("radius"), TEXT("61"));
        TestFalse(TEXT("增益周圍範圍超過 60 格：失敗"), FNodeContentLowering::ResolveModifier(Tg, Id, Err));
        FModifierEntry Bd = Mod(TEXT("attach_buff"), 2.f, TEXT("Invincible")); Bd.Params.Add(TEXT("duration"), TEXT("9999"));
        TestFalse(TEXT("增益持續秒數超過 600：失敗"), FNodeContentLowering::ResolveModifier(Bd, Id, Err));
    }
    TestTrue(TEXT("霸體可解析"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 2.f, TEXT("SuperArmor")), Id, Err));
    TestTrue(TEXT("霸體 → green_super_armor"), Id == FName(TEXT("green_super_armor")));
    TestTrue(TEXT("無敵可解析"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 2.f, TEXT("Invincible")), Id, Err));
    TestTrue(TEXT("無敵 → green_invincible"), Id == FName(TEXT("green_invincible")));
    TestFalse(TEXT("不在選單的值：失敗"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 2.f, TEXT("Nope")), Id, Err));
    TestTrue(TEXT("減速 → red_slow"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_status"), 3.f, TEXT("Slow")), Id, Err) && Id == FName(TEXT("red_slow")));
    for (const FName& S : FNodeContentLowering::DeclareWindowOptions())
        TestTrue(*FString::Printf(TEXT("宣告窗口 %s"), *S.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("blue_declare_window"), 2.f, *S.ToString()), Id, Err) && SkillModify::IsModifyEngraveId(Id));
    {
        FEngraveData Short = *FTotemLibrary::FindEngraving(TEXT("blue_declare_window_short")); Short.Points = 4;
        FEngraveData Long  = *FTotemLibrary::FindEngraving(TEXT("blue_declare_window_long"));  Long.Points = 5;
        TestTrue(TEXT("縮短 4 點＝0.3 秒"), FMath::IsNearlyEqual(Short.CalculateEffect(), 0.3f, 0.001f));
        TestTrue(TEXT("拉長 5 點＝1.0 秒，且是返還點數"), FMath::IsNearlyEqual(Long.CalculateEffect(), 1.0f, 0.001f) && Long.TotalAbilityPointCost() < 0);
    }
    for (const TCHAR* RId : { TEXT("blue_chargeable"), TEXT("blue_no_interrupt"), TEXT("blue_quick_cancel"), TEXT("blue_multi"), TEXT("blue_declare_window_short"), TEXT("blue_declare_window_long"), TEXT("blue_toggle") })
    {
        const FEngraveData* RD = FTotemLibrary::FindEngraving(RId);
        TestTrue(*FString::Printf(TEXT("%s 是改造類刻印（獨立一類）"), RId), RD && RD->Category == EEngraveCategory::Remodel && SkillModify::IsModifyEngraveId(RD->EngraveId));
    }
    {   // 連鎖用的〔無效化〕：範圍選單（最上面一層／對方所有層 +4），沒有點數欄
        FModifierEntry Ng = Mod(TEXT("red_negate"), 5);
        TestTrue(TEXT("無效化預設可解析"), FNodeContentLowering::ResolveModifier(Ng, Id, Err) && Id == FName(TEXT("red_negate")));
        FEngraveData ND = *FTotemLibrary::FindEngraving(TEXT("red_negate")); ND.Points = 5;
        TestEqual(TEXT("無效化最上面一層：基礎 6，點數不計"), ND.TotalAbilityPointCost(), 6);
        ND.Params.Add(TEXT("scope"), TEXT("all"));
        TestEqual(TEXT("無效化對方所有層：6＋4"), ND.TotalAbilityPointCost(), 10);
        Ng.Params.Add(TEXT("scope"), TEXT("nope"));
        TestFalse(TEXT("範圍不在選單內：失敗"), FNodeContentLowering::ResolveModifier(Ng, Id, Err));
    }
    {   // 免疫異常狀態：免疫哪一類（控制／減益／全部 +4），點數＝持續秒數 1～600
        FModifierEntry Im = Mod(TEXT("green_immunity"), 5);
        TestTrue(TEXT("免疫預設可解析"), FNodeContentLowering::ResolveModifier(Im, Id, Err) && Id == FName(TEXT("green_immunity")));
        FEngraveData ID = *FTotemLibrary::FindEngraving(TEXT("green_immunity")); ID.Points = 5;
        TestEqual(TEXT("免疫控制類 5 秒＝基礎 6＋點數 5"), ID.TotalAbilityPointCost(), 11);
        ID.Params.Add(TEXT("scope"), TEXT("all"));
        TestEqual(TEXT("免疫所有異常狀態再 +4"), ID.TotalAbilityPointCost(), 15);
        TestTrue(TEXT("持續秒數＝點數"), FMath::IsNearlyEqual(ID.CalculateEffect(), 5.f));
        Im.Params.Add(TEXT("scope"), TEXT("nope"));
        TestFalse(TEXT("範圍不在選單內：失敗"), FNodeContentLowering::ResolveModifier(Im, Id, Err));
        FModifierEntry Zero = Mod(TEXT("green_immunity"), 0);
        TestFalse(TEXT("持續秒數 0：失敗"), FNodeContentLowering::ResolveModifier(Zero, Id, Err));
    }
    TestFalse(TEXT("舊減速刻印已移除"), FNodeContentLowering::ResolveModifier(Mod(TEXT("orange_slow"), 1.f), Id, Err));
    // 附加狀態的持續秒數：附加狀態自己的參數（0＝預設），範圍 0～600
    {
        FModifierEntry St = Mod(TEXT("attach_status"), 3.f, TEXT("Slow")); St.Params.Add(TEXT("duration"), TEXT("8"));
        TestTrue(TEXT("減速＋持續 8 秒可解析，仍是 red_slow"), FNodeContentLowering::ResolveModifier(St, Id, Err) && Id == FName(TEXT("red_slow")));
        St.Params.Add(TEXT("duration"), TEXT("9999"));
        TestFalse(TEXT("持續秒數超過 600：失敗"), FNodeContentLowering::ResolveModifier(St, Id, Err));
    }
    {   // 領域修飾（天藍）：範圍／位置／存續／對象／觸發／持續封鎖；數字參數有預設與範圍
        for (const TCHAR* ZId : { TEXT("zone_range"), TEXT("zone_anchor"), TEXT("zone_lifetime"), TEXT("zone_target"), TEXT("zone_trigger"), TEXT("zone_block") })
        {
            FModifierEntry Z = Mod(ZId, 0);
            TestTrue(*FString::Printf(TEXT("%s 預設可解析"), ZId), FNodeContentLowering::ResolveModifier(Z, Id, Err) && Id == NcNm(ZId));
            const FEngraveData* ZD = FTotemLibrary::FindEngraving(ZId);
            TestTrue(*FString::Printf(TEXT("%s 是領域修飾色的修飾刻印"), ZId), ZD && ZD->Category == EEngraveCategory::Modifier && ZD->Color == EEngraveColor::Zone);
        }
        FModifierEntry Rg = Mod(TEXT("zone_range"), 0); Rg.Params.Add(TEXT("radius"), TEXT("100"));
        TestFalse(TEXT("領域半徑超過 60 格：失敗"), FNodeContentLowering::ResolveModifier(Rg, Id, Err));
        FEngraveData LD = *FTotemLibrary::FindEngraving(TEXT("zone_lifetime"));
        const int32 TimedCost = LD.TotalAbilityPointCost();
        LD.Params.Add(TEXT("mode"), TEXT("toggle"));
        TestEqual(TEXT("領域存續改開關：+2"), LD.TotalAbilityPointCost(), TimedCost + 2);
        FEngraveData BD = *FTotemLibrary::FindEngraving(TEXT("zone_block")); BD.Points = 3;
        TestEqual(TEXT("持續封鎖（所有技能）：基礎 6＋4＋優先級加成 3"), BD.TotalAbilityPointCost(), 13);
        BD.Params.Add(TEXT("block"), TEXT("fire"));
        TestEqual(TEXT("持續封鎖（單一元素）：基礎 6＋加成 3"), BD.TotalAbilityPointCost(), 9);
    }
    {   // 增益選單新增四項、吸收／反傷／吸血（2026-12-28）
        TestEqual(TEXT("增益選單 7 項"), FNodeContentLowering::BuffOptions().Num(), 7);
        for (const FName& O : FNodeContentLowering::BuffOptions())
            TestTrue(*FString::Printf(TEXT("增益 %s 可解析成存在的刻印"), *O.ToString()), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_buff"), 0.f, *O.ToString()), Id, Err) && FTotemLibrary::FindEngraving(Id) != nullptr);
        TestTrue(TEXT("飛翔 → green_flight"), FNodeContentLowering::ResolveModifier(Mod(TEXT("attach_buff"), 0.f, TEXT("Flight")), Id, Err) && Id == FName(TEXT("green_flight")));
        for (const TCHAR* RId : { TEXT("green_absorb"), TEXT("green_thorns"), TEXT("green_lifesteal") })
        {
            FModifierEntry R = Mod(RId, 0);
            TestTrue(*FString::Printf(TEXT("%s 預設可解析"), RId), FNodeContentLowering::ResolveModifier(R, Id, Err) && Id == FName(RId));
            R.Params.Add(TEXT("percent"), TEXT("101"));
            TestFalse(*FString::Printf(TEXT("%s 百分比超過 100：失敗"), RId), FNodeContentLowering::ResolveModifier(R, Id, Err));
        }
        FModifierEntry Ab = Mod(TEXT("green_absorb"), 0); Ab.Params.Add(TEXT("mode"), TEXT("nope"));
        TestFalse(TEXT("吸收的轉換對象不在選單內：失敗"), FNodeContentLowering::ResolveModifier(Ab, Id, Err));
    }
    {   // 反射攻擊（綠，原橙色空刻印）：移到綠色，選單三項＋持續秒數
        TestTrue(TEXT("橙色的反射攻擊已移除"), FTotemLibrary::FindEngraving(TEXT("orange_reflect_atk")) == nullptr);
        const FEngraveData* RD = FTotemLibrary::FindEngraving(TEXT("green_reflect_atk"));
        TestTrue(TEXT("綠色反射攻擊是修飾刻印"), RD && RD->Category == EEngraveCategory::Modifier && RD->Color == EEngraveColor::Green);
        FModifierEntry Rf = Mod(TEXT("green_reflect_atk"), 0);
        TestTrue(TEXT("預設可解析"), FNodeContentLowering::ResolveModifier(Rf, Id, Err) && Id == FName(TEXT("green_reflect_atk")));
        FEngraveData RC = *RD; RC.Params.Add(TEXT("mode"), TEXT("both"));
        TestEqual(TEXT("兩者：基礎 6＋2"), RC.TotalAbilityPointCost(), 8);
        Rf.Params.Add(TEXT("mode"), TEXT("nope"));
        TestFalse(TEXT("對象不在選單內：失敗"), FNodeContentLowering::ResolveModifier(Rf, Id, Err));
        Rf.Params.Add(TEXT("mode"), TEXT("technique")); Rf.Params.Add(TEXT("duration"), TEXT("0"));
        TestFalse(TEXT("持續秒數 0：失敗"), FNodeContentLowering::ResolveModifier(Rf, Id, Err));
    }
    {   // 臨時強化（綠）：屬性選單＋百分比＋持續秒數
        FModifierEntry Tb = Mod(TEXT("green_temp_boost"), 0);
        TestTrue(TEXT("臨時強化預設可解析"), FNodeContentLowering::ResolveModifier(Tb, Id, Err) && Id == FName(TEXT("green_temp_boost")));
        const FEngraveData* TD = FTotemLibrary::FindEngraving(TEXT("green_temp_boost"));
        TestTrue(TEXT("臨時強化是綠色修飾刻印"), TD && TD->Category == EEngraveCategory::Modifier && TD->Color == EEngraveColor::Green);
        FEngraveData TC = *TD;
        TestEqual(TEXT("暴擊率（預設）：基礎 5＋2"), TC.TotalAbilityPointCost(), 7);
        TC.Params.Add(TEXT("attr"), TEXT("phys_def"));
        TestEqual(TEXT("物理防禦：5＋1"), TC.TotalAbilityPointCost(), 6);
        Tb.Params.Add(TEXT("attr"), TEXT("nope"));
        TestFalse(TEXT("屬性不在選單內：失敗"), FNodeContentLowering::ResolveModifier(Tb, Id, Err));
        Tb.Params.Add(TEXT("attr"), TEXT("power")); Tb.Params.Add(TEXT("percent"), TEXT("101"));
        TestFalse(TEXT("百分比超過 100：失敗"), FNodeContentLowering::ResolveModifier(Tb, Id, Err));
        Tb.Params.Add(TEXT("percent"), TEXT("50")); Tb.Params.Add(TEXT("duration"), TEXT("0"));
        TestFalse(TEXT("持續秒數 0：失敗"), FNodeContentLowering::ResolveModifier(Tb, Id, Err));
    }
    {   // 入口的〔使用條件〕：沒有門檻就沒有要評估的條件
        FSpellGraph G; FSpellGraphContents C;
        MakeExec(G, C, { SetVarAction(TEXT("x"), 1.f) });
        FCondExpr Guard;
        TestFalse(TEXT("入口沒有接使用條件：LowerEntryGuard 回傳 false"), FNodeContentLowering::LowerEntryGuard(G, C, Guard));
    }
    {   // 技能無效化的堆疊外範圍（2026-12-28）：成本 +3／+5／+3；屬性只有選 held_elem 才算
        FEngraveData ND = *FTotemLibrary::FindEngraving(TEXT("red_negate"));
        ND.Params.Add(TEXT("scope"), TEXT("next"));
        TestEqual(TEXT("對方的下一次攻擊：6＋3"), ND.TotalAbilityPointCost(), 9);
        ND.Params.Add(TEXT("scope"), TEXT("held"));
        TestEqual(TEXT("對方正在持續的所有能力：6＋5"), ND.TotalAbilityPointCost(), 11);
        ND.Params.Add(TEXT("scope"), TEXT("held_elem")); ND.Params.Add(TEXT("element"), TEXT("fire"));
        TestEqual(TEXT("某屬性：6＋3"), ND.TotalAbilityPointCost(), 9);
        FModifierEntry Ng = Mod(TEXT("red_negate"), 0); Ng.Params.Add(TEXT("scope"), TEXT("held_elem")); Ng.Params.Add(TEXT("element"), TEXT("nope"));
        TestFalse(TEXT("屬性不在選單內：失敗"), FNodeContentLowering::ResolveModifier(Ng, Id, Err));
        Ng.Params.Add(TEXT("element"), TEXT("time"));
        TestTrue(TEXT("法則 time 可以"), FNodeContentLowering::ResolveModifier(Ng, Id, Err));
        for (const TCHAR* MId : { TEXT("mark_duration"), TEXT("mark_stacks") })
        {
            const FEngraveData* MD = FTotemLibrary::FindEngraving(MId);
            TestTrue(*FString::Printf(TEXT("%s 是標記修飾色的修飾刻印"), MId), MD && MD->Category == EEngraveCategory::Modifier && MD->Color == EEngraveColor::Mark);
        }
        FModifierEntry Mk = Mod(TEXT("mark_stacks"), 0); Mk.Params.Add(TEXT("stacks"), TEXT("11"));
        TestFalse(TEXT("標記疊層超過 10：失敗"), FNodeContentLowering::ResolveModifier(Mk, Id, Err));
    }
    {   // 領域動作：沒選定義圖騰就是問題；選了就把名稱放進動作刻印的 Text
        const FName ZoneAct = NcNm(TEXT("act_zone"));
        const FEngraveData* AD = FTotemLibrary::FindEngraving(ZoneAct);
        TestTrue(TEXT("act_zone 是動作刻印"), AD && AD->Category == EEngraveCategory::Action);
        bool bMapped = false;
        for (const TPair<FName, FName>& KV : FTotemLibrary::DefaultActionEngraveId()) if (KV.Value == ZoneAct) bMapped = KV.Key == FName(TEXT("domain_zone"));
        TestTrue(TEXT("領域圖騰 domain_zone 對應 act_zone"), bMapped);
        FSpellGraph G; FSpellGraphContents C;
        FActionEntry A = LegacyAction(TEXT("act_zone"));
        MakeExec(G, C, { A });
        TestTrue(TEXT("領域沒有定義圖騰也合法（領域發動只是一個動作，2026-12-31）"), FNodeContentLowering::ToPayloads(G, C).Ok());
        TestTrue(TEXT("呼叫此容器：綠色修飾刻印、成本 1"), FTotemLibrary::FindEngraving(FName(TEXT("green_call_container"))) && FTotemLibrary::FindEngraving(FName(TEXT("green_call_container")))->BaseCost == 1);
        A.DefineName = NcNm(TEXT("雷霆場"));
        FSpellGraph G2; FSpellGraphContents C2;
        MakeExec(G2, C2, { A });
        TestTrue(TEXT("領域選了定義圖騰：沒有問題"), FNodeContentLowering::ToPayloads(G2, C2).Ok());
    }
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
