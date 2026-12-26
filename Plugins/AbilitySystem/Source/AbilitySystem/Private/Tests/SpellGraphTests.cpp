#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "SpellGraph.h"

// 節點圖資料模型（docs/plan-skill-node-graph.md P1a 第一批）：建立、連線規則、刪除、驗證。

using namespace SpellGraphPorts;

static bool HasIssue(const TArray<FGraphIssue>& Issues, EGraphIssueCode Code)
{
    return Issues.ContainsByPredicate([Code](const FGraphIssue& I) { return I.Code == Code; });
}

// ── 能量圖騰：第一個成為入口、數量上限、入口只能是能量圖騰 ──────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphTest_EnergyAndEntry,
    "AbilitySystem.Graph.EnergyAndEntry",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphTest_EnergyAndEntry::RunTest(const FString&)
{
    FSpellGraph G;
    const int32 E1 = G.AddEnergy();
    const int32 E2 = G.AddEnergy();
    const int32 E3 = G.AddEnergy();
    TestEqual(TEXT("第一個放入的能量圖騰自動成為入口"), G.EntryNodeId, E1);
    TestEqual(TEXT("預設最多 3 個能量圖騰：第 4 個不建立"), G.AddEnergy(), (int32)INDEX_NONE);
    TestEqual(TEXT("能量圖騰數量"), G.CountKind(EGraphNodeKind::Energy), 3);

    TestTrue(TEXT("可手動改入口"), G.SetEntry(E3));
    TestEqual(TEXT("入口已改"), G.EntryNodeId, E3);
    const int32 S = G.AddStructure(EStructureKind::Execute);
    TestFalse(TEXT("結構圖騰不能當入口"), G.SetEntry(S));

    // 刪掉入口：入口改為剩下的第一個能量圖騰
    G.RemoveWithChain(E3);
    TestEqual(TEXT("入口被刪後改為剩下的第一個能量圖騰"), G.EntryNodeId, E1);
    (void)E2;

    // 遊戲可覆寫上限
    FSpellGraph G2;
    G2.MaxEnergyTotems = 1;
    TestTrue(TEXT("上限 1：第 1 個可以"), G2.AddEnergy() != INDEX_NONE);
    TestEqual(TEXT("上限 1：第 2 個不行"), G2.AddEnergy(), (int32)INDEX_NONE);
    return true;
}

// ── 連線規則 ─────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphTest_ConnectRules,
    "AbilitySystem.Graph.ConnectRules",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphTest_ConnectRules::RunTest(const FString&)
{
    FSpellGraph G;
    const int32 E  = G.AddEnergy();
    const int32 D  = G.AddDefine(TEXT("fn"));
    const int32 If = G.AddStructure(EStructureKind::If);
    const int32 Ex = G.AddStructure(EStructureKind::Execute);
    const int32 Rp = G.AddStructure(EStructureKind::Repeat);

    TestTrue(TEXT("能量 → 如果"), G.Connect(E, Out(), If) == EGraphConnectResult::Ok);
    TestTrue(TEXT("同一個埠只能接一條線"), G.Connect(E, Out(), Ex) == EGraphConnectResult::PortOccupied);
    TestTrue(TEXT("子節點已有上游"), G.Connect(D, Body(), If) == EGraphConnectResult::ChildAlreadyLinked);
    TestTrue(TEXT("如果沒有 Body 埠"), G.Connect(If, Body(), Ex) == EGraphConnectResult::InvalidPort);
    TestTrue(TEXT("如果.成立 → 執行"), G.Connect(If, Then(), Ex) == EGraphConnectResult::Ok);
    TestTrue(TEXT("連到自己"), G.Connect(If, After(), If) == EGraphConnectResult::SelfLink);
    TestTrue(TEXT("能量圖騰不能被連入"), G.Connect(If, Else(), E) == EGraphConnectResult::ChildIsRoot);
    TestTrue(TEXT("定義圖騰不能被連入"), G.Connect(If, Else(), D) == EGraphConnectResult::ChildIsRoot);
    TestTrue(TEXT("不存在的父節點"), G.Connect(999, Out(), Rp) == EGraphConnectResult::ParentNotFound);
    TestTrue(TEXT("不存在的子節點"), G.Connect(If, Else(), 999) == EGraphConnectResult::ChildNotFound);

    // 環：X(如果) → Y(重複)；再把 Y.Body 接回 X（X 沒有上游，但是 Y 的祖先）
    const int32 X = G.AddStructure(EStructureKind::If);
    const int32 Y = G.AddStructure(EStructureKind::Repeat);
    TestTrue(TEXT("X.成立 → Y"), G.Connect(X, Then(), Y) == EGraphConnectResult::Ok);
    TestTrue(TEXT("Y.每次 → X 會形成環"), G.Connect(Y, Body(), X) == EGraphConnectResult::WouldCycle);

    // 分流支數
    const int32 Br = G.AddStructure(EStructureKind::Branch);
    TestTrue(TEXT("分流預設 2 支：Arm0 有效"), FSpellGraph::IsValidPort(*G.Find(Br), Arm(0)));
    TestFalse(TEXT("分流預設 2 支：Arm2 無效"), FSpellGraph::IsValidPort(*G.Find(Br), Arm(2)));
    TestTrue(TEXT("改成 3 支"), G.SetBranchArms(Br, 3));
    TestTrue(TEXT("3 支：Arm2 有效"), FSpellGraph::IsValidPort(*G.Find(Br), Arm(2)));
    TestFalse(TEXT("支數至少 2"), G.SetBranchArms(Br, 1));
    TestFalse(TEXT("支數最多 8"), G.SetBranchArms(Br, 9));
    const int32 Ex2 = G.AddStructure(EStructureKind::Execute);
    TestTrue(TEXT("Arm2 → 執行"), G.Connect(Br, Arm(2), Ex2) == EGraphConnectResult::Ok);
    TestFalse(TEXT("縮減會截掉已連線的支：拒絕"), G.SetBranchArms(Br, 2));
    return true;
}

// ── 刪除整串與拆分（Scratch 式）───────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphTest_RemoveAndDetach,
    "AbilitySystem.Graph.RemoveAndDetach",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphTest_RemoveAndDetach::RunTest(const FString&)
{
    // 能量 → 如果 { 成立: 執行1, 不成立: 執行2, 之後: 重複 { 每次: 執行3 } }
    auto Build = [](FSpellGraph& G, int32& If, int32& Rp, int32& E1, int32& E2, int32& E3, int32& En)
    {
        En = G.AddEnergy();
        If = G.AddStructure(EStructureKind::If);
        E1 = G.AddStructure(EStructureKind::Execute);
        E2 = G.AddStructure(EStructureKind::Execute);
        Rp = G.AddStructure(EStructureKind::Repeat);
        E3 = G.AddStructure(EStructureKind::Execute);
        G.Connect(En, Out(), If);
        G.Connect(If, Then(), E1);
        G.Connect(If, Else(), E2);
        G.Connect(If, After(), Rp);
        G.Connect(Rp, Body(), E3);
    };

    {   // 預設：刪「如果」連同下游整串
        FSpellGraph G; int32 If, Rp, E1, E2, E3, En;
        Build(G, If, Rp, E1, E2, E3, En);
        const TArray<int32> Removed = G.RemoveWithChain(If);
        TestEqual(TEXT("整串 5 個節點一起刪"), Removed.Num(), 5);
        TestEqual(TEXT("只剩能量圖騰"), G.Nodes.Num(), 1);
        TestFalse(TEXT("能量圖騰的 Out 埠已清空"), G.Find(En)->Ports.Contains(Out()));
    }
    {   // 先拆下游再刪：只刪一個，下游留在畫布上（變成未接上）
        FSpellGraph G; int32 If, Rp, E1, E2, E3, En;
        Build(G, If, Rp, E1, E2, E3, En);
        TestTrue(TEXT("把「重複」及其下游從「如果」拆下"), G.Disconnect(Rp));
        TestTrue(TEXT("拆下後它沒有上游"), G.FindParent(Rp) == INDEX_NONE);
        const TArray<int32> Removed = G.RemoveWithChain(If);
        TestEqual(TEXT("只刪「如果」與其成立／不成立兩支（3 個）"), Removed.Num(), 3);
        TestTrue(TEXT("被拆下的「重複」還在"), G.Find(Rp) != nullptr);
        TestTrue(TEXT("它的下游「執行3」也還在"), G.Find(E3) != nullptr);
        TestTrue(TEXT("且它們仍相連"), G.FindParent(E3) == Rp);
        TestTrue(TEXT("驗證時被拆下的結構圖騰是警告而不是錯誤"),
            HasIssue(G.Validate(), EGraphIssueCode::Unreachable));
    }
    {   // 沒有上游的節點 Disconnect 回傳 false
        FSpellGraph G;
        const int32 S = G.AddStructure(EStructureKind::Execute);
        TestFalse(TEXT("沒有上游：Disconnect 回傳 false"), G.Disconnect(S));
        TestEqual(TEXT("刪除不存在的節點：回傳空"), G.RemoveWithChain(999).Num(), 0);
    }
    return true;
}

// ── MP 類型 ──────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphTest_ManaTypes,
    "AbilitySystem.Graph.ManaTypes",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphTest_ManaTypes::RunTest(const FString&)
{
    FSpellGraph G;
    const int32 E = G.AddEnergy();
    TestTrue(TEXT("加第 1 種"), G.AddManaType(E, TEXT("a")));
    TestFalse(TEXT("重複不能加"), G.AddManaType(E, TEXT("a")));
    TestTrue(TEXT("加第 2 種"), G.AddManaType(E, TEXT("b")));
    TestTrue(TEXT("加第 3 種"), G.AddManaType(E, TEXT("c")));
    TestFalse(TEXT("單一能量圖騰最多 3 種"), G.AddManaType(E, TEXT("d")));
    TestFalse(TEXT("空名稱不能加"), G.AddManaType(E, NAME_None));
    TestTrue(TEXT("可移除"), G.RemoveManaType(E, TEXT("c")));
    TestFalse(TEXT("移除不存在的"), G.RemoveManaType(E, TEXT("zzz")));
    const int32 S = G.AddStructure(EStructureKind::Execute);
    TestFalse(TEXT("結構圖騰不能放 MP"), G.AddManaType(S, TEXT("a")));
    return true;
}

// ── 驗證 ─────────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphTest_Validate,
    "AbilitySystem.Graph.Validate",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphTest_Validate::RunTest(const FString&)
{
    {   // 空圖
        FSpellGraph G;
        TestTrue(TEXT("空圖：沒有能量圖騰"), HasIssue(G.Validate(), EGraphIssueCode::NoEnergyTotem));
    }
    {   // 合法的圖
        FSpellGraph G;
        const int32 E = G.AddEnergy();
        G.AddManaType(E, TEXT("a"));
        const int32 Ex = G.AddStructure(EStructureKind::Execute);
        G.Connect(E, Out(), Ex);
        TestFalse(TEXT("合法的圖沒有錯誤"), FSpellGraph::HasErrors(G.Validate()));
        TestEqual(TEXT("也沒有任何問題"), G.Validate().Num(), 0);
    }
    {   // 能量圖騰沒選 MP
        FSpellGraph G;
        G.AddEnergy();
        TestTrue(TEXT("能量圖騰沒選 MP 類型"), HasIssue(G.Validate(), EGraphIssueCode::EnergyNoManaType));
    }
    {   // MP 種類總數上限：兩個能量圖騰各 2 種不同 = 4 種
        FSpellGraph G;
        const int32 E1 = G.AddEnergy(), E2 = G.AddEnergy();
        G.AddManaType(E1, TEXT("a")); G.AddManaType(E1, TEXT("b"));
        G.AddManaType(E2, TEXT("c")); G.AddManaType(E2, TEXT("d"));
        TestTrue(TEXT("預設上限 3：4 種報錯"), HasIssue(G.Validate(), EGraphIssueCode::TooManyManaTypes));
        TestFalse(TEXT("上限 5：4 種不報錯"), HasIssue(G.Validate(5), EGraphIssueCode::TooManyManaTypes));
        // 兩個能量圖騰用同樣的種類，不重複計算
        FSpellGraph H;
        const int32 H1 = H.AddEnergy(), H2 = H.AddEnergy();
        H.AddManaType(H1, TEXT("a")); H.AddManaType(H2, TEXT("a"));
        TestFalse(TEXT("相同種類只算一種"), HasIssue(H.Validate(), EGraphIssueCode::TooManyManaTypes));
    }
    {   // 定義圖騰名稱
        FSpellGraph G;
        G.AddDefine(NAME_None);
        G.AddDefine(TEXT("fn"));
        G.AddDefine(TEXT("fn"));
        const TArray<FGraphIssue> Issues = G.Validate();
        TestTrue(TEXT("定義圖騰沒有名稱"), HasIssue(Issues, EGraphIssueCode::DefineNoName));
        TestTrue(TEXT("定義圖騰名稱重複"), HasIssue(Issues, EGraphIssueCode::DuplicateDefineName));
    }
    {   // 參數
        FSpellGraph G;
        const int32 R = G.AddStructure(EStructureKind::Repeat);
        G.Find(R)->RepeatCount = 0;
        TestTrue(TEXT("重複次數 0 不合法"), HasIssue(G.Validate(), EGraphIssueCode::BadParameter));
    }
    {   // 單雙交替只能 2 支
        FSpellGraph G;
        const int32 B = G.AddStructure(EStructureKind::Branch);
        G.Find(B)->BranchMode = EBranchMode::OddEven;
        G.SetBranchArms(B, 3);
        TestTrue(TEXT("單雙交替 3 支不合法"), HasIssue(G.Validate(), EGraphIssueCode::BadParameter));
        G.Find(B)->BranchMode = EBranchMode::Sequential;
        TestFalse(TEXT("依序 3 支合法"), HasIssue(G.Validate(), EGraphIssueCode::BadParameter));
    }
    {   // 手動造出被破壞的資料（模擬載入壞檔）：多上游、環、懸空連線、連入根
        FSpellGraph G;
        const int32 E = G.AddEnergy();
        const int32 A = G.AddStructure(EStructureKind::If);
        const int32 B = G.AddStructure(EStructureKind::If);
        G.Find(E)->Ports.Add(Out(), A);
        G.Find(A)->Ports.Add(Then(), B);
        G.Find(A)->Ports.Add(Else(), B);                 // B 被連兩次
        G.Find(B)->Ports.Add(Then(), A);                 // A ↔ B 成環
        G.Find(B)->Ports.Add(Else(), 999);               // 懸空
        G.Find(B)->Ports.Add(After(), E);                // 連入根
        G.Find(B)->Ports.Add(Body(), A);                 // 如果沒有 Body 埠
        const TArray<FGraphIssue> Issues = G.Validate();
        TestTrue(TEXT("多個上游"), HasIssue(Issues, EGraphIssueCode::MultipleParents));
        TestTrue(TEXT("有環"), HasIssue(Issues, EGraphIssueCode::Cycle));
        TestTrue(TEXT("懸空連線"), HasIssue(Issues, EGraphIssueCode::DanglingLink));
        TestTrue(TEXT("連入根"), HasIssue(Issues, EGraphIssueCode::LinkToRoot));
        TestTrue(TEXT("無效的埠"), HasIssue(Issues, EGraphIssueCode::InvalidPort));
        // 損壞資料不能讓 CollectChain 無窮迴圈
        TestTrue(TEXT("CollectChain 在有環時也會結束"), G.CollectChain(E).Num() <= 3);
    }
    return true;
}

// ── 快照：整張圖以值複製即可還原（撤銷重做的基礎）───────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphTest_ValueSnapshot,
    "AbilitySystem.Graph.ValueSnapshot",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphTest_ValueSnapshot::RunTest(const FString&)
{
    FSpellGraph G;
    const int32 E = G.AddEnergy();
    G.AddManaType(E, TEXT("a"));
    const int32 Ex = G.AddStructure(EStructureKind::Execute);
    G.Connect(E, Out(), Ex);

    const FSpellGraph Snapshot = G;           // 一步前的快照
    G.RemoveWithChain(Ex);                    // 修改
    TestEqual(TEXT("修改後只剩 1 個節點"), G.Nodes.Num(), 1);
    TestEqual(TEXT("快照不受修改影響"), Snapshot.Nodes.Num(), 2);
    TestTrue(TEXT("快照的連線仍在"), Snapshot.Find(E)->Ports.Contains(Out()));

    G = Snapshot;                             // 還原
    TestEqual(TEXT("還原後節點數"), G.Nodes.Num(), 2);
    TestEqual(TEXT("還原後連線"), G.FindParent(Ex), E);
    TestEqual(TEXT("還原後入口"), G.EntryNodeId, E);
    TestEqual(TEXT("還原後 Id 計數不倒退（新節點 Id 不與舊節點重複）"), G.AddStructure(EStructureKind::Execute), Ex + 1);
    return true;
}

// ── 形態與既有發動類型的對應 ───────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphTest_FormMapping,
    "AbilitySystem.Graph.FormMapping",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphTest_FormMapping::RunTest(const FString&)
{
    TestEqual(TEXT("即時 → Instant"), (int32)SpellFormToActivationTypeValue(ESpellForm::Instant), 0);
    TestEqual(TEXT("宣告 → Declare"), (int32)SpellFormToActivationTypeValue(ESpellForm::Declare), 1);
    TestEqual(TEXT("被動 → Sustained（列舉值不更名，存檔相容）"), (int32)SpellFormToActivationTypeValue(ESpellForm::Passive), 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphTest_PassiveOnly,
    "AbilitySystem.Graph.PassiveOnly",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphTest_PassiveOnly::RunTest(const FString&)
{
    // 邊緣觸發的「如果」只有被動形態能用（D11）
    FSpellGraph G;
    const int32 E = G.AddEnergy();
    G.AddManaType(E, TEXT("fire"));
    const int32 If = G.AddStructure(EStructureKind::If);
    G.Find(If)->IfTrigger = EIfTrigger::RisingEdge;
    G.Connect(E, Out(), If);
    auto Has = [&G]() { return G.Validate().ContainsByPredicate([](const FGraphIssue& I) { return I.Code == EGraphIssueCode::PassiveOnly; }); };
    G.Form = ESpellForm::Instant;
    TestTrue(TEXT("瞬發：邊緣觸發是錯誤"), Has());
    G.Form = ESpellForm::Declare;
    TestTrue(TEXT("宣告：邊緣觸發是錯誤"), Has());
    G.Form = ESpellForm::Passive;
    TestFalse(TEXT("被動：可用"), Has());
    G.Find(If)->IfTrigger = EIfTrigger::WhileTrue;
    G.Form = ESpellForm::Instant;
    TestFalse(TEXT("一般的如果不受限"), Has());
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
