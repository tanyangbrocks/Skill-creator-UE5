#include "Engraving.h"
#include "DiagLog.h"
#include "ProjectileSplit.h"
#include "NumExpr.h"
#include "RuneDefs.h"
#include "SpellCompiler.h"

// ── 刻印定義表 ────────────────────────────────────────────────────

namespace
{
    FEngraveSlotDef TypedSlot(const TCHAR* Name, ESlotType Type, float DefaultNumber = 0.f)
    {
        FEngraveSlotDef S;
        S.Name = FName(Name); S.Kind = ESlotKind::Typed; S.Type = Type; S.DefaultNumber = DefaultNumber;
        return S;
    }
    FEngraveSlotDef OptionSlot(const TCHAR* Name, const TArray<FName>& Options)
    {
        FEngraveSlotDef S;
        S.Name = FName(Name); S.Kind = ESlotKind::Option; S.Options = Options;
        S.DefaultOption = Options.Num() > 0 ? Options[0] : FName();
        return S;
    }
    FEngraveSlotDef TextSlot(const TCHAR* Name)
    {
        FEngraveSlotDef S;
        S.Name = FName(Name); S.Kind = ESlotKind::Text;
        return S;
    }
    FEngraveDef Def(const TCHAR* Id, const TCHAR* Display, ESlotType Output, const TArray<FEngraveSlotDef>& Slots)
    {
        FEngraveDef D;
        D.Id = FName(Id); D.DisplayName = Display; D.Output = Output; D.Slots = Slots;
        return D;
    }

    FEngraveDef ActDef(const TCHAR* Id, const TCHAR* Display, const TArray<FEngraveSlotDef>& Slots)
    {
        FEngraveDef D = Def(Id, Display, ESlotType::Number, Slots);   // 輸出型別對動作沒有意義，固定為 Number
        D.Role = EEngraveRole::Action;
        return D;
    }

    // 流程刻印：與動作刻印同樣放在執行節點的清單裡、照順序執行，但沒有戰鬥效果，也不吃修飾。
    FEngraveDef FlowDef(const TCHAR* Id, const TCHAR* Display, const TArray<FEngraveSlotDef>& Slots)
    {
        FEngraveDef D = ActDef(Id, Display, Slots);
        D.Role = EEngraveRole::Flow;
        return D;
    }

    TArray<FEngraveDef> BuildDefs()
    {
        const TArray<FName> CmpOps  = { FName(TEXT("==")), FName(TEXT("!=")), FName(TEXT("<")), FName(TEXT("<=")), FName(TEXT(">")), FName(TEXT(">=")) };
        const TArray<FName> MathOps = { FName(TEXT("+")), FName(TEXT("-")), FName(TEXT("*")), FName(TEXT("/")) };
        const TArray<FName> PlayerStats = { FName(TEXT("hp")), FName(TEXT("mp")), FName(TEXT("hpPct")), FName(TEXT("mpPct")) };
        const TArray<FName> EntityProps = { FName(TEXT("hp")), FName(TEXT("maxhp")), FName(TEXT("mp")), FName(TEXT("maxmp")),
                                            FName(TEXT("x")), FName(TEXT("y")), FName(TEXT("z")),
                                            FName(TEXT("attack")), FName(TEXT("defense")), FName(TEXT("speed")) };
        TArray<FEngraveDef> D;
        // 條件
        D.Add(Def(TEXT("cmp"), TEXT("比較"), ESlotType::Condition,
            { TypedSlot(TEXT("left"), ESlotType::Poly), OptionSlot(TEXT("op"), CmpOps), TypedSlot(TEXT("right"), ESlotType::Poly) }));
        D.Add(Def(TEXT("xor"), TEXT("互斥或"), ESlotType::Condition,
            { TypedSlot(TEXT("a"), ESlotType::Condition), TypedSlot(TEXT("b"), ESlotType::Condition) }));
        D.Add(Def(TEXT("and"), TEXT("且"), ESlotType::Condition,
            { TypedSlot(TEXT("a"), ESlotType::Condition), TypedSlot(TEXT("b"), ESlotType::Condition) }));
        D.Add(Def(TEXT("or"), TEXT("或"), ESlotType::Condition,
            { TypedSlot(TEXT("a"), ESlotType::Condition), TypedSlot(TEXT("b"), ESlotType::Condition) }));
        D.Add(Def(TEXT("not"), TEXT("非"), ESlotType::Condition,
            { TypedSlot(TEXT("a"), ESlotType::Condition) }));
        D.Add(Def(TEXT("took_damage"), TEXT("本幀受到傷害"), ESlotType::Condition, {}));
        // 狀態事件：本幀某狀態剛施加／剛解除（2026-12-24；對齊網頁原型）
        D.Add(Def(TEXT("status_event"), TEXT("狀態事件"), ESlotType::Condition,
            { TextSlot(TEXT("status")), OptionSlot(TEXT("kind"), { FName(TEXT("applied")), FName(TEXT("removed")) }) }));
        // 數值
        D.Add(Def(TEXT("var"), TEXT("取變數"), ESlotType::Number,
            { TextSlot(TEXT("name")) }));
        D.Add(Def(TEXT("player_stat"), TEXT("玩家屬性"), ESlotType::Number,
            { OptionSlot(TEXT("stat"), PlayerStats) }));
        // 四則運算的輸出型別依運算元決定（Poly；見 FEngraveTypes::Resolve）
        D.Add(Def(TEXT("math"), TEXT("四則運算"), ESlotType::Poly,
            { TypedSlot(TEXT("a"), ESlotType::Poly), OptionSlot(TEXT("op"), MathOps), TypedSlot(TEXT("b"), ESlotType::Poly) }));
        D.Add(Def(TEXT("dist"), TEXT("距離"), ESlotType::Number,
            { TypedSlot(TEXT("a"), ESlotType::Vector), TypedSlot(TEXT("b"), ESlotType::Vector) }));
        D.Add(Def(TEXT("comp"), TEXT("座標分量"), ESlotType::Number,
            { TypedSlot(TEXT("v"), ESlotType::Vector), OptionSlot(TEXT("axis"), { FName(TEXT("x")), FName(TEXT("y")), FName(TEXT("z")) }) }));
        D.Add(Def(TEXT("near_count"), TEXT("附近敵人數量"), ESlotType::Number,
            { TypedSlot(TEXT("radius"), ESlotType::Number, 10.f) }));
        D.Add(Def(TEXT("near_projectile_count"), TEXT("附近投射物數量"), ESlotType::Number,
            { TypedSlot(TEXT("radius"), ESlotType::Number, 10.f) }));
        D.Add(Def(TEXT("entity_prop"), TEXT("敵人屬性"), ESlotType::Number,
            { TypedSlot(TEXT("entity"), ESlotType::Entity), OptionSlot(TEXT("prop"), EntityProps) }));
        // 實體
        D.Add(Def(TEXT("self_entity"), TEXT("自己"), ESlotType::Entity, {}));
        D.Add(Def(TEXT("nearest_enemy"), TEXT("第 N 近的敵人"), ESlotType::Entity,
            { TypedSlot(TEXT("radius"), ESlotType::Number, 10.f), TypedSlot(TEXT("index"), ESlotType::Number, 0.f) }));
        // 座標（向量）：座標、實體位置、向量加減（2026-12-23）
        const TArray<FName> VecOps = { FName(TEXT("+")), FName(TEXT("-")) };
        D.Add(Def(TEXT("coord"), TEXT("座標"), ESlotType::Vector,
            { TypedSlot(TEXT("x"), ESlotType::Number), TypedSlot(TEXT("y"), ESlotType::Number), TypedSlot(TEXT("z"), ESlotType::Number) }));
        D.Add(Def(TEXT("entity_pos"), TEXT("實體位置"), ESlotType::Vector,
            { TypedSlot(TEXT("entity"), ESlotType::Entity) }));
        D.Add(Def(TEXT("entity_facing"), TEXT("實體面向"), ESlotType::Vector,
            { TypedSlot(TEXT("entity"), ESlotType::Entity) }));
        D.Add(Def(TEXT("vec_op"), TEXT("向量運算"), ESlotType::Vector,
            { TypedSlot(TEXT("a"), ESlotType::Vector), OptionSlot(TEXT("op"), VecOps), TypedSlot(TEXT("b"), ESlotType::Vector) }));
        // ── 動作與流程（P2b；2026-12-23 起設定變數、設定實體屬性、廣播、設錨點、回溯、等待、終止歸流程刻印；移動到實體＝瞬移的引擎端、施加狀態＝附加狀態的引擎端，編輯器不另外列出）：本批只有「引擎已經有指令」的動作；29 個舊動作刻印（act_*）仍走舊刻印資料庫，見 NodeContent.h ──
        const TArray<FName> WritableProps = { FName(TEXT("hp")), FName(TEXT("x")), FName(TEXT("y")), FName(TEXT("z")) };
        const TArray<FName> StatusTargets = { FName(TEXT("self")), FName(TEXT("current")) };
        D.Add(FlowDef(TEXT("set_var"), TEXT("設定變數"),
            { TextSlot(TEXT("name")), TypedSlot(TEXT("value"), ESlotType::Number) }));
        D.Add(FlowDef(TEXT("set_entity_prop"), TEXT("設定實體屬性"),
            { TypedSlot(TEXT("entity"), ESlotType::Entity), OptionSlot(TEXT("prop"), WritableProps), TypedSlot(TEXT("value"), ESlotType::Number) }));
        D.Add(ActDef(TEXT("move_to_entity"), TEXT("移動到實體位置"),
            { TypedSlot(TEXT("entity"), ESlotType::Entity) }));
        D.Add(ActDef(TEXT("teleport_to"), TEXT("瞬移到座標"),
            { TypedSlot(TEXT("dest"), ESlotType::Vector) }));
        D.Add(ActDef(TEXT("apply_status"), TEXT("施加狀態"),
            { TextSlot(TEXT("status")), TypedSlot(TEXT("level"), ESlotType::Number, 1.f), OptionSlot(TEXT("target"), StatusTargets) }));
        D.Add(FlowDef(TEXT("broadcast"), TEXT("廣播"),
            { TextSlot(TEXT("signal")) }));
        D.Add(FlowDef(TEXT("anchor"), TEXT("設錨點"),
            { TypedSlot(TEXT("radius"), ESlotType::Number, 10.f) }));
        D.Add(FlowDef(TEXT("rollback"), TEXT("回溯到錨點"),
            { TypedSlot(TEXT("radius"), ESlotType::Number, 10.f) }));
        D.Add(FlowDef(TEXT("wait"), TEXT("等待（秒）"),
            { TypedSlot(TEXT("seconds"), ESlotType::Number, 1.f) }));
        D.Add(FlowDef(TEXT("call_define"), TEXT("呼叫定義"),
            { TextSlot(TEXT("name")) }));
        // 投射物專屬動作（2026-12-31，docs/設定-定義圖騰與呼叫.md §六）：只在回應投射物的定義圖騰裡有意義
        D.Add(FlowDef(TEXT("proj_split"), TEXT("投射物分裂"),
            { TypedSlot(TEXT("count"), ESlotType::Number, 3.f) }));
        D.Add(FlowDef(TEXT("proj_wait_hit"), TEXT("等待命中"), {}));
        D.Add(FlowDef(TEXT("proj_rotate"), TEXT("路徑變換"), { TextSlot(TEXT("arg")) }));   // 「軸 度數」例：x 90
        D.Add(FlowDef(TEXT("proj_phase"), TEXT("相位躍遷"), { TypedSlot(TEXT("dist"), ESlotType::Number, 5.f) }));   // 沿前進方向瞬移 N 格，可穿牆
        D.Add(FlowDef(TEXT("proj_accel"), TEXT("投射物加速"), { TypedSlot(TEXT("percent"), ESlotType::Number, 50.f) }));
        D.Add(FlowDef(TEXT("cast_spell"), TEXT("施放其他技能"),
            { TextSlot(TEXT("spell")) }));
        D.Add(FlowDef(TEXT("loop_break"), TEXT("跳出迴圈"), {}));
        D.Add(FlowDef(TEXT("loop_continue"), TEXT("繼續下一輪"), {}));
        D.Add(FlowDef(TEXT("terminate"), TEXT("終止技能"), {}));
        // 子彈操控、第一人稱射擊（2026-12-28 你要求先放進流程刻印，不再是修飾刻印）：現在沒有執行端效果（降階成空操作）
        D.Add(FlowDef(TEXT("bullet_control"), TEXT("子彈操控"), {}));
        D.Add(FlowDef(TEXT("fps_shoot"), TEXT("第一人稱射擊"), {}));

        // ── 技能符文（2026-01-01，docs/plan-技能符文.md R1）──
        // 取變數、本幀受到傷害本來就沒有 Typed 插槽，直接改成符文角色（存檔格式不變）。
        for (FEngraveDef& X : D)
            if (X.Id == TEXT("var") || X.Id == TEXT("took_damage")) X.Role = EEngraveRole::Rune;
        // 被符文取代的舊刻印：讀檔與執行照常，編輯器面板不再列出（Id 永遠不刪，存檔相容）
        for (FEngraveDef& X : D)
            if (X.Id == TEXT("self_entity") || X.Id == TEXT("nearest_enemy") || X.Id == TEXT("entity_prop")
                || X.Id == TEXT("near_count") || X.Id == TEXT("near_projectile_count") || X.Id == TEXT("status_event"))
                X.bLegacy = true;
        RuneDefs::Append(D);
        return D;
    }
}

const TArray<FName>& FRuneSubjects::All()
{
    static const TArray<FName> L = { FName(TEXT("self")), FName(TEXT("nearest")), FName(TEXT("eye_enemy")), FName(TEXT("locked")),
                                     FName(TEXT("attacker")), FName(TEXT("ally")), FName(TEXT("enemy")), FName(TEXT("any")) };
    return L;
}
bool FRuneSubjects::IsMulti(FName S) { return S == TEXT("ally") || S == TEXT("enemy") || S == TEXT("any"); }
uint8 FRuneSubjects::FilterOf(FName S) { return S == TEXT("any") ? 0 : (S == TEXT("ally") ? 1 : (S == TEXT("enemy") ? 2 : 255)); }

// 符文的多值對象判斷（驗證與降階共用）：這個刻印本身是不是「代表符合的任何一個」
namespace
{
    FName RuneSubjectOf(const FEngraveInst& N, const FEngraveDef& D, const TCHAR* Slot)
    {
        const FEngraveFill* F = N.Fills.Find(FName(Slot));
        if (F && !F->Text.IsNone()) { SC_DECISION_CHANGE(SpellExit, "FRuneSubjects::All", false, "F_F_Text_IsNone", TEXT("")); return F->Text; }
        for (const FEngraveSlotDef& S : D.Slots) if (S.Name == FName(Slot)) return S.DefaultOption;
        return FName();
    }
    bool NodeIsMulti(const FEngraveInst& N, const FEngraveDef& D)
    {
        if (D.Role != EEngraveRole::Rune) { SC_DECISION_CHANGE(SpellExit, "FRuneSubjects::All", false, "D_Role_EEngraveRole_Rune", TEXT("")); return false; }
        if (N.DefId == TEXT("rune_any")) { SC_DECISION_CHANGE(SpellExit, "FRuneSubjects::All", false, "N_DefId_TEXT_rune_any", TEXT("")); return true; }
        return FRuneSubjects::IsMulti(RuneSubjectOf(N, D, TEXT("subject"))) || FRuneSubjects::IsMulti(RuneSubjectOf(N, D, TEXT("subject_b")));
    }
    // 這個刻印用到的多值對象篩選（0 任意、1 友方、2 敵方）
    void NodeMultiFilters(const FEngraveInst& N, const FEngraveDef& D, TSet<uint8>& Out)
    {
        if (D.Role != EEngraveRole::Rune) { SC_DECISION_CHANGE(SpellExit, "FRuneSubjects::All", false, "D_Role_EEngraveRole_Rune", TEXT("")); return; }
        if (N.DefId == TEXT("rune_any"))
        {
            const FEngraveFill* F = N.Fills.Find(FName(TEXT("filter")));
            const FName V = (F && !F->Text.IsNone()) ? F->Text : FName(TEXT("any"));
            Out.Add(V == TEXT("ally") ? 1 : (V == TEXT("enemy") ? 2 : 0));
            SC_EXIT(SpellExit, "FRuneSubjects::All", "N_DefId_TEXT");
            return;
        }
        for (const TCHAR* Slot : { TEXT("subject"), TEXT("subject_b") })
        {
            const FName Sub = RuneSubjectOf(N, D, Slot);
            if (FRuneSubjects::IsMulti(Sub)) Out.Add(FRuneSubjects::FilterOf(Sub));
        }
    }
    void CollectSubtreeFilters(const FEngraveExpr& E, int32 Idx, TSet<uint8>& Out, int32 Depth = 0)
    {
        if (!E.Nodes.IsValidIndex(Idx) || Depth > FEngraveExpr::MaxDepth) { SC_DECISION_CHANGE(SpellExit, "FRuneSubjects::All", false, "E_Nodes_IsValidIndex_Idx_Depth_FEngraveExpr_MaxDepth", TEXT("")); return; }
        const FEngraveInst& N = E.Nodes[Idx];
        const FEngraveDef* D = FEngraveRegistry::Find(N.DefId);
        if (!D) { SC_DECISION_CHANGE(SpellExit, "FRuneSubjects::All", false, "D", TEXT("")); return; }
        NodeMultiFilters(N, *D, Out);
        for (const TPair<FName, FEngraveFill>& P : N.Fills) if (P.Value.Child != INDEX_NONE) CollectSubtreeFilters(E, P.Value.Child, Out, Depth + 1);
    }
    bool IsLogicOp(FName Id) { return Id == TEXT("and") || Id == TEXT("or") || Id == TEXT("not") || Id == TEXT("xor"); }
}

const TArray<FEngraveDef>& FEngraveRegistry::All()
{
    static const TArray<FEngraveDef> Defs = BuildDefs();
    return Defs;
}

const FEngraveDef* FEngraveRegistry::Find(FName Id)
{
    for (const FEngraveDef& D : All()) if (D.Id == Id) return &D;
    return nullptr;
}

// ── 型別規則 ──────────────────────────────────────────────────────

namespace
{
    ESlotType AsValueType(ESlotType T)
    {
        return T == ESlotType::Condition ? ESlotType::Number : (T == ESlotType::Entity ? ESlotType::Vector : T);
    }
}

bool FEngraveTypes::Accepts(ESlotType Slot, ESlotType Output)
{
    switch (Slot)
    {
    case ESlotType::Condition: return Output == ESlotType::Condition || Output == ESlotType::Number;
    case ESlotType::Number:    return Output == ESlotType::Number || Output == ESlotType::Condition;
    case ESlotType::Vector:    return Output == ESlotType::Vector || Output == ESlotType::Entity;
    case ESlotType::Poly:      return Output == ESlotType::Number || Output == ESlotType::Condition
                                   || Output == ESlotType::Vector || Output == ESlotType::Entity;
    default:                   return Output == Slot;
    }
}

bool FEngraveTypes::Resolve(const FEngraveExpr& Expr, int32 Inst, ESlotType& OutType, int32 Depth)
{
    if (!Expr.Nodes.IsValidIndex(Inst) || Depth > FEngraveExpr::MaxDepth) { SC_DECISION_CHANGE(SpellExit, "FEngraveTypes::Resolve", false, "Expr_Nodes_IsValidIndex_Inst_Depth_FEngraveExpr_MaxDepth", TEXT("")); return false; }
    const FEngraveInst& N = Expr.Nodes[Inst];
    const FEngraveDef* D = FEngraveRegistry::Find(N.DefId);
    if (!D) { SC_DECISION_CHANGE(SpellExit, "FEngraveTypes::Resolve", false, "D", TEXT("")); return false; }
    if (N.DefId == TEXT("rune_attr"))   // 符文「實體屬性」：位置、面向＝座標，其餘＝數值
    {
        const FEngraveFill* AF = N.Fills.Find(FName(TEXT("attr")));
        OutType = RuneDefs::IsVectorAttr((AF && !AF->Text.IsNone()) ? AF->Text : FName(TEXT("hp"))) ? ESlotType::Vector : ESlotType::Number;
        SC_EXIT(SpellExit, "FEngraveTypes::Resolve", "N_DefId_TEXT");
        return true;
    }
    if (D->Output != ESlotType::Poly) { SC_EXIT(SpellExit, "FEngraveTypes::Resolve", "D_Output_ESlotType_Poly"); OutType = D->Output; return true; }

    // Poly 輸出：四則運算。運算元沒放刻印就是字面數字（數值）
    auto Operand = [&](const TCHAR* SlotName, ESlotType& T) -> bool
    {
        const FEngraveFill* F = N.Fills.Find(FName(SlotName));
        if (F && F->Child != INDEX_NONE)
        {
            ESlotType Child = ESlotType::Number;
            if (!Resolve(Expr, F->Child, Child, Depth + 1)) { SC_DECISION_CHANGE(SpellExit, "FEngraveTypes::Resolve", false, "Resolve_Expr_F_Child_Child_Depth_1", TEXT("")); return false; }
            T = AsValueType(Child);
            SC_EXIT(SpellExit, "FEngraveTypes::Resolve", "F_F_Child_INDEX_NONE");
            return true;
        }
        T = ESlotType::Number;
        return true;
    };
    ESlotType A = ESlotType::Number, B = ESlotType::Number;
    if (!Operand(TEXT("a"), A) || !Operand(TEXT("b"), B)) { SC_DECISION_CHANGE(SpellExit, "FEngraveTypes::Resolve", false, "Operand_TEXT_a_A_Operand_TEXT_b_B", TEXT("")); return false; }
    const FEngraveFill* OpFill = N.Fills.Find(FName(TEXT("op")));
    const FName Op = (OpFill && !OpFill->Text.IsNone()) ? OpFill->Text : FName(TEXT("+"));
    const bool bAddSub = Op == TEXT("+") || Op == TEXT("-");
    const bool bMulDiv = Op == TEXT("*") || Op == TEXT("/");
    if (A == ESlotType::Number && B == ESlotType::Number) { SC_EXIT(SpellExit, "FEngraveTypes::Resolve", "A_ESlotType_Number_B_ESlotType_Number"); OutType = ESlotType::Number; return true; }
    if (A == ESlotType::Vector && B == ESlotType::Vector && bAddSub) { SC_EXIT(SpellExit, "FEngraveTypes::Resolve", "A_ESlotType_Vector_B_ESlotType_Vector_bAddSub"); OutType = ESlotType::Vector; return true; }
    if (A == ESlotType::Vector && B == ESlotType::Number && bMulDiv) { SC_EXIT(SpellExit, "FEngraveTypes::Resolve", "A_ESlotType_Vector_B_ESlotType_Number_bMulDiv"); OutType = ESlotType::Vector; return true; }
    if (A == ESlotType::Number && B == ESlotType::Vector && Op == TEXT("*")) { SC_EXIT(SpellExit, "FEngraveTypes::Resolve", "A_ESlotType_Number_B_ESlotType_Vector_Op_TEXT"); OutType = ESlotType::Vector; return true; }
    return false;
}

// ── 運算式編輯輔助 ────────────────────────────────────────────────

int32 FEngraveExpr::Add(FName DefId)
{
    FEngraveInst I; I.DefId = DefId;
    Nodes.Add(I);
    return Nodes.Num() - 1;
}

void FEngraveExpr::SetNumber(int32 Inst, FName Slot, float V)
{
    if (!Nodes.IsValidIndex(Inst)) { SC_DECISION_CHANGE(SpellExit, "FEngraveExpr::SetNumber", false, "Nodes_IsValidIndex_Inst", TEXT("")); return; }
    FEngraveFill& F = Nodes[Inst].Fills.FindOrAdd(Slot);
    F.bHasNumber = true; F.Number = V;
}

void FEngraveExpr::SetText(int32 Inst, FName Slot, FName V)
{
    if (!Nodes.IsValidIndex(Inst)) { SC_DECISION_CHANGE(SpellExit, "FEngraveExpr::SetText", false, "Nodes_IsValidIndex_Inst", TEXT("")); return; }
    Nodes[Inst].Fills.FindOrAdd(Slot).Text = V;
}

void FEngraveExpr::SetChild(int32 Inst, FName Slot, int32 Child)
{
    if (!Nodes.IsValidIndex(Inst)) { SC_DECISION_CHANGE(SpellExit, "FEngraveExpr::SetChild", false, "Nodes_IsValidIndex_Inst", TEXT("")); return; }
    Nodes[Inst].Fills.FindOrAdd(Slot).Child = Child;
}

// ── 驗證 ──────────────────────────────────────────────────────────

namespace
{
    struct FValidateCtx
    {
        const FEngraveExpr&      E;
        TArray<FEngraveIssue>&   Out;
        TArray<uint8>            State;   // 0 未走過、1 在堆疊上、2 已完成
    };

    void AddIssue(FValidateCtx& C, EEngraveIssueCode Code, int32 Inst, FName Slot, const FString& Msg)
    {
        FEngraveIssue I; I.Code = Code; I.Inst = Inst; I.Slot = Slot; I.Message = Msg;
        C.Out.Add(I);
    }

    void ValidateNode(FValidateCtx& C, int32 Idx, int32 Depth)
    {
        C.State[Idx] = 1;
        const FEngraveInst& N = C.E.Nodes[Idx];
        const FEngraveDef* D = FEngraveRegistry::Find(N.DefId);
        if (!D)
        {
            AddIssue(C, EEngraveIssueCode::UnknownEngraving, Idx, FName(),
                     FString::Printf(TEXT("找不到刻印「%s」"), *N.DefId.ToString()));
            C.State[Idx] = 2;
            SC_EXIT(SpellExit, "FEngraveExpr::SetChild", "D");
            return;
        }
        if (D->Role == EEngraveRole::Rune)   // 符文只能有選單、文字、字面數字（登記表完整性）
            for (const FEngraveSlotDef& SD : D->Slots)
                if (SD.Kind == ESlotKind::Typed)
                    AddIssue(C, EEngraveIssueCode::RuneHasSlot, Idx, SD.Name,
                             FString::Printf(TEXT("符文「%s」不能有可放刻印的插槽「%s」"), *D->DisplayName, *SD.Name.ToString()));
        for (const TPair<FName, FEngraveFill>& P : N.Fills)
        {
            bool bFound = false;
            for (const FEngraveSlotDef& SD : D->Slots) if (SD.Name == P.Key) { bFound = true; break; }
            if (!bFound)
                AddIssue(C, EEngraveIssueCode::UnknownSlot, Idx, P.Key,
                         FString::Printf(TEXT("刻印「%s」沒有插槽「%s」"), *D->DisplayName, *P.Key.ToString()));
        }
        for (const FEngraveSlotDef& SD : D->Slots)
        {
            const FEngraveFill* F = N.Fills.Find(SD.Name);
            switch (SD.Kind)
            {
            case ESlotKind::Option:
            {
                const FName V = (F && !F->Text.IsNone()) ? F->Text : SD.DefaultOption;
                if (!SD.Options.Contains(V))
                    AddIssue(C, EEngraveIssueCode::InvalidOption, Idx, SD.Name,
                             FString::Printf(TEXT("「%s」的選項「%s」不在選單內"), *D->DisplayName, *V.ToString()));
                break;
            }
            case ESlotKind::Text:
                if (!F || F->Text.IsNone())
                    AddIssue(C, EEngraveIssueCode::EmptySlot, Idx, SD.Name,
                             FString::Printf(TEXT("「%s」的「%s」不可為空"), *D->DisplayName, *SD.Name.ToString()));
                break;
            case ESlotKind::Literal:   // 符文的數字欄：只收數字，不收刻印
                if (F && F->Child != INDEX_NONE)
                    AddIssue(C, EEngraveIssueCode::SlotTypeMismatch, Idx, SD.Name,
                             FString::Printf(TEXT("「%s」的「%s」只能填數字，不能放刻印"), *D->DisplayName, *SD.Name.ToString()));
                break;
            case ESlotKind::Typed:
                if (F && F->Child != INDEX_NONE)
                {
                    if (!C.E.Nodes.IsValidIndex(F->Child))
                    {
                        AddIssue(C, EEngraveIssueCode::BadChildIndex, Idx, SD.Name, TEXT("插槽內的刻印不存在"));
                        SC_EXIT(SpellExit, "FEngraveExpr::SetChild", "C_E_Nodes_IsValidIndex_F_Child");
                        break;
                    }
                    if (Depth + 1 > FEngraveExpr::MaxDepth)
                    {
                        AddIssue(C, EEngraveIssueCode::TooDeep, Idx, SD.Name, TEXT("刻印巢狀太深"));
                        SC_EXIT(SpellExit, "FEngraveExpr::SetChild", "Depth_1_FEngraveExpr_MaxDepth");
                        break;
                    }
                    if (C.State[F->Child] == 1)
                    {
                        AddIssue(C, EEngraveIssueCode::Cycle, Idx, SD.Name, TEXT("刻印不能放進自己裡面"));
                        SC_EXIT(SpellExit, "FEngraveExpr::SetChild", "C_State_F_Child_1");
                        break;
                    }
                    if (C.State[F->Child] == 2)
                    {
                        AddIssue(C, EEngraveIssueCode::SharedChild, Idx, SD.Name, TEXT("同一個刻印不能同時放在兩個插槽"));
                        SC_EXIT(SpellExit, "FEngraveExpr::SetChild", "C_State_F_Child_2");
                        break;
                    }
                    const FEngraveDef* CD = FEngraveRegistry::Find(C.E.Nodes[F->Child].DefId);
                    if (CD)
                    {
                        ESlotType ChildType = CD->Output;
                        const bool bResolved = FEngraveTypes::Resolve(C.E, F->Child, ChildType);
                        if (!bResolved)
                            AddIssue(C, EEngraveIssueCode::SlotTypeMismatch, Idx, SD.Name,
                                     FString::Printf(TEXT("「%s」的運算組合不合理（座標只能加減座標、乘除數值）"), *CD->DisplayName));
                        else if ((CD->Role != EEngraveRole::Value && CD->Role != EEngraveRole::Rune) || !FEngraveTypes::Accepts(SD.Type, ChildType))
                            AddIssue(C, EEngraveIssueCode::SlotTypeMismatch, Idx, SD.Name,
                                     FString::Printf(TEXT("「%s」的「%s」插槽放不進「%s」"), *D->DisplayName, *SD.Name.ToString(), *CD->DisplayName));
                    }
                    ValidateNode(C, F->Child, Depth + 1);
                }
                else if (SD.Type != ESlotType::Number && SD.Type != ESlotType::Poly)
                {
                    AddIssue(C, EEngraveIssueCode::EmptySlot, Idx, SD.Name,
                             FString::Printf(TEXT("「%s」的「%s」插槽還沒放刻印"), *D->DisplayName, *SD.Name.ToString()));
                }
                break;
            }
        }
        // 比較：兩邊型別要相同；座標只能比 ==、!=
        if (N.DefId == TEXT("cmp"))
        {
            auto OperandType = [&](const TCHAR* SlotName) -> ESlotType
            {
                const FEngraveFill* F = N.Fills.Find(FName(SlotName));
                if (F && F->Child != INDEX_NONE)
                {
                    ESlotType T = ESlotType::Number;
                    if (FEngraveTypes::Resolve(C.E, F->Child, T)) { SC_DECISION_CHANGE(SpellExit, "FEngraveExpr::SetChild", false, "FEngraveTypes_Resolve_C_E_F_Child_T", TEXT("")); return AsValueType(T); }
                }
                return ESlotType::Number;
            };
            const ESlotType L = OperandType(TEXT("left")), R = OperandType(TEXT("right"));
            if (L != R)
                AddIssue(C, EEngraveIssueCode::SlotTypeMismatch, Idx, FName(), TEXT("比較的兩邊型別不同（數值只能比數值，座標只能比座標）"));
            else if (L == ESlotType::Vector)
            {
                const FEngraveFill* OpF = N.Fills.Find(FName(TEXT("op")));
                const FName Op = (OpF && !OpF->Text.IsNone()) ? OpF->Text : FName(TEXT("=="));
                if (Op != TEXT("==") && Op != TEXT("!="))
                    AddIssue(C, EEngraveIssueCode::InvalidOption, Idx, FName(TEXT("op")), TEXT("座標只能比「==」「!=」"));
            }
        }
        C.State[Idx] = 2;
    }
}

namespace
{
    // 多值對象（友方／敵方／任意）只能用在條件裡（docs/plan-技能符文.md 3.2、3.3）：
    // 由「最上面那個非邏輯的條件刻印」（比較、實體狀態…）做「存在任何一個」的量詞；該條件的整棵子樹共用同一個被綁定的實體。
    // 條件路徑＝從根一路只經過邏輯運算（且／或／非／互斥或）的條件插槽；一旦遇到量詞節點，底下整棵子樹都算在量詞內。
    void CheckMulti(FValidateCtx& C, int32 Idx, bool bCondPath, bool bQuant, int32 Depth)
    {
        if (!C.E.Nodes.IsValidIndex(Idx) || Depth > FEngraveExpr::MaxDepth) { SC_DECISION_CHANGE(SpellExit, "FEngraveExpr::SetChild", false, "C_E_Nodes_IsValidIndex_Idx_Depth_FEngraveExpr_MaxDepth", TEXT("")); return; }
        const FEngraveInst& N = C.E.Nodes[Idx];
        const FEngraveDef* D = FEngraveRegistry::Find(N.DefId);
        if (!D) { SC_DECISION_CHANGE(SpellExit, "FEngraveExpr::SetChild", false, "D", TEXT("")); return; }
        const bool bLogic = IsLogicOp(N.DefId);
        ESlotType Own = D->Output;
        FEngraveTypes::Resolve(C.E, Idx, Own);
        bool bQ = bQuant;
        if (!bQ && bCondPath && Own == ESlotType::Condition && !bLogic)
        {
            bQ = true;   // 這個節點就是量詞節點
            TSet<uint8> Fs;
            CollectSubtreeFilters(C.E, Idx, Fs);
            if (Fs.Num() > 1)
                AddIssue(C, EEngraveIssueCode::MixedMultiSubject, Idx, FName(), TEXT("同一個條件裡不能同時用「友方」「敵方」「任意」中的不同種類，請拆成兩個條件"));
        }
        if (!bQ && NodeIsMulti(N, *D))
            AddIssue(C, EEngraveIssueCode::MultiSubjectOutsideCondition, Idx, FName(),
                     FString::Printf(TEXT("「%s」用了友方／敵方／任意，只能放在比較之類的條件裡"), *D->DisplayName));
        for (const FEngraveSlotDef& SD : D->Slots)
        {
            if (SD.Kind != ESlotKind::Typed) { SC_EXIT(SpellExit, "FEngraveExpr::SetChild", "SD_Kind_ESlotKind_Typed"); continue; }
            const FEngraveFill* F = N.Fills.Find(SD.Name);
            if (F && F->Child != INDEX_NONE)
                CheckMulti(C, F->Child, bCondPath && bLogic && SD.Type == ESlotType::Condition, bQ, Depth + 1);
        }
    }

    TArray<FEngraveIssue> RunValidate(const FEngraveExpr& Expr, ESlotType RootType, bool bAction)
    {
        TArray<FEngraveIssue> Out;
        FValidateCtx C{ Expr, Out, TArray<uint8>() };
        if (!Expr.Nodes.IsValidIndex(Expr.Root))
        {
            AddIssue(C, EEngraveIssueCode::NoRoot, INDEX_NONE, FName(), TEXT("沒有放任何刻印"));
            SC_EXIT(SpellExit, "FEngraveExpr::SetChild", "Expr_Nodes_IsValidIndex_Expr_Root");
            return Out;
        }
        C.State.Init(0, Expr.Nodes.Num());
        const FEngraveDef* RD = FEngraveRegistry::Find(Expr.Nodes[Expr.Root].DefId);
        if (RD)
        {
            const bool bRoleOk = bAction ? (RD->Role == EEngraveRole::Action || RD->Role == EEngraveRole::Flow) : (RD->Role == EEngraveRole::Value || RD->Role == EEngraveRole::Rune);
            bool bTypeOk = true;
            if (!bAction)
            {
                ESlotType RootOut = RD->Output;
                bTypeOk = FEngraveTypes::Resolve(Expr, Expr.Root, RootOut) && FEngraveTypes::Accepts(RootType, RootOut);
            }
            if (!bRoleOk || !bTypeOk)
                AddIssue(C, EEngraveIssueCode::BadRootType, Expr.Root, FName(), FString::Printf(TEXT("「%s」的輸出型別不符"), *RD->DisplayName));
        }
        ValidateNode(C, Expr.Root, 0);
        CheckMulti(C, Expr.Root, !bAction && RootType == ESlotType::Condition, false, 0);
        return Out;
    }
}

TArray<FEngraveIssue> FEngraveValidator::Validate(const FEngraveExpr& Expr, ESlotType RootType)
{
    return RunValidate(Expr, RootType, false);
}

TArray<FEngraveIssue> FEngraveValidator::ValidateAction(const FEngraveExpr& Expr)
{
    return RunValidate(Expr, ESlotType::Number, true);
}

// ── 降階 ──────────────────────────────────────────────────────────

namespace
{
    template<typename T>
    FInstruction EngMakeInstr(EOpCode Op, const T& Args)
    {
        FInstruction I;
        I.OpCode  = Op;
        I.Payload = FInstancedStruct::Make<T>(Args);
        return I;
    }

    FName TempName(const FString& P, int32 Idx) { return FName(*FString::Printf(TEXT("%s_%d"), *P, Idx)); }

    const FEngraveSlotDef* FindSlot(const FEngraveDef& D, FName Slot)
    {
        for (const FEngraveSlotDef& S : D.Slots) if (S.Name == Slot) return &S;
        return nullptr;
    }

    // 下拉選單／文字的值（沒填用預設）
    FName OptionOf(const FEngraveInst& N, const FEngraveDef& D, FName Slot)
    {
        const FEngraveFill* F = N.Fills.Find(Slot);
        if (F && !F->Text.IsNone()) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "F_F_Text_IsNone", TEXT("")); return F->Text; }
        const FEngraveSlotDef* S = FindSlot(D, Slot);
        return S ? S->DefaultOption : FName();
    }

    uint8 MathOpOf(FName Op)
    {
        if (Op == TEXT("-")) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "Op_TEXT", TEXT("")); return MathOpKind::Sub; }
        if (Op == TEXT("*")) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "Op_TEXT", TEXT("")); return MathOpKind::Mul; }
        if (Op == TEXT("/")) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "Op_TEXT", TEXT("")); return MathOpKind::Div; }
        return MathOpKind::Add;
    }

    struct FLowerCtx
    {
        const FEngraveExpr& E;
        FString             P;
        FName               BoundVar;   // 量詞子程式裡，多值對象（友方／敵方／任意）綁定的實體變數名；一般降階時為空
    };

    FNumRef LowerNumberNode(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps);
    FName   LowerEntityNode(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps);
    FName   LowerVectorNode(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps);
    FNumRef LowerCondAsNumber(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps);
    FName   LowerSubject(const FLowerCtx& C, int32 Idx, const FEngraveInst& N, const FEngraveDef& D, FName Slot, TArray<FInstruction>& Steps);
    FReadRuneArgs MakeReadRune(const FLowerCtx& C, int32 Idx, const FEngraveInst& N, const FEngraveDef& D, uint8 ResultKind, TArray<FInstruction>& Steps);
    FName   LowerRuneCondVar(const FLowerCtx& C, int32 Idx, const FEngraveInst& N, const FEngraveDef& D, TArray<FInstruction>& Steps);

    // 這個運算元（插槽）算出的型別（條件當數值、實體當座標）；沒放刻印就是字面數字
    ESlotType OperandValueType(const FLowerCtx& C, const FEngraveInst& N, FName Slot)
    {
        const FEngraveFill* F = N.Fills.Find(Slot);
        if (F && F->Child != INDEX_NONE)
        {
            ESlotType T = ESlotType::Number;
            if (FEngraveTypes::Resolve(C.E, F->Child, T))
                { SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "FEngraveTypes_Resolve_C_E_F_Child_T"); return T == ESlotType::Condition ? ESlotType::Number : (T == ESlotType::Entity ? ESlotType::Vector : T); }
        }
        return ESlotType::Number;
    }

    FNumRef LowerNumberSlot(const FLowerCtx& C, const FEngraveInst& N, const FEngraveDef& D, FName Slot, TArray<FInstruction>& Steps)
    {
        const FEngraveFill* F = N.Fills.Find(Slot);
        if (F && F->Child != INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "F_F_Child_INDEX_NONE", TEXT("")); return LowerNumberNode(C, F->Child, Steps); }
        const FEngraveSlotDef* S = FindSlot(D, Slot);
        return FNumRef::Lit((F && F->bHasNumber) ? F->Number : (S ? S->DefaultNumber : 0.f));
    }

    FName LowerEntitySlot(const FLowerCtx& C, const FEngraveInst& N, FName Slot, TArray<FInstruction>& Steps)
    {
        const FEngraveFill* F = N.Fills.Find(Slot);
        return (F && F->Child != INDEX_NONE) ? LowerEntityNode(C, F->Child, Steps) : FName();
    }

    FName LowerEntityNode(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps)
    {
        const FEngraveInst& N = C.E.Nodes[Idx];
        const FEngraveDef*  D = FEngraveRegistry::Find(N.DefId);
        if (!D) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "D", TEXT("")); return FName(); }
        if (N.DefId == TEXT("nearest_enemy"))
        {
            FEntityVarArgs A;
            A.EntityVar = TempName(C.P, Idx);
            A.Radius    = LowerNumberSlot(C, N, *D, FName(TEXT("radius")), Steps);
            A.Index     = LowerNumberSlot(C, N, *D, FName(TEXT("index")),  Steps);
            Steps.Add(EngMakeInstr(EOpCode::EntityNearest, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return A.EntityVar;
        }
        if (N.DefId == TEXT("self_entity"))
        {
            FEntityVarArgs A;
            A.EntityVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::EntitySelf, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return A.EntityVar;
        }
        // 符文（2026-01-01）
        if (N.DefId == TEXT("rune_entity")) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "N_DefId_TEXT_rune_entity", TEXT("")); return LowerSubject(C, Idx, N, *D, FName(TEXT("subject")), Steps); }
        if (N.DefId == TEXT("rune_eye_enemy") || N.DefId == TEXT("rune_locked") || N.DefId == TEXT("rune_attacker"))
            { SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT_rune_eye_enemy_N_DefId_TEXT_rune_locked_N_D"); return MakeReadRune(C, Idx, N, *D, 3, Steps).ResultVar; }
        if (N.DefId == TEXT("rune_any")) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "N_DefId_TEXT_rune_any", TEXT("")); return C.BoundVar; }
        return FName();
    }

    // 座標插槽：回傳存放該座標的向量變數名（沒填或填錯回傳空名，驗證階段已擋掉）
    FName LowerVectorSlot(const FLowerCtx& C, const FEngraveInst& N, FName Slot, TArray<FInstruction>& Steps)
    {
        const FEngraveFill* F = N.Fills.Find(Slot);
        return (F && F->Child != INDEX_NONE) ? LowerVectorNode(C, F->Child, Steps) : FName();
    }

    FName LowerVectorNode(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps)
    {
        const FEngraveInst& N = C.E.Nodes[Idx];
        const FEngraveDef*  D = FEngraveRegistry::Find(N.DefId);
        if (!D) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "D", TEXT("")); return FName(); }
        // 實體放進座標槽：自動取它的位置（使用者決定，照網頁原型）
        if (D->Output == ESlotType::Entity)
        {
            FEntityVarArgs V;
            V.EntityVar = LowerEntityNode(C, Idx, Steps);
            V.ResultVar = TempName(C.P + TEXT("p"), Idx);
            Steps.Add(EngMakeInstr(EOpCode::VecFromEntityVar, V));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "D_Output_ESlotType_Entity");
            return V.ResultVar;
        }
        // 座標的四則運算：座標＋－座標、座標×÷數值、數值×座標
        if (N.DefId == TEXT("math"))
        {
            const FName Op = OptionOf(N, *D, FName(TEXT("op")));
            const bool bVecA = OperandValueType(C, N, FName(TEXT("a"))) == ESlotType::Vector;
            const bool bVecB = OperandValueType(C, N, FName(TEXT("b"))) == ESlotType::Vector;
            if (bVecA && bVecB)
            {
                FVecBinopArgs B;
                B.VecA   = LowerVectorSlot(C, N, FName(TEXT("a")), Steps);
                B.VecB   = LowerVectorSlot(C, N, FName(TEXT("b")), Steps);
                B.Result = TempName(C.P, Idx);
                Steps.Add(EngMakeInstr(Op == FName(TEXT("-")) ? EOpCode::VecSub : EOpCode::VecAdd, B));
                SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "bVecA_bVecB");
                return B.Result;
            }
            // 座標與數值：乘用 VecScale；除以 n 先算 1/n（除以 0 的結果是 0，與純量的除法規則一致）
            const FName VecSlot = bVecA ? FName(TEXT("a")) : FName(TEXT("b"));
            const FName NumSlot = bVecA ? FName(TEXT("b")) : FName(TEXT("a"));
            FVecScaleArgs S;
            S.Vec    = LowerVectorSlot(C, N, VecSlot, Steps);
            FNumRef Scalar = LowerNumberSlot(C, N, *D, NumSlot, Steps);
            if (Op == FName(TEXT("/")))
            {
                FMathOpArgs Recip;
                Recip.Op        = MathOpKind::Div;
                Recip.A         = FNumRef::Lit(1.f);
                Recip.B         = Scalar;
                Recip.ResultVar = TempName(C.P + TEXT("r"), Idx);
                Steps.Add(EngMakeInstr(EOpCode::MathOp, Recip));
                Scalar = FNumRef::Ref(Recip.ResultVar);
            }
            S.Scalar = Scalar;
            S.Result = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::VecScale, S));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return S.Result;
        }
        if (N.DefId == TEXT("coord"))
        {
            FVecMakeArgs A;
            A.ResultName = TempName(C.P, Idx);
            A.X = LowerNumberSlot(C, N, *D, FName(TEXT("x")), Steps);
            A.Y = LowerNumberSlot(C, N, *D, FName(TEXT("y")), Steps);
            A.Z = LowerNumberSlot(C, N, *D, FName(TEXT("z")), Steps);
            Steps.Add(EngMakeInstr(EOpCode::VecMake, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return A.ResultName;
        }
        if (N.DefId == TEXT("entity_pos"))
        {
            FEntityVarArgs V;
            V.EntityVar = LowerEntitySlot(C, N, FName(TEXT("entity")), Steps);
            V.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::VecFromEntityVar, V));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return V.ResultVar;
        }
        if (N.DefId == TEXT("entity_facing"))
        {
            FEntityVarArgs V;
            V.EntityVar = LowerEntitySlot(C, N, FName(TEXT("entity")), Steps);
            V.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::VecFacingFromEntityVar, V));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return V.ResultVar;
        }
        if (N.DefId == TEXT("rune_aim_point") || N.DefId == TEXT("rune_anchor"))
            { SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT_rune_aim_point_N_DefId_TEXT_rune_anchor"); return MakeReadRune(C, Idx, N, *D, 1, Steps).ResultVar; }
        if (N.DefId == TEXT("rune_attr"))   // 符文「實體屬性」選位置／面向（Resolve 會把輸出型別變成座標）
        {
            FEntityVarArgs V;
            V.EntityVar = LowerSubject(C, Idx, N, *D, FName(TEXT("subject")), Steps);
            V.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(OptionOf(N, *D, FName(TEXT("attr"))) == FName(TEXT("facing")) ? EOpCode::VecFacingFromEntityVar : EOpCode::VecFromEntityVar, V));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return V.ResultVar;
        }
        if (N.DefId == TEXT("vec_op"))
        {
            FVecBinopArgs B;
            B.VecA   = LowerVectorSlot(C, N, FName(TEXT("a")), Steps);
            B.VecB   = LowerVectorSlot(C, N, FName(TEXT("b")), Steps);
            B.Result = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(OptionOf(N, *D, FName(TEXT("op"))) == FName(TEXT("-")) ? EOpCode::VecSub : EOpCode::VecAdd, B));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return B.Result;
        }
        return FName();
    }

    // ── 符文降階的共用小工具（2026-01-01）──
    // 字面數字（符文的 Literal 插槽）：沒填用預設值
    float LiteralOf(const FEngraveInst& N, const FEngraveDef& D, FName Slot)
    {
        const FEngraveFill* F = N.Fills.Find(Slot);
        if (F && F->bHasNumber) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "F_F_bHasNumber", TEXT("")); return F->Number; }
        const FEngraveSlotDef* S = FindSlot(D, Slot);
        return S ? S->DefaultNumber : 0.f;
    }

    // 符文的「對象」→ 實體變數名。單一對象各自取（自己、最近敵人、眼前敵人、鎖定目標、攻擊者）；
    // 多值對象（友方／敵方／任意）讀量詞子程式綁定的變數。失敗回空名（驗證階段已擋掉）。
    FName LowerSubject(const FLowerCtx& C, int32 Idx, const FEngraveInst& N, const FEngraveDef& D, FName Slot, TArray<FInstruction>& Steps)
    {
        const FName Subj = OptionOf(N, D, Slot);
        const FName Var  = TempName(C.P + TEXT("s") + Slot.ToString(), Idx);
        if (Subj == TEXT("self"))
        {
            FEntityVarArgs A; A.EntityVar = Var;
            Steps.Add(EngMakeInstr(EOpCode::EntitySelf, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "Subj_TEXT");
            return Var;
        }
        if (Subj == TEXT("nearest"))
        {
            FEntityVarArgs A; A.EntityVar = Var;
            A.Radius = FNumRef::Lit(LiteralOf(N, D, FName(TEXT("radius"))));
            A.Index  = FNumRef::Lit(LiteralOf(N, D, FName(TEXT("nth"))));
            Steps.Add(EngMakeInstr(EOpCode::EntityNearest, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "Subj_TEXT");
            return Var;
        }
        if (Subj == TEXT("eye_enemy") || Subj == TEXT("locked") || Subj == TEXT("attacker"))
        {
            FReadRuneArgs R;
            R.RuneId     = FName(*(FString(TEXT("rune_")) + Subj.ToString()));
            R.ResultVar  = Var;
            R.ResultKind = 3;
            R.Num1       = Subj == TEXT("eye_enemy") ? 30.f : 0.f;   // 眼前敵人的最大距離（格）預設值
            Steps.Add(EngMakeInstr(EOpCode::ReadRune, R));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "Subj_TEXT_Subj_TEXT_Subj_TEXT");
            return Var;
        }
        return C.BoundVar;   // ally／enemy／any
    }

    // 通用的符文讀值：插槽依定義順序分配——對象插槽（subject、subject_b）轉成實體變數；
    // 選單／文字依序放 Arg1、Arg2；字面數字依序放 Num1、Num2（有 subject 的符文，nth、radius 屬於對象，不算）。
    FReadRuneArgs MakeReadRune(const FLowerCtx& C, int32 Idx, const FEngraveInst& N, const FEngraveDef& D, uint8 ResultKind, TArray<FInstruction>& Steps)
    {
        FReadRuneArgs R;
        R.RuneId = N.DefId; R.ResultKind = ResultKind; R.ResultVar = TempName(C.P, Idx);
        const bool bHasSubject = FindSlot(D, FName(TEXT("subject"))) != nullptr;
        int32 ArgN = 0, NumN = 0;
        for (const FEngraveSlotDef& S : D.Slots)
        {
            if (S.Name == TEXT("subject")) { SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "S_Name_TEXT_subject"); R.EntityVar  = LowerSubject(C, Idx, N, D, S.Name, Steps); continue; }
            if (S.Name == TEXT("subject_b")) { SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "S_Name_TEXT_subject_b"); R.EntityVar2 = LowerSubject(C, Idx, N, D, S.Name, Steps); continue; }
            if (bHasSubject && (S.Name == TEXT("nth") || S.Name == TEXT("radius"))) { SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "bHasSubject_S_Name_TEXT_nth_S_Name_TEXT_radius"); continue; }
            if (S.Kind == ESlotKind::Literal)
            {
                const float V = LiteralOf(N, D, S.Name);
                if (NumN == 0) R.Num1 = V; else if (NumN == 1) R.Num2 = V;
                ++NumN;
            }
            else
            {
                const FName V = OptionOf(N, D, S.Name);
                if (ArgN == 0) R.Arg1 = V; else if (ArgN == 1) R.Arg2 = V;
                ++ArgN;
            }
        }
        Steps.Add(EngMakeInstr(EOpCode::ReadRune, R));
        return R;
    }

    // 條件型符文 → 存 0／1 的變數名（讀值步驟已加進 Steps）。自己的狀態「剛施加／剛解除」沿用既有的 ReadStatusEvent；其餘問提供者。
    FName LowerRuneCondVar(const FLowerCtx& C, int32 Idx, const FEngraveInst& N, const FEngraveDef& D, TArray<FInstruction>& Steps)
    {
        if (N.DefId == TEXT("rune_status") && OptionOf(N, D, FName(TEXT("subject"))) == FName(TEXT("self"))
            && OptionOf(N, D, FName(TEXT("mode"))) != FName(TEXT("has")))
        {
            FStatusEventArgs A;
            A.StatusId  = OptionOf(N, D, FName(TEXT("status")));
            A.bApplied  = OptionOf(N, D, FName(TEXT("mode"))) == FName(TEXT("applied"));
            A.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::ReadStatusEvent, A));
            return A.ResultVar;
        }
        return MakeReadRune(C, Idx, N, D, 2, Steps).ResultVar;
    }

    FNumRef LowerNumberNode(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps)
    {
        const FEngraveInst& N = C.E.Nodes[Idx];
        const FEngraveDef*  D = FEngraveRegistry::Find(N.DefId);
        if (!D) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "D", TEXT("")); return FNumRef::Lit(0.f); }

        // 條件放進數值槽：成立 1、不成立 0（使用者決定，照網頁原型）
        if (D->Output == ESlotType::Condition) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "D_Output_ESlotType_Condition", TEXT("")); return LowerCondAsNumber(C, Idx, Steps); }

        if (N.DefId == TEXT("dist"))
        {
            FVecBinopArgs Sub;
            Sub.VecA   = LowerVectorSlot(C, N, FName(TEXT("a")), Steps);
            Sub.VecB   = LowerVectorSlot(C, N, FName(TEXT("b")), Steps);
            Sub.Result = TempName(C.P + TEXT("d"), Idx);
            Steps.Add(EngMakeInstr(EOpCode::VecSub, Sub));
            FVecUnopArgs Len;
            Len.Vec    = Sub.Result;
            Len.Result = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::VecLength, Len));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return FNumRef::Ref(Len.Result);
        }
        if (N.DefId == TEXT("comp"))
        {
            FVecUnopArgs Get;
            Get.Vec       = LowerVectorSlot(C, N, FName(TEXT("v")), Steps);
            Get.Component = OptionOf(N, *D, FName(TEXT("axis")));
            Get.Result    = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::VecGetComp, Get));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return FNumRef::Ref(Get.Result);
        }

        if (N.DefId == TEXT("var"))
            { SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT_var"); return FNumRef::Ref(OptionOf(N, *D, FName(TEXT("name")))); }

        if (N.DefId == TEXT("player_stat"))
        {
            FReadStatArgs A;
            A.StatName  = OptionOf(N, *D, FName(TEXT("stat")));
            A.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::ReadPlayerStat, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return FNumRef::Ref(A.ResultVar);
        }
        if (N.DefId == TEXT("math"))
        {
            FMathOpArgs S;
            S.A         = LowerNumberSlot(C, N, *D, FName(TEXT("a")), Steps);
            S.B         = LowerNumberSlot(C, N, *D, FName(TEXT("b")), Steps);
            S.Op        = MathOpOf(OptionOf(N, *D, FName(TEXT("op"))));
            S.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::MathOp, S));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return FNumRef::Ref(S.ResultVar);
        }
        if (N.DefId == TEXT("near_count"))
        {
            FQueryArgs Q;
            Q.Radius    = LowerNumberSlot(C, N, *D, FName(TEXT("radius")), Steps);
            Q.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::QueryNearCount, Q));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return FNumRef::Ref(Q.ResultVar);
        }
        if (N.DefId == TEXT("near_projectile_count"))
        {
            FQueryArgs Q;
            Q.Radius    = LowerNumberSlot(C, N, *D, FName(TEXT("radius")), Steps);
            Q.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::QueryProjectileCount, Q));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return FNumRef::Ref(Q.ResultVar);
        }
        if (N.DefId == TEXT("entity_prop"))
        {
            FEntityVarArgs A;
            A.EntityVar = LowerEntitySlot(C, N, FName(TEXT("entity")), Steps);
            A.PropName  = OptionOf(N, *D, FName(TEXT("prop")));
            A.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::GetEntityPropOf, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return FNumRef::Ref(A.ResultVar);
        }
        // ── 符文（2026-01-01）──
        if (N.DefId == TEXT("rune_attr"))
        {
            FEntityVarArgs A;
            A.EntityVar = LowerSubject(C, Idx, N, *D, FName(TEXT("subject")), Steps);
            A.PropName  = OptionOf(N, *D, FName(TEXT("attr")));
            A.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::GetEntityPropOf, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return FNumRef::Ref(A.ResultVar);
        }
        if (N.DefId == TEXT("rune_near_count") || N.DefId == TEXT("rune_near_projectile_count"))
        {
            FQueryArgs Q;
            Q.Radius    = FNumRef::Lit(LiteralOf(N, *D, FName(TEXT("radius"))));
            Q.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(N.DefId == TEXT("rune_near_count") ? EOpCode::QueryNearCount : EOpCode::QueryProjectileCount, Q));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT_N_DefId_TEXT");
            return FNumRef::Ref(Q.ResultVar);
        }
        if (D->Role == EEngraveRole::Rune && D->Output == ESlotType::Number)
            { SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "D_Role_EEngraveRole_Rune_D_Output_ESlotType_Number"); return FNumRef::Ref(MakeReadRune(C, Idx, N, *D, 0, Steps).ResultVar); }
        return FNumRef::Lit(0.f);
    }

    // 條件 → 0／1 的數值（不用跳轉：只用 StoreCompare 與 MathOp，所以能嵌在任何指令序列裡）
    FNumRef LowerCondAsNumber(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps)
    {
        const FEngraveInst& N = C.E.Nodes[Idx];
        const FEngraveDef*  D = FEngraveRegistry::Find(N.DefId);
        if (!D) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "D", TEXT("")); return FNumRef::Lit(0.f); }
        auto Store = [&](const FNumRef& L, FName Op, const FNumRef& R) -> FNumRef
        {
            FStoreCompareArgs S;
            S.Left = L; S.Right = R; S.Op = Op;
            S.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::StoreCompare, S));
            return FNumRef::Ref(S.ResultVar);
        };
        auto Math = [&](uint8 Op, const FNumRef& A, const FNumRef& B, const TCHAR* Tag) -> FNumRef
        {
            FMathOpArgs M;
            M.Op = Op; M.A = A; M.B = B;
            M.ResultVar = TempName(C.P + Tag, Idx);
            Steps.Add(EngMakeInstr(EOpCode::MathOp, M));
            return FNumRef::Ref(M.ResultVar);
        };
        if (N.DefId == TEXT("cmp"))
        {
            const FName Op = OptionOf(N, *D, FName(TEXT("op")));
            if (OperandValueType(C, N, FName(TEXT("left"))) == ESlotType::Vector)
            {
                FVecBinopArgs Diff;
                Diff.VecA   = LowerVectorSlot(C, N, FName(TEXT("left")),  Steps);
                Diff.VecB   = LowerVectorSlot(C, N, FName(TEXT("right")), Steps);
                Diff.Result = TempName(C.P + TEXT("d"), Idx);
                Steps.Add(EngMakeInstr(EOpCode::VecSub, Diff));
                FVecUnopArgs Len;
                Len.Vec    = Diff.Result;
                Len.Result = TempName(C.P + TEXT("l"), Idx);
                Steps.Add(EngMakeInstr(EOpCode::VecLength, Len));
                SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "OperandValueType_C_N_FName_TEXT_ESlotType_Vector");
                return Store(FNumRef::Ref(Len.Result), Op == FName(TEXT("!=")) ? FName(TEXT("!=")) : FName(TEXT("==")), FNumRef::Lit(0.f));
            }
            const FNumRef L = LowerNumberSlot(C, N, *D, FName(TEXT("left")),  Steps);
            const FNumRef R = LowerNumberSlot(C, N, *D, FName(TEXT("right")), Steps);
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return Store(L, Op, R);
        }
        if (N.DefId == TEXT("and") || N.DefId == TEXT("or") || N.DefId == TEXT("xor"))
        {
            const FNumRef A = LowerNumberSlot(C, N, *D, FName(TEXT("a")), Steps);
            const FNumRef B = LowerNumberSlot(C, N, *D, FName(TEXT("b")), Steps);
            if (N.DefId == TEXT("and")) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "N_DefId_TEXT_and", TEXT("")); return Math(MathOpKind::Mul, A, B, TEXT("m")); }
            if (N.DefId == TEXT("xor")) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "N_DefId_TEXT_xor", TEXT("")); return Store(A, FName(TEXT("!=")), B); }
            return Store(Math(MathOpKind::Add, A, B, TEXT("s")), FName(TEXT(">")), FNumRef::Lit(0.f));
        }
        if (N.DefId == TEXT("not"))
        {
            const FNumRef A = LowerNumberSlot(C, N, *D, FName(TEXT("a")), Steps);
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return Store(A, FName(TEXT("==")), FNumRef::Lit(0.f));
        }
        if (N.DefId == TEXT("took_damage"))
        {
            FReadStatArgs A;
            A.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::ReadTookDamage, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return FNumRef::Ref(A.ResultVar);
        }
        if (N.DefId == TEXT("status_event"))
        {
            FStatusEventArgs A;
            A.StatusId  = OptionOf(N, *D, FName(TEXT("status")));
            A.bApplied  = OptionOf(N, *D, FName(TEXT("kind"))) != FName(TEXT("removed"));
            A.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::ReadStatusEvent, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return FNumRef::Ref(A.ResultVar);
        }
        if (D->Role == EEngraveRole::Rune && D->Output == ESlotType::Condition && N.DefId != TEXT("took_damage"))
            { SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "D_Role_EEngraveRole_Rune_D_Output_ESlotType_Condition_N_"); return FNumRef::Ref(LowerRuneCondVar(C, Idx, N, *D, Steps)); }
        return FNumRef::Lit(0.f);
    }

    int32 LowerCondNode(const FLowerCtx& C, int32 Idx, FCondExpr& Out);

    // 量詞節點（plan-技能符文.md 3.3）：這棵子樹用了多值對象（友方／敵方／任意）→ 整棵編成一段條件子程式，
    // 放進 AnyEntityCond 指令；執行時對候選實體逐一跑，有一個成立就成立。回傳新葉節點索引。
    int32 LowerQuantified(const FLowerCtx& C, int32 Idx, FCondExpr& Out)
    {
        TSet<uint8> Fs;
        CollectSubtreeFilters(C.E, Idx, Fs);
        FLowerCtx Sub{ C.E, C.P + TEXT("q") + FString::FromInt(Idx), FName(*FString::Printf(TEXT("_any_%s_%d"), *C.P, Idx)) };
        FCondExpr SubCond;
        const int32 SubRoot = LowerCondNode(Sub, Idx, SubCond);
        if (SubRoot == INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "SubRoot_INDEX_NONE", TEXT("")); return INDEX_NONE; }
        SubCond.Root = SubRoot;
        FAnyEntityArgs A;
        A.Filter    = 0;
        for (const uint8 F : Fs) { A.Filter = F; break; }   // 驗證已保證只有一種篩選
        A.SubCode   = FSpellCompiler::CompileGuard(SubCond);
        A.BindVar   = Sub.BoundVar;
        A.ResultVar = TempName(C.P + TEXT("a"), Idx);
        FConditionArgs Cond;
        Cond.Type    = EConditionType::VarBool;
        Cond.BoolVar = A.ResultVar;
        const int32 Leaf = Out.AddLeaf(Cond);
        Out.Nodes[Leaf].PreCode.Add(EngMakeInstr(EOpCode::AnyEntityCond, A));
        return Leaf;
    }

    // 這個節點是不是量詞節點：輸出條件、不是邏輯運算、子樹用了多值對象，而且現在不在量詞子程式裡
    bool IsQuantifierNode(const FLowerCtx& C, int32 Idx)
    {
        if (!C.BoundVar.IsNone()) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "C_BoundVar_IsNone", TEXT("")); return false; }
        const FEngraveInst& N = C.E.Nodes[Idx];
        const FEngraveDef* D = FEngraveRegistry::Find(N.DefId);
        if (!D || IsLogicOp(N.DefId)) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "D_IsLogicOp_N_DefId", TEXT("")); return false; }
        ESlotType Own = D->Output;
        FEngraveTypes::Resolve(C.E, Idx, Own);
        if (Own != ESlotType::Condition) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "Own_ESlotType_Condition", TEXT("")); return false; }
        TSet<uint8> Fs;
        CollectSubtreeFilters(C.E, Idx, Fs);
        return Fs.Num() > 0;
    }

    int32 LowerCondSlot(const FLowerCtx& C, const FEngraveInst& N, FName Slot, FCondExpr& Out)
    {
        const FEngraveFill* F = N.Fills.Find(Slot);
        return (F && F->Child != INDEX_NONE) ? LowerCondNode(C, F->Child, Out) : (int32)INDEX_NONE;
    }

    int32 LowerCondNode(const FLowerCtx& C, int32 Idx, FCondExpr& Out)
    {
        const FEngraveInst& N = C.E.Nodes[Idx];
        const FEngraveDef*  D = FEngraveRegistry::Find(N.DefId);
        if (!D) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "D", TEXT("")); return INDEX_NONE; }
        if (IsQuantifierNode(C, Idx)) { SC_DECISION_CHANGE(SpellExit, "FEngraveValidator::ValidateAction", false, "IsQuantifierNode_C_Idx", TEXT("")); return LowerQuantified(C, Idx, Out); }

        // 數值放進條件槽：不等於 0 就成立（使用者決定，照網頁原型）
        ESlotType OwnType = D->Output;
        FEngraveTypes::Resolve(C.E, Idx, OwnType);
        if (OwnType == ESlotType::Number)
        {
            TArray<FInstruction> Steps;
            FConditionArgs Cond;
            Cond.Type  = EConditionType::Compare;
            Cond.Left  = LowerNumberNode(C, Idx, Steps);
            Cond.Right = FNumRef::Lit(0.f);
            Cond.Op    = FName(TEXT("!="));
            const int32 Leaf = Out.AddLeaf(Cond);
            Out.Nodes[Leaf].PreCode = Steps;
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "OwnType_ESlotType_Number");
            return Leaf;
        }
        if (N.DefId == TEXT("xor"))
        {
            TArray<FInstruction> Steps;
            FConditionArgs Cond;
            Cond.Type  = EConditionType::Compare;
            Cond.Left  = LowerNumberSlot(C, N, *D, FName(TEXT("a")), Steps);
            Cond.Right = LowerNumberSlot(C, N, *D, FName(TEXT("b")), Steps);
            Cond.Op    = FName(TEXT("!="));
            const int32 Leaf = Out.AddLeaf(Cond);
            Out.Nodes[Leaf].PreCode = Steps;
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return Leaf;
        }
        if (N.DefId == TEXT("cmp") && OperandValueType(C, N, FName(TEXT("left"))) == ESlotType::Vector)
        {
            // 座標比較：兩點相減、取長度，長度與 0 比較（只有 ==、!=）
            TArray<FInstruction> Steps;
            FVecBinopArgs Diff;
            Diff.VecA   = LowerVectorSlot(C, N, FName(TEXT("left")),  Steps);
            Diff.VecB   = LowerVectorSlot(C, N, FName(TEXT("right")), Steps);
            Diff.Result = TempName(C.P + TEXT("d"), Idx);
            Steps.Add(EngMakeInstr(EOpCode::VecSub, Diff));
            FVecUnopArgs Len;
            Len.Vec    = Diff.Result;
            Len.Result = TempName(C.P + TEXT("l"), Idx);
            Steps.Add(EngMakeInstr(EOpCode::VecLength, Len));
            FConditionArgs Cond;
            Cond.Type  = EConditionType::Compare;
            Cond.Left  = FNumRef::Ref(Len.Result);
            Cond.Right = FNumRef::Lit(0.f);
            Cond.Op    = OptionOf(N, *D, FName(TEXT("op"))) == FName(TEXT("!=")) ? FName(TEXT("!=")) : FName(TEXT("=="));
            const int32 Leaf = Out.AddLeaf(Cond);
            Out.Nodes[Leaf].PreCode = Steps;
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT_OperandValueType_C_N_FName_TEXT_ESlotType_V");
            return Leaf;
        }

        if (N.DefId == TEXT("and") || N.DefId == TEXT("or"))
        {
            const int32 A = LowerCondSlot(C, N, FName(TEXT("a")), Out);
            const int32 B = LowerCondSlot(C, N, FName(TEXT("b")), Out);
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT_N_DefId_TEXT");
            return N.DefId == TEXT("and") ? Out.AddAnd(A, B) : Out.AddOr(A, B);
        }
        if (N.DefId == TEXT("not"))
        {
            const int32 A = LowerCondSlot(C, N, FName(TEXT("a")), Out);
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return Out.AddNot(A);
        }
        if (N.DefId == TEXT("cmp"))
        {
            TArray<FInstruction> Steps;
            FConditionArgs Cond;
            Cond.Type  = EConditionType::Compare;
            Cond.Left  = LowerNumberSlot(C, N, *D, FName(TEXT("left")),  Steps);
            Cond.Right = LowerNumberSlot(C, N, *D, FName(TEXT("right")), Steps);
            Cond.Op    = OptionOf(N, *D, FName(TEXT("op")));
            const int32 Leaf = Out.AddLeaf(Cond);
            Out.Nodes[Leaf].PreCode = Steps;
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return Leaf;
        }
        if (N.DefId == TEXT("took_damage"))
        {
            FReadStatArgs A;
            A.ResultVar = TempName(C.P, Idx);
            FConditionArgs Cond;
            Cond.Type    = EConditionType::VarBool;
            Cond.BoolVar = A.ResultVar;
            const int32 Leaf = Out.AddLeaf(Cond);
            Out.Nodes[Leaf].PreCode.Add(EngMakeInstr(EOpCode::ReadTookDamage, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return Leaf;
        }
        if (N.DefId == TEXT("status_event"))
        {
            FStatusEventArgs A;
            A.StatusId  = OptionOf(N, *D, FName(TEXT("status")));
            A.bApplied  = OptionOf(N, *D, FName(TEXT("kind"))) != FName(TEXT("removed"));
            A.ResultVar = TempName(C.P, Idx);
            FConditionArgs Cond;
            Cond.Type    = EConditionType::VarBool;
            Cond.BoolVar = A.ResultVar;
            const int32 Leaf = Out.AddLeaf(Cond);
            Out.Nodes[Leaf].PreCode.Add(EngMakeInstr(EOpCode::ReadStatusEvent, A));
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "N_DefId_TEXT");
            return Leaf;
        }
        if (D->Role == EEngraveRole::Rune && D->Output == ESlotType::Condition && N.DefId != TEXT("took_damage"))
        {
            TArray<FInstruction> Steps;
            FConditionArgs Cond;
            Cond.Type    = EConditionType::VarBool;
            Cond.BoolVar = LowerRuneCondVar(C, Idx, N, *D, Steps);
            const int32 Leaf = Out.AddLeaf(Cond);
            Out.Nodes[Leaf].PreCode = Steps;
            SC_EXIT(SpellExit, "FEngraveValidator::ValidateAction", "D_Role_EEngraveRole_Rune_D_Output_ESlotType_Condition_N_");
            return Leaf;
        }
        return INDEX_NONE;
    }
}

bool FEngraveLowering::LowerCondition(const FEngraveExpr& Expr, const FString& TempPrefix,
                                      FCondExpr& Out, TArray<FEngraveIssue>& Issues)
{
    Issues = FEngraveValidator::Validate(Expr, ESlotType::Condition);
    if (Issues.Num() > 0) { SC_DECISION_CHANGE(SpellExit, "FEngraveLowering::LowerCondition", false, "Issues_Num_0", TEXT("")); return false; }
    Out = FCondExpr();
    const FLowerCtx C{ Expr, TempPrefix };
    const int32 Root = LowerCondNode(C, Expr.Root, Out);
    if (Root == INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "FEngraveLowering::LowerCondition", false, "Root_INDEX_NONE", TEXT("")); return false; }
    Out.Root = Root;
    return true;
}

bool FEngraveLowering::LowerNumber(const FEngraveExpr& Expr, const FString& TempPrefix,
                                   TArray<FInstruction>& OutSteps, FNumRef& OutResult, TArray<FEngraveIssue>& Issues)
{
    Issues = FEngraveValidator::Validate(Expr, ESlotType::Number);
    if (Issues.Num() > 0) { SC_DECISION_CHANGE(SpellExit, "FEngraveLowering::LowerNumber", false, "Issues_Num_0", TEXT("")); return false; }
    const FLowerCtx C{ Expr, TempPrefix };
    OutResult = LowerNumberNode(C, Expr.Root, OutSteps);
    return true;
}

bool FEngraveLowering::LowerAction(const FEngraveExpr& Expr, const FString& TempPrefix,
                                   TArray<FInstruction>& OutSteps, TArray<FEngraveIssue>& Issues)
{
    Issues = FEngraveValidator::ValidateAction(Expr);
    if (Issues.Num() > 0) { SC_DECISION_CHANGE(SpellExit, "FEngraveLowering::LowerAction", false, "Issues_Num_0", TEXT("")); return false; }
    const FLowerCtx C{ Expr, TempPrefix };
    const int32 Root = Expr.Root;
    const FEngraveInst& N = Expr.Nodes[Root];
    const FEngraveDef*  D = FEngraveRegistry::Find(N.DefId);
    if (!D) { SC_DECISION_CHANGE(SpellExit, "FEngraveLowering::LowerAction", false, "D", TEXT("")); return false; }

    auto Fail = [&](const TCHAR* Msg)
    {
        FEngraveIssue I; I.Code = EEngraveIssueCode::SlotTypeMismatch; I.Inst = Root; I.Message = Msg;
        Issues.Add(I);
        return false;
    };

    if (N.DefId == TEXT("set_var"))
    {
        FSetVarArgs A;
        A.VarName = OptionOf(N, *D, FName(TEXT("name")));
        A.Value   = LowerNumberSlot(C, N, *D, FName(TEXT("value")), OutSteps);
        OutSteps.Add(EngMakeInstr(EOpCode::SetVar, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("set_entity_prop"))
    {
        FEntityVarArgs A;
        A.EntityVar = LowerEntitySlot(C, N, FName(TEXT("entity")), OutSteps);
        A.PropName  = OptionOf(N, *D, FName(TEXT("prop")));
        A.Value     = LowerNumberSlot(C, N, *D, FName(TEXT("value")), OutSteps);
        OutSteps.Add(EngMakeInstr(EOpCode::StoreEntityPropOf, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("move_to_entity"))
    {
        FEntityVarArgs V;
        V.EntityVar = LowerEntitySlot(C, N, FName(TEXT("entity")), OutSteps);
        V.ResultVar = TempName(C.P, Root);
        OutSteps.Add(EngMakeInstr(EOpCode::VecFromEntityVar, V));
        FMoveSelfToArgs M;
        M.Vec = V.ResultVar;
        OutSteps.Add(EngMakeInstr(EOpCode::MoveSelfTo, M));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("teleport_to"))
    {
        FMoveSelfToArgs M;
        M.Vec = LowerVectorSlot(C, N, FName(TEXT("dest")), OutSteps);
        OutSteps.Add(EngMakeInstr(EOpCode::MoveSelfTo, M));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("apply_status"))
    {
        const FEngraveFill* F = N.Fills.Find(FName(TEXT("level")));
        if (F && F->Child != INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "FEngraveLowering::LowerAction", false, "F_F_Child_INDEX_NONE", TEXT("")); return Fail(TEXT("「施加狀態」的等級只能直接輸入數字")); }
        FApplyGasEffectArgs A;
        A.StatusTagLeaf = OptionOf(N, *D, FName(TEXT("status")));
        A.Level         = (F && F->bHasNumber) ? F->Number : 1.f;
        A.bSelf         = OptionOf(N, *D, FName(TEXT("target"))) == FName(TEXT("self"));
        OutSteps.Add(EngMakeInstr(EOpCode::ApplyStatus, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("broadcast"))
    {
        FBroadcastArgs A;
        A.SignalName = OptionOf(N, *D, FName(TEXT("signal")));
        OutSteps.Add(EngMakeInstr(EOpCode::Broadcast, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("anchor") || N.DefId == TEXT("rollback"))
    {
        FSnapshotArgs A;
        A.Radius = LowerNumberSlot(C, N, *D, FName(TEXT("radius")), OutSteps);
        OutSteps.Add(EngMakeInstr(N.DefId == TEXT("anchor") ? EOpCode::AnchorSnapshot : EOpCode::RollbackSnapshot, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT_N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("wait"))
    {
        FWaitArgs A;
        A.Duration = LowerNumberSlot(C, N, *D, FName(TEXT("seconds")), OutSteps);
        OutSteps.Add(EngMakeInstr(EOpCode::Wait, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("loop_break") || N.DefId == TEXT("loop_continue"))
    {
        // 負載是占位用的空結構；編譯器依所在迴圈補上實際的跳轉目標
        OutSteps.Add(EngMakeInstr(N.DefId == TEXT("loop_break") ? EOpCode::LoopBreak : EOpCode::LoopContinue, FLoopBreakArgs{}));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT_N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("proj_split"))
    {
        // 數量只能直接輸入數字（編進呼叫名稱 "__proj_split:N"，由遊戲端的 InvokeTotemFn 在執行時處理）
        const FEngraveFill* F = N.Fills.Find(FName(TEXT("count")));
        if (F && F->Child != INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "FEngraveLowering::LowerAction", false, "F_F_Child_INDEX_NONE", TEXT("")); return Fail(TEXT("「投射物分裂」的數量只能直接輸入數字")); }
        FInvokeTotemArgs A;
        A.SlotRef = FName(*FString::Printf(TEXT("__proj_split:%d"), ProjectileSplit::ClampPieces((F && F->bHasNumber) ? F->Number : float(ProjectileSplit::DefaultPieces))));
        OutSteps.Add(EngMakeInstr(EOpCode::InvokeTotem, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("proj_rotate"))
    {
        const FEngraveFill* F = N.Fills.Find(FName(TEXT("arg")));
        FInvokeTotemArgs A;
        FString Arg = (F && !F->Text.IsNone()) ? F->Text.ToString() : FString(TEXT("x 90"));
        Arg = Arg.TrimStartAndEnd().Replace(TEXT(" "), TEXT(":"));
        A.SlotRef = FName(*(TEXT("__proj_rotate:") + Arg));
        OutSteps.Add(EngMakeInstr(EOpCode::InvokeTotem, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("proj_phase") || N.DefId == TEXT("proj_accel"))
    {
        const bool bPhase = N.DefId == TEXT("proj_phase");
        const FEngraveFill* F = N.Fills.Find(FName(bPhase ? TEXT("dist") : TEXT("percent")));
        if (F && F->Child != INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "FEngraveLowering::LowerAction", false, "F_F_Child_INDEX_NONE", TEXT("")); return Fail(TEXT("這個動作的數值只能直接輸入數字")); }
        FInvokeTotemArgs A;
        const float V = (F && F->bHasNumber) ? F->Number : (bPhase ? 5.f : 50.f);
        A.SlotRef = FName(*FString::Printf(TEXT("%s:%g"), bPhase ? TEXT("__proj_phase") : TEXT("__proj_accel"), V));
        OutSteps.Add(EngMakeInstr(EOpCode::InvokeTotem, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT_N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("proj_wait_hit"))
    {
        FInvokeTotemArgs A;
        A.SlotRef = FName(TEXT("__proj_wait_hit"));
        OutSteps.Add(EngMakeInstr(EOpCode::InvokeTotem, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("call_define"))
    {
        // 以定義圖騰的名稱當 SlotRef；由遊戲端的 InvokeTotemFn 依名稱找到並執行該定義（見 spell-host-interface.md）
        FInvokeTotemArgs A;
        A.SlotRef = OptionOf(N, *D, FName(TEXT("name")));
        OutSteps.Add(EngMakeInstr(EOpCode::InvokeTotem, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("cast_spell"))
    {
        FInvokeSpellArgs A;
        A.SpellName = OptionOf(N, *D, FName(TEXT("spell")));
        OutSteps.Add(EngMakeInstr(EOpCode::InvokeSpell, A));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    if (N.DefId == TEXT("bullet_control") || N.DefId == TEXT("fps_shoot"))
    {
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT_N_DefId_TEXT");
        return true;   // 還沒有執行端效果：不產生指令（放了不會報錯，也不會有作用）
    }
    if (N.DefId == TEXT("terminate"))
    {
        OutSteps.Add(EngMakeInstr(EOpCode::Die, FJumpArgs{}));
        SC_EXIT(SpellExit, "FEngraveLowering::LowerAction", "N_DefId_TEXT");
        return true;
    }
    return Fail(TEXT("這個動作刻印還沒有降階實作"));
}
