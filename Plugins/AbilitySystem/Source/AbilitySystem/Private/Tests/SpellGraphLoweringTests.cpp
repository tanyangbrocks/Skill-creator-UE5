#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "SpellGraphLowering.h"
#ifndef GRAPH_LOWERING_MOCK
#include "SpellCompiler.h"
#include "ExecutionContext.h"
#include "ExecutionLoop.h"
#endif

// 降階轉換器（docs/plan-skill-node-graph.md P1a 第二批）：節點圖 → FBlockNode 積木樹。

using namespace SpellGraphPorts;

namespace
{
    // 過渡內容：用 Sleep 積木當「動作」，Frames 區分是哪一個
    FGraphBlock Act(float Frames)
    {
        FGraphBlock B;
        B.Type = EBlockType::Sleep;
        FSleepArgs A; A.Frames = FNumRef::Lit(Frames);
        B.Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FSleepArgs>(A));
        return B;
    }

    float ActFrames(const FBlockNode& B)
    {
        const FInstancedStruct* IS = B.Params.Find(FName(TEXT("args")));
        const FSleepArgs* A = IS ? IS->GetPtr<FSleepArgs>() : nullptr;
        return A ? A->Frames.Val : -1.f;
    }

    int32 AddExec(FSpellGraph& G, FSpellGraphPayloads& P, std::initializer_list<float> Frames)
    {
        const int32 Id = G.AddStructure(EStructureKind::Execute);
        for (float F : Frames) P.FindOrAdd(Id).Blocks.Add(Act(F));
        return Id;
    }

    FConditionArgs Cmp(const TCHAR* Op, float Right)
    {
        FConditionArgs C;
        C.Type = EConditionType::Compare;
        C.Left = FNumRef::Ref(FName(TEXT("hp")));
        C.Right = FNumRef::Lit(Right);
        C.Op = FName(Op);
        return C;
    }

    bool HasUnsupported(const FLowerResult& R, int32 NodeId)
    {
        return R.Issues.ContainsByPredicate([NodeId](const FGraphIssue& I)
        { return I.Code == EGraphIssueCode::Unsupported && I.NodeId == NodeId; });
    }
}

// ── 執行節點串接：依「之後」順序輸出 ───────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLowerTest_ExecuteChain,
    "AbilitySystem.Graph.Lower.ExecuteChain",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FLowerTest_ExecuteChain::RunTest(const FString&)
{
    FSpellGraph G; FSpellGraphPayloads P;
    const int32 E  = G.AddEnergy();
    const int32 X1 = AddExec(G, P, {1.f, 2.f});
    const int32 X2 = AddExec(G, P, {3.f});
    G.Connect(E, Out(), X1);
    G.Connect(X1, After(), X2);

    FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
    TestTrue(TEXT("無問題"), R.Ok());
    TestEqual(TEXT("共 3 個積木"), R.Blocks.Num(), 3);
    if (R.Blocks.Num() == 3)
    {
        TestEqual(TEXT("順序 1"), (int32)ActFrames(*R.Blocks[0]), 1);
        TestEqual(TEXT("順序 2"), (int32)ActFrames(*R.Blocks[1]), 2);
        TestEqual(TEXT("順序 3"), (int32)ActFrames(*R.Blocks[2]), 3);
    }
    // 沒有入口連線：空
    FSpellGraph Empty; Empty.AddEnergy();
    TestEqual(TEXT("能量圖騰沒接線：沒有積木"), FSpellGraphLowering::LowerEntry(Empty, P).Blocks.Num(), 0);
    return true;
}

// ── 如果：成立／不成立／之後 ─────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLowerTest_If,
    "AbilitySystem.Graph.Lower.If",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FLowerTest_If::RunTest(const FString&)
{
    FSpellGraph G; FSpellGraphPayloads P;
    const int32 E  = G.AddEnergy();
    const int32 If = G.AddStructure(EStructureKind::If);
    P.FindOrAdd(If).Cond = Cmp(TEXT("<"), 50.f);
    const int32 T = AddExec(G, P, {10.f});
    const int32 F = AddExec(G, P, {20.f});
    const int32 A = AddExec(G, P, {30.f});
    G.Connect(E, Out(), If);
    G.Connect(If, Then(), T);
    G.Connect(If, Else(), F);
    G.Connect(If, After(), A);

    FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
    TestTrue(TEXT("無問題"), R.Ok());
    TestEqual(TEXT("頂層：If 與其後的積木"), R.Blocks.Num(), 2);
    if (R.Blocks.Num() == 2)
    {
        const FBlockNode& B = *R.Blocks[0];
        TestTrue(TEXT("型別為 If"), B.Type == EBlockType::If);
        TestEqual(TEXT("成立分支 1 個"), B.ThenBranch.Num(), 1);
        TestEqual(TEXT("不成立分支 1 個"), B.ElseBranch.Num(), 1);
        if (B.ThenBranch.Num() == 1) TestEqual(TEXT("成立內容"), (int32)ActFrames(*B.ThenBranch[0]), 10);
        if (B.ElseBranch.Num() == 1) TestEqual(TEXT("不成立內容"), (int32)ActFrames(*B.ElseBranch[0]), 20);
        const FInstancedStruct* IS = B.Params.Find(FName(TEXT("cond")));
        const FConditionArgs* C = IS ? IS->GetPtr<FConditionArgs>() : nullptr;
        TestTrue(TEXT("條件已帶入"), C && C->Op == FName(TEXT("<")));
        TestEqual(TEXT("之後的內容"), (int32)ActFrames(*R.Blocks[1]), 30);
        // 來源節點：每個積木都記得自己來自哪個節點
        TestEqual(TEXT("If 積木的來源是如果節點"), B.SourceNodeId, If);
        if (B.ThenBranch.Num() == 1) TestEqual(TEXT("成立內容的來源"), B.ThenBranch[0]->SourceNodeId, T);
        if (B.ElseBranch.Num() == 1) TestEqual(TEXT("不成立內容的來源"), B.ElseBranch[0]->SourceNodeId, F);
        TestEqual(TEXT("之後內容的來源"), R.Blocks[1]->SourceNodeId, A);
    }
    // else-if：不成立 → 另一個如果
    FSpellGraph G2; FSpellGraphPayloads P2;
    const int32 E2 = G2.AddEnergy();
    const int32 I1 = G2.AddStructure(EStructureKind::If);
    const int32 I2 = G2.AddStructure(EStructureKind::If);
    G2.Connect(E2, Out(), I1);
    G2.Connect(I1, Else(), I2);
    FLowerResult R2 = FSpellGraphLowering::LowerEntry(G2, P2);
    TestTrue(TEXT("else-if：不成立分支內是另一個 If"),
        R2.Blocks.Num() == 1 && R2.Blocks[0]->ElseBranch.Num() == 1 && R2.Blocks[0]->ElseBranch[0]->Type == EBlockType::If);

    // 邊緣觸發：降階成 EdgeIf（不卡住的邊緣判斷）；不支援「不成立時」分支，其後節點仍照常輸出
    FSpellGraph G3; FSpellGraphPayloads P3;
    const int32 E3 = G3.AddEnergy();
    const int32 I3 = G3.AddStructure(EStructureKind::If);
    G3.Find(I3)->IfTrigger = EIfTrigger::RisingEdge;
    const int32 X3 = AddExec(G3, P3, {7.f});
    const int32 Y3 = AddExec(G3, P3, {8.f});
    G3.Connect(E3, Out(), I3);
    G3.Connect(I3, Then(), X3);
    G3.Connect(I3, After(), Y3);
    FLowerResult R3 = FSpellGraphLowering::LowerEntry(G3, P3);
    TestTrue(TEXT("邊緣觸發：Ok"), R3.Ok());
    TestEqual(TEXT("EdgeIf 加上其後節點共 2 個積木"), R3.Blocks.Num(), 2);
    if (R3.Blocks.Num() == 2)
    {
        TestTrue(TEXT("第一個是 EdgeIf"), R3.Blocks[0]->Type == EBlockType::EdgeIf);
        TestEqual(TEXT("成立時內容 1 個"), R3.Blocks[0]->ThenBranch.Num(), 1);
    }
    FSpellGraph G4; FSpellGraphPayloads P4;
    const int32 E4 = G4.AddEnergy();
    const int32 I4 = G4.AddStructure(EStructureKind::If);
    G4.Find(I4)->IfTrigger = EIfTrigger::FallingEdge;
    const int32 X4 = AddExec(G4, P4, {7.f});
    G4.Connect(E4, Out(), I4);
    G4.Connect(I4, Else(), X4);
    FLowerResult R4 = FSpellGraphLowering::LowerEntry(G4, P4);
    TestFalse(TEXT("邊緣觸發加不成立分支：不 Ok"), R4.Ok());
    TestTrue(TEXT("回報 Unsupported 且指向該節點"), HasUnsupported(R4, I4));
    return true;
}

// ── 如果的條件運算式（且／或／非）降階後放進 condExpr ──────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLowerTest_CondExpr,
    "AbilitySystem.Graph.Lower.CondExpr",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FLowerTest_CondExpr::RunTest(const FString&)
{
    FSpellGraph G; FSpellGraphPayloads P;
    const int32 E  = G.AddEnergy();
    const int32 If = G.AddStructure(EStructureKind::If);
    FCondExpr& Ex = P.FindOrAdd(If).CondExpr;
    const int32 A = Ex.AddLeaf(Cmp(TEXT("<"), 50.f));
    const int32 B = Ex.AddLeaf(Cmp(TEXT(">"), 100.f));
    Ex.AddAnd(A, B);
    G.Connect(E, Out(), If);
    FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
    TestTrue(TEXT("無問題"), R.Ok() && R.Blocks.Num() == 1);
    if (R.Blocks.Num() == 1)
    {
        TestTrue(TEXT("有 condExpr"), R.Blocks[0]->Params.Contains(FName(TEXT("condExpr"))));
        TestFalse(TEXT("沒有單一 cond"), R.Blocks[0]->Params.Contains(FName(TEXT("cond"))));
    }
    return true;
}

// ── 使用條件（門檻）：連線規則、取出條件、定義圖騰以「如果」包住 Body ───────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLowerTest_Require,
    "AbilitySystem.Graph.Lower.Require",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FLowerTest_Require::RunTest(const FString&)
{
    FSpellGraph G; FSpellGraphPayloads P;
    const int32 E   = G.AddEnergy();
    const int32 Def = G.AddDefine(TEXT("護盾"));
    const int32 Rq1 = G.AddStructure(EStructureKind::Require);
    const int32 Rq2 = G.AddStructure(EStructureKind::Require);
    const int32 Ex  = G.AddStructure(EStructureKind::Execute);
    const int32 Ex2 = G.AddStructure(EStructureKind::Execute);

    // 連線規則：門檻埠只接使用條件；使用條件只能接門檻埠
    TestTrue(TEXT("使用條件接到輸出埠：不合法"), G.Connect(E, SpellGraphPorts::Out(), Rq1) == EGraphConnectResult::InvalidPort);
    TestTrue(TEXT("執行接到門檻埠：不合法"), G.Connect(E, SpellGraphPorts::Gate(), Ex) == EGraphConnectResult::InvalidPort);
    TestTrue(TEXT("使用條件接到門檻埠"), G.Connect(E, SpellGraphPorts::Gate(), Rq1) == EGraphConnectResult::Ok);
    TestTrue(TEXT("門檻埠只能一個"), G.Connect(E, SpellGraphPorts::Gate(), Rq2) == EGraphConnectResult::PortOccupied);
    TestTrue(TEXT("使用條件沒有輸出埠"), G.Connect(Rq1, SpellGraphPorts::After(), Ex) == EGraphConnectResult::InvalidPort);
    TestTrue(TEXT("定義圖騰也有門檻埠"), G.Connect(Def, SpellGraphPorts::Gate(), Rq2) == EGraphConnectResult::Ok);
    TestTrue(TEXT("能量圖騰 Out 照常"), G.Connect(E, Out(), Ex) == EGraphConnectResult::Ok);
    TestTrue(TEXT("定義圖騰 Body 照常"), G.Connect(Def, SpellGraphPorts::Body(), Ex2) == EGraphConnectResult::Ok);
    P.FindOrAdd(Ex2).Blocks.Add(Act(1.f));
    TestEqual(TEXT("FindGate（能量）"), G.FindGate(E), Rq1);
    TestEqual(TEXT("FindGate（定義）"), G.FindGate(Def), Rq2);
    TestEqual(TEXT("FindGate（沒有）"), G.FindGate(Ex), (int32)INDEX_NONE);

    // 取出條件
    P.FindOrAdd(Rq1).Cond = Cmp(TEXT(">"), 100.f);
    FCondExpr Out1;
    TestTrue(TEXT("能量圖騰有使用條件"), FSpellGraphLowering::LowerGuard(G, P, E, Out1));
    TestTrue(TEXT("單一比較條件包成運算式"), Out1.IsValid() && Out1.Nodes.Num() == 1);
    FCondExpr None;
    TestFalse(TEXT("沒有使用條件的節點"), FSpellGraphLowering::LowerGuard(G, P, Ex, None));

    // 運算式優先於單一條件
    FCondExpr& Ce = P.FindOrAdd(Rq2).CondExpr;
    const int32 A = Ce.AddLeaf(Cmp(TEXT("<"), 5.f)); const int32 B = Ce.AddLeaf(Cmp(TEXT(">"), 1.f));
    Ce.AddAnd(A, B);
    FCondExpr Out2;
    TestTrue(TEXT("定義圖騰有使用條件"), FSpellGraphLowering::LowerGuard(G, P, Def, Out2));
    TestEqual(TEXT("用的是運算式（3 個節點）"), Out2.Nodes.Num(), 3);

    // 定義圖騰：Body 被「如果」包住；能量圖騰的入口鏈不受影響（門檻另外評估）
    FLowerResult RD = FSpellGraphLowering::LowerDefine(G, P, Def);
    TestTrue(TEXT("定義降階無問題"), RD.Ok());
    TestEqual(TEXT("只剩一個積木（如果）"), RD.Blocks.Num(), 1);
    if (RD.Blocks.Num() == 1)
    {
        TestTrue(TEXT("是「如果」"), RD.Blocks[0]->Type == EBlockType::If);
        TestTrue(TEXT("帶 condExpr"), RD.Blocks[0]->Params.Contains(FName(TEXT("condExpr"))));
        TestEqual(TEXT("Body 在成立分支裡"), RD.Blocks[0]->ThenBranch.Num(), 1);
    }
    FLowerResult RE = FSpellGraphLowering::LowerEntry(G, P);
    TestTrue(TEXT("入口降階無問題"), RE.Ok());
    return true;
}

// ── 重複：四種模式 ───────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLowerTest_Repeat,
    "AbilitySystem.Graph.Lower.Repeat",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FLowerTest_Repeat::RunTest(const FString&)
{
    auto Make = [](ERepeatMode Mode, FSpellGraph& G, FSpellGraphPayloads& P) -> int32
    {
        const int32 E = G.AddEnergy();
        const int32 R = G.AddStructure(EStructureKind::Repeat);
        G.Find(R)->RepeatMode = Mode;
        G.Find(R)->RepeatCount = 4;
        const int32 X = AddExec(G, P, {1.f});
        G.Connect(E, Out(), R);
        G.Connect(R, Body(), X);
        return R;
    };

    {   // 次數
        FSpellGraph G; FSpellGraphPayloads P; Make(ERepeatMode::Count, G, P);
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        TestTrue(TEXT("次數：RepeatN"), R.Blocks.Num() == 1 && R.Blocks[0]->Type == EBlockType::RepeatN);
        if (R.Blocks.Num() == 1)
        {
            const FInstancedStruct* IS = R.Blocks[0]->Params.Find(FName(TEXT("args")));
            const FRepeatPushArgs* A = IS ? IS->GetPtr<FRepeatPushArgs>() : nullptr;
            TestTrue(TEXT("次數 4"), A && (int32)A->Count.Val == 4);
            TestEqual(TEXT("每次的內容在 LoopBody"), R.Blocks[0]->LoopBody.Num(), 1);
        }
    }
    {   // 次數用變數
        FSpellGraph G; FSpellGraphPayloads P; const int32 Rp = Make(ERepeatMode::Count, G, P);
        P.FindOrAdd(Rp).Count = FNumRef::Ref(FName(TEXT("n")));
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        const FInstancedStruct* IS = R.Blocks.Num() == 1 ? R.Blocks[0]->Params.Find(FName(TEXT("args"))) : nullptr;
        const FRepeatPushArgs* A = IS ? IS->GetPtr<FRepeatPushArgs>() : nullptr;
        TestTrue(TEXT("次數用變數 n"), A && A->Count.Var == FName(TEXT("n")));
    }
    {   // 當 … 時
        FSpellGraph G; FSpellGraphPayloads P; const int32 Rp = Make(ERepeatMode::While, G, P);
        P.FindOrAdd(Rp).Cond = Cmp(TEXT(">"), 0.f);
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        TestTrue(TEXT("當：RepeatWhile"), R.Blocks.Num() == 1 && R.Blocks[0]->Type == EBlockType::RepeatWhile);
    }
    {   // 直到：條件取反
        FSpellGraph G; FSpellGraphPayloads P; const int32 Rp = Make(ERepeatMode::Until, G, P);
        P.FindOrAdd(Rp).Cond = Cmp(TEXT("<"), 5.f);
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        TestTrue(TEXT("直到：RepeatWhile"), R.Blocks.Num() == 1 && R.Blocks[0]->Type == EBlockType::RepeatWhile);
        if (R.Blocks.Num() == 1)
        {
            const FInstancedStruct* IS = R.Blocks[0]->Params.Find(FName(TEXT("cond")));
            const FConditionArgs* C = IS ? IS->GetPtr<FConditionArgs>() : nullptr;
            TestTrue(TEXT("「直到 < 5」＝「當 >= 5」"), C && C->Op == FName(TEXT(">=")));
        }
        // 非比較條件：改為外包一層「非」的條件運算式
        FSpellGraph G2; FSpellGraphPayloads P2; const int32 Rp2 = Make(ERepeatMode::Until, G2, P2);
        P2.FindOrAdd(Rp2).Cond.Type = EConditionType::VarBool;
        FLowerResult R2 = FSpellGraphLowering::LowerEntry(G2, P2);
        TestTrue(TEXT("非比較條件：可降階"), R2.Ok() && R2.Blocks.Num() == 1);
        if (R2.Blocks.Num() == 1)
        {
            const FInstancedStruct* IS = R2.Blocks[0]->Params.Find(FName(TEXT("condExpr")));
            const FCondExpr* Ex = IS ? IS->GetPtr<FCondExpr>() : nullptr;
            TestTrue(TEXT("使用條件運算式"), Ex != nullptr);
            TestTrue(TEXT("根是「非」、底下是原條件"),
                Ex && Ex->IsValid() && Ex->Nodes[Ex->Root].Kind == CondExprKind::Not &&
                Ex->Nodes[Ex->Nodes[Ex->Root].A].Kind == CondExprKind::Leaf);
        }
    }
    {   // 對附近每個
        FSpellGraph G; FSpellGraphPayloads P; const int32 Rp = Make(ERepeatMode::ForEachNearby, G, P);
        P.FindOrAdd(Rp).Query.Radius = FNumRef::Lit(5.f);
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        TestTrue(TEXT("ForEachNearby"), R.Blocks.Num() == 1 && R.Blocks[0]->Type == EBlockType::ForEachNearby);
    }
    {   // 巢狀：重複內包如果
        FSpellGraph G; FSpellGraphPayloads P;
        const int32 E = G.AddEnergy();
        const int32 Rp = G.AddStructure(EStructureKind::Repeat);
        const int32 If = G.AddStructure(EStructureKind::If);
        const int32 X = AddExec(G, P, {1.f});
        G.Connect(E, Out(), Rp);
        G.Connect(Rp, Body(), If);
        G.Connect(If, Then(), X);
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        TestTrue(TEXT("巢狀：RepeatN.LoopBody[0] 是 If"),
            R.Blocks.Num() == 1 && R.Blocks[0]->LoopBody.Num() == 1 && R.Blocks[0]->LoopBody[0]->Type == EBlockType::If);
    }
    return true;
}

// ── 分流 ─────────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLowerTest_Branch,
    "AbilitySystem.Graph.Lower.Branch",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FLowerTest_Branch::RunTest(const FString&)
{
    auto Make = [](EBranchMode Mode, int32 Arms, FSpellGraph& G, FSpellGraphPayloads& P) -> int32
    {
        const int32 E = G.AddEnergy();
        const int32 B = G.AddStructure(EStructureKind::Branch);
        G.Find(B)->BranchMode = Mode;
        G.SetBranchArms(B, Arms);
        const int32 X0 = AddExec(G, P, {1.f});
        const int32 X1 = AddExec(G, P, {2.f});
        G.Connect(E, Out(), B);
        G.Connect(B, Arm(0), X0);
        G.Connect(B, Arm(1), X1);
        return B;
    };
    {
        FSpellGraph G; FSpellGraphPayloads P; Make(EBranchMode::Random, 2, G, P);
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        TestTrue(TEXT("隨機：RandomChoice"), R.Blocks.Num() == 1 && R.Blocks[0]->Type == EBlockType::RandomChoice);
        if (R.Blocks.Num() == 1)
        {
            TestEqual(TEXT("第 1 支在 ThenBranch"), R.Blocks[0]->ThenBranch.Num(), 1);
            TestEqual(TEXT("第 2 支在 ElseBranch"), R.Blocks[0]->ElseBranch.Num(), 1);
        }
    }
    {
        FSpellGraph G; FSpellGraphPayloads P; Make(EBranchMode::OddEven, 2, G, P);
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        TestTrue(TEXT("單雙：AlternateTrigger"), R.Blocks.Num() == 1 && R.Blocks[0]->Type == EBlockType::AlternateTrigger);
    }
    {   // 隨機 3 支：使用 Arms
        FSpellGraph G; FSpellGraphPayloads P; Make(EBranchMode::Random, 3, G, P);
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        TestTrue(TEXT("隨機 3 支：RandomChoice"), R.Blocks.Num() == 1 && R.Blocks[0]->Type == EBlockType::RandomChoice);
        if (R.Blocks.Num() == 1)
        {
            TestEqual(TEXT("Arms 有 3 支"), R.Blocks[0]->Arms.Num(), 3);
            TestEqual(TEXT("Then／Else 不使用"), R.Blocks[0]->ThenBranch.Num() + R.Blocks[0]->ElseBranch.Num(), 0);
            if (R.Blocks[0]->Arms.Num() == 3)
            {
                TestEqual(TEXT("第 1 支 1 個積木"), R.Blocks[0]->Arms[0].Num(), 1);
                TestEqual(TEXT("第 2 支 1 個積木"), R.Blocks[0]->Arms[1].Num(), 1);
                TestEqual(TEXT("第 3 支沒接線：空"), R.Blocks[0]->Arms[2].Num(), 0);
            }
        }
    }
    {   // 依序（含 2 支）：SequentialGate＋Arms
        FSpellGraph G; FSpellGraphPayloads P; Make(EBranchMode::Sequential, 2, G, P);
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        TestTrue(TEXT("依序：SequentialGate"), R.Blocks.Num() == 1 && R.Blocks[0]->Type == EBlockType::SequentialGate);
        TestTrue(TEXT("依序 2 支：Arms 有 2 支"), R.Blocks.Num() == 1 && R.Blocks[0]->Arms.Num() == 2);
    }
    {   // 單雙交替 3 支不合法
        FSpellGraph G; FSpellGraphPayloads P; const int32 B = Make(EBranchMode::OddEven, 3, G, P);
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        TestTrue(TEXT("單雙交替 3 支：Unsupported 且不輸出"), HasUnsupported(R, B) && R.Blocks.Num() == 0);
    }
    return true;
}

// ── 定義圖騰與損壞資料 ───────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLowerTest_DefineAndCorrupt,
    "AbilitySystem.Graph.Lower.DefineAndCorrupt",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FLowerTest_DefineAndCorrupt::RunTest(const FString&)
{
    FSpellGraph G; FSpellGraphPayloads P;
    const int32 D = G.AddDefine(FName(TEXT("fn")));
    const int32 X = AddExec(G, P, {5.f, 6.f});
    G.Connect(D, Body(), X);
    FLowerResult R = FSpellGraphLowering::LowerDefine(G, P, D);
    TestEqual(TEXT("定義圖騰 Body 降階為 2 個積木"), R.Blocks.Num(), 2);
    TestEqual(TEXT("對非定義圖騰：空"), FSpellGraphLowering::LowerDefine(G, P, X).Blocks.Num(), 0);

    // 損壞資料：之後成環。不可無窮迴圈
    FSpellGraph C; FSpellGraphPayloads PC;
    const int32 E = C.AddEnergy();
    const int32 A = AddExec(C, PC, {1.f});
    const int32 B = AddExec(C, PC, {2.f});
    C.Find(E)->Ports.Add(Out(), A);
    C.Find(A)->Ports.Add(After(), B);
    C.Find(B)->Ports.Add(After(), A);
    TestEqual(TEXT("環：每個節點只輸出一次"), FSpellGraphLowering::LowerEntry(C, PC).Blocks.Num(), 2);
    return true;
}

#ifndef GRAPH_LOWERING_MOCK
// ── 等價測試：降階後編譯的指令，必須與手工建出的舊積木樹編譯結果一致 ──
namespace
{
    TArray<EOpCode> Ops(const TArray<FInstruction>& Code)
    {
        TArray<EOpCode> R;
        for (const FInstruction& I : Code) R.Add(I.OpCode);
        return R;
    }

    TUniquePtr<FBlockNode> Old(EBlockType T)
    {
        TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
        B->Type = T;
        return B;
    }

    TUniquePtr<FBlockNode> OldSleep(float Frames)
    {
        TUniquePtr<FBlockNode> B = Old(EBlockType::Sleep);
        FSleepArgs A; A.Frames = FNumRef::Lit(Frames);
        B->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FSleepArgs>(A));
        return B;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLowerTest_CompileEquivalence,
    "AbilitySystem.Graph.Lower.CompileEquivalence",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FLowerTest_CompileEquivalence::RunTest(const FString&)
{
    // 節點圖：能量 → 如果(hp<50){ 睡1 } else { 睡2 } → 之後：重複4次{ 睡3 } → 之後：隨機分流{ 睡4 | 睡5 }
    FSpellGraph G; FSpellGraphPayloads P;
    const int32 E  = G.AddEnergy();
    const int32 If = G.AddStructure(EStructureKind::If);
    P.FindOrAdd(If).Cond = Cmp(TEXT("<"), 50.f);
    const int32 T  = AddExec(G, P, {1.f});
    const int32 F  = AddExec(G, P, {2.f});
    const int32 Rp = G.AddStructure(EStructureKind::Repeat);
    G.Find(Rp)->RepeatCount = 4;
    const int32 Body3 = AddExec(G, P, {3.f});
    const int32 Br = G.AddStructure(EStructureKind::Branch);
    const int32 A0 = AddExec(G, P, {4.f});
    const int32 A1 = AddExec(G, P, {5.f});
    G.Connect(E, Out(), If);
    G.Connect(If, Then(), T);
    G.Connect(If, Else(), F);
    G.Connect(If, After(), Rp);
    G.Connect(Rp, Body(), Body3);
    G.Connect(Rp, After(), Br);
    G.Connect(Br, Arm(0), A0);
    G.Connect(Br, Arm(1), A1);

    FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
    TestTrue(TEXT("降階無問題"), R.Ok());
    const TArray<FInstruction> FromGraph = FSpellCompiler::Compile(R.Blocks);

    // 來源節點：從節點圖降階的程式，每一條指令都要找得回節點；跳轉等附加指令記為所屬結構的節點
    bool bAllHaveSource = true;
    for (const FInstruction& I : FromGraph) if (I.SourceNodeId == INDEX_NONE) bAllHaveSource = false;
    TestTrue(TEXT("每條指令都有來源節點"), bAllHaveSource);
    const FInstruction* JumpIf = FromGraph.FindByPredicate([](const FInstruction& I){ return I.OpCode == EOpCode::JumpIfFalse; });
    TestTrue(TEXT("JumpIfFalse 來自如果節點"), JumpIf && JumpIf->SourceNodeId == If);
    const FInstruction* RepPush = FromGraph.FindByPredicate([](const FInstruction& I){ return I.OpCode == EOpCode::RepeatPush; });
    TestTrue(TEXT("RepeatPush 來自重複節點"), RepPush && RepPush->SourceNodeId == Rp);
    const FInstruction* RandJump = FromGraph.FindByPredicate([](const FInstruction& I){ return I.OpCode == EOpCode::RandomJump; });
    TestTrue(TEXT("RandomJump 來自分流節點"), RandJump && RandJump->SourceNodeId == Br);
    int32 SleepFromBody3 = 0;
    for (const FInstruction& I : FromGraph) if (I.OpCode == EOpCode::SleepFrames && I.SourceNodeId == Body3) ++SleepFromBody3;
    TestEqual(TEXT("重複內的睡眠指令來自它自己的執行節點（內層優先於外層重複節點）"), SleepFromBody3, 1);
    TestEqual(TEXT("NodeIdAtPc 越界回傳 INDEX_NONE"), FSpellGraphLowering::NodeIdAtPc(FromGraph, 9999), (int32)INDEX_NONE);

    // 舊做法：手工建同樣結構
    TArray<TUniquePtr<FBlockNode>> OldTree;
    {
        TUniquePtr<FBlockNode> I = Old(EBlockType::If);
        I->Params.Add(FName(TEXT("cond")), FInstancedStruct::Make<FConditionArgs>(Cmp(TEXT("<"), 50.f)));
        I->ThenBranch.Add(OldSleep(1.f));
        I->ElseBranch.Add(OldSleep(2.f));
        OldTree.Add(MoveTemp(I));

        TUniquePtr<FBlockNode> Rep = Old(EBlockType::RepeatN);
        FRepeatPushArgs RA; RA.Count = FNumRef::Lit(4.f);
        Rep->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FRepeatPushArgs>(RA));
        Rep->LoopBody.Add(OldSleep(3.f));
        OldTree.Add(MoveTemp(Rep));

        TUniquePtr<FBlockNode> Rc = Old(EBlockType::RandomChoice);
        Rc->ThenBranch.Add(OldSleep(4.f));
        Rc->ElseBranch.Add(OldSleep(5.f));
        OldTree.Add(MoveTemp(Rc));
    }
    const TArray<FInstruction> FromOld = FSpellCompiler::Compile(OldTree);

    TestEqual(TEXT("指令數相同"), FromGraph.Num(), FromOld.Num());
    TestTrue(TEXT("OpCode 序列完全相同"), Ops(FromGraph) == Ops(FromOld));
    return true;
}

// ── N 支分流：編譯結果與實際執行 ─────────────────────────────
namespace
{
    // 建「重複 Times 次 { 分流(Mode, 3 支) { 第 i 支：SetVar last = i+1 } }」並轉換編譯
    TArray<FInstruction> BuildBranchProgram(EBranchMode Mode, int32 Times)
    {
        FSpellGraph G; FSpellGraphPayloads P;
        const int32 E  = G.AddEnergy();
        const int32 Rp = G.AddStructure(EStructureKind::Repeat);
        G.Find(Rp)->RepeatCount = Times;
        const int32 Br = G.AddStructure(EStructureKind::Branch);
        G.Find(Br)->BranchMode = Mode;
        G.SetBranchArms(Br, 3);
        G.Connect(E, Out(), Rp);
        G.Connect(Rp, Body(), Br);
        for (int32 i = 0; i < 3; ++i)
        {
            const int32 X = G.AddStructure(EStructureKind::Execute);
            FGraphBlock B;
            B.Type = EBlockType::SetVar;
            FSetVarArgs A; A.VarName = FName(TEXT("last")); A.Value = FNumRef::Lit((float)(i + 1));
            B.Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FSetVarArgs>(A));
            P.FindOrAdd(X).Blocks.Add(B);
            G.Connect(Br, Arm(i), X);
        }
        FLowerResult R = FSpellGraphLowering::LowerEntry(G, P);
        return FSpellCompiler::Compile(R.Blocks);
    }

    float RunAndGetLast(TArray<FInstruction> Code)
    {
        FExecutionContext Ctx(MoveTemp(Code));
        FExecutionLoop Loop;
        for (int32 i = 0; i < 5; ++i) { Loop.ResetTick(); Loop.Step(Ctx, 0.016f); }
        return Ctx.InstanceVars.FindRef(FName(TEXT("last")));
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLowerTest_NArmBranchRuns,
    "AbilitySystem.Graph.Lower.NArmBranchRuns",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FLowerTest_NArmBranchRuns::RunTest(const FString&)
{
    // 依序：重複 N 次，最後一次走的是第 ((N-1) % 3) + 1 支
    TestEqual(TEXT("依序 1 次 → 第 1 支"), (int32)RunAndGetLast(BuildBranchProgram(EBranchMode::Sequential, 1)), 1);
    TestEqual(TEXT("依序 2 次 → 第 2 支"), (int32)RunAndGetLast(BuildBranchProgram(EBranchMode::Sequential, 2)), 2);
    TestEqual(TEXT("依序 3 次 → 第 3 支"), (int32)RunAndGetLast(BuildBranchProgram(EBranchMode::Sequential, 3)), 3);
    TestEqual(TEXT("依序 4 次 → 回到第 1 支"), (int32)RunAndGetLast(BuildBranchProgram(EBranchMode::Sequential, 4)), 1);

    // 隨機：結果不固定，只確認每次都落在 1 到 3 之間（沒有跳到範圍外或漏掉結尾跳轉）
    for (int32 Run = 0; Run < 20; ++Run)
    {
        const int32 V = (int32)RunAndGetLast(BuildBranchProgram(EBranchMode::Random, 5));
        TestTrue(TEXT("隨機的結果在 1 到 3 之間"), V >= 1 && V <= 3);
    }
    return true;
}
#endif

#endif // WITH_DEV_AUTOMATION_TESTS
