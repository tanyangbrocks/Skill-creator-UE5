#include "SpellCompiler.h"
#include "DiagLog.h"
#include "SkillChant.h"
#include "BlockType.h"
#include "NumExpr.h"

namespace
{
    // 編譯期的迴圈脈絡：跳出／繼續積木要知道自己在哪個迴圈裡，等迴圈編完再回頭補跳轉目標
    struct FLoopCtx
    {
        int32 Kind = 0;               // 0 條件迴圈、1 重複 N 次、2 附近每個
        TArray<int32> Breaks;         // LoopBreak 指令的位置
        TArray<int32> Continues;      // 繼續用的 Jump 指令的位置
    };
    TArray<FLoopCtx>& LoopStack()
    {
        static thread_local TArray<FLoopCtx> Stack;
        return Stack;
    }
}

// ── 靜態輔助 ─────────────────────────────────────────────────────

// N 支分流：Jump 指令（RandomJump／SequentialJump，Payload 皆為 Targets 陣列）→ 各支 → 各支結尾跳到整段之後
void FSpellCompiler::EmitArms(const FBlockNode& Block, EOpCode JumpOp,
                              TArray<FInstruction>& Code, const TMap<FName, FName>& Tsm)
{
    const int32 JumpIdx = Code.Num();
    if (JumpOp == EOpCode::RandomJump)
        Code.Add(MakeI(JumpOp, FRandomJumpArgs()));
    else
        Code.Add(MakeI(JumpOp, FSequentialJumpArgs()));

    TArray<int32> Targets;
    TArray<int32> EndJumps;
    for (int32 i = 0; i < Block.Arms.Num(); ++i)
    {
        Targets.Add(Code.Num());
        EmitList(Block.Arms[i], Code, Tsm);
        EndJumps.Add(Code.Num());
        Code.Add(MakeJump(0));   // 最後一支的跳轉會指到下一條指令，無害
    }
    const int32 EndPC = Code.Num();
    for (int32 J : EndJumps) PatchJump(Code, J, EndPC);

    if (JumpOp == EOpCode::RandomJump)
    {
        if (FRandomJumpArgs* P = Code[JumpIdx].Payload.GetMutablePtr<FRandomJumpArgs>()) P->Targets = Targets;
    }
    else
    {
        if (FSequentialJumpArgs* P = Code[JumpIdx].Payload.GetMutablePtr<FSequentialJumpArgs>()) P->Targets = Targets;
    }
}

bool FSpellCompiler::ReadCondExpr(const FBlockNode& Block, FCondExpr& Out)
{
    const FInstancedStruct* IS = Block.Params.Find("condExpr");
    if (!IS) { SC_DECISION_CHANGE(SpellExit, "FSpellCompiler::ReadCondExpr", false, "IS", TEXT("")); return false; }
    const FCondExpr* E = IS->GetPtr<FCondExpr>();
    if (!E) { SC_DECISION_CHANGE(SpellExit, "FSpellCompiler::ReadCondExpr", false, "E", TEXT("")); return false; }
    if (!E->IsValid())
    {
        SC_DIAG(SpellCompiler, Warn, TEXT("條件運算式不合法（索引無效、種類未知或有環）；視為恆為假"));
        Out = FCondExpr();   // 空運算式：EmitCondExpr 會當作恆為假
        SC_EXIT(SpellExit, "FSpellCompiler::ReadCondExpr", "E_IsValid");
        return true;
    }
    Out = *E;
    return true;
}

void FSpellCompiler::PatchTargets(TArray<FInstruction>& Code, const TArray<int32>& Indices, int32 TargetPC)
{
    for (int32 I : Indices)
    {
        if (Code[I].OpCode == EOpCode::JumpIfFalse) PatchJumpIf(Code, I, TargetPC);
        else                                         PatchJump(Code, I, TargetPC);
    }
}

void FSpellCompiler::EmitCondExpr(const FCondExpr& E, int32 NodeIdx, bool bJumpWhen,
                                  TArray<FInstruction>& Code, TArray<int32>& Patches)
{
    if (!E.Nodes.IsValidIndex(NodeIdx))
    {
        // 空或無效：恆為假。「假時跳走」要無條件跳；「真時跳走」永遠不跳，不需要指令。
        if (!bJumpWhen) { Patches.Add(Code.Num()); Code.Add(MakeJump(0)); }
        SC_EXIT(SpellExit, "FSpellCompiler::EmitCondExpr", "E_Nodes_IsValidIndex_NodeIdx");
        return;
    }
    const FCondExprNode& N = E.Nodes[NodeIdx];
    switch (N.Kind)
    {
    case CondExprKind::Leaf:
    {
        for (const FMathOpArgs& Step : N.Pre) Code.Add(MakeI(EOpCode::MathOp, Step));
        for (const FInstruction& Step : N.PreCode) Code.Add(Step);
        FJumpIfArgs J; J.Cond = N.Leaf; J.TargetPC = 0;
        if (!bJumpWhen)
        {
            Patches.Add(Code.Num());
            Code.Add(MakeI(EOpCode::JumpIfFalse, J));
        }
        else
        {
            // 為真時跳走：為假則跳過下一條無條件跳轉
            const int32 JifIdx = Code.Num();
            Code.Add(MakeI(EOpCode::JumpIfFalse, J));
            Patches.Add(Code.Num());
            Code.Add(MakeJump(0));
            PatchJumpIf(Code, JifIdx, Code.Num());
        }
        break;
    }
    case CondExprKind::Not:
        EmitCondExpr(E, N.A, !bJumpWhen, Code, Patches);
        break;
    case CondExprKind::And:
        if (!bJumpWhen)
        {
            // A 且 B 為假時跳走：A 假就跳、B 假就跳
            EmitCondExpr(E, N.A, false, Code, Patches);
            EmitCondExpr(E, N.B, false, Code, Patches);
        }
        else
        {
            // A 且 B 為真時跳走：A 假 → 直接往下（不跳）；A 真再看 B
            TArray<int32> Skip;
            EmitCondExpr(E, N.A, false, Code, Skip);
            EmitCondExpr(E, N.B, true,  Code, Patches);
            PatchTargets(Code, Skip, Code.Num());
        }
        break;
    case CondExprKind::Or:
        if (bJumpWhen)
        {
            EmitCondExpr(E, N.A, true, Code, Patches);
            EmitCondExpr(E, N.B, true, Code, Patches);
        }
        else
        {
            // A 或 B 為假時跳走：A 真 → 直接往下（不跳）；A 假再看 B
            TArray<int32> Skip;
            EmitCondExpr(E, N.A, true,  Code, Skip);
            EmitCondExpr(E, N.B, false, Code, Patches);
            PatchTargets(Code, Skip, Code.Num());
        }
        break;
    default:
        break;
    }
}

FConditionArgs FSpellCompiler::ReadCond(const FBlockNode& Block)
{
    const FInstancedStruct* IS = Block.Params.Find("cond");
    if (IS)
        if (const FConditionArgs* A = IS->GetPtr<FConditionArgs>()) { SC_DECISION_CHANGE(SpellExit, "FSpellCompiler::ReadCond", false, "const_FConditionArgs_A_IS_GetPtr_FConditionArgs", TEXT("")); return *A; }
    return FConditionArgs{};
}

FInstruction FSpellCompiler::MakeJump(int32 TargetPC)
{
    FJumpArgs A; A.TargetPC = TargetPC;
    FInstruction I; I.OpCode = EOpCode::Jump; I.Payload = FInstancedStruct::Make<FJumpArgs>(A);
    return I;
}

void FSpellCompiler::PatchJump(TArray<FInstruction>& Code, int32 Idx, int32 TargetPC)
{
    if (FJumpArgs* A = Code[Idx].Payload.GetMutablePtr<FJumpArgs>()) A->TargetPC = TargetPC;
}

void FSpellCompiler::PatchJumpIf(TArray<FInstruction>& Code, int32 Idx, int32 TargetPC)
{
    if (FJumpIfArgs* A = Code[Idx].Payload.GetMutablePtr<FJumpIfArgs>()) A->TargetPC = TargetPC;
}

void FSpellCompiler::PatchWhile(TArray<FInstruction>& Code, int32 Idx, int32 LoopEndPC)
{
    if (FWhileArgs* A = Code[Idx].Payload.GetMutablePtr<FWhileArgs>()) A->LoopEndPC = LoopEndPC;
}

void FSpellCompiler::PatchEdge(TArray<FInstruction>& Code, int32 Idx, int32 TargetPC)
{
    if (FEdgeArgs* A = Code[Idx].Payload.GetMutablePtr<FEdgeArgs>()) A->TargetPC = TargetPC;
}

void FSpellCompiler::PatchCounter(TArray<FInstruction>& Code, int32 Idx, int32 TargetPC)
{
    if (FTaskCounterArgs* A = Code[Idx].Payload.GetMutablePtr<FTaskCounterArgs>())
        A->TargetPC = TargetPC;
}

void FSpellCompiler::PatchForEach(TArray<FInstruction>& Code, int32 Idx, int32 LoopEndPC)
{
    if (FQueryArgs* A = Code[Idx].Payload.GetMutablePtr<FQueryArgs>()) A->LoopEndPC = LoopEndPC;
}

// ── 公開入口 ─────────────────────────────────────────────────────

TArray<FInstruction> FSpellCompiler::CompileGuard(const FCondExpr& Expr)
{
    auto SetGuard = [](float V)
    {
        TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
        B->Type = EBlockType::SetVar;
        FSetVarArgs A; A.VarName = FName(TEXT("_guard")); A.Value = FNumRef::Lit(V);
        B->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FSetVarArgs>(A));
        return B;
    };
    TUniquePtr<FBlockNode> If = MakeUnique<FBlockNode>();
    If->Type = EBlockType::If;
    If->Params.Add(FName(TEXT("condExpr")), FInstancedStruct::Make<FCondExpr>(Expr));
    If->ThenBranch.Add(SetGuard(1.f));
    If->ElseBranch.Add(SetGuard(0.f));
    TArray<TUniquePtr<FBlockNode>> Root;
    Root.Add(MoveTemp(If));
    return Compile(Root);
}

TArray<FInstruction> FSpellCompiler::Compile(
    const TArray<TUniquePtr<FBlockNode>>& Blocks,
    const TMap<FName, FName>& TotemSlotMap)
{
    TArray<FInstruction> Code;
    EmitList(Blocks, Code, TotemSlotMap);
    return Code;
}

void FSpellCompiler::EmitList(const TArray<TUniquePtr<FBlockNode>>& Blocks,
                               TArray<FInstruction>& Code,
                               const TMap<FName, FName>& Tsm)
{
    for (const TUniquePtr<FBlockNode>& B : Blocks)
    {
        if (!B) { SC_EXIT(SpellExit, "FSpellCompiler::EmitList", "B"); continue; }
        const int32 Start = Code.Num();
        EmitBlock(*B, Code, Tsm);
        // 這個積木新增的指令：尚未標記來源者（巢狀內層會先標自己的）記為此積木的來源節點
        for (int32 i = Start; i < Code.Num(); ++i)
            if (Code[i].SourceNodeId == INDEX_NONE) Code[i].SourceNodeId = B->SourceNodeId;
    }
}

// ── EmitBlock（對應 Godot SpellCompiler.EmitBlock）──────────────

void FSpellCompiler::EmitBlock(const FBlockNode& Block,
                                TArray<FInstruction>& Code,
                                const TMap<FName, FName>& Tsm)
{
    // 迴圈編完後：把「繼續」補成跳到 ContinuePC、「跳出」補成跳到 EndPC，並結束這個迴圈脈絡
    auto FinishLoop = [&Code](int32 ContinuePC, int32 EndPC)
    {
        FLoopCtx Ctx = LoopStack().Pop();
        for (int32 i : Ctx.Continues) PatchJump(Code, i, ContinuePC);
        for (int32 i : Ctx.Breaks)
            if (FLoopBreakArgs* A = Code[i].Payload.GetMutablePtr<FLoopBreakArgs>()) A->TargetPC = EndPC;
    };
    auto PushLoop = [](int32 Kind) { FLoopCtx C; C.Kind = Kind; LoopStack().Push(MoveTemp(C)); };

    switch (Block.Type)
    {
        case EBlockType::LoopBreak:
        {
            if (LoopStack().Num() > 0)
            {
                FLoopBreakArgs A; A.Kind = LoopStack().Last().Kind;
                LoopStack().Last().Breaks.Add(Code.Num());
                Code.Add(MakeI(EOpCode::LoopBreak, A));
            }
            break;
        }
        case EBlockType::LoopContinue:
        {
            if (LoopStack().Num() > 0)
            {
                LoopStack().Last().Continues.Add(Code.Num());
                Code.Add(MakeJump(0));
            }
            break;
        }

        // ── 直接對應：讀 "args" → 同型別 Payload ─────────────────
        case EBlockType::Wait:
        {
            FWaitArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::Wait, A));
            break;
        }
        case EBlockType::SetVar:
        case EBlockType::GetVar:
        case EBlockType::SetVarBool:
        case EBlockType::GetVarBool:
        {
            FSetVarArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::SetVar, A));
            break;
        }
        case EBlockType::InvokeSpell:
        {
            FInvokeSpellArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::InvokeSpell, A));
            break;
        }
        case EBlockType::InvokeTotem:
        {
            FInvokeTotemArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::InvokeTotem, A));
            break;
        }
        case EBlockType::Sleep:
        {
            FSleepArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::SleepFrames, A));
            break;
        }
        case EBlockType::Compare:
        {
            FStoreCompareArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::StoreCompare, A));
            break;
        }
        case EBlockType::QueryNearest:
        {
            FQueryArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::QueryNearest, A));
            break;
        }
        case EBlockType::QueryNear:
        {
            FQueryArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::QueryNearCount, A));
            break;
        }
        case EBlockType::GetEntityProp:
        {
            FEntityPropArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::GetEntityProp, A));
            break;
        }
        case EBlockType::SetEntityProp:
        {
            FEntityPropArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::StoreEntityProp, A));
            break;
        }
        case EBlockType::Broadcast:
        case EBlockType::BroadcastAndWait:
        {
            FBroadcastArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::Broadcast, A));
            break;
        }
        case EBlockType::OnReceive:
        {
            FBroadcastArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::OnReceive, A));
            break;
        }
        case EBlockType::ListCreate:  { FListArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ListCreate,  A)); break; }
        case EBlockType::ListAppend:  { FListArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ListAppend,  A)); break; }
        case EBlockType::ListPop:     { FListArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ListPop,     A)); break; }
        case EBlockType::ListGet:     { FListArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ListGet,     A)); break; }
        case EBlockType::ListDequeue: { FListArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ListDequeue, A)); break; }
        case EBlockType::ListSet:     { FListArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ListSet,     A)); break; }
        case EBlockType::ListLength:  { FListArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ListLength,  A)); break; }
        case EBlockType::ListContains:{ FListArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ListContains,A)); break; }
        case EBlockType::ListRemoveAt:{ FListArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ListRemoveAt,A)); break; }
        case EBlockType::ListClear:   { FListArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ListClear,   A)); break; }
        case EBlockType::VecMake:     { FVecMakeArgs   A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecMake,    A)); break; }
        case EBlockType::VecGetComp:  { FVecUnopArgs   A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecGetComp, A)); break; }
        case EBlockType::VecAdd:      { FVecBinopArgs  A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecAdd,     A)); break; }
        case EBlockType::VecSub:      { FVecBinopArgs  A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecSub,     A)); break; }
        case EBlockType::VecScale:    { FVecScaleArgs  A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecScale,   A)); break; }
        case EBlockType::VecNegate:   { FVecUnopArgs   A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecNegate,  A)); break; }
        case EBlockType::VecNorm:     { FVecUnopArgs   A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecNorm,    A)); break; }
        case EBlockType::VecLength:   { FVecUnopArgs   A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecLength,  A)); break; }
        case EBlockType::VecDot:      { FVecBinopArgs  A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecDot,     A)); break; }
        case EBlockType::VecCross:    { FVecBinopArgs  A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecCross,   A)); break; }
        case EBlockType::VecFromEntity:{ FVecFromEntityArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecFromEntity, A)); break; }
        case EBlockType::Raycast:     { FRaycastArgs   A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::Raycast,    A)); break; }
        case EBlockType::FocalPoint:  { FGetFocalPointArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::GetFocalPoint, A)); break; }
        case EBlockType::EntityStore:      { FEntityVarArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::EntityStore, A)); break; }
        case EBlockType::EntityNearest:    { FEntityVarArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::EntityNearest, A)); break; }
        case EBlockType::GetEntityPropOf:  { FEntityVarArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::GetEntityPropOf, A)); break; }
        case EBlockType::StoreEntityPropOf:{ FEntityVarArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::StoreEntityPropOf, A)); break; }
        case EBlockType::VecFromEntityVar: { FEntityVarArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecFromEntityVar, A)); break; }
        case EBlockType::EntitySelf:             { FEntityVarArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::EntitySelf, A)); break; }
        case EBlockType::QueryProjectileCount:   { FQueryArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::QueryProjectileCount, A)); break; }
        case EBlockType::ReadStatusEvent:        { FStatusEventArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ReadStatusEvent, A)); break; }
        case EBlockType::ReadRune:               { FReadRuneArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ReadRune, A)); break; }
        case EBlockType::VecFacingFromEntityVar: { FEntityVarArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::VecFacingFromEntityVar, A)); break; }
        case EBlockType::MoveSelfTo:{ FMoveSelfToArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::MoveSelfTo, A)); break; }
        case EBlockType::MathOp:{ FMathOpArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::MathOp, A)); break; }
        case EBlockType::ReadPlayerStat:{ FReadStatArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ReadPlayerStat, A)); break; }
        case EBlockType::ReadTookDamage:{ FReadStatArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ReadTookDamage, A)); break; }
        case EBlockType::GetBattleStat:{ FReadStatArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::ReadBattleStat, A)); break; }
        case EBlockType::RisingEdge:   { FEdgeArgs A; A.Cond = ReadCond(Block); Code.Add(MakeI(EOpCode::EdgeRising,  A)); break; }
        case EBlockType::FallingEdge:  { FEdgeArgs A; A.Cond = ReadCond(Block); Code.Add(MakeI(EOpCode::EdgeFalling, A)); break; }
        case EBlockType::TaskCounterSet:  { FTaskCounterArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::TaskCounterSet,  A)); break; }
        case EBlockType::TaskCounterAdd:  { FTaskCounterArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::TaskCounterAdd,  A)); break; }
        case EBlockType::TaskCounterGet:  { FTaskCounterArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::TaskCounterGet,  A)); break; }
        case EBlockType::TaskCounterReset:{ FTaskCounterArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::TaskCounterReset,A)); break; }
        case EBlockType::DamageShield:    { FRegisterFilterArgs A; ReadArgs(Block, A); A.FilterType = "DamageShield"; Code.Add(MakeI(EOpCode::RegisterFilter, A)); break; }
        case EBlockType::DeathGuard:      { FRegisterFilterArgs A; ReadArgs(Block, A); A.FilterType = "DeathGuard";   Code.Add(MakeI(EOpCode::RegisterFilter, A)); break; }
        case EBlockType::Anchor:   { FSnapshotArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::AnchorSnapshot,   A)); break; }
        case EBlockType::Rollback: { FSnapshotArgs A; ReadArgs(Block, A); Code.Add(MakeI(EOpCode::RollbackSnapshot, A)); break; }
        case EBlockType::Die:
            Code.Add(MakeI(EOpCode::Die, FJumpArgs{}));
            break;

        // ── 執行統計 ──────────────────────────────────────────────
        case EBlockType::LoopcastIndex:
        {
            FReadStatArgs A; ReadArgs(Block, A); A.StatName = "loopcastIndex";
            Code.Add(MakeI(EOpCode::ReadExecStat, A));
            break;
        }
        case EBlockType::SuccessCount:
        {
            FReadStatArgs A; ReadArgs(Block, A); A.StatName = "successCount";
            Code.Add(MakeI(EOpCode::ReadExecStat, A));
            break;
        }
        case EBlockType::GetComboCount:
        {
            FReadStatArgs A; ReadArgs(Block, A); A.StatName = "comboCount";
            Code.Add(MakeI(EOpCode::ReadExecStat, A));
            break;
        }

        // ── 被動觸發條件 ──────────────────────────────────────────
        case EBlockType::DetectHpThreshold:
        {
            // S-2: UI 儲存百分比原始值（如 30），PlayerStatsQuery("hpPct") 回傳 [0,1]，
            // 故需除以 100 才能正確比對（對應 Godot SpellCompiler.cs:224-229）。
            FWaitConditionArgs A; ReadArgs(Block, A); A.CondKey = "hpPct";
            A.Threshold /= 100.f;
            Code.Add(MakeI(EOpCode::WaitCondition, A));
            break;
        }
        case EBlockType::DetectMpThreshold:
        {
            FWaitConditionArgs A; ReadArgs(Block, A); A.CondKey = "mpPct";
            A.Threshold /= 100.f;
            Code.Add(MakeI(EOpCode::WaitCondition, A));
            break;
        }
        case EBlockType::DetectHitReceived:
        {
            FWaitConditionArgs A; A.CondKey = "damaged"; A.Threshold = 0.f;
            Code.Add(MakeI(EOpCode::WaitCondition, A));
            break;
        }
        case EBlockType::DetectEntityEnter:
        {
            FWaitConditionArgs A; ReadArgs(Block, A); A.CondKey = "entityInRange";
            Code.Add(MakeI(EOpCode::WaitCondition, A));
            break;
        }

        // ── Activation mode ───────────────────────────────────────
        case EBlockType::SetActivationInstant:
        {
            FSetActivationModeArgs A; A.Mode = 0;
            Code.Add(MakeI(EOpCode::SetActivationMode, A));
            break;
        }
        case EBlockType::SetActivationDeclare:
        {
            FSetActivationModeArgs A; A.Mode = 1;
            Code.Add(MakeI(EOpCode::SetActivationMode, A));
            break;
        }
        case EBlockType::SetActivationSustained:
        {
            FSetActivationModeArgs A; A.Mode = 2;
            Code.Add(MakeI(EOpCode::SetActivationMode, A));
            break;
        }

        // ── 圖騰積木（查 Tsm 轉 SlotRef）─────────────────────────
        case EBlockType::Totem:
        {
            FTotemBlockArgs A;
            if (ReadArgs(Block, A) && !A.TotemId.IsNone())
            {
                FName SlotRef = Tsm.FindRef(A.TotemId);
                if (!SlotRef.IsNone())
                {
                    FInvokeTotemArgs Invoke;
                    Invoke.SlotRef = SlotRef;
                    Code.Add(MakeI(EOpCode::InvokeTotem, Invoke));
                }
            }
            break;
        }

        // ApplyStatus 積木 → ApplyStatus 指令（參數結構名稱 FApplyGasEffectArgs 因存檔相容暫不改，見 docs/split-record-skill-system.md）
        case EBlockType::ApplyStatus:
        {
            FApplyGasEffectArgs A;
            ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::ApplyStatus, A));
            break;
        }

        // ── 純 UI 積木（不產生指令）──────────────────────────────
        case EBlockType::Discard:
        case EBlockType::EffectLabel:
            break;
        // 刻印積木：多半是設計時標記；詠唱刻印要在「執行到這裡」才要求詠唱（2026-12-27），所以編成 ChantWait
        case EBlockType::Engraving:
        {
            FEngravingBlockArgs EA; ReadArgs(Block, EA);
            SkillChant::EMode ChantMode;
            if (SkillChant::ModeFromEngraveId(EA.EngraveId, ChantMode) && !EA.Text.IsEmpty())
            {
                FChantWaitArgs W; W.Mode = (uint8)ChantMode; W.Text = EA.Text;
                Code.Add(MakeI(EOpCode::ChantWait, W));
            }
            break;
        }

        // ── If / Evaluate（條件分支）──────────────────────────────
        case EBlockType::If:
        {
            // 條件運算式（且／或／非）：短路跳轉鏈 → ThenBranch → Jump → ElseBranch
            FCondExpr Ex;
            if (ReadCondExpr(Block, Ex))
            {
                TArray<int32> ToElse;
                EmitCondExpr(Ex, Ex.Root, false, Code, ToElse);
                EmitList(Block.ThenBranch, Code, Tsm);
                const int32 JmpEx = Code.Num();
                Code.Add(MakeJump(0));
                PatchTargets(Code, ToElse, Code.Num());
                EmitList(Block.ElseBranch, Code, Tsm);
                PatchJump(Code, JmpEx, Code.Num());
                SC_EXIT(SpellExit, "FSpellCompiler::EmitBlock", "ReadCondExpr_Block_Ex");
                break;
            }
            // JumpIfFalse → ThenBranch → Jump → ElseBranch
            FJumpIfArgs JifA; JifA.Cond = ReadCond(Block); JifA.TargetPC = 0;
            int32 JifIdx = Code.Num();
            Code.Add(MakeI(EOpCode::JumpIfFalse, JifA));
            EmitList(Block.ThenBranch, Code, Tsm);
            int32 JmpIdx = Code.Num();
            Code.Add(MakeJump(0));
            PatchJumpIf(Code, JifIdx, Code.Num());
            EmitList(Block.ElseBranch, Code, Tsm);
            PatchJump(Code, JmpIdx, Code.Num());
            break;
        }

        case EBlockType::Evaluate:
        {
            FCondExpr Ex;
            if (ReadCondExpr(Block, Ex))
            {
                TArray<int32> ToEnd;
                EmitCondExpr(Ex, Ex.Root, false, Code, ToEnd);
                EmitList(Block.ThenBranch, Code, Tsm);
                PatchTargets(Code, ToEnd, Code.Num());
                SC_EXIT(SpellExit, "FSpellCompiler::EmitBlock", "ReadCondExpr_Block_Ex");
                break;
            }
            FJumpIfArgs JifA; JifA.Cond = ReadCond(Block); JifA.TargetPC = 0;
            int32 JifIdx = Code.Num();
            Code.Add(MakeI(EOpCode::JumpIfFalse, JifA));
            EmitList(Block.ThenBranch, Code, Tsm);
            PatchJumpIf(Code, JifIdx, Code.Num());
            break;
        }

        // ── RepeatN ───────────────────────────────────────────────
        case EBlockType::RepeatN:
        {
            FRepeatPushArgs PA; ReadArgs(Block, PA);
            Code.Add(MakeI(EOpCode::RepeatPush, PA));
            int32 LoopStart = Code.Num();
            PushLoop(1);
            EmitList(Block.LoopBody, Code, Tsm);
            const int32 StepPC = Code.Num();
            FRepeatStepArgs SA; SA.LoopStartPC = LoopStart;
            Code.Add(MakeI(EOpCode::RepeatStep, SA));
            FinishLoop(StepPC, Code.Num());
            break;
        }

        // ── RepeatWhile ───────────────────────────────────────────
        case EBlockType::RepeatWhile:
        {
            FCondExpr Ex;
            if (ReadCondExpr(Block, Ex))
            {
                const int32 Start = Code.Num();
                TArray<int32> ToEnd;
                EmitCondExpr(Ex, Ex.Root, false, Code, ToEnd);
                PushLoop(0);
                EmitList(Block.LoopBody, Code, Tsm);
                Code.Add(MakeJump(Start));
                FinishLoop(Start, Code.Num());
                PatchTargets(Code, ToEnd, Code.Num());
                SC_EXIT(SpellExit, "FSpellCompiler::EmitBlock", "ReadCondExpr_Block_Ex");
                break;
            }
            int32 LoopStart = Code.Num();
            FWhileArgs WA; WA.Cond = ReadCond(Block); WA.LoopEndPC = 0;
            int32 WhileIdx = Code.Num();
            Code.Add(MakeI(EOpCode::WhileCheck, WA));
            PushLoop(0);
            EmitList(Block.LoopBody, Code, Tsm);
            Code.Add(MakeJump(LoopStart));
            FinishLoop(LoopStart, Code.Num());
            PatchWhile(Code, WhileIdx, Code.Num());
            break;
        }

        // ── ForEachNearby ─────────────────────────────────────────
        case EBlockType::ForEachNearby:
        {
            int32 ForIdx = Code.Num();
            FQueryArgs QA; ReadArgs(Block, QA); QA.LoopEndPC = 0;
            Code.Add(MakeI(EOpCode::ForEachStart, QA));
            PushLoop(2);
            EmitList(Block.LoopBody, Code, Tsm);
            const int32 StepPC = Code.Num();
            FForEachStepArgs SA; SA.LoopStartPC = ForIdx + 1;   // 迴圈體第一條；跳回 ForEachStart 會重新查詢並從頭開始，永遠跑不完
            Code.Add(MakeI(EOpCode::ForEachStep, SA));
            FinishLoop(StepPC, Code.Num());
            PatchForEach(Code, ForIdx, Code.Num());
            break;
        }

        // ── SinglePulse（邊緣單次觸發）───────────────────────────
        case EBlockType::SinglePulse:
        {
            FEdgeArgs EA; EA.Cond = ReadCond(Block); EA.TargetPC = 0;
            int32 EdgeIdx = Code.Num();
            Code.Add(MakeI(EOpCode::EdgeSinglePulse, EA));
            EmitList(Block.ThenBranch, Code, Tsm);
            PatchEdge(Code, EdgeIdx, Code.Num());
            break;
        }

        // ── TaskCounterOnReach ────────────────────────────────────
        case EBlockType::TaskCounterOnReach:
        {
            FTaskCounterArgs CA; ReadArgs(Block, CA); CA.TargetPC = 0;
            int32 CounterIdx = Code.Num();
            Code.Add(MakeI(EOpCode::TaskCounterOnReach, CA));
            EmitList(Block.ThenBranch, Code, Tsm);
            PatchCounter(Code, CounterIdx, Code.Num());
            break;
        }

        // ── RandomChoice ─────────────────────────────────────────
        case EBlockType::SpendMp:
        {
            FSpendMpArgs A; ReadArgs(Block, A);
            Code.Add(MakeI(EOpCode::SpendMp, A));
            break;
        }

        // 被動形態：內容每幀執行一次（睡 1 幀再回頭），永遠重複
        case EBlockType::PassiveLoop:
        {
            const int32 Start = Code.Num();
            EmitList(Block.LoopBody, Code, Tsm);
            FSleepArgs S; S.Frames = FNumRef::Lit(1.f);
            Code.Add(MakeI(EOpCode::SleepFrames, S));
            Code.Add(MakeJump(Start));
            break;
        }

        // 邊緣觸發的「如果」：先把條件算成暫存變數（1／0），再用不卡住的邊緣判斷決定要不要執行 Then
        case EBlockType::EdgeIf:
        {
            FEdgeTestArgs EA; ReadArgs(Block, EA);
            const FName Tmp(*FString::Printf(TEXT("_edge%d"), Code.Num()));
            FCondExpr Ex;
            if (!ReadCondExpr(Block, Ex)) { Ex = FCondExpr(); Ex.AddLeaf(ReadCond(Block)); }
            auto SetTmp = [&](float V)
            {
                FSetVarArgs SV; SV.VarName = Tmp; SV.Value = FNumRef::Lit(V);
                Code.Add(MakeI(EOpCode::SetVar, SV));
            };
            TArray<int32> ToFalse;
            EmitCondExpr(Ex, Ex.Root, false, Code, ToFalse);
            SetTmp(1.f);
            const int32 JoinJmp = Code.Num();
            Code.Add(MakeJump(0));
            PatchTargets(Code, ToFalse, Code.Num());
            SetTmp(0.f);
            PatchJump(Code, JoinJmp, Code.Num());

            EA.Cond = FConditionArgs{};
            EA.Cond.Type  = EConditionType::Compare;
            EA.Cond.Left  = FNumRef::Ref(Tmp);
            EA.Cond.Right = FNumRef::Lit(0.5f);
            EA.Cond.Op    = FName(TEXT(">"));
            EA.TargetPC   = 0;
            const int32 EdgeIdx = Code.Num();
            Code.Add(MakeI(EOpCode::EdgeTest, EA));
            EmitList(Block.ThenBranch, Code, Tsm);
            if (FEdgeTestArgs* P = Code[EdgeIdx].Payload.GetMutablePtr<FEdgeTestArgs>()) P->TargetPC = Code.Num();
            break;
        }

        case EBlockType::ChoiceGate:
        {
            EmitArms(Block, EOpCode::ChoiceJump, Code, Tsm);
            break;
        }

        case EBlockType::SequentialGate:
        {
            EmitArms(Block, EOpCode::SequentialJump, Code, Tsm);
            break;
        }

        case EBlockType::RandomChoice:
        {
            if (Block.Arms.Num() > 0)
            {
                EmitArms(Block, EOpCode::RandomJump, Code, Tsm);
                SC_EXIT(SpellExit, "FSpellCompiler::EmitBlock", "Block_Arms_Num_0");
                break;
            }
            FRandomJumpArgs RJ;
            int32 RjIdx = Code.Num();
            Code.Add(MakeI(EOpCode::RandomJump, RJ));
            int32 AddrA = Code.Num();
            EmitList(Block.ThenBranch, Code, Tsm);
            int32 JmpIdx = Code.Num();
            Code.Add(MakeJump(0));
            int32 AddrB = Code.Num();
            EmitList(Block.ElseBranch, Code, Tsm);
            // patch RandomJump targets
            if (FRandomJumpArgs* P = Code[RjIdx].Payload.GetMutablePtr<FRandomJumpArgs>())
            {
                P->Targets = { AddrA, AddrB };
            }
            PatchJump(Code, JmpIdx, Code.Num());
            break;
        }

        // ── AlternateTrigger ──────────────────────────────────────
        case EBlockType::AlternateTrigger:
        {
            FAlternateJumpArgs AJ; AJ.EvenPC = 0; AJ.OddPC = 0;
            int32 AjIdx = Code.Num();
            Code.Add(MakeI(EOpCode::AlternateJump, AJ));
            int32 EvenStart = Code.Num();
            EmitList(Block.ThenBranch, Code, Tsm);
            int32 JmpIdx = Code.Num();
            Code.Add(MakeJump(0));
            int32 OddStart = Code.Num();
            EmitList(Block.ElseBranch, Code, Tsm);
            if (FAlternateJumpArgs* P = Code[AjIdx].Payload.GetMutablePtr<FAlternateJumpArgs>())
            {
                P->EvenPC = EvenStart;
                P->OddPC  = OddStart;
            }
            PatchJump(Code, JmpIdx, Code.Num());
            break;
        }

        default:
            SC_DIAG(SpellCompiler, Warn, TEXT("Unhandled BlockType: %d"),
                   (int32)Block.Type);
            break;
    }
}
