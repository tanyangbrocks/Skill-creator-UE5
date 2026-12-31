#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "ExecutionContext.h"
#include "ExecutionLoop.h"
#include "SpellCompiler.h"
#include "SpellRunner.h"
#include "FBlockNodeSaveData.h"
#include "TotemLibrary.h"
#include "SpellSlotSync.h"

DEFINE_LOG_CATEGORY_STATIC(LogAbilityTest, Log, All);

// ── 工具：快速建立 FInstruction ──────────────────────────────────

template<typename T>
static FInstruction MakeInstr(EOpCode Op, const T& Args)
{
    FInstruction I;
    I.OpCode  = Op;
    I.Payload = FInstancedStruct::Make<T>(Args);
    return I;
}

static FInstruction MakeSetVar(FName Name, float Val, bool bGlobal = false)
{
    FSetVarArgs A;
    A.VarName       = Name;
    A.Value.Val     = Val;
    A.bGlobal       = bGlobal;
    return MakeInstr(EOpCode::SetVar, A);
}

static FInstruction MakeJump(int32 TargetPC)
{
    FJumpArgs A; A.TargetPC = TargetPC;
    return MakeInstr(EOpCode::Jump, A);
}

// ══════════════════════════════════════════════════════════════════
//  T01 — SetVar + 立即完成
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_SetVar,
    "AbilitySystem.VM.SetVar",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_SetVar::RunTest(const FString&)
{
    TArray<FInstruction> Code;
    Code.Add(MakeSetVar("x", 42.f));
    Code.Add(MakeSetVar("y", 7.f));

    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;
    Loop.ResetTick();
    Loop.Step(Ctx, 0.016f);

    TestTrue(TEXT("State = Completed"), Ctx.State == EExecutionState::Completed);
    TestEqual(TEXT("x == 42"), Ctx.InstanceVars.FindRef("x"), 42.f);
    TestEqual(TEXT("y == 7"),  Ctx.InstanceVars.FindRef("y"),  7.f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T02 — Wait 計時
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_Wait,
    "AbilitySystem.VM.Wait",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_Wait::RunTest(const FString&)
{
    FWaitArgs WA; WA.Duration.Val = 0.5f;
    TArray<FInstruction> Code;
    Code.Add(MakeInstr(EOpCode::Wait, WA));
    Code.Add(MakeSetVar("done", 1.f));

    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;

    // 第 1 幀：Wait 開始
    Loop.ResetTick();
    Loop.Step(Ctx, 0.016f);
    TestTrue(TEXT("Waiting after first tick"), Ctx.State == EExecutionState::Waiting);
    TestEqual(TEXT("done not set yet"), Ctx.InstanceVars.FindRef("done"), 0.f);

    // 模擬 0.3 秒（尚未到 0.5）
    Loop.ResetTick();
    Loop.Step(Ctx, 0.3f);
    TestTrue(TEXT("Still waiting at 0.316s"), Ctx.State == EExecutionState::Waiting);

    // 超過閾值（剩餘 ≈ 0.184，再 step 0.2）
    Loop.ResetTick();
    Loop.Step(Ctx, 0.2f);
    TestTrue(TEXT("Completed after timer"), Ctx.State == EExecutionState::Completed);
    TestEqual(TEXT("done == 1"), Ctx.InstanceVars.FindRef("done"), 1.f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T03 — RepeatN 迴圈
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_RepeatN,
    "AbilitySystem.VM.RepeatN",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_RepeatN::RunTest(const FString&)
{
    // RepeatPush(3) → SetVar("x", x+1) [用 Var] → RepeatStep(1)
    // 因為 SetVar 只能設字面值，改成 accumulate via 3 separate SetVar：
    // 簡易測試：迴圈3次，每次把 counter 加字面 1（用 Var ref 累加）
    // 這裡直接驗證迴圈產生正確的指令序列行為

    FRepeatPushArgs PushA; PushA.Count.Val = 3.f;
    FRepeatStepArgs StepA; StepA.LoopStartPC = 1;  // 迴圈體 = index 1

    // counter 透過 Var ref 累加：SetVar("cnt", {Var="cnt"}) + 1 不支援
    // 改用：每次 invoke 對 "hits" 寫 1，最終只取最後一次（驗證迴圈確實執行）
    // 真正的累加在 SpellCompiler + 遊戲層；這裡只測試 RepeatN 結構本身
    TArray<FInstruction> Code;
    Code.Add(MakeInstr(EOpCode::RepeatPush, PushA));  // PC=0
    Code.Add(MakeSetVar("iter", 1.f));                 // PC=1（迴圈體）
    Code.Add(MakeInstr(EOpCode::RepeatStep, StepA));   // PC=2

    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;
    Loop.ResetTick();
    Loop.Step(Ctx, 0.f);

    TestTrue(TEXT("RepeatN completed"), Ctx.State == EExecutionState::Completed);
    TestEqual(TEXT("iter set in body"), Ctx.InstanceVars.FindRef("iter"), 1.f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T04 — If/else 分支（JumpIfFalse + Jump）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_IfElse,
    "AbilitySystem.VM.IfElse",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_IfElse::RunTest(const FString&)
{
    // if (1 > 2) { branch="then" } else { branch="else" }
    // Expected: condition false → jump to else
    FConditionArgs Cond;
    Cond.Type      = EConditionType::Compare;
    Cond.Left.Val  = 1.f;
    Cond.Right.Val = 2.f;
    Cond.Op        = ">";

    FJumpIfArgs JifA; JifA.Cond = Cond; JifA.TargetPC = 3;  // → else (PC=3)
    FJumpArgs   JmpA; JmpA.TargetPC = 4;                      // → end (PC=4)

    TArray<FInstruction> Code;
    Code.Add(MakeInstr(EOpCode::JumpIfFalse, JifA));   // PC=0
    Code.Add(MakeSetVar("branch", 10.f));               // PC=1 (then: 10)
    Code.Add(MakeInstr(EOpCode::Jump, JmpA));           // PC=2
    Code.Add(MakeSetVar("branch", 20.f));               // PC=3 (else: 20)
    // PC=4 → end

    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;
    Loop.ResetTick();
    Loop.Step(Ctx, 0.f);

    TestTrue(TEXT("Completed"), Ctx.State == EExecutionState::Completed);
    TestEqual(TEXT("else branch taken (branch==20)"), Ctx.InstanceVars.FindRef("branch"), 20.f);

    // now test true branch: 5 > 2
    Cond.Left.Val = 5.f;
    JifA.Cond = Cond;
    TArray<FInstruction> Code2;
    Code2.Add(MakeInstr(EOpCode::JumpIfFalse, JifA));
    Code2.Add(MakeSetVar("branch", 10.f));
    Code2.Add(MakeInstr(EOpCode::Jump, JmpA));
    Code2.Add(MakeSetVar("branch", 20.f));

    FExecutionContext Ctx2(MoveTemp(Code2));
    FExecutionLoop   Loop2;
    Loop2.ResetTick();
    Loop2.Step(Ctx2, 0.f);

    TestEqual(TEXT("then branch taken (branch==10)"), Ctx2.InstanceVars.FindRef("branch"), 10.f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T05 — StoreCompare（Compare 積木）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_StoreCompare,
    "AbilitySystem.VM.StoreCompare",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_StoreCompare::RunTest(const FString&)
{
    FStoreCompareArgs CA;
    CA.Left.Val  = 5.f;
    CA.Right.Val = 3.f;
    CA.Op        = ">";
    CA.ResultVar = "result";

    TArray<FInstruction> Code;
    Code.Add(MakeInstr(EOpCode::StoreCompare, CA));

    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;
    Loop.ResetTick();
    Loop.Step(Ctx, 0.f);

    TestEqual(TEXT("5 > 3 → result == 1"), Ctx.InstanceVars.FindRef("result"), 1.f);

    // 反向
    CA.Left.Val = 1.f;
    TArray<FInstruction> Code2;
    Code2.Add(MakeInstr(EOpCode::StoreCompare, CA));
    FExecutionContext Ctx2(MoveTemp(Code2));
    FExecutionLoop   Loop2;
    Loop2.ResetTick();
    Loop2.Step(Ctx2, 0.f);
    TestEqual(TEXT("1 > 3 → result == 0"), Ctx2.InstanceVars.FindRef("result"), 0.f);

    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T06 — 3D VecMake + VecAdd
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_VecMakeAdd,
    "AbilitySystem.VM.VecMakeAdd",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_VecMakeAdd::RunTest(const FString&)
{
    FVecMakeArgs MA;
    MA.ResultName = "a";
    MA.X.Val = 1.f; MA.Y.Val = 2.f; MA.Z.Val = 3.f;

    FVecMakeArgs MB;
    MB.ResultName = "b";
    MB.X.Val = 4.f; MB.Y.Val = 5.f; MB.Z.Val = 6.f;

    FVecBinopArgs AddA;
    AddA.VecA = "a"; AddA.VecB = "b"; AddA.Result = "c";

    TArray<FInstruction> Code;
    Code.Add(MakeInstr(EOpCode::VecMake, MA));
    Code.Add(MakeInstr(EOpCode::VecMake, MB));
    Code.Add(MakeInstr(EOpCode::VecAdd,  AddA));

    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;
    Loop.ResetTick();
    Loop.Step(Ctx, 0.f);

    TestEqual(TEXT("c.x == 5"), Ctx.InstanceVars.FindRef("c.x"), 5.f);
    TestEqual(TEXT("c.y == 7"), Ctx.InstanceVars.FindRef("c.y"), 7.f);
    TestEqual(TEXT("c.z == 9"), Ctx.InstanceVars.FindRef("c.z"), 9.f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T07 — VecNorm 正規化
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_VecNorm,
    "AbilitySystem.VM.VecNorm",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_VecNorm::RunTest(const FString&)
{
    // VecMake(v, 0, 3, 4) → VecNorm(v, n) → |n| == 1
    FVecMakeArgs MA; MA.ResultName = "v"; MA.X.Val = 0.f; MA.Y.Val = 3.f; MA.Z.Val = 4.f;
    FVecUnopArgs NA; NA.Vec = "v"; NA.Result = "n";

    FVecUnopArgs LenA; LenA.Vec = "n"; LenA.Result = "len";

    TArray<FInstruction> Code;
    Code.Add(MakeInstr(EOpCode::VecMake,   MA));
    Code.Add(MakeInstr(EOpCode::VecNorm,   NA));
    Code.Add(MakeInstr(EOpCode::VecLength, LenA));

    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;
    Loop.ResetTick();
    Loop.Step(Ctx, 0.f);

    float Len = Ctx.InstanceVars.FindRef("len");
    TestTrue(TEXT("|normalized| ≈ 1"), FMath::IsNearlyEqual(Len, 1.f, 0.0001f));
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T08 — SpellRunner Tick（完整執行）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_SpellRunner,
    "AbilitySystem.VM.SpellRunner",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_SpellRunner::RunTest(const FString&)
{
    TArray<FInstruction> Code;
    Code.Add(MakeSetVar("result", 99.f));

    auto Ctx = MakeUnique<FExecutionContext>(MoveTemp(Code));
    float* ResultPtr = nullptr;

    FSpellRunner Runner;
    Runner.Submit(MoveTemp(Ctx));
    Runner.Tick(0.016f);

    TestEqual(TEXT("ActiveCount == 0 after completion"), Runner.GetActiveCount(), 0);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T09 — List 操作
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_List,
    "AbilitySystem.VM.List",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_List::RunTest(const FString&)
{
    FListArgs CreateA; CreateA.ListName = "myList";
    FListArgs AppA1;   AppA1.ListName = "myList"; AppA1.Value.Val = 10.f;
    FListArgs AppA2;   AppA2.ListName = "myList"; AppA2.Value.Val = 20.f;
    FListArgs AppA3;   AppA3.ListName = "myList"; AppA3.Value.Val = 30.f;
    FListArgs LenA;    LenA.ListName  = "myList"; LenA.ResultVar  = "len";
    FListArgs GetA;    GetA.ListName  = "myList"; GetA.Index.Val  = 2.f; GetA.ResultVar = "mid";
    FListArgs PopA;    PopA.ListName  = "myList"; PopA.ResultVar  = "popped";

    TArray<FInstruction> Code;
    Code.Add(MakeInstr(EOpCode::ListCreate, CreateA));
    Code.Add(MakeInstr(EOpCode::ListAppend, AppA1));
    Code.Add(MakeInstr(EOpCode::ListAppend, AppA2));
    Code.Add(MakeInstr(EOpCode::ListAppend, AppA3));
    Code.Add(MakeInstr(EOpCode::ListLength, LenA));
    Code.Add(MakeInstr(EOpCode::ListGet,    GetA));   // index 2 → value 20
    Code.Add(MakeInstr(EOpCode::ListPop,    PopA));   // pops 30

    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;
    Loop.ResetTick();
    Loop.Step(Ctx, 0.f);

    TestEqual(TEXT("len == 3"), Ctx.InstanceVars.FindRef("len"),    3.f);
    TestEqual(TEXT("mid == 20"), Ctx.InstanceVars.FindRef("mid"),   20.f);
    TestEqual(TEXT("popped == 30"), Ctx.InstanceVars.FindRef("popped"), 30.f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T10 — SpellCompiler：If 積木編譯
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_CompilerIf,
    "AbilitySystem.VM.CompilerIf",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_CompilerIf::RunTest(const FString&)
{
    // Compile: if (3 > 1) { result=1 } else { result=0 }
    FConditionArgs Cond;
    Cond.Type      = EConditionType::Compare;
    Cond.Left.Val  = 3.f;
    Cond.Right.Val = 1.f;
    Cond.Op        = ">";

    // ThenBranch: SetVar("result", 1)
    TUniquePtr<FBlockNode> ThenBlock = MakeUnique<FBlockNode>();
    ThenBlock->Type = EBlockType::SetVar;
    {
        FSetVarArgs A; A.VarName = "result"; A.Value.Val = 1.f;
        ThenBlock->Params.Add("args", FInstancedStruct::Make<FSetVarArgs>(A));
    }

    // ElseBranch: SetVar("result", 0)
    TUniquePtr<FBlockNode> ElseBlock = MakeUnique<FBlockNode>();
    ElseBlock->Type = EBlockType::SetVar;
    {
        FSetVarArgs A; A.VarName = "result"; A.Value.Val = 0.f;
        ElseBlock->Params.Add("args", FInstancedStruct::Make<FSetVarArgs>(A));
    }

    TUniquePtr<FBlockNode> IfBlock = MakeUnique<FBlockNode>();
    IfBlock->Type = EBlockType::If;
    IfBlock->Params.Add("cond", FInstancedStruct::Make<FConditionArgs>(Cond));
    IfBlock->ThenBranch.Add(MoveTemp(ThenBlock));
    IfBlock->ElseBranch.Add(MoveTemp(ElseBlock));

    TArray<TUniquePtr<FBlockNode>> Root;
    Root.Add(MoveTemp(IfBlock));

    TArray<FInstruction> Code = FSpellCompiler::Compile(Root);
    TestTrue(TEXT("Code generated"), Code.Num() >= 3);

    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;
    Loop.ResetTick();
    Loop.Step(Ctx, 0.f);

    TestTrue(TEXT("Completed"), Ctx.State == EExecutionState::Completed);
    TestEqual(TEXT("3>1 → then → result==1"), Ctx.InstanceVars.FindRef("result"), 1.f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T-Save — FBlockTreeSaveData 攤平/還原往返（積木編輯器存檔持久化用）
//  覆蓋：If + ThenBranch + ElseBranch 巢狀結構、Params（FInstancedStruct）
//  正確攤平成 index pool 並還原，編譯後執行結果與還原前一致。
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_BlockTreeSaveRoundTrip,
    "AbilitySystem.Save.BlockTreeRoundTrip",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_BlockTreeSaveRoundTrip::RunTest(const FString&)
{
    // 建一棵跟上面 If/Else 測試相同的樹：3 > 1 → then(result=1) / else(result=0)
    FConditionArgs Cond;
    Cond.Type  = EConditionType::Compare;
    Cond.Left  = FNumRef::Lit(3.f);
    Cond.Right = FNumRef::Lit(1.f);
    // 比較運算子必須指定：EvalCompare 遇到沒有設定（None）的 Op 一律回傳 false，
    // 會讓 If 走 else 分支（2026-12-22 電腦實測 result==0 的原因；其他 If 測試都有設 ">"）。
    Cond.Op    = ">";

    TUniquePtr<FBlockNode> ThenBlock = MakeUnique<FBlockNode>();
    ThenBlock->Type = EBlockType::SetVar;
    {
        FSetVarArgs A; A.VarName = "result"; A.Value.Val = 1.f;
        ThenBlock->Params.Add("args", FInstancedStruct::Make<FSetVarArgs>(A));
    }

    TUniquePtr<FBlockNode> ElseBlock = MakeUnique<FBlockNode>();
    ElseBlock->Type = EBlockType::SetVar;
    {
        FSetVarArgs A; A.VarName = "result"; A.Value.Val = 0.f;
        ElseBlock->Params.Add("args", FInstancedStruct::Make<FSetVarArgs>(A));
    }

    TUniquePtr<FBlockNode> IfBlock = MakeUnique<FBlockNode>();
    IfBlock->Type = EBlockType::If;
    IfBlock->Params.Add("cond", FInstancedStruct::Make<FConditionArgs>(Cond));
    IfBlock->ThenBranch.Add(MoveTemp(ThenBlock));
    IfBlock->ElseBranch.Add(MoveTemp(ElseBlock));

    TArray<TUniquePtr<FBlockNode>> Original;
    Original.Add(MoveTemp(IfBlock));

    // 攤平 → 還原
    FBlockTreeSaveData Tree = FBlockTreeSaveData::FromBlocks(Original);
    TestEqual(TEXT("攤平後 Pool 含 3 個節點（If+Then+Else）"), Tree.Pool.Num(), 3);
    TestEqual(TEXT("Roots 只有 1 個根節點"), Tree.Roots.Num(), 1);

    TArray<TUniquePtr<FBlockNode>> Restored = FBlockTreeSaveData::ToBlocks(Tree);
    TestEqual(TEXT("還原後根節點數一致"), Restored.Num(), 1);
    TestTrue(TEXT("根節點型別為 If"), Restored[0]->Type == EBlockType::If);
    TestEqual(TEXT("ThenBranch 還原 1 個節點"), Restored[0]->ThenBranch.Num(), 1);
    TestEqual(TEXT("ElseBranch 還原 1 個節點"), Restored[0]->ElseBranch.Num(), 1);

    // 還原後的樹編譯+執行，結果應與原始樹一致（驗證 Params/FInstancedStruct 沒有失真）
    TArray<FInstruction> Code = FSpellCompiler::Compile(Restored);
    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;
    Loop.ResetTick();
    Loop.Step(Ctx, 0.f);

    TestTrue(TEXT("還原後編譯執行 Completed"), Ctx.State == EExecutionState::Completed);
    TestEqual(TEXT("還原後 3>1 → then → result==1"), Ctx.InstanceVars.FindRef("result"), 1.f);
    return true;
}

// ═══════════════════════════════════════════════════════
//  存檔驗證 ⑥ — MP 種類數上限（FSpellArray::MaxManaTypes = 3）
// ═══════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_ManaTypeLimitValidation,
    "AbilitySystem.Save.ManaTypeLimit",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_ManaTypeLimitValidation::RunTest(const FString&)
{
    auto HasLimitError = [](const TArray<FString>& Errors)
    {
        return Errors.ContainsByPredicate([](const FString& E) { return E.Contains(TEXT("MP 類型，超過上限")); });
    };
    auto MakeSpell = [](int32 TypeCount)
    {
        FSpellArray S;
        S.Name = TEXT("t");
        static const TCHAR* Keys[] = { TEXT("k1"), TEXT("k2"), TEXT("k3"), TEXT("k4"), TEXT("k5"), TEXT("k6") };
        for (int32 i = 0; i < TypeCount; ++i)
        {
            FSpellSlot Slot;
            Slot.TotemId     = FName(TEXT("area_fan"));
            Slot.ManaTypeKey = FName(Keys[i]);
            S.Slots.Add(Slot);
        }
        return S;
    };
    const TArray<TUniquePtr<FBlockNode>> NoBlocks;

    TestFalse(TEXT("3 種 MP：不報上限錯誤"),
        HasLimitError(FSpellSlotSync::ValidateSpell(MakeSpell(3), NoBlocks, 1)));
    TestTrue(TEXT("4 種 MP：超過預設上限 3，報錯"),
        HasLimitError(FSpellSlotSync::ValidateSpell(MakeSpell(4), NoBlocks, 1)));
    TestFalse(TEXT("4 種 MP、上限改為 5：不報錯（特殊方式可達 5 種）"),
        HasLimitError(FSpellSlotSync::ValidateSpell(MakeSpell(4), NoBlocks, 1, 5)));
    TestTrue(TEXT("6 種 MP、上限 5：報錯"),
        HasLimitError(FSpellSlotSync::ValidateSpell(MakeSpell(6), NoBlocks, 1, 5)));
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  積木編輯器 UMG 重做 Phase 0 — TotemLibrary 資料表筆數核對
//  （Godot UI/TotemLibrary.cs：new TotemData 29 筆、new EngraveData 117 筆，
//   檔頭註解寫「27種」/「90種」是 Godot 自己過時的註解，已用 grep 核實實際筆數）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_TotemLibraryCounts,
    "AbilitySystem.Data.TotemLibraryCounts",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_TotemLibraryCounts::RunTest(const FString&)
{
    TestEqual(TEXT("AllTotems 30 筆"), FTotemLibrary::AllTotems().Num(), 30);   // 2026-12-31 +迴旋旋風
    // 2026-12-27：白色傷害刻印重整，117 → 158：−3 舊刻印（連續傷害、無視防禦、無視抗性）、＋2 新刻印（真實傷害、多段攻擊）、
    // ＋連續傷害間隔 7 個、連續傷害強度 6 個、無視防禦 2 個、無視抗性 25 個選項刻印、
    // 紅色持續傷害 1 個換成 4 個持續秒數選項（＋3）、拿掉能力封印（−1）
    // 之後又：負面代價 1 個換成 29 個異常狀態選項（＋28）、紅色持續傷害頻率 6 個（＋6）、能力複製／奪取換成技能奪取／複製（±0）→ 192
    // 多段發動：1 個換成 6 個「時間限制」選項（＋5）→ 197；詠唱：輸入詠唱、發聲詠唱（＋2）→ 199；2026-12-28 效果劫奪、回復效果移除（−2），單次回復 9＋持續回復 9＋持續時間 1＋頻率 6（＋25）→ 222；減速刻印換成 red_slow（±0）、附加狀態持續時間 10、負面代價加減速（＋11）→ 233；宣告窗口 2 個、開關切換 2 個（＋4）→ 237；回復合成一個（−25＋1）→ 213；步驟 2：持續傷害 −9、連續傷害 −12、無視防禦 −1、無視抗性 −24、技能奪取／複製 −1、負面代價 −29、多段發動 −5、開關切換 −1、附加狀態持續時間 −10 → 121；子彈操控、第一人稱射擊改流程刻印（−2）→ 119；連鎖：新增〔無效化〕（＋1）→ 120；免疫異常狀態（＋1）→ 121；領域修飾 6 個（範圍、位置、存續、對象、觸發、持續封鎖）→ 127；抵擋領域（＋1）→ 128；標記修飾 2 個（存續、疊層）→ 130；增益 4（偏折、隱匿、加速時流、飛翔）、吸收、反傷（＋6）→ 136；專注（＋1）→ 137；臨時強化（＋1）→ 131；閃避強化移除（−1）→ 130；2026-12-31 可破壞地形＋附加爆炸三選項（＋4）→ 141；呼叫此容器（＋1）→ 142；使前一個動作附加標記（＋1）→ 143；移除領域觸發（−1）→ 142；投射物修飾 6、戰技修飾 7（＋13）→ 155
    TestEqual(TEXT("AllEngravings 155 筆"), FTotemLibrary::AllEngravings().Num(), 155);
    TestEqual(TEXT("ContainerActionIds 8 筆"), FTotemLibrary::ContainerActionIds().Num(), 8);
    TestEqual(TEXT("DefaultActionEngraveId 29 筆"), FTotemLibrary::DefaultActionEngraveId().Num(), 29);

    const FTotemData* AreaFan = FTotemLibrary::FindTotem(TEXT("area_fan"));
    TestNotNull(TEXT("找得到 area_fan"), AreaFan);
    if (AreaFan)
        TestEqual(TEXT("area_fan 成本 6"), AreaFan->BaseAbilityPointCost, 6);

    const FEngraveData* WhiteDmg = FTotemLibrary::FindEngraving(TEXT("white_dmg"));
    TestNotNull(TEXT("找得到 white_dmg"), WhiteDmg);
    if (WhiteDmg)
    {
        TestTrue(TEXT("white_dmg 顏色為 White"), WhiteDmg->Color == EEngraveColor::White);
        TestEqual(TEXT("white_dmg 基礎成本 2"), WhiteDmg->BaseCost, 2);
    }

    const FEngraveData* YellowHpCost = FTotemLibrary::FindEngraving(TEXT("yellow_hp_cost"));
    TestNotNull(TEXT("找得到 yellow_hp_cost"), YellowHpCost);
    if (YellowHpCost)
        TestTrue(TEXT("yellow_hp_cost 是限制型"), YellowHpCost->bIsRestriction);

    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T11 — S-2 回歸：DetectHpThreshold Threshold /100（Godot SpellCompiler.cs:224-229）
//
//  Bug：UI 儲存 30.0（30%），但 PlayerStatsQuery("hpPct") 回傳 [0,1] 範圍，
//  SpellCompiler 未 /100 → WaitCondition.Threshold=30.f，條件永遠不成立（hpPct 最大 1.0）。
//  Fix：EmitBlock case DetectHpThreshold 加 A.Threshold /= 100.f。
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_DetectHpThresholdDivide,
    "AbilitySystem.Compiler.DetectHpThresholdDividesBy100",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_DetectHpThresholdDivide::RunTest(const FString&)
{
    FWaitConditionArgs A;
    A.Threshold = 30.f;   // UI 存的原始百分比值

    TUniquePtr<FBlockNode> Block = MakeUnique<FBlockNode>();
    Block->Type = EBlockType::DetectHpThreshold;
    Block->Params.Add("args", FInstancedStruct::Make<FWaitConditionArgs>(A));

    TArray<TUniquePtr<FBlockNode>> Root;
    Root.Add(MoveTemp(Block));

    TArray<FInstruction> Code = FSpellCompiler::Compile(Root);
    TestTrue(TEXT("編譯後有指令"), Code.Num() >= 1);

    const FInstruction* WC = Code.FindByPredicate(
        [](const FInstruction& I){ return I.OpCode == EOpCode::WaitCondition; });
    TestNotNull(TEXT("有 WaitCondition 指令"), WC);
    if (WC)
    {
        const FWaitConditionArgs* Out = WC->Payload.GetPtr<FWaitConditionArgs>();
        TestNotNull(TEXT("Payload 是 FWaitConditionArgs"), Out);
        if (Out)
        {
            TestEqual(TEXT("CondKey == hpPct"), Out->CondKey, FName("hpPct"));
            TestTrue(TEXT("Threshold 30.0 已 /100 → 0.3"),
                FMath::IsNearlyEqual(Out->Threshold, 0.3f, 0.0001f));
        }
    }
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T12 — S-12 回歸：TotemToContainer 依 TotemId 正確區分三種召喚容器
//         （Godot AbilityEditorUI.cs:1232-1234）
//
//  Bug：所有 Summon 類型全映射到 SummonMinion，summon_turret/summon_guardian
//  無法取得正確容器類型 → 施法管線套用錯誤槽位資料。
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_TotemToContainer,
    "AbilitySystem.SpellSlot.TotemToContainerMapping",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_TotemToContainer::RunTest(const FString&)
{
    TestEqual(TEXT("nullptr → DirectCast"),
        FSpellSlotSync::TotemToContainer(nullptr), EContainerType::DirectCast);

    FTotemBlockArgs Proj;
    Proj.TotemType = ETotemType::Projectile;
    TestEqual(TEXT("Projectile → Projectile"),
        FSpellSlotSync::TotemToContainer(&Proj), EContainerType::Projectile);

    FTotemBlockArgs Turret;
    Turret.TotemType = ETotemType::Summon;
    Turret.TotemId   = TEXT("summon_turret");
    TestEqual(TEXT("Summon+summon_turret → SummonTurret"),
        FSpellSlotSync::TotemToContainer(&Turret), EContainerType::SummonTurret);

    FTotemBlockArgs Guardian;
    Guardian.TotemType = ETotemType::Summon;
    Guardian.TotemId   = TEXT("summon_guardian");
    TestEqual(TEXT("Summon+summon_guardian → SummonGuardian"),
        FSpellSlotSync::TotemToContainer(&Guardian), EContainerType::SummonGuardian);

    FTotemBlockArgs Minion;
    Minion.TotemType = ETotemType::Summon;
    Minion.TotemId   = TEXT("summon_basic");
    TestEqual(TEXT("Summon+其他 id → SummonMinion"),
        FSpellSlotSync::TotemToContainer(&Minion), EContainerType::SummonMinion);

    return true;
}

// ══════════════════════════════════════════════════════════════════
//  跳出迴圈（2026-12-24）：RepeatPush(5) → SetVar(a) → LoopBreak(Kind=1，跳到 4) → RepeatStep → SetVar(b)
//  期待：a 有設、迴圈只跑一輪、計數被彈出、迴圈之後的 b 照常執行
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAbilityTest_LoopBreak,
    "AbilitySystem.VM.LoopBreak",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FAbilityTest_LoopBreak::RunTest(const FString&)
{
    FRepeatPushArgs PushA; PushA.Count.Val = 5.f;
    FRepeatStepArgs StepA; StepA.LoopStartPC = 1;
    FLoopBreakArgs  BrkA;  BrkA.Kind = 1; BrkA.TargetPC = 4;
    TArray<FInstruction> Code;
    Code.Add(MakeInstr(EOpCode::RepeatPush, PushA));   // 0
    Code.Add(MakeSetVar("a", 1.f));                    // 1
    Code.Add(MakeInstr(EOpCode::LoopBreak, BrkA));     // 2
    Code.Add(MakeInstr(EOpCode::RepeatStep, StepA));   // 3
    Code.Add(MakeSetVar("b", 2.f));                    // 4

    FExecutionContext Ctx(MoveTemp(Code));
    FExecutionLoop   Loop;
    Loop.ResetTick();
    Loop.Step(Ctx, 0.f);

    TestTrue(TEXT("完成"), Ctx.State == EExecutionState::Completed);
    TestEqual(TEXT("迴圈體有跑"), Ctx.InstanceVars.FindRef("a"), 1.f);
    TestEqual(TEXT("迴圈之後照常執行"), Ctx.InstanceVars.FindRef("b"), 2.f);
    TestEqual(TEXT("重複計數已彈出"), Ctx.LoopCounters.Num(), 0);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
