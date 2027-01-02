#include "SpellGraph.h"
#include "DiagLog.h"
#include "ManaType.h"

uint8 SpellFormToActivationTypeValue(ESpellForm Form)
{
    switch (Form)
    {
    case ESpellForm::Instant: return (uint8)EAbilityActivationType::Instant;
    case ESpellForm::Declare: return (uint8)EAbilityActivationType::Declare;
    case ESpellForm::Passive: return (uint8)EAbilityActivationType::Sustained;
    }
    return (uint8)EAbilityActivationType::None;
}

// ── 建立 ────────────────────────────────────────────────

int32 FSpellGraph::AddEnergy()
{
    if (CountKind(EGraphNodeKind::Energy) >= MaxEnergyTotems) { SC_EXIT(SpellExit, "FSpellGraph::AddEnergy", "CountKind_EGraphNodeKind_Energy_MaxEnergyTotems"); return INDEX_NONE; }
    FGraphNode N;
    N.Id   = NextNodeId++;
    N.Kind = EGraphNodeKind::Energy;
    const int32 Id = N.Id;
    Nodes.Add(MoveTemp(N));
    if (EntryNodeId == INDEX_NONE) EntryNodeId = Id;   // 第一個放入的能量圖騰自動成為入口
    return Id;
}

int32 FSpellGraph::AddDefine(FName Name)
{
    FGraphNode N;
    N.Id   = NextNodeId++;
    N.Kind = EGraphNodeKind::Define;
    N.Name = Name;
    const int32 Id = N.Id;
    Nodes.Add(MoveTemp(N));
    return Id;
}

int32 FSpellGraph::AddStructure(EStructureKind Kind)
{
    FGraphNode N;
    N.Id        = NextNodeId++;
    N.Kind      = EGraphNodeKind::Structure;
    N.Structure = Kind;
    const int32 Id = N.Id;
    Nodes.Add(MoveTemp(N));
    return Id;
}

// ── 查詢 ────────────────────────────────────────────────

FGraphNode* FSpellGraph::Find(int32 Id)
{
    return Nodes.FindByPredicate([Id](const FGraphNode& N) { return N.Id == Id; });
}

const FGraphNode* FSpellGraph::Find(int32 Id) const
{
    return Nodes.FindByPredicate([Id](const FGraphNode& N) { return N.Id == Id; });
}

int32 FSpellGraph::CountKind(EGraphNodeKind Kind) const
{
    int32 Count = 0;
    for (const FGraphNode& N : Nodes)
        if (N.Kind == Kind) ++Count;
    return Count;
}

int32 FSpellGraph::FindParent(int32 ChildId, FName* OutPort) const
{
    for (const FGraphNode& N : Nodes)
    {
        for (const TPair<FName, int32>& P : N.Ports)
        {
            if (P.Value == ChildId)
            {
                if (OutPort) *OutPort = P.Key;
                SC_EXIT(SpellExit, "FSpellGraph::FindParent", "P_Value_ChildId");
                return N.Id;
            }
        }
    }
    return INDEX_NONE;
}

TArray<FName> FSpellGraph::PortsOf(const FGraphNode& Node)
{
    TArray<FName> Out;
    switch (Node.Kind)
    {
    case EGraphNodeKind::Energy:
        Out.Add(SpellGraphPorts::Out());
        Out.Add(SpellGraphPorts::Gate());
        Out.Add(SpellGraphPorts::Modify());
        break;
    case EGraphNodeKind::Define:
        Out.Add(SpellGraphPorts::Body());
        Out.Add(SpellGraphPorts::Gate());
        Out.Add(SpellGraphPorts::Modify());
        break;
    case EGraphNodeKind::Structure:
        switch (Node.Structure)
        {
        case EStructureKind::If:
            Out.Add(SpellGraphPorts::Then());
            Out.Add(SpellGraphPorts::Else());
            Out.Add(SpellGraphPorts::After());
            break;
        case EStructureKind::Repeat:
            Out.Add(SpellGraphPorts::Body());
            Out.Add(SpellGraphPorts::After());
            break;
        case EStructureKind::Branch:
        case EStructureKind::Choice:
            for (int32 i = 0; i < Node.BranchArms; ++i) Out.Add(SpellGraphPorts::Arm(i));
            Out.Add(SpellGraphPorts::After());
            break;
        case EStructureKind::Require:
        case EStructureKind::Modify:
            break;   // 沒有輸出埠
        case EStructureKind::Execute:
            Out.Add(SpellGraphPorts::After());
            break;
        }
        break;
    }
    return Out;
}

bool FSpellGraph::IsValidPort(const FGraphNode& Node, FName Port)
{
    return PortsOf(Node).Contains(Port);
}

TArray<int32> FSpellGraph::CollectChain(int32 Id) const
{
    TArray<int32> Result;
    TSet<int32> Seen;   // 防止資料損壞（有環）時無窮遞迴
    TArray<int32> Stack;
    Stack.Add(Id);
    while (Stack.Num() > 0)
    {
        const int32 Cur = Stack.Pop();
        if (Seen.Contains(Cur)) { SC_EXIT(SpellExit, "FSpellGraph::CollectChain", "Seen_Contains_Cur"); continue; }
        const FGraphNode* N = Find(Cur);
        if (!N) { SC_EXIT(SpellExit, "FSpellGraph::CollectChain", "N"); continue; }
        Seen.Add(Cur);
        Result.Add(Cur);
        // 依埠順序反向推入，使深度優先時先走第一個埠
        TArray<FName> Ports = PortsOf(*N);
        for (int32 i = Ports.Num() - 1; i >= 0; --i)
            if (const int32* Child = N->Ports.Find(Ports[i])) Stack.Add(*Child);
    }
    return Result;
}

// ── 編輯 ────────────────────────────────────────────────

EGraphConnectResult FSpellGraph::Connect(int32 ParentId, FName Port, int32 ChildId)
{
    if (ParentId == ChildId) { SC_EXIT(SpellExit, "FSpellGraph::Connect", "ParentId_ChildId"); return EGraphConnectResult::SelfLink; }
    FGraphNode* Parent = Find(ParentId);
    if (!Parent) { SC_EXIT(SpellExit, "FSpellGraph::Connect", "Parent"); return EGraphConnectResult::ParentNotFound; }
    FGraphNode* Child = Find(ChildId);
    if (!Child) { SC_EXIT(SpellExit, "FSpellGraph::Connect", "Child"); return EGraphConnectResult::ChildNotFound; }
    if (!IsValidPort(*Parent, Port)) { SC_EXIT(SpellExit, "FSpellGraph::Connect", "IsValidPort_Parent_Port"); return EGraphConnectResult::InvalidPort; }
    if (Parent->Ports.Contains(Port)) { SC_EXIT(SpellExit, "FSpellGraph::Connect", "Parent_Ports_Contains_Port"); return EGraphConnectResult::PortOccupied; }
    if (Child->Kind != EGraphNodeKind::Structure) { SC_EXIT(SpellExit, "FSpellGraph::Connect", "Child_Kind_EGraphNodeKind_Structure"); return EGraphConnectResult::ChildIsRoot; }
    // 門檻埠只接使用條件，使用條件也只能接門檻埠
    const bool bChildIsRequire = Child->Structure == EStructureKind::Require;
    if ((Port == SpellGraphPorts::Gate()) != bChildIsRequire) { SC_EXIT(SpellExit, "FSpellGraph::Connect", "Port_SpellGraphPorts_Gate_bChildIsRequire"); return EGraphConnectResult::InvalidPort; }
    // 改造埠只接改造圖騰，改造圖騰也只能接改造埠
    const bool bChildIsModify = Child->Structure == EStructureKind::Modify;
    if ((Port == SpellGraphPorts::Modify()) != bChildIsModify) { SC_EXIT(SpellExit, "FSpellGraph::Connect", "Port_SpellGraphPorts_Modify_bChildIsModify"); return EGraphConnectResult::InvalidPort; }
    if (FindParent(ChildId) != INDEX_NONE) { SC_EXIT(SpellExit, "FSpellGraph::Connect", "FindParent_ChildId_INDEX_NONE"); return EGraphConnectResult::ChildAlreadyLinked; }

    // 環檢查：從 Parent 一路往上游走，若遇到 Child 就會形成環
    int32 Cur = ParentId;
    for (int32 Guard = 0; Cur != INDEX_NONE && Guard <= Nodes.Num(); ++Guard)
    {
        if (Cur == ChildId) { SC_EXIT(SpellExit, "FSpellGraph::Connect", "Cur_ChildId"); return EGraphConnectResult::WouldCycle; }
        Cur = FindParent(Cur);
    }

    Parent->Ports.Add(Port, ChildId);
    return EGraphConnectResult::Ok;
}

bool FSpellGraph::Disconnect(int32 ChildId)
{
    FName Port;
    const int32 ParentId = FindParent(ChildId, &Port);
    if (ParentId == INDEX_NONE) { SC_EXIT(SpellExit, "FSpellGraph::Disconnect", "ParentId_INDEX_NONE"); return false; }
    FGraphNode* Parent = Find(ParentId);
    if (!Parent) { SC_EXIT(SpellExit, "FSpellGraph::Disconnect", "Parent"); return false; }
    Parent->Ports.Remove(Port);
    return true;
}

TArray<int32> FSpellGraph::RemoveWithChain(int32 Id)
{
    TArray<int32> Removed;
    if (!Find(Id)) { SC_EXIT(SpellExit, "FSpellGraph::RemoveWithChain", "Find_Id"); return Removed; }
    Removed = CollectChain(Id);
    Disconnect(Id);   // 先從上游拆下，免得上游留著指向已刪除節點的線
    const TSet<int32> RemovedSet(Removed);
    Nodes.RemoveAll([&RemovedSet](const FGraphNode& N) { return RemovedSet.Contains(N.Id); });

    if (RemovedSet.Contains(EntryNodeId))
    {
        EntryNodeId = INDEX_NONE;
        for (const FGraphNode& N : Nodes)
            if (N.Kind == EGraphNodeKind::Energy) { SC_EXIT(SpellExit, "FSpellGraph::RemoveWithChain", "N_Kind_EGraphNodeKind_Energy"); EntryNodeId = N.Id; break; }
    }
    return Removed;
}

bool FSpellGraph::SetEntry(int32 Id)
{
    const FGraphNode* N = Find(Id);
    if (!N || N->Kind != EGraphNodeKind::Energy) { SC_EXIT(SpellExit, "FSpellGraph::SetEntry", "N_N_Kind_EGraphNodeKind_Energy"); return false; }
    EntryNodeId = Id;
    return true;
}

bool FSpellGraph::AddManaType(int32 EnergyId, FName ManaType)
{
    FGraphNode* N = Find(EnergyId);
    if (!N || N->Kind != EGraphNodeKind::Energy || ManaType.IsNone()) { SC_EXIT(SpellExit, "FSpellGraph::AddManaType", "N_N_Kind_EGraphNodeKind_Energy_ManaType_IsNone"); return false; }
    if (N->ManaTypes.Contains(ManaType)) { SC_EXIT(SpellExit, "FSpellGraph::AddManaType", "N_ManaTypes_Contains_ManaType"); return false; }
    if (N->ManaTypes.Num() >= MaxManaPerEnergy) { SC_EXIT(SpellExit, "FSpellGraph::AddManaType", "N_ManaTypes_Num_MaxManaPerEnergy"); return false; }
    N->ManaTypes.Add(ManaType);
    return true;
}

bool FSpellGraph::RemoveManaType(int32 EnergyId, FName ManaType)
{
    FGraphNode* N = Find(EnergyId);
    if (!N || N->Kind != EGraphNodeKind::Energy) { SC_EXIT(SpellExit, "FSpellGraph::RemoveManaType", "N_N_Kind_EGraphNodeKind_Energy"); return false; }
    return N->ManaTypes.RemoveSingle(ManaType) > 0;
}

bool FSpellGraph::SetBranchArms(int32 BranchId, int32 Arms)
{
    FGraphNode* N = Find(BranchId);
    if (!N || N->Kind != EGraphNodeKind::Structure || N->Structure != EStructureKind::Branch) { SC_EXIT(SpellExit, "FSpellGraph::SetBranchArms", "N_N_Kind_EGraphNodeKind_Structure_N_Structure_EStructure"); return false; }
    if (Arms < MinBranchArms || Arms > MaxBranchArms) { SC_EXIT(SpellExit, "FSpellGraph::SetBranchArms", "Arms_MinBranchArms_Arms_MaxBranchArms"); return false; }
    for (int32 i = Arms; i < N->BranchArms; ++i)   // 縮減：被截掉的支不能還有連線
        if (N->Ports.Contains(SpellGraphPorts::Arm(i))) { SC_EXIT(SpellExit, "FSpellGraph::SetBranchArms", "N_Ports_Contains_SpellGraphPorts_Arm_i"); return false; }
    N->BranchArms = Arms;
    return true;
}

// ── 驗證 ────────────────────────────────────────────────

bool FSpellGraph::HasErrors(const TArray<FGraphIssue>& Issues)
{
    return Issues.ContainsByPredicate([](const FGraphIssue& I) { return I.Severity == EGraphIssueSeverity::Error; });
}

TArray<FGraphIssue> FSpellGraph::Validate(int32 ManaTypeLimit) const
{
    TArray<FGraphIssue> Issues;
    auto Add = [&Issues](EGraphIssueCode Code, EGraphIssueSeverity Sev, int32 NodeId, const FString& Msg)
    {
        FGraphIssue I; I.Code = Code; I.Severity = Sev; I.NodeId = NodeId; I.Message = Msg;
        Issues.Add(MoveTemp(I));
    };
    const EGraphIssueSeverity Err = EGraphIssueSeverity::Error;

    // 能量圖騰與入口
    const int32 EnergyCount = CountKind(EGraphNodeKind::Energy);
    if (EnergyCount == 0)
        Add(EGraphIssueCode::NoEnergyTotem, Err, INDEX_NONE, TEXT("請放入至少一個能量圖騰作為入口"));
    if (EnergyCount > MaxEnergyTotems)
        Add(EGraphIssueCode::TooManyEnergyTotems, Err, INDEX_NONE,
            FString::Printf(TEXT("能量圖騰有 %d 個，超過上限 %d 個"), EnergyCount, MaxEnergyTotems));
    if (EnergyCount > 0)
    {
        const FGraphNode* Entry = Find(EntryNodeId);
        if (!Entry || Entry->Kind != EGraphNodeKind::Energy)
            Add(EGraphIssueCode::NoEntry, Err, EntryNodeId, TEXT("入口必須是能量圖騰"));
    }

    TSet<FName> AllMana;
    TSet<FName> DefineNames;
    TSet<int32> DefineStages;
    TMap<int32, int32> IncomingCount;
    for (const FGraphNode& N : Nodes)
    {
        switch (N.Kind)
        {
        case EGraphNodeKind::Energy:
            if (N.ManaTypes.Num() == 0)
                Add(EGraphIssueCode::EnergyNoManaType, Err, N.Id, TEXT("有能量圖騰尚未指定 MP 類型"));
            if (N.ManaTypes.Num() > MaxManaPerEnergy)
                Add(EGraphIssueCode::EnergyTooManyManaTypes, Err, N.Id,
                    FString::Printf(TEXT("單一能量圖騰最多 %d 種 MP 類型"), MaxManaPerEnergy));
            for (const FName& M : N.ManaTypes) AllMana.Add(M);
            break;
        case EGraphNodeKind::Define:
            if (N.Name.IsNone())
                Add(EGraphIssueCode::DefineNoName, Err, N.Id, TEXT("定義圖騰需要名稱"));
            else if (DefineNames.Contains(N.Name))
                Add(EGraphIssueCode::DuplicateDefineName, Err, N.Id,
                    FString::Printf(TEXT("定義圖騰名稱「%s」重複"), *N.Name.ToString()));
            else
                DefineNames.Add(N.Name);
            // 段（多段發動）：從第 2 段起算（被改造的那串是第 1 段），同一張圖內不可重複
            if (N.Stage != 0)
            {
                if (N.Stage < 2)
                    Add(EGraphIssueCode::BadParameter, Err, N.Id, TEXT("「段」要從第 2 段起算（被改造的那串是第 1 段）"));
                else if (DefineStages.Contains(N.Stage))
                    Add(EGraphIssueCode::BadParameter, Err, N.Id, FString::Printf(TEXT("第 %d 段有不只一個定義圖騰"), N.Stage));
                else
                    DefineStages.Add(N.Stage);
            }
            break;
        case EGraphNodeKind::Structure:
            if (N.Structure == EStructureKind::Repeat && N.RepeatMode == ERepeatMode::Count && N.RepeatCount < 1)
                Add(EGraphIssueCode::BadParameter, Err, N.Id, TEXT("重複次數至少為 1"));
            if ((N.Structure == EStructureKind::Branch || N.Structure == EStructureKind::Choice) && (N.BranchArms < MinBranchArms || N.BranchArms > MaxBranchArms))
                Add(EGraphIssueCode::BadParameter, Err, N.Id,
                    FString::Printf(TEXT("分流的支數需在 %d 到 %d 之間"), MinBranchArms, MaxBranchArms));
            // 邊緣觸發（剛成立／剛不成立／第一次成立）只有被動形態能用（D11）
            if (N.Structure == EStructureKind::If && N.IfTrigger != EIfTrigger::WhileTrue && Form != ESpellForm::Passive)
                Add(EGraphIssueCode::PassiveOnly, Err, N.Id, TEXT("邊緣觸發的「如果」只有被動形態能用"));
            if (N.Structure == EStructureKind::Branch && N.BranchMode == EBranchMode::OddEven && N.BranchArms != 2)
                Add(EGraphIssueCode::BadParameter, Err, N.Id, TEXT("「單雙交替」的分流只能有 2 支"));
            break;
        }

        // 連線檢查
        for (const TPair<FName, int32>& P : N.Ports)
        {
            if (!IsValidPort(N, P.Key))
                Add(EGraphIssueCode::InvalidPort, Err, N.Id,
                    FString::Printf(TEXT("圖騰沒有「%s」這個輸出埠"), *P.Key.ToString()));
            const FGraphNode* Target = Find(P.Value);
            if (!Target)
            {
                Add(EGraphIssueCode::DanglingLink, Err, N.Id, TEXT("有連線指向不存在的圖騰"));
                SC_EXIT(SpellExit, "FSpellGraph::Validate", "Target");
                continue;
            }
            if (Target->Kind != EGraphNodeKind::Structure)
                Add(EGraphIssueCode::LinkToRoot, Err, Target->Id, TEXT("能量圖騰與定義圖騰不能被連入"));
            IncomingCount.FindOrAdd(P.Value)++;
        }
    }

    if (AllMana.Num() > ManaTypeLimit)
        Add(EGraphIssueCode::TooManyManaTypes, Err, INDEX_NONE,
            FString::Printf(TEXT("使用了 %d 種 MP 類型，超過上限 %d 種"), AllMana.Num(), ManaTypeLimit));

    for (const TPair<int32, int32>& P : IncomingCount)
        if (P.Value > 1)
            Add(EGraphIssueCode::MultipleParents, Err, P.Key, TEXT("一個圖騰不能同時被多條線連入"));

    // 環：沿著連線做深度優先搜尋（白／灰／黑著色），碰到灰色節點（仍在目前路徑上）就是環。
    // 不能用「往上游走」判斷：損壞資料中一個節點可能有多個上游，FindParent 只會回傳其中一個。
    {
        enum class EMark : uint8 { White, Gray, Black };
        TMap<int32, EMark> Marks;
        TSet<int32> Reported;
        struct FFrame { int32 Id; TArray<int32> Children; int32 Next = 0; };
        for (const FGraphNode& Start : Nodes)
        {
            if (Marks.Contains(Start.Id)) { SC_EXIT(SpellExit, "FSpellGraph::Validate", "Marks_Contains_Start_Id"); continue; }
            TArray<FFrame> Stack;
            auto Push = [&](int32 Id)
            {
                FFrame F;
                F.Id = Id;
                if (const FGraphNode* N = Find(Id))
                    for (const TPair<FName, int32>& P : N->Ports) F.Children.Add(P.Value);
                Marks.Add(Id, EMark::Gray);
                Stack.Add(MoveTemp(F));
            };
            Push(Start.Id);
            while (Stack.Num() > 0)
            {
                FFrame& Top = Stack.Last();
                if (Top.Next >= Top.Children.Num())
                {
                    Marks.Add(Top.Id, EMark::Black);
                    Stack.Pop();
                    SC_EXIT(SpellExit, "FSpellGraph::Validate", "Top_Next_Top_Children_Num");
                    continue;
                }
                const int32 Child = Top.Children[Top.Next++];
                if (!Find(Child)) { SC_EXIT(SpellExit, "FSpellGraph::Validate", "Find_Child"); continue; }
                const EMark* M = Marks.Find(Child);
                if (M && *M == EMark::Gray)
                {
                    if (!Reported.Contains(Child))
                    {
                        Reported.Add(Child);
                        Add(EGraphIssueCode::Cycle, Err, Child, TEXT("圖中有環；迴圈只能由「重複」圖騰產生"));
                    }
                }
                else if (!M)
                {
                    Push(Child);   // 注意：Push 可能使 Stack 重新配置，之後不再使用 Top
                }
            }
        }
    }

    // 未接上的結構圖騰（警告）：從所有根（能量、定義）往下走，沒走到的結構圖騰
    TSet<int32> Reached;
    for (const FGraphNode& N : Nodes)
        if (N.Kind != EGraphNodeKind::Structure)
            for (int32 Id : CollectChain(N.Id)) Reached.Add(Id);
    for (const FGraphNode& N : Nodes)
        if (N.Kind == EGraphNodeKind::Structure && !Reached.Contains(N.Id))
            Add(EGraphIssueCode::Unreachable, EGraphIssueSeverity::Warning, N.Id, TEXT("有圖騰沒有接到任何入口，不會被執行"));

    return Issues;
}
