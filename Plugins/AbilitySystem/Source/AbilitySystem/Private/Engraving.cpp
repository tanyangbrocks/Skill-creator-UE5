#include "Engraving.h"
#include "NumExpr.h"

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

    TArray<FEngraveDef> BuildDefs()
    {
        const TArray<FName> CmpOps  = { FName(TEXT("==")), FName(TEXT("!=")), FName(TEXT("<")), FName(TEXT("<=")), FName(TEXT(">")), FName(TEXT(">=")) };
        const TArray<FName> MathOps = { FName(TEXT("+")), FName(TEXT("-")), FName(TEXT("*")), FName(TEXT("/")) };
        const TArray<FName> PlayerStats = { FName(TEXT("hp")), FName(TEXT("mp")), FName(TEXT("hpPct")), FName(TEXT("mpPct")) };
        const TArray<FName> EntityProps = { FName(TEXT("hp")), FName(TEXT("maxhp")), FName(TEXT("mp")), FName(TEXT("maxmp")),
                                            FName(TEXT("x")), FName(TEXT("y")), FName(TEXT("z")) };
        TArray<FEngraveDef> D;
        // 條件
        D.Add(Def(TEXT("cmp"), TEXT("比較"), ESlotType::Condition,
            { TypedSlot(TEXT("left"), ESlotType::Number), OptionSlot(TEXT("op"), CmpOps), TypedSlot(TEXT("right"), ESlotType::Number) }));
        D.Add(Def(TEXT("and"), TEXT("且"), ESlotType::Condition,
            { TypedSlot(TEXT("a"), ESlotType::Condition), TypedSlot(TEXT("b"), ESlotType::Condition) }));
        D.Add(Def(TEXT("or"), TEXT("或"), ESlotType::Condition,
            { TypedSlot(TEXT("a"), ESlotType::Condition), TypedSlot(TEXT("b"), ESlotType::Condition) }));
        D.Add(Def(TEXT("not"), TEXT("非"), ESlotType::Condition,
            { TypedSlot(TEXT("a"), ESlotType::Condition) }));
        D.Add(Def(TEXT("took_damage"), TEXT("本幀受到傷害"), ESlotType::Condition, {}));
        // 數值
        D.Add(Def(TEXT("var"), TEXT("取變數"), ESlotType::Number,
            { TextSlot(TEXT("name")) }));
        D.Add(Def(TEXT("player_stat"), TEXT("玩家屬性"), ESlotType::Number,
            { OptionSlot(TEXT("stat"), PlayerStats) }));
        D.Add(Def(TEXT("math"), TEXT("四則運算"), ESlotType::Number,
            { TypedSlot(TEXT("a"), ESlotType::Number), OptionSlot(TEXT("op"), MathOps), TypedSlot(TEXT("b"), ESlotType::Number) }));
        D.Add(Def(TEXT("near_count"), TEXT("附近敵人數量"), ESlotType::Number,
            { TypedSlot(TEXT("radius"), ESlotType::Number, 10.f) }));
        D.Add(Def(TEXT("entity_prop"), TEXT("敵人屬性"), ESlotType::Number,
            { TypedSlot(TEXT("entity"), ESlotType::Entity), OptionSlot(TEXT("prop"), EntityProps) }));
        // 實體
        D.Add(Def(TEXT("nearest_enemy"), TEXT("第 N 近的敵人"), ESlotType::Entity,
            { TypedSlot(TEXT("radius"), ESlotType::Number, 10.f), TypedSlot(TEXT("index"), ESlotType::Number, 0.f) }));
        return D;
    }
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

// ── 運算式編輯輔助 ────────────────────────────────────────────────

int32 FEngraveExpr::Add(FName DefId)
{
    FEngraveInst I; I.DefId = DefId;
    Nodes.Add(I);
    return Nodes.Num() - 1;
}

void FEngraveExpr::SetNumber(int32 Inst, FName Slot, float V)
{
    if (!Nodes.IsValidIndex(Inst)) return;
    FEngraveFill& F = Nodes[Inst].Fills.FindOrAdd(Slot);
    F.bHasNumber = true; F.Number = V;
}

void FEngraveExpr::SetText(int32 Inst, FName Slot, FName V)
{
    if (!Nodes.IsValidIndex(Inst)) return;
    Nodes[Inst].Fills.FindOrAdd(Slot).Text = V;
}

void FEngraveExpr::SetChild(int32 Inst, FName Slot, int32 Child)
{
    if (!Nodes.IsValidIndex(Inst)) return;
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
            return;
        }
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
            case ESlotKind::Typed:
                if (F && F->Child != INDEX_NONE)
                {
                    if (!C.E.Nodes.IsValidIndex(F->Child))
                    {
                        AddIssue(C, EEngraveIssueCode::BadChildIndex, Idx, SD.Name, TEXT("插槽內的刻印不存在"));
                        break;
                    }
                    if (Depth + 1 > FEngraveExpr::MaxDepth)
                    {
                        AddIssue(C, EEngraveIssueCode::TooDeep, Idx, SD.Name, TEXT("刻印巢狀太深"));
                        break;
                    }
                    if (C.State[F->Child] == 1)
                    {
                        AddIssue(C, EEngraveIssueCode::Cycle, Idx, SD.Name, TEXT("刻印不能放進自己裡面"));
                        break;
                    }
                    if (C.State[F->Child] == 2)
                    {
                        AddIssue(C, EEngraveIssueCode::SharedChild, Idx, SD.Name, TEXT("同一個刻印不能同時放在兩個插槽"));
                        break;
                    }
                    const FEngraveDef* CD = FEngraveRegistry::Find(C.E.Nodes[F->Child].DefId);
                    if (CD && CD->Output != SD.Type)
                        AddIssue(C, EEngraveIssueCode::SlotTypeMismatch, Idx, SD.Name,
                                 FString::Printf(TEXT("「%s」的「%s」插槽放不進「%s」"), *D->DisplayName, *SD.Name.ToString(), *CD->DisplayName));
                    ValidateNode(C, F->Child, Depth + 1);
                }
                else if (SD.Type != ESlotType::Number)
                {
                    AddIssue(C, EEngraveIssueCode::EmptySlot, Idx, SD.Name,
                             FString::Printf(TEXT("「%s」的「%s」插槽還沒放刻印"), *D->DisplayName, *SD.Name.ToString()));
                }
                break;
            }
        }
        C.State[Idx] = 2;
    }
}

TArray<FEngraveIssue> FEngraveValidator::Validate(const FEngraveExpr& Expr, ESlotType RootType)
{
    TArray<FEngraveIssue> Out;
    FValidateCtx C{ Expr, Out, TArray<uint8>() };
    if (!Expr.Nodes.IsValidIndex(Expr.Root))
    {
        AddIssue(C, EEngraveIssueCode::NoRoot, INDEX_NONE, FName(), TEXT("沒有放任何刻印"));
        return Out;
    }
    C.State.Init(0, Expr.Nodes.Num());
    const FEngraveDef* RD = FEngraveRegistry::Find(Expr.Nodes[Expr.Root].DefId);
    if (RD && RD->Output != RootType)
        AddIssue(C, EEngraveIssueCode::BadRootType, Expr.Root, FName(), FString::Printf(TEXT("「%s」的輸出型別不符"), *RD->DisplayName));
    ValidateNode(C, Expr.Root, 0);
    return Out;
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
        if (F && !F->Text.IsNone()) return F->Text;
        const FEngraveSlotDef* S = FindSlot(D, Slot);
        return S ? S->DefaultOption : FName();
    }

    uint8 MathOpOf(FName Op)
    {
        if (Op == TEXT("-")) return MathOpKind::Sub;
        if (Op == TEXT("*")) return MathOpKind::Mul;
        if (Op == TEXT("/")) return MathOpKind::Div;
        return MathOpKind::Add;
    }

    struct FLowerCtx
    {
        const FEngraveExpr& E;
        FString             P;
    };

    FNumRef LowerNumberNode(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps);
    FName   LowerEntityNode(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps);

    FNumRef LowerNumberSlot(const FLowerCtx& C, const FEngraveInst& N, const FEngraveDef& D, FName Slot, TArray<FInstruction>& Steps)
    {
        const FEngraveFill* F = N.Fills.Find(Slot);
        if (F && F->Child != INDEX_NONE) return LowerNumberNode(C, F->Child, Steps);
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
        if (!D) return FName();
        if (N.DefId == TEXT("nearest_enemy"))
        {
            FEntityVarArgs A;
            A.EntityVar = TempName(C.P, Idx);
            A.Radius    = LowerNumberSlot(C, N, *D, FName(TEXT("radius")), Steps);
            A.Index     = LowerNumberSlot(C, N, *D, FName(TEXT("index")),  Steps);
            Steps.Add(EngMakeInstr(EOpCode::EntityNearest, A));
            return A.EntityVar;
        }
        return FName();
    }

    FNumRef LowerNumberNode(const FLowerCtx& C, int32 Idx, TArray<FInstruction>& Steps)
    {
        const FEngraveInst& N = C.E.Nodes[Idx];
        const FEngraveDef*  D = FEngraveRegistry::Find(N.DefId);
        if (!D) return FNumRef::Lit(0.f);

        if (N.DefId == TEXT("var"))
            return FNumRef::Ref(OptionOf(N, *D, FName(TEXT("name"))));

        if (N.DefId == TEXT("player_stat"))
        {
            FReadStatArgs A;
            A.StatName  = OptionOf(N, *D, FName(TEXT("stat")));
            A.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::ReadPlayerStat, A));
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
            return FNumRef::Ref(S.ResultVar);
        }
        if (N.DefId == TEXT("near_count"))
        {
            FQueryArgs Q;
            Q.Radius    = LowerNumberSlot(C, N, *D, FName(TEXT("radius")), Steps);
            Q.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::QueryNearCount, Q));
            return FNumRef::Ref(Q.ResultVar);
        }
        if (N.DefId == TEXT("entity_prop"))
        {
            FEntityVarArgs A;
            A.EntityVar = LowerEntitySlot(C, N, FName(TEXT("entity")), Steps);
            A.PropName  = OptionOf(N, *D, FName(TEXT("prop")));
            A.ResultVar = TempName(C.P, Idx);
            Steps.Add(EngMakeInstr(EOpCode::GetEntityPropOf, A));
            return FNumRef::Ref(A.ResultVar);
        }
        return FNumRef::Lit(0.f);
    }

    int32 LowerCondNode(const FLowerCtx& C, int32 Idx, FCondExpr& Out);

    int32 LowerCondSlot(const FLowerCtx& C, const FEngraveInst& N, FName Slot, FCondExpr& Out)
    {
        const FEngraveFill* F = N.Fills.Find(Slot);
        return (F && F->Child != INDEX_NONE) ? LowerCondNode(C, F->Child, Out) : (int32)INDEX_NONE;
    }

    int32 LowerCondNode(const FLowerCtx& C, int32 Idx, FCondExpr& Out)
    {
        const FEngraveInst& N = C.E.Nodes[Idx];
        const FEngraveDef*  D = FEngraveRegistry::Find(N.DefId);
        if (!D) return INDEX_NONE;

        if (N.DefId == TEXT("and") || N.DefId == TEXT("or"))
        {
            const int32 A = LowerCondSlot(C, N, FName(TEXT("a")), Out);
            const int32 B = LowerCondSlot(C, N, FName(TEXT("b")), Out);
            return N.DefId == TEXT("and") ? Out.AddAnd(A, B) : Out.AddOr(A, B);
        }
        if (N.DefId == TEXT("not"))
        {
            const int32 A = LowerCondSlot(C, N, FName(TEXT("a")), Out);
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
            return Leaf;
        }
        return INDEX_NONE;
    }
}

bool FEngraveLowering::LowerCondition(const FEngraveExpr& Expr, const FString& TempPrefix,
                                      FCondExpr& Out, TArray<FEngraveIssue>& Issues)
{
    Issues = FEngraveValidator::Validate(Expr, ESlotType::Condition);
    if (Issues.Num() > 0) return false;
    Out = FCondExpr();
    const FLowerCtx C{ Expr, TempPrefix };
    const int32 Root = LowerCondNode(C, Expr.Root, Out);
    if (Root == INDEX_NONE) return false;
    Out.Root = Root;
    return true;
}

bool FEngraveLowering::LowerNumber(const FEngraveExpr& Expr, const FString& TempPrefix,
                                   TArray<FInstruction>& OutSteps, FNumRef& OutResult, TArray<FEngraveIssue>& Issues)
{
    Issues = FEngraveValidator::Validate(Expr, ESlotType::Number);
    if (Issues.Num() > 0) return false;
    const FLowerCtx C{ Expr, TempPrefix };
    OutResult = LowerNumberNode(C, Expr.Root, OutSteps);
    return true;
}
