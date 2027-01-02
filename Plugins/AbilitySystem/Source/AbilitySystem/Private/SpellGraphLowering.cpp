#include "SpellGraphLowering.h"
#include "DiagLog.h"

using namespace SpellGraphPorts;

namespace
{
    void AddUnsupported(TArray<FGraphIssue>& Issues, int32 NodeId, const TCHAR* Msg)
    {
        FGraphIssue I;
        I.Code     = EGraphIssueCode::Unsupported;
        I.Severity = EGraphIssueSeverity::Error;
        I.NodeId   = NodeId;
        I.Message  = Msg;
        Issues.Add(I);
    }

    // 把條件放進積木：有運算式用 "condExpr"，否則用單一比較 "cond"
    void SetCondition(FBlockNode& B, const FGraphPayload& P)
    {
        if (!P.CondExpr.IsEmpty())
            B.Params.Add(FName(TEXT("condExpr")), FInstancedStruct::Make<FCondExpr>(P.CondExpr));
        else
            B.Params.Add(FName(TEXT("cond")), FInstancedStruct::Make<FConditionArgs>(P.Cond));
    }

    TUniquePtr<FBlockNode> MakeBlock(EBlockType Type)
    {
        TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
        B->Type = Type;
        return B;
    }
}

namespace
{
    // 圖騰自己持有的動作（執行；2026-12-28 起重複、分流、選擇也有）降階後的積木，依序加進 Out
    void EmitOwnBlocks(const FGraphPayload& P, int32 NodeId, TArray<TUniquePtr<FBlockNode>>& Out)
    {
        for (const FGraphBlock& GB : P.Blocks)
        {
            TUniquePtr<FBlockNode> B = MakeBlock(GB.Type);
            B->Params = GB.Params;
            B->SourceNodeId = NodeId;
            Out.Add(MoveTemp(B));
        }
    }
}

bool FSpellGraphLowering::InvertCondition(const FConditionArgs& In, FConditionArgs& Out)
{
    if (In.Type != EConditionType::Compare) { SC_EXIT(SpellExit, "FSpellGraphLowering::InvertCondition", "In_Type_EConditionType_Compare"); return false; }
    Out = In;
    const FName Op = In.Op;
    if      (Op == FName(TEXT("==")))  Out.Op = FName(TEXT("!="));
    else if (Op == FName(TEXT("!=")))  Out.Op = FName(TEXT("=="));
    else if (Op == FName(TEXT("<")))   Out.Op = FName(TEXT(">="));
    else if (Op == FName(TEXT("<=")))  Out.Op = FName(TEXT(">"));
    else if (Op == FName(TEXT(">")))   Out.Op = FName(TEXT("<="));
    else if (Op == FName(TEXT(">=")))  Out.Op = FName(TEXT("<"));
    else return false;
    return true;
}

void FSpellGraphLowering::LowerPort(const FSpellGraph& Graph, const FSpellGraphPayloads& Payloads,
                                    const FGraphNode& Node, FName Port, TArray<TUniquePtr<FBlockNode>>& Out,
                                    TArray<FGraphIssue>& Issues, TSet<int32>& Visited)
{
    if (const int32* Child = Node.Ports.Find(Port))
        LowerChain(Graph, Payloads, *Child, Out, Issues, Visited);
}

// 沿著「之後」把同一層的節點串成積木列表；每個節點把自己的分支降階進它的積木
void FSpellGraphLowering::LowerChain(const FSpellGraph& Graph, const FSpellGraphPayloads& Payloads,
                                     int32 FirstId, TArray<TUniquePtr<FBlockNode>>& Out,
                                     TArray<FGraphIssue>& Issues, TSet<int32>& Visited)
{
    int32 Id = FirstId;
    while (Id != INDEX_NONE)
    {
        const FGraphNode* N = Graph.Find(Id);
        if (!N || N->Kind != EGraphNodeKind::Structure) { SC_EXIT(SpellExit, "FSpellGraphLowering::LowerChain", "N_N_Kind_EGraphNodeKind_Structure"); return; }
        if (Visited.Contains(Id)) { SC_EXIT(SpellExit, "FSpellGraphLowering::LowerChain", "Visited_Contains_Id"); return; }
        Visited.Add(Id);

        const FGraphPayload* P = Payloads.Find(Id);
        const FGraphPayload Empty;
        if (!P) P = &Empty;

        switch (N->Structure)
        {
        case EStructureKind::Require:
            break;   // 只會出現在門檻埠，不會在鏈上；由 LowerGuard／LowerDefine 處理
        case EStructureKind::Modify:
            break;   // 只會出現在改造埠，不會在鏈上；內容由 FNodeContentLowering::ReadModifyConfig 讀成技能設定，不輸出積木
        case EStructureKind::Choice:
        {
            EmitOwnBlocks(*P, Id, Out);   // 圖騰內的動作先執行，再依選擇規則進各支
            TUniquePtr<FBlockNode> B = MakeBlock(EBlockType::ChoiceGate);
            B->Arms.SetNum(N->BranchArms);
            for (int32 i = 0; i < N->BranchArms; ++i)
                LowerPort(Graph, Payloads, *N, Arm(i), B->Arms[i], Issues, Visited);
            B->SourceNodeId = Id;
            Out.Add(MoveTemp(B));
            break;
        }

        case EStructureKind::Execute:
            // 被動形態：每次執行到效果才扣 MP（不是啟動時一次扣完）
            if (Graph.Form == ESpellForm::Passive && P->MpCost > 0.f && P->Blocks.Num() > 0)
            {
                TUniquePtr<FBlockNode> Sp = MakeBlock(EBlockType::SpendMp);
                FSpendMpArgs SA; SA.Cost = P->MpCost;
                Sp->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FSpendMpArgs>(SA));
                Sp->SourceNodeId = Id;
                Out.Add(MoveTemp(Sp));
            }
            for (const FGraphBlock& GB : P->Blocks)
            {
                TUniquePtr<FBlockNode> B = MakeBlock(GB.Type);
                B->Params = GB.Params;
                B->SourceNodeId = Id;
                Out.Add(MoveTemp(B));
            }
            break;

        case EStructureKind::If:
            if (N->IfTrigger != EIfTrigger::WhileTrue)
            {
                // 邊緣觸發：不卡住的判斷，適合放在被動形態（每幀評估）。不成立時的分支沒有明確意義，不支援。
                if (N->Ports.Contains(Else()))
                {
                    AddUnsupported(Issues, Id, TEXT("邊緣觸發的「如果」不支援「不成立時」分支（每幀沒有邊緣時都會走，語意不明）"));
                    SC_EXIT(SpellExit, "FSpellGraphLowering::LowerChain", "N_Ports_Contains_Else");
                    break;
                }
                TUniquePtr<FBlockNode> B = MakeBlock(EBlockType::EdgeIf);
                SetCondition(*B, *P);
                FEdgeTestArgs EA;
                EA.Mode = N->IfTrigger == EIfTrigger::RisingEdge ? 0 : (N->IfTrigger == EIfTrigger::FallingEdge ? 1 : 2);
                B->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FEdgeTestArgs>(EA));
                B->SourceNodeId = Id;
                LowerPort(Graph, Payloads, *N, Then(), B->ThenBranch, Issues, Visited);
                Out.Add(MoveTemp(B));
                SC_EXIT(SpellExit, "FSpellGraphLowering::LowerChain", "N_IfTrigger_EIfTrigger_WhileTrue");
                break;
            }
            {
                TUniquePtr<FBlockNode> B = MakeBlock(EBlockType::If);
                SetCondition(*B, *P);
                B->SourceNodeId = Id;
                LowerPort(Graph, Payloads, *N, Then(), B->ThenBranch, Issues, Visited);
                LowerPort(Graph, Payloads, *N, Else(), B->ElseBranch, Issues, Visited);
                Out.Add(MoveTemp(B));
            }
            break;

        case EStructureKind::Repeat:
            {
                TUniquePtr<FBlockNode> B;
                switch (N->RepeatMode)
                {
                case ERepeatMode::Count:
                {
                    B = MakeBlock(EBlockType::RepeatN);
                    FRepeatPushArgs A;
                    A.Count = (P->bHasCount || !P->Count.Var.IsNone()) ? P->Count : FNumRef::Lit((float)N->RepeatCount);
                    B->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FRepeatPushArgs>(A));
                    break;
                }
                case ERepeatMode::While:
                    B = MakeBlock(EBlockType::RepeatWhile);
                    SetCondition(*B, *P);
                    break;
                case ERepeatMode::Until:
                {
                    // 直到 X ＝ 當 非X。單一比較條件直接取反運算符（與舊編輯器的積木樹一致）；
                    // 運算式或非比較條件則外包一層「非」。
                    B = MakeBlock(EBlockType::RepeatWhile);
                    FConditionArgs Inv;
                    if (P->CondExpr.IsEmpty() && InvertCondition(P->Cond, Inv))
                    {
                        B->Params.Add(FName(TEXT("cond")), FInstancedStruct::Make<FConditionArgs>(Inv));
                    }
                    else
                    {
                        FCondExpr Ex = P->CondExpr;
                        if (Ex.IsEmpty()) Ex.AddLeaf(P->Cond);
                        Ex.AddNot(Ex.Root);
                        B->Params.Add(FName(TEXT("condExpr")), FInstancedStruct::Make<FCondExpr>(Ex));
                    }
                    break;
                }
                case ERepeatMode::ForEachNearby:
                    B = MakeBlock(EBlockType::ForEachNearby);
                    B->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FQueryArgs>(P->Query));
                    break;
                }
                if (B)
                {
                    B->SourceNodeId = Id;
                    EmitOwnBlocks(*P, Id, B->LoopBody);   // 圖騰內的動作是每一輪的本體，之後才是本體埠接的鏈
                    LowerPort(Graph, Payloads, *N, Body(), B->LoopBody, Issues, Visited);
                    Out.Add(MoveTemp(B));
                }
            }
            break;

        case EStructureKind::Branch:
            EmitOwnBlocks(*P, Id, Out);   // 圖騰內的動作先執行，再依分流規則進各支
            if (N->BranchMode == EBranchMode::OddEven && N->BranchArms != 2)
            {
                AddUnsupported(Issues, Id, TEXT("「單雙交替」的分流只能有 2 支"));
                SC_EXIT(SpellExit, "FSpellGraphLowering::LowerChain", "N_BranchMode_EBranchMode_OddEven_N_BranchArms_2");
                break;
            }
            {
                const bool bTwoArmLegacy = (N->BranchArms == 2) && (N->BranchMode != EBranchMode::Sequential);
                TUniquePtr<FBlockNode> B;
                if (bTwoArmLegacy)
                {
                    // 2 支的隨機／單雙：沿用舊的 Then／Else 寫法，與舊編輯器產生的積木樹一致
                    B = MakeBlock(N->BranchMode == EBranchMode::Random
                        ? EBlockType::RandomChoice : EBlockType::AlternateTrigger);
                    LowerPort(Graph, Payloads, *N, Arm(0), B->ThenBranch, Issues, Visited);
                    LowerPort(Graph, Payloads, *N, Arm(1), B->ElseBranch, Issues, Visited);
                }
                else
                {
                    // N 支（或依序）：使用 Arms
                    B = MakeBlock(N->BranchMode == EBranchMode::Random
                        ? EBlockType::RandomChoice : EBlockType::SequentialGate);
                    B->Arms.SetNum(N->BranchArms);
                    for (int32 i = 0; i < N->BranchArms; ++i)
                        LowerPort(Graph, Payloads, *N, Arm(i), B->Arms[i], Issues, Visited);
                }
                B->SourceNodeId = Id;
                Out.Add(MoveTemp(B));
            }
            break;
        }

        const int32* Next = N->Ports.Find(After());
        Id = Next ? *Next : INDEX_NONE;
    }
}

bool FSpellGraphLowering::LowerGuard(const FSpellGraph& Graph, const FSpellGraphPayloads& Payloads,
                                     int32 OwnerId, FCondExpr& OutExpr)
{
    const int32 GateId = Graph.FindGate(OwnerId);
    const FGraphNode* G = Graph.Find(GateId);
    if (!G || G->Kind != EGraphNodeKind::Structure || G->Structure != EStructureKind::Require) { SC_EXIT(SpellExit, "FSpellGraphLowering::LowerGuard", "G_G_Kind_EGraphNodeKind_Structure_G_Structure_EStructure"); return false; }
    const FGraphPayload* P = Payloads.Find(GateId);
    FGraphPayload Empty;
    if (!P) P = &Empty;
    if (!P->CondExpr.IsEmpty()) OutExpr = P->CondExpr;
    else { OutExpr = FCondExpr(); OutExpr.AddLeaf(P->Cond); }
    return true;
}

FLowerResult FSpellGraphLowering::LowerEntry(const FSpellGraph& Graph, const FSpellGraphPayloads& Payloads)
{
    FLowerResult R;
    const FGraphNode* E = Graph.Find(Graph.EntryNodeId);
    if (!E || E->Kind != EGraphNodeKind::Energy) { SC_EXIT(SpellExit, "FSpellGraphLowering::LowerEntry", "E_E_Kind_EGraphNodeKind_Energy"); return R; }
    TSet<int32> Visited;
    LowerPort(Graph, Payloads, *E, Out(), R.Blocks, R.Issues, Visited);

    // 被動形態：整段每幀執行一次（永遠重複）；「剛成立」等邊緣觸發靠它每幀評估
    if (Graph.Form == ESpellForm::Passive && R.Blocks.Num() > 0)
    {
        TUniquePtr<FBlockNode> Loop = MakeBlock(EBlockType::PassiveLoop);
        Loop->LoopBody = MoveTemp(R.Blocks);
        Loop->SourceNodeId = E->Id;
        R.Blocks.Reset();
        R.Blocks.Add(MoveTemp(Loop));
    }
    return R;
}

FLowerResult FSpellGraphLowering::LowerDefine(const FSpellGraph& Graph, const FSpellGraphPayloads& Payloads, int32 DefineId)
{
    FLowerResult R;
    const FGraphNode* D = Graph.Find(DefineId);
    if (!D || D->Kind != EGraphNodeKind::Define) { SC_EXIT(SpellExit, "FSpellGraphLowering::LowerDefine", "D_D_Kind_EGraphNodeKind_Define"); return R; }
    TSet<int32> Visited;
    LowerPort(Graph, Payloads, *D, Body(), R.Blocks, R.Issues, Visited);

    // 使用條件：呼叫時先檢查，不符就整段略過（以「如果」包住 Body，不需要新增指令）
    FCondExpr Gate;
    if (LowerGuard(Graph, Payloads, DefineId, Gate) && R.Blocks.Num() > 0)
    {
        TUniquePtr<FBlockNode> If = MakeBlock(EBlockType::If);
        If->Params.Add(FName(TEXT("condExpr")), FInstancedStruct::Make<FCondExpr>(Gate));
        If->ThenBranch = MoveTemp(R.Blocks);
        If->SourceNodeId = Graph.FindGate(DefineId);
        R.Blocks.Reset();
        R.Blocks.Add(MoveTemp(If));
    }
    return R;
}
