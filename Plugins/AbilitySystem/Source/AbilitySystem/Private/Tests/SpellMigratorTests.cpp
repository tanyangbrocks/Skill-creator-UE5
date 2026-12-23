#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "SpellMigrator.h"
#include "SpellSlotSync.h"
#include "TotemLibrary.h"
#include "AbilityPointCalculator.h"
#include "SpellCompiler.h"

// P2c：舊技能遷移器（docs/plan-skill-node-graph.md）。用合成的舊技能（插槽＋積木樹）驗證結構、能力點與報告。

namespace
{
    template<typename T>
    TUniquePtr<FBlockNode> MigTestBlock(EBlockType Type, const T& Args, const TCHAR* Key = TEXT("args"))
    {
        TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
        B->Type = Type;
        B->Params.Add(FName(Key), FInstancedStruct::Make<T>(Args));
        return B;
    }

    TUniquePtr<FBlockNode> MigTestPlain(EBlockType Type)
    {
        TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
        B->Type = Type;
        return B;
    }

    // 圖書館裡第一個有動作刻印對照的圖騰
    const FTotemData* MigTestTotem()
    {
        for (const FTotemData& T : FTotemLibrary::AllTotems())
            if (T.Type != ETotemType::Passive && FTotemLibrary::DefaultActionEngraveId().Contains(T.TotemId)) return &T;
        return nullptr;
    }

    FSpellSlot MigTestSlot(const FTotemData& T, const TCHAR* Mana)
    {
        FSpellSlot S;
        S.TotemId = T.TotemId; S.TotemType = T.Type; S.AbilityPointCost = T.BaseAbilityPointCost;
        S.ManaTypeKey = FName(Mana);
        return S;
    }

    TUniquePtr<FBlockNode> MigTestTotemBlock(const FTotemData& T, const TCHAR* Mana)
    {
        FTotemBlockArgs A;
        A.TotemId = T.TotemId; A.TotemType = T.Type; A.BaseAbilityPointCost = T.BaseAbilityPointCost;
        A.ManaTypeKey = FName(Mana);
        return MigTestBlock(EBlockType::Totem, A);
    }

    FConditionArgs MigTestCmp(const TCHAR* Var, const TCHAR* Op, float Right)
    {
        FConditionArgs C;
        C.Type = EConditionType::Compare;
        C.Left = FNumRef::Ref(FName(Var)); C.Op = FName(Op); C.Right = FNumRef::Lit(Right);
        return C;
    }

    bool MigTestHasNote(const FMigrationResult& R, EMigrationNoteKind K)
    {
        return R.CountNotes(K) > 0;
    }
}

// ── 最簡單：一個圖騰 ──────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMigrationTest_SingleTotem,
    "AbilitySystem.Migration.SingleTotem",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FMigrationTest_SingleTotem::RunTest(const FString&)
{
    const FTotemData* T = MigTestTotem();
    if (!TestNotNull(TEXT("圖騰庫有可對照的圖騰"), T)) return false;

    FSpellArray Old;
    Old.Name = TEXT("test");
    Old.Slots.Add(MigTestSlot(*T, TEXT("fire")));
    TArray<TUniquePtr<FBlockNode>> Blocks;
    Blocks.Add(MigTestPlain(EBlockType::SetActivationInstant));
    Blocks.Add(MigTestTotemBlock(*T, TEXT("fire")));
    Old.SetBlocks(MoveTemp(Blocks));

    const FMigrationResult R = FSpellMigrator::Migrate(Old);
    TestTrue(TEXT("可完整遷移"), R.bComplete);
    TestTrue(TEXT("形態＝即時"), R.Graph.Form == ESpellForm::Instant);
    TestEqual(TEXT("一個能量圖騰"), R.Graph.CountKind(EGraphNodeKind::Energy), 1);
    TestEqual(TEXT("一個執行節點"), R.Graph.CountKind(EGraphNodeKind::Structure), 1);
    const FGraphNode* En = R.Graph.Find(R.Graph.EntryNodeId);
    TestTrue(TEXT("能量圖騰帶 MP 類型"), En && En->ManaTypes.Num() == 1 && En->ManaTypes[0] == FName(TEXT("fire")));
    TestTrue(TEXT("能力點一致"), R.PointsMatch());
    TestEqual(TEXT("能力點＝圖騰基礎點"), R.NewPoints, T->BaseAbilityPointCost);

    // 唯一的內容：一個舊動作刻印
    int32 Actions = 0;
    FName ActId;
    for (const TPair<int32, FNodeContent>& KV : R.Contents)
        for (const FActionEntry& A : KV.Value.Actions) { ++Actions; FString Err; FNodeContentLowering::ResolveAction(A, ActId, Err); }
    TestEqual(TEXT("一個動作"), Actions, 1);
    TestTrue(TEXT("動作刻印編號對照正確"), ActId == FTotemLibrary::DefaultActionEngraveId().FindRef(T->TotemId));

    // 降階後第一個積木是圖騰，且帶 MP 類型
    FLowerResult Low = FNodeContentLowering::LowerEntry(R.Graph, R.Contents);
    TestTrue(TEXT("降階成功"), Low.Ok());
    if (TestTrue(TEXT("至少一個積木"), Low.Blocks.Num() >= 1))
    {
        TestTrue(TEXT("第一個是圖騰積木"), Low.Blocks[0]->Type == EBlockType::Totem);
        const FInstancedStruct* IS = Low.Blocks[0]->Params.Find(FName(TEXT("args")));
        const FTotemBlockArgs* TA = IS ? IS->GetPtr<FTotemBlockArgs>() : nullptr;
        TestTrue(TEXT("圖騰積木帶 MP 類型"), TA && TA->ManaTypeKey == FName(TEXT("fire")));
    }
    return true;
}

// ── 控制結構：如果／重複／分流 ───────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMigrationTest_ControlFlow,
    "AbilitySystem.Migration.ControlFlow",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FMigrationTest_ControlFlow::RunTest(const FString&)
{
    const FTotemData* T = MigTestTotem();
    if (!TestNotNull(TEXT("圖騰庫有可對照的圖騰"), T)) return false;

    FSpellArray Old;
    Old.Name = TEXT("flow");
    Old.Slots.Add(MigTestSlot(*T, TEXT("fire")));

    // If (hp < 50) { Wait 1 } else { Die }；RepeatN 3 { Totem }；RandomChoice { Totem | Wait }
    TArray<TUniquePtr<FBlockNode>> Blocks;
    Blocks.Add(MigTestTotemBlock(*T, TEXT("fire")));
    {
        TUniquePtr<FBlockNode> If = MigTestBlock(EBlockType::If, MigTestCmp(TEXT("hp"), TEXT("<"), 50.f), TEXT("cond"));
        FWaitArgs W; W.Duration = FNumRef::Lit(1.f);
        If->ThenBranch.Add(MigTestBlock(EBlockType::Wait, W));
        If->ElseBranch.Add(MigTestPlain(EBlockType::Die));
        Blocks.Add(MoveTemp(If));
    }
    {
        TUniquePtr<FBlockNode> Rep = MakeUnique<FBlockNode>();
        Rep->Type = EBlockType::RepeatN;
        FRepeatPushArgs RA; RA.Count = FNumRef::Lit(3.f);
        Rep->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FRepeatPushArgs>(RA));
        Rep->LoopBody.Add(MigTestTotemBlock(*T, TEXT("fire")));
        Blocks.Add(MoveTemp(Rep));
    }
    {
        TUniquePtr<FBlockNode> Rnd = MigTestPlain(EBlockType::RandomChoice);
        Rnd->ThenBranch.Add(MigTestTotemBlock(*T, TEXT("fire")));
        FWaitArgs W; W.Duration = FNumRef::Lit(2.f);
        Rnd->ElseBranch.Add(MigTestBlock(EBlockType::Wait, W));
        Blocks.Add(MoveTemp(Rnd));
    }
    Old.SetBlocks(MoveTemp(Blocks));

    const FMigrationResult R = FSpellMigrator::Migrate(Old);
    TestTrue(TEXT("可完整遷移"), R.bComplete);
    int32 Ifs = 0, Reps = 0, Brs = 0;
    for (const FGraphNode& N : R.Graph.Nodes)
    {
        if (N.Kind != EGraphNodeKind::Structure) continue;
        if (N.Structure == EStructureKind::If) ++Ifs;
        if (N.Structure == EStructureKind::Repeat) { ++Reps; TestEqual(TEXT("重複 3 次"), N.RepeatCount, 3); }
        if (N.Structure == EStructureKind::Branch) { ++Brs; TestTrue(TEXT("隨機分流"), N.BranchMode == EBranchMode::Random); }
    }
    TestEqual(TEXT("一個如果"), Ifs, 1);
    TestEqual(TEXT("一個重複"), Reps, 1);
    TestEqual(TEXT("一個分流"), Brs, 1);
    TestTrue(TEXT("圖合法"), !FSpellGraph::HasErrors(R.Graph.Validate()));
    TestTrue(TEXT("降階成功"), FNodeContentLowering::LowerEntry(R.Graph, R.Contents).Ok());
    // 圖騰出現 3 次（頂層 1、重複 1、分流 1），舊版插槽只有 1 個 → 能力點不同，必須在報告裡看得到
    TestTrue(TEXT("重複使用同一插槽：能力點不一致要警告"), R.PointsMatch() || MigTestHasNote(R, EMigrationNoteKind::Warning));
    return true;
}

// ── 全域刻印：合併刻印換成選單形式，降階後放回最前面 ─────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMigrationTest_GlobalEngravings,
    "AbilitySystem.Migration.GlobalEngravings",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FMigrationTest_GlobalEngravings::RunTest(const FString&)
{
    const FTotemData* T = MigTestTotem();
    const FEngraveData* Stun = FTotemLibrary::FindEngraving(FName(TEXT("red_stun")));
    if (!TestNotNull(TEXT("圖騰"), T) || !TestNotNull(TEXT("red_stun 存在"), Stun)) return false;

    FSpellArray Old;
    Old.Name = TEXT("global");
    Old.Slots.Add(MigTestSlot(*T, TEXT("fire")));
    FEngraveData G = *Stun; G.Points = 3; G.bIsGlobal = true;
    Old.GlobalEngravings.Add(G);
    TArray<TUniquePtr<FBlockNode>> Blocks;
    Blocks.Add(MigTestTotemBlock(*T, TEXT("fire")));
    Old.SetBlocks(MoveTemp(Blocks));

    const FMigrationResult R = FSpellMigrator::Migrate(Old);
    TestTrue(TEXT("可完整遷移"), R.bComplete);
    TestTrue(TEXT("能力點一致"), R.PointsMatch());
    const FNodeContent* EC = R.Contents.Find(R.Graph.EntryNodeId);
    if (TestTrue(TEXT("入口能量圖騰帶全域刻印"), EC && EC->GlobalMods.Num() == 1))
    {
        TestTrue(TEXT("換成〔附加異常狀態〕"), EC->GlobalMods[0].Id == FName(TEXT("attach_status")));
        TestTrue(TEXT("選單值＝Stun"), EC->GlobalMods[0].Option == FName(TEXT("Stun")));
        TestEqual(TEXT("點數保留"), (int32)EC->GlobalMods[0].Points, 3);
    }
    FLowerResult Low = FNodeContentLowering::LowerEntry(R.Graph, R.Contents);
    TestTrue(TEXT("降階成功"), Low.Ok());
    if (TestTrue(TEXT("積木數"), Low.Blocks.Num() >= 2))
    {
        TestTrue(TEXT("全域刻印排在最前面"), Low.Blocks[0]->Type == EBlockType::Engraving);
        const FInstancedStruct* IS = Low.Blocks[0]->Params.Find(FName(TEXT("args")));
        const FEngravingBlockArgs* EA = IS ? IS->GetPtr<FEngravingBlockArgs>() : nullptr;
        TestTrue(TEXT("換回舊編號 red_stun"), EA && EA->EngraveId == FName(TEXT("red_stun")));
    }

    // 降階後的積木樹再同步，得到同樣的全域刻印與插槽（遷移的往返檢查）
    FSpellArray Round;
    Round.SetBlocks(MoveTemp(Low.Blocks));
    FSpellSlotSync::SyncSlotsFromBlocks(Round);
    TestEqual(TEXT("往返：一個插槽"), Round.Slots.Num(), 1);
    // 降階時動作會輸出「圖騰積木＋動作標記刻印」，SyncSlotsFromBlocks 會把動作標記一起收成全域刻印（舊編輯器本來就是這樣），
    // 所以只數非動作類別的刻印
    int32 NonAction = 0;
    for (const FEngraveData& E : Round.GlobalEngravings)
        if (E.Category != EEngraveCategory::Action) ++NonAction;
    TestEqual(TEXT("往返：一個（非動作）全域刻印"), NonAction, 1);
    TestTrue(TEXT("往返：插槽 MP 類型"), Round.Slots.Num() > 0 && Round.Slots[0].ManaTypeKey == FName(TEXT("fire")));
    TestEqual(TEXT("往返：能力點與舊技能相同"), FAbilityPointCalculator::CalculateTotalCost(Round), R.OldPoints);
    return true;
}

// ── 丟棄與不支援 ──────────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMigrationTest_DroppedAndUnsupported,
    "AbilitySystem.Migration.DroppedAndUnsupported",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FMigrationTest_DroppedAndUnsupported::RunTest(const FString&)
{
    const FTotemData* T = MigTestTotem();
    const FEngraveData* Cond = FTotemLibrary::FindEngraving(FName(TEXT("blue_condition_trigger")));
    if (!TestNotNull(TEXT("圖騰"), T)) return false;

    // 丟棄：捨棄輸出、條件觸發（不影響 bComplete）
    {
        FSpellArray Old;
        Old.Name = TEXT("dropped");
        Old.Slots.Add(MigTestSlot(*T, TEXT("fire")));
        if (Cond) { FEngraveData G = *Cond; G.bIsGlobal = true; Old.GlobalEngravings.Add(G); }
        TArray<TUniquePtr<FBlockNode>> Blocks;
        Blocks.Add(MigTestTotemBlock(*T, TEXT("fire")));
        Blocks.Add(MigTestPlain(EBlockType::Discard));
        Old.SetBlocks(MoveTemp(Blocks));
        const FMigrationResult R = FSpellMigrator::Migrate(Old);
        TestTrue(TEXT("丟棄不影響完整性"), R.bComplete);
        TestTrue(TEXT("報告有丟棄項"), MigTestHasNote(R, EMigrationNoteKind::Dropped));
        TestTrue(TEXT("報告文字不為空"), FSpellMigrator::FormatReport(Old.Name, R).Len() > 0);
    }
    // 不支援：列表積木
    {
        FSpellArray Old;
        Old.Name = TEXT("unsupported");
        Old.Slots.Add(MigTestSlot(*T, TEXT("fire")));
        TArray<TUniquePtr<FBlockNode>> Blocks;
        Blocks.Add(MigTestTotemBlock(*T, TEXT("fire")));
        Blocks.Add(MigTestPlain(EBlockType::ListCreate));
        Old.SetBlocks(MoveTemp(Blocks));
        const FMigrationResult R = FSpellMigrator::Migrate(Old);
        TestFalse(TEXT("有不支援的積木：不完整"), R.bComplete);
        TestTrue(TEXT("報告有不支援項"), MigTestHasNote(R, EMigrationNoteKind::Unsupported));
    }
    // 不支援：圖騰命中條件
    {
        FSpellArray Old;
        Old.Name = TEXT("totemcond");
        Old.Slots.Add(MigTestSlot(*T, TEXT("fire")));
        FConditionArgs C; C.Type = EConditionType::TotemHit; C.TotemName = FName(TEXT("x"));
        TArray<TUniquePtr<FBlockNode>> Blocks;
        Blocks.Add(MigTestTotemBlock(*T, TEXT("fire")));
        Blocks.Add(MigTestBlock(EBlockType::If, C, TEXT("cond")));
        Old.SetBlocks(MoveTemp(Blocks));
        const FMigrationResult R = FSpellMigrator::Migrate(Old);
        TestFalse(TEXT("圖騰命中條件：不完整"), R.bComplete);
    }
    return true;
}

// ── 被動技能與形態 ────────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMigrationTest_Form,
    "AbilitySystem.Migration.Form",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FMigrationTest_Form::RunTest(const FString&)
{
    const FTotemData* T = MigTestTotem();
    if (!TestNotNull(TEXT("圖騰"), T)) return false;

    // 沒有發動類型積木 → 看 ActivationType
    {
        FSpellArray Old;
        Old.Name = TEXT("form");
        Old.ActivationType = EAbilityActivationType::Instant;
        Old.Slots.Add(MigTestSlot(*T, TEXT("fire")));
        TArray<TUniquePtr<FBlockNode>> Blocks;
        Blocks.Add(MigTestTotemBlock(*T, TEXT("fire")));
        Old.SetBlocks(MoveTemp(Blocks));
        TestTrue(TEXT("沿用 ActivationType＝即時"), FSpellMigrator::Migrate(Old).Graph.Form == ESpellForm::Instant);
    }
    // 積木優先於欄位
    {
        FSpellArray Old;
        Old.Name = TEXT("form2");
        Old.ActivationType = EAbilityActivationType::Instant;
        Old.Slots.Add(MigTestSlot(*T, TEXT("fire")));
        TArray<TUniquePtr<FBlockNode>> Blocks;
        Blocks.Add(MigTestPlain(EBlockType::SetActivationDeclare));
        Blocks.Add(MigTestTotemBlock(*T, TEXT("fire")));
        Old.SetBlocks(MoveTemp(Blocks));
        TestTrue(TEXT("積木指定宣告型"), FSpellMigrator::Migrate(Old).Graph.Form == ESpellForm::Declare);
    }
    // 被動圖騰 → 被動形態；基礎 MP > 0 要警告
    {
        const FTotemData* P = nullptr;
        for (const FTotemData& X : FTotemLibrary::AllTotems())
            if (X.Type == ETotemType::Passive && FTotemLibrary::DefaultActionEngraveId().Contains(X.TotemId)) { P = &X; break; }
        if (TestNotNull(TEXT("有被動圖騰"), P))
        {
            FSpellArray Old;
            Old.Name = TEXT("passive");
            Old.BaseMpCost = 5.f;
            Old.Slots.Add(MigTestSlot(*P, TEXT("fire")));
            TArray<TUniquePtr<FBlockNode>> Blocks;
            Blocks.Add(MigTestTotemBlock(*P, TEXT("fire")));
            Old.SetBlocks(MoveTemp(Blocks));
            const FMigrationResult R = FSpellMigrator::Migrate(Old);
            TestTrue(TEXT("被動形態"), R.Graph.Form == ESpellForm::Passive);
            TestTrue(TEXT("被動且基礎 MP > 0：要警告"), MigTestHasNote(R, EMigrationNoteKind::Warning));
        }
    }
    return true;
}

// ── 不修改輸入 ────────────────────────────────────────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMigrationTest_InputUntouched,
    "AbilitySystem.Migration.InputUntouched",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FMigrationTest_InputUntouched::RunTest(const FString&)
{
    const FTotemData* T = MigTestTotem();
    if (!TestNotNull(TEXT("圖騰"), T)) return false;

    // 還沒同步過插槽的舊技能：遷移器要自己從積木樹重建，而且不能改動輸入
    FSpellArray Old;
    Old.Name = TEXT("unsynced");
    TArray<TUniquePtr<FBlockNode>> Blocks;
    Blocks.Add(MigTestTotemBlock(*T, TEXT("fire")));
    Old.SetBlocks(MoveTemp(Blocks));
    const FMigrationResult R = FSpellMigrator::Migrate(Old);
    TestTrue(TEXT("可完整遷移"), R.bComplete);
    TestEqual(TEXT("輸入的插槽沒被改"), Old.Slots.Num(), 0);
    TestEqual(TEXT("輸入的積木沒被改"), Old.Blocks.IsValid() ? Old.Blocks->Num() : -1, 1);
    TestEqual(TEXT("能力點＝圖騰基礎點"), R.NewPoints, T->BaseAbilityPointCost);
    return true;
}

// ── 指令碼等價：舊積木樹與遷移後降階的積木樹，編譯出的指令序列相同 ────────────────
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMigrationTest_CompileEquivalence,
    "AbilitySystem.Migration.CompileEquivalence",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FMigrationTest_CompileEquivalence::RunTest(const FString&)
{
    const FTotemData* T = MigTestTotem();
    if (!TestNotNull(TEXT("圖騰"), T)) return false;

    FSpellArray Old;
    Old.Name = TEXT("equiv");
    Old.Slots.Add(MigTestSlot(*T, TEXT("fire")));
    TArray<TUniquePtr<FBlockNode>> Blocks;
    Blocks.Add(MigTestTotemBlock(*T, TEXT("fire")));
    {
        TUniquePtr<FBlockNode> If = MigTestBlock(EBlockType::If, MigTestCmp(TEXT("hp"), TEXT("<"), 50.f), TEXT("cond"));
        FWaitArgs W; W.Duration = FNumRef::Lit(1.f);
        If->ThenBranch.Add(MigTestBlock(EBlockType::Wait, W));
        If->ElseBranch.Add(MigTestPlain(EBlockType::Die));
        Blocks.Add(MoveTemp(If));
    }
    {
        TUniquePtr<FBlockNode> Rep = MakeUnique<FBlockNode>();
        Rep->Type = EBlockType::RepeatN;
        FRepeatPushArgs RA; RA.Count = FNumRef::Lit(3.f);
        Rep->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FRepeatPushArgs>(RA));
        FWaitArgs W; W.Duration = FNumRef::Lit(2.f);
        Rep->LoopBody.Add(MigTestBlock(EBlockType::Wait, W));
        Blocks.Add(MoveTemp(Rep));
    }
    Old.SetBlocks(MoveTemp(Blocks));

    TMap<FName, FName> Tsm;
    Tsm.Add(T->TotemId, FName(TEXT("slot0")));
    const TArray<FInstruction> OldCode = FSpellCompiler::Compile(*Old.Blocks, Tsm);

    const FMigrationResult R = FSpellMigrator::Migrate(Old);
    if (!TestTrue(TEXT("可完整遷移"), R.bComplete)) return false;
    const FLowerResult Low = FNodeContentLowering::LowerEntry(R.Graph, R.Contents);
    if (!TestTrue(TEXT("降階成功"), Low.Ok())) return false;
    const TArray<FInstruction> NewCode = FSpellCompiler::Compile(Low.Blocks, Tsm);

    TestEqual(TEXT("指令數相同"), NewCode.Num(), OldCode.Num());
    for (int32 i = 0; i < FMath::Min(OldCode.Num(), NewCode.Num()); ++i)
        TestTrue(*FString::Printf(TEXT("第 %d 條指令的 OpCode 相同"), i), OldCode[i].OpCode == NewCode[i].OpCode);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
