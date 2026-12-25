#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "SpellGraphSaveData.h"

// 節點圖存檔格式（docs/plan-skill-node-graph.md P1a 第三批）

using namespace SpellGraphPorts;

namespace
{
    // 比較兩張圖是否完全相同（含連線）
    bool SameGraph(const FSpellGraph& A, const FSpellGraph& B)
    {
        if (A.Form != B.Form || A.EntryNodeId != B.EntryNodeId || A.NextNodeId != B.NextNodeId ||
            A.MaxEnergyTotems != B.MaxEnergyTotems || A.Nodes.Num() != B.Nodes.Num()) return false;
        for (const FGraphNode& NA : A.Nodes)
        {
            const FGraphNode* NB = B.Find(NA.Id);
            if (!NB) return false;
            if (NA.Kind != NB->Kind || NA.Name != NB->Name || NA.Structure != NB->Structure ||
                NA.IfTrigger != NB->IfTrigger || NA.RepeatMode != NB->RepeatMode ||
                NA.RepeatCount != NB->RepeatCount || NA.BranchMode != NB->BranchMode ||
                NA.BranchArms != NB->BranchArms || NA.ManaTypes != NB->ManaTypes ||
                NA.Ports.Num() != NB->Ports.Num()) return false;
            for (const TPair<FName, int32>& P : NA.Ports)
            {
                const int32* C = NB->Ports.Find(P.Key);
                if (!C || *C != P.Value) return false;
            }
        }
        return true;
    }

    FSpellGraph MakeSample()
    {
        FSpellGraph G;
        G.Form = ESpellForm::Passive;
        G.MaxEnergyTotems = 2;
        const int32 E1 = G.AddEnergy();
        G.AddManaType(E1, TEXT("fire")); G.AddManaType(E1, TEXT("water"));
        const int32 E2 = G.AddEnergy();
        G.AddManaType(E2, TEXT("wind"));
        const int32 D  = G.AddDefine(TEXT("heal"));
        const int32 If = G.AddStructure(EStructureKind::If);
        G.Find(If)->IfTrigger = EIfTrigger::RisingEdge;
        const int32 Rp = G.AddStructure(EStructureKind::Repeat);
        G.Find(Rp)->RepeatMode = ERepeatMode::Until;
        G.Find(Rp)->RepeatCount = 7;
        const int32 Br = G.AddStructure(EStructureKind::Branch);
        G.Find(Br)->BranchMode = EBranchMode::Sequential;
        G.SetBranchArms(Br, 4);
        const int32 X1 = G.AddStructure(EStructureKind::Execute);
        const int32 X2 = G.AddStructure(EStructureKind::Execute);
        G.Connect(E1, Out(), If);
        G.Connect(If, Then(), Rp);
        G.Connect(If, Else(), X1);
        G.Connect(Rp, Body(), Br);
        G.Connect(Br, Arm(3), X2);
        G.Connect(D, Body(), G.AddStructure(EStructureKind::Execute));
        G.SetEntry(E2);
        return G;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphSaveTest_RoundTrip,
    "AbilitySystem.Graph.Save.RoundTrip",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphSaveTest_RoundTrip::RunTest(const FString&)
{
    const FSpellGraph G = MakeSample();
    const FSpellGraphSaveData D = FSpellGraphSaveData::FromGraph(G);
    TestEqual(TEXT("版本"), D.FormatVersion, FSpellGraphSaveData::CurrentFormatVersion);
    TestEqual(TEXT("節點數"), D.Nodes.Num(), G.Nodes.Num());

    FSpellGraph Back; FString Err;
    TestTrue(TEXT("還原成功"), FSpellGraphSaveData::ToGraph(D, Back, &Err));
    TestTrue(TEXT("還原後與原圖完全相同（含入口、形態、連線、各種參數）"), SameGraph(G, Back));

    // 還原後 Id 計數不倒退：新節點不與舊節點重複
    const int32 NewId = Back.AddStructure(EStructureKind::Execute);
    TestTrue(TEXT("新節點 Id 是新的"), G.Find(NewId) == nullptr);

    // 同一張圖兩次存出的內容一致（連線已排序）
    const FSpellGraphSaveData D2 = FSpellGraphSaveData::FromGraph(G);
    bool bSame = D.Nodes.Num() == D2.Nodes.Num();
    for (int32 i = 0; bSame && i < D.Nodes.Num(); ++i)
    {
        if (D.Nodes[i].Links.Num() != D2.Nodes[i].Links.Num()) { bSame = false; break; }
        for (int32 j = 0; j < D.Nodes[i].Links.Num(); ++j)
            if (D.Nodes[i].Links[j].Port != D2.Nodes[i].Links[j].Port ||
                D.Nodes[i].Links[j].Child != D2.Nodes[i].Links[j].Child) bSame = false;
    }
    TestTrue(TEXT("輸出穩定"), bSame);

    // 空圖
    FSpellGraph Empty, EmptyBack;
    TestTrue(TEXT("空圖可存可還原"), FSpellGraphSaveData::ToGraph(FSpellGraphSaveData::FromGraph(Empty), EmptyBack));
    TestTrue(TEXT("空圖還原後相同"), SameGraph(Empty, EmptyBack));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphSaveTest_BadData,
    "AbilitySystem.Graph.Save.BadData",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphSaveTest_BadData::RunTest(const FString&)
{
    const FSpellGraphSaveData Good = FSpellGraphSaveData::FromGraph(MakeSample());
    FSpellGraph Out; FString Err;

    { FSpellGraphSaveData D = Good; D.FormatVersion = FSpellGraphSaveData::CurrentFormatVersion + 1;
      TestFalse(TEXT("版本較新：拒絕"), FSpellGraphSaveData::ToGraph(D, Out, &Err));
      TestTrue(TEXT("有錯誤訊息"), !Err.IsEmpty()); }
    { FSpellGraphSaveData D = Good; D.FormatVersion = 0;
      TestFalse(TEXT("版本 0：拒絕"), FSpellGraphSaveData::ToGraph(D, Out)); }
    { FSpellGraphSaveData D = Good; D.FormOrdinal = 99;
      TestFalse(TEXT("形態序號超出：拒絕"), FSpellGraphSaveData::ToGraph(D, Out)); }
    { FSpellGraphSaveData D = Good; D.Nodes[0].KindOrdinal = 99;
      TestFalse(TEXT("圖騰種類序號超出：拒絕"), FSpellGraphSaveData::ToGraph(D, Out)); }
    { FSpellGraphSaveData D = Good; D.Nodes[3].StructureOrdinal = 99;
      TestFalse(TEXT("結構種類序號超出：拒絕"), FSpellGraphSaveData::ToGraph(D, Out)); }
    { FSpellGraphSaveData D = Good; D.Nodes[1].Id = D.Nodes[0].Id;
      TestFalse(TEXT("節點 Id 重複：拒絕"), FSpellGraphSaveData::ToGraph(D, Out)); }
    { FSpellGraphSaveData D = Good; D.Nodes[0].Id = 0;
      TestFalse(TEXT("節點 Id 非正數：拒絕"), FSpellGraphSaveData::ToGraph(D, Out)); }

    // 寬容的部分：NextNodeId 偏小 → 修正；連線指向不存在的節點 → 載入成功，由 Validate 回報
    { FSpellGraphSaveData D = Good; D.NextNodeId = 1;
      FSpellGraph G2;
      TestTrue(TEXT("NextNodeId 偏小：可載入"), FSpellGraphSaveData::ToGraph(D, G2));
      const int32 NewId = G2.AddStructure(EStructureKind::Execute);
      bool bUnique = true;
      for (const FGraphNodeSave& S : Good.Nodes) if (S.Id == NewId) bUnique = false;
      TestTrue(TEXT("且已修正到不與既有節點重複"), bUnique); }
    { FSpellGraphSaveData D = Good;
      FGraphLinkSave L; L.Port = After(); L.Child = 9999;
      D.Nodes[D.Nodes.Num() - 1].Links.Add(L);
      FSpellGraph G2;
      TestTrue(TEXT("懸空連線：可載入"), FSpellGraphSaveData::ToGraph(D, G2));
      bool bDangling = false;
      for (const FGraphIssue& I : G2.Validate()) if (I.Code == EGraphIssueCode::DanglingLink) bDangling = true;
      TestTrue(TEXT("驗證會回報懸空連線"), bDangling); }
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
