#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "ContentSaveData.h"
#include "SpellMigrator.h"
#include "SpellCompiler.h"
#include "TotemLibrary.h"

// P2d：刻印內容的存檔格式（docs/plan-skill-node-graph.md）

using namespace SpellGraphPorts;

namespace
{
    bool CsSameExpr(const FEngraveExpr& A, const FEngraveExpr& B)
    {
        if (A.Root != B.Root || A.Nodes.Num() != B.Nodes.Num()) return false;
        for (int32 i = 0; i < A.Nodes.Num(); ++i)
        {
            const FEngraveInst& X = A.Nodes[i];
            const FEngraveInst& Y = B.Nodes[i];
            if (X.DefId != Y.DefId || X.Fills.Num() != Y.Fills.Num()) return false;
            for (const TPair<FName, FEngraveFill>& KV : X.Fills)
            {
                const FEngraveFill* F = Y.Fills.Find(KV.Key);
                if (!F || F->bHasNumber != KV.Value.bHasNumber || !FMath::IsNearlyEqual(F->Number, KV.Value.Number) ||
                    F->Text != KV.Value.Text || F->Child != KV.Value.Child) return false;
            }
        }
        return true;
    }

    bool CsSameMods(const TArray<FModifierEntry>& A, const TArray<FModifierEntry>& B)
    {
        if (A.Num() != B.Num()) return false;
        for (int32 i = 0; i < A.Num(); ++i)
            if (A[i].Id != B[i].Id || A[i].Option != B[i].Option || !FMath::IsNearlyEqual(A[i].Points, B[i].Points)) return false;
        return true;
    }

    bool CsSameContents(const FSpellGraphContents& A, const FSpellGraphContents& B)
    {
        if (A.Num() != B.Num()) return false;
        for (const TPair<int32, FNodeContent>& KV : A)
        {
            const FNodeContent* Y = B.Find(KV.Key);
            if (!Y) return false;
            const FNodeContent& X = KV.Value;
            if (!CsSameExpr(X.Cond, Y->Cond) || !CsSameExpr(X.Count, Y->Count) || !CsSameExpr(X.Radius, Y->Radius) ||
                X.QueryVar != Y->QueryVar || !FMath::IsNearlyEqual(X.MpCost, Y->MpCost) ||
                !CsSameMods(X.GlobalMods, Y->GlobalMods) || X.Actions.Num() != Y->Actions.Num()) return false;
            for (int32 i = 0; i < X.Actions.Num(); ++i)
            {
                const FActionEntry& P = X.Actions[i];
                const FActionEntry& Q = Y->Actions[i];
                if (!CsSameExpr(P.Expr, Q.Expr) || P.LegacyActionId != Q.LegacyActionId || P.MergedId != Q.MergedId ||
                    P.Option != Q.Option || P.DefineName != Q.DefineName || P.ManaTypeKey != Q.ManaTypeKey || !CsSameMods(P.Mods, Q.Mods)) return false;
            }
        }
        return true;
    }

    // 一份內容齊全的樣本：如果（條件含巢狀）、重複（次數是變數）、執行（新動作＋合併動作＋舊動作＋修飾）、全域刻印
    void CsMakeSample(FSpellGraph& G, FSpellGraphContents& C)
    {
        const int32 E = G.AddEnergy();
        G.AddManaType(E, FName(TEXT("fire")));
        const int32 If = G.AddStructure(EStructureKind::If);
        const int32 Rep = G.AddStructure(EStructureKind::Repeat);
        const int32 Ex = G.AddStructure(EStructureKind::Execute);
        G.Connect(E, Out(), If);
        G.Connect(If, Then(), Rep);
        G.Connect(Rep, Body(), Ex);

        FNodeContent& EC = C.FindOrAdd(E);
        FModifierEntry GM; GM.Id = FName(TEXT("attach_status")); GM.Option = FName(TEXT("Stun")); GM.Points = 3.f;
        EC.GlobalMods.Add(GM);

        FNodeContent& IC = C.FindOrAdd(If);
        {
            FEngraveExpr& X = IC.Cond;
            const int32 Cmp = X.Add(FName(TEXT("cmp")));
            const int32 Stat = X.Add(FName(TEXT("player_stat")));
            X.SetText(Stat, FName(TEXT("stat")), FName(TEXT("hp")));
            X.SetChild(Cmp, FName(TEXT("left")), Stat);
            X.SetText(Cmp, FName(TEXT("op")), FName(TEXT("<")));
            X.SetNumber(Cmp, FName(TEXT("right")), 50.f);
            X.Root = Cmp;
        }
        FNodeContent& RC = C.FindOrAdd(Rep);
        {
            const int32 V = RC.Count.Add(FName(TEXT("var")));
            RC.Count.SetText(V, FName(TEXT("name")), FName(TEXT("n")));
            RC.Count.Root = V;
        }
        FNodeContent& XC = C.FindOrAdd(Ex);
        XC.MpCost = 1.5f;
        {
            FActionEntry A;
            const int32 I = A.Expr.Add(FName(TEXT("set_var")));
            A.Expr.SetText(I, FName(TEXT("name")), FName(TEXT("a")));
            A.Expr.SetNumber(I, FName(TEXT("value")), 2.f);
            A.Expr.Root = I;
            XC.Actions.Add(A);
        }
        {
            FActionEntry A; A.MergedId = FName(TEXT("act_summon")); A.Option = FName(TEXT("turret")); A.ManaTypeKey = FName(TEXT("fire"));
            FModifierEntry M; M.Id = FName(TEXT("attach_element")); M.Option = FName(TEXT("fire")); M.Points = 2.f;
            A.Mods.Add(M);
            XC.Actions.Add(A);
        }
        {
            FActionEntry A; A.LegacyActionId = FName(TEXT("act_dash"));
            XC.Actions.Add(A);
        }
        {
            FActionEntry A; A.LegacyActionId = FName(TEXT("act_zone")); A.DefineName = FName(TEXT("雷霆場"));   // 領域容器：定義圖騰名稱要存得回來
            XC.Actions.Add(A);
        }
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FContentSaveTest_RoundTrip,
    "AbilitySystem.ContentSave.RoundTrip",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FContentSaveTest_RoundTrip::RunTest(const FString&)
{
    FSpellGraph G; FSpellGraphContents C;
    CsMakeSample(G, C);

    const FSpellGraphDocSaveData Doc = FSpellGraphDocSaveData::FromParts(G, C);
    FSpellGraph G2; FSpellGraphContents C2; FString Err; TArray<FString> Warn;
    TestTrue(TEXT("還原成功"), FSpellGraphDocSaveData::ToParts(Doc, G2, C2, &Err, &Warn));
    TestEqual(TEXT("沒有警告"), Warn.Num(), 0);
    TestTrue(TEXT("內容完全相同"), CsSameContents(C, C2));
    TestEqual(TEXT("節點數相同"), G2.Nodes.Num(), G.Nodes.Num());

    // 輸出穩定：同樣的內容存兩次，順序與內容相同
    const FNodeContentSaveData A = FNodeContentSaveData::FromContents(C);
    const FNodeContentSaveData B = FNodeContentSaveData::FromContents(C2);
    if (TestEqual(TEXT("存兩次筆數相同"), A.Contents.Num(), B.Contents.Num()))
        for (int32 i = 0; i < A.Contents.Num(); ++i)
            TestEqual(*FString::Printf(TEXT("第 %d 筆節點 Id 相同"), i), A.Contents[i].NodeId, B.Contents[i].NodeId);
    for (int32 i = 1; i < A.Contents.Num(); ++i)
        TestTrue(TEXT("依節點 Id 排序"), A.Contents[i - 1].NodeId < A.Contents[i].NodeId);

    // 還原後降階，與還原前降階結果一致（指令序列相同）
    const FLowerResult L1 = FNodeContentLowering::LowerEntry(G, C);
    const FLowerResult L2 = FNodeContentLowering::LowerEntry(G2, C2);
    TestEqual(TEXT("降階結果的問題數相同"), L1.Issues.Num(), L2.Issues.Num());
    const TArray<FInstruction> K1 = FSpellCompiler::Compile(L1.Blocks);
    const TArray<FInstruction> K2 = FSpellCompiler::Compile(L2.Blocks);
    if (TestEqual(TEXT("指令數相同"), K1.Num(), K2.Num()))
        for (int32 i = 0; i < K1.Num(); ++i)
            TestTrue(*FString::Printf(TEXT("第 %d 條指令 OpCode 相同"), i), K1[i].OpCode == K2[i].OpCode);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FContentSaveTest_BadData,
    "AbilitySystem.ContentSave.BadData",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FContentSaveTest_BadData::RunTest(const FString&)
{
    FSpellGraph G; FSpellGraphContents C;
    CsMakeSample(G, C);
    const FNodeContentSaveData Good = FNodeContentSaveData::FromContents(C);
    FSpellGraphContents Loaded; FString Err;

    {   // 版本比目前新
        FNodeContentSaveData D = Good; D.FormatVersion = FNodeContentSaveData::CurrentFormatVersion + 1;
        TestFalse(TEXT("版本較新：拒絕"), FNodeContentSaveData::ToContents(D, Loaded, &Err));
        TestTrue(TEXT("訊息不為空"), Err.Len() > 0);
    }
    {   // 版本不合法
        FNodeContentSaveData D = Good; D.FormatVersion = 0;
        TestFalse(TEXT("版本 0：拒絕"), FNodeContentSaveData::ToContents(D, Loaded, &Err));
    }
    {   // 節點 Id 不是正數
        FNodeContentSaveData D = Good; D.Contents[0].NodeId = 0;
        TestFalse(TEXT("節點 Id 0：拒絕"), FNodeContentSaveData::ToContents(D, Loaded, &Err));
    }
    {   // 節點 Id 重複
        FNodeContentSaveData D = Good; const FNodeContentSave Dup = D.Contents[0]; D.Contents.Add(Dup);
        TestFalse(TEXT("節點 Id 重複：拒絕"), FNodeContentSaveData::ToContents(D, Loaded, &Err));
    }
    {   // 同一刻印實例的插槽重複
        FNodeContentSaveData D = Good;
        for (FNodeContentSave& S : D.Contents)
            if (S.Cond.Nodes.Num() > 0 && S.Cond.Nodes[0].Fills.Num() > 0)
            {
                const FEngraveFillSave DupFill = S.Cond.Nodes[0].Fills[0]; S.Cond.Nodes[0].Fills.Add(DupFill);
                break;
            }
        TestFalse(TEXT("插槽重複：拒絕"), FNodeContentSaveData::ToContents(D, Loaded, &Err));
    }
    {   // 內容指向不存在的節點：略過並警告，不算失敗
        FSpellGraphDocSaveData Doc = FSpellGraphDocSaveData::FromParts(G, C);
        FNodeContentSave Extra; Extra.NodeId = 999;
        Doc.Contents.Contents.Add(Extra);
        FSpellGraph G2; FSpellGraphContents C2; TArray<FString> Warn;
        TestTrue(TEXT("多出的內容不算失敗"), FSpellGraphDocSaveData::ToParts(Doc, G2, C2, &Err, &Warn));
        TestEqual(TEXT("一則警告"), Warn.Num(), 1);
        TestFalse(TEXT("該筆被略過"), C2.Contains(999));
        TestTrue(TEXT("其餘內容還在"), CsSameContents(C, C2));
    }
    {   // 文件版本太新
        FSpellGraphDocSaveData Doc = FSpellGraphDocSaveData::FromParts(G, C);
        Doc.FormatVersion = FSpellGraphDocSaveData::CurrentFormatVersion + 1;
        FSpellGraph G2; FSpellGraphContents C2;
        TestFalse(TEXT("文件版本較新：拒絕"), FSpellGraphDocSaveData::ToParts(Doc, G2, C2, &Err));
    }
    {   // 壞的刻印樹（未知刻印）能載入，由驗證器與降階回報
        FSpellGraphContents Bad;
        FNodeContent N; const int32 I = N.Cond.Add(FName(TEXT("no_such_engraving"))); N.Cond.Root = I;
        Bad.Add(1, N);
        const FNodeContentSaveData D = FNodeContentSaveData::FromContents(Bad);
        FSpellGraphContents Back;
        TestTrue(TEXT("內容有問題也能載入"), FNodeContentSaveData::ToContents(D, Back, &Err));
        TestTrue(TEXT("驗證器看得到問題"), FEngraveValidator::Validate(Back.FindChecked(1).Cond, ESlotType::Condition).Num() > 0);
    }
    return true;
}

// ── 端到端：舊技能 → 遷移 → 存 → 讀 → 降階，指令序列與直接降階相同 ───────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FContentSaveTest_MigrateSaveLoad,
    "AbilitySystem.ContentSave.MigrateSaveLoad",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FContentSaveTest_MigrateSaveLoad::RunTest(const FString&)
{
    const FTotemData* T = nullptr;
    for (const FTotemData& X : FTotemLibrary::AllTotems())
        if (X.Type != ETotemType::Passive && FTotemLibrary::DefaultActionEngraveId().Contains(X.TotemId)) { T = &X; break; }
    if (!TestNotNull(TEXT("圖騰"), T)) return false;

    FSpellArray Old;
    Old.Name = TEXT("e2e");
    FSpellSlot S; S.TotemId = T->TotemId; S.TotemType = T->Type; S.AbilityPointCost = T->BaseAbilityPointCost; S.ManaTypeKey = FName(TEXT("fire"));
    Old.Slots.Add(S);
    FTotemBlockArgs TA; TA.TotemId = T->TotemId; TA.TotemType = T->Type; TA.BaseAbilityPointCost = T->BaseAbilityPointCost; TA.ManaTypeKey = FName(TEXT("fire"));
    TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
    B->Type = EBlockType::Totem;
    B->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FTotemBlockArgs>(TA));
    TArray<TUniquePtr<FBlockNode>> Blocks;
    Blocks.Add(MoveTemp(B));
    Old.SetBlocks(MoveTemp(Blocks));

    const FMigrationResult R = FSpellMigrator::Migrate(Old);
    if (!TestTrue(TEXT("可完整遷移"), R.bComplete)) return false;

    const FSpellGraphDocSaveData Doc = FSpellGraphDocSaveData::FromParts(R.Graph, R.Contents);
    FSpellGraph G2; FSpellGraphContents C2; FString Err;
    if (!TestTrue(TEXT("還原成功"), FSpellGraphDocSaveData::ToParts(Doc, G2, C2, &Err))) return false;
    TestTrue(TEXT("內容相同"), CsSameContents(R.Contents, C2));
    TestEqual(TEXT("能力點相同"), FNodeContentLowering::TotalPoints(C2), R.NewPoints);

    const FLowerResult L1 = FNodeContentLowering::LowerEntry(R.Graph, R.Contents);
    const FLowerResult L2 = FNodeContentLowering::LowerEntry(G2, C2);
    TestTrue(TEXT("兩邊都降階成功"), L1.Ok() && L2.Ok());
    TestEqual(TEXT("積木數相同"), L1.Blocks.Num(), L2.Blocks.Num());
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
