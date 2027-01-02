#include "ExecutionLoop.h"
#include "CondExpr.h"
#include "DiagLog.h"

// ── 工具方法 ─────────────────────────────────────────────────────

FName FExecutionLoop::VecKey(FName VecName, TCHAR Comp)
{
    return FName(*FString::Printf(TEXT("%s.%c"), *VecName.ToString(), Comp));
}

void FExecutionLoop::GetVec(const TMap<FName, float>& Vars, FName Name,
                             float& X, float& Y, float& Z)
{
    auto Get = [&](FName K) -> float
    {
        const float* V = Vars.Find(K);
        return V ? *V : 0.f;
    };
    X = Get(VecKey(Name, 'x'));
    Y = Get(VecKey(Name, 'y'));
    Z = Get(VecKey(Name, 'z'));
}

void FExecutionLoop::SetVec(TMap<FName, float>& Vars, FName Name,
                             float X, float Y, float Z)
{
    Vars.FindOrAdd(VecKey(Name, 'x')) = X;
    Vars.FindOrAdd(VecKey(Name, 'y')) = Y;
    Vars.FindOrAdd(VecKey(Name, 'z')) = Z;
}

void FExecutionLoop::SetEntityVars(FExecutionContext& Ctx, const FEntityInfo& E)
{
    Ctx.InstanceVars.FindOrAdd("_e.x")     = (float)E.Position.X;
    Ctx.InstanceVars.FindOrAdd("_e.y")     = (float)E.Position.Y;
    Ctx.InstanceVars.FindOrAdd("_e.z")     = (float)E.Position.Z;
    Ctx.InstanceVars.FindOrAdd("_e.hp")    = E.Hp;
    Ctx.InstanceVars.FindOrAdd("_e.maxhp") = E.MaxHp;
    Ctx.InstanceVars.FindOrAdd("_e.mp")    = E.Mp;
    Ctx.InstanceVars.FindOrAdd("_e.maxmp") = E.MaxMp;
    Ctx.InstanceVars.FindOrAdd("_e.idx")   = (float)E.Id;
}

namespace
{
    // 屬性名 → 數值（未知屬性回 0）
    float ReadEntityProp(const FEntityInfo& E, FName Prop)
    {
        if      (Prop == "hp") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Prop_hp", TEXT("")); return E.Hp; }
        else if (Prop == "maxhp") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Prop_maxhp", TEXT("")); return E.MaxHp; }
        else if (Prop == "mp") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Prop_mp", TEXT("")); return E.Mp; }
        else if (Prop == "maxmp") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Prop_maxmp", TEXT("")); return E.MaxMp; }
        else if (Prop == "x") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Prop_x", TEXT("")); return (float)E.Position.X; }
        else if (Prop == "y") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Prop_y", TEXT("")); return (float)E.Position.Y; }
        else if (Prop == "z") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Prop_z", TEXT("")); return (float)E.Position.Z; }
        else if (Prop == "attack") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Prop_attack", TEXT("")); return E.Attack; }
        else if (Prop == "defense") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Prop_defense", TEXT("")); return E.Defense; }
        else if (Prop == "speed") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Prop_speed", TEXT("")); return E.Speed; }
        return 0.f;
    }

    // 對實體寫入屬性：hp（>0 視為傷害）、x／y／z（移動）；其餘（含 mp）目前不支援，忽略
    void StoreEntityPropTo(FExecutionContext& Ctx, const FEntityInfo& E, FName Prop, float Val)
    {
        if (Prop == "hp" && Val > 0.f)
        {
            Ctx.PendingEntityDamageId     = E.Id;
            Ctx.PendingEntityDamageAmount = Val;
        }
        else if (Prop == "x") { Ctx.PendingEntityMoveId = E.Id; Ctx.PendingEntityMovePos = FVector((double)Val, E.Position.Y, E.Position.Z); }
        else if (Prop == "y") { Ctx.PendingEntityMoveId = E.Id; Ctx.PendingEntityMovePos = FVector(E.Position.X, (double)Val, E.Position.Z); }
        else if (Prop == "z") { Ctx.PendingEntityMoveId = E.Id; Ctx.PendingEntityMovePos = FVector(E.Position.X, E.Position.Y, (double)Val); }
    }

    // 實體變數 → 實體。變數存的是 Id+1（0＝沒有）；實體已死亡／不存在、或沒有注入查詢函式 → 空值
    TOptional<FEntityInfo> ResolveEntityVar(const FExecutionContext& Ctx, FName Var)
    {
        if (Var.IsNone() || !Ctx.EntityByIdFn) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Var_IsNone_Ctx_EntityByIdFn", TEXT("")); return TOptional<FEntityInfo>(); }
        float Stored = 0.f;
        if (const float* V = Ctx.InstanceVars.Find(Var))        Stored = *V;
        else if (const float* G = Ctx.Globals->Vars.Find(Var))  Stored = *G;
        const int32 Id = FMath::RoundToInt(Stored) - 1;
        if (Id < 0) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Id_0", TEXT("")); return TOptional<FEntityInfo>(); }
        return Ctx.EntityByIdFn(Id);
    }

    void WriteEntityVar(FExecutionContext& Ctx, FName Var, bool bGlobal, int32 Id)
    {
        if (Var.IsNone()) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::SetEntityVars", false, "Var_IsNone", TEXT("")); return; }
        const float Stored = (float)(Id + 1);
        if (bGlobal) Ctx.Globals->Vars.FindOrAdd(Var) = Stored;
        else         Ctx.InstanceVars.FindOrAdd(Var) = Stored;
    }
}

bool FExecutionLoop::EvaluateGuard(FExecutionContext& Ctx)
{
    FExecutionLoop Loop;
    for (int32 i = 0; i < 16 && !Ctx.IsFinished(); ++i)
    {
        Loop.ResetTick();
        Loop.Step(Ctx, 0.f);
    }
    if (!Ctx.IsFinished()) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::EvaluateGuard", false, "Ctx_IsFinished", TEXT("")); return false; }
    const float* G = Ctx.InstanceVars.Find(FName(TEXT("_guard")));
    return G && *G > 0.5f;
}

float FExecutionLoop::ResolveNum(const FNumRef& Ref, const FExecutionContext& Ctx)
{
    if (!Ref.Var.IsNone())
    {
        if (const float* V = Ctx.InstanceVars.Find(Ref.Var)) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::ResolveNum", false, "const_float_V_Ctx_InstanceVars_Find_Ref_Var", TEXT("")); return *V; }
        if (const float* V = Ctx.Globals->Vars.Find(Ref.Var)) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::ResolveNum", false, "const_float_V_Ctx_Globals_Vars_Find_Ref_Var", TEXT("")); return *V; }
        return 0.f;
    }
    return Ref.Val;
}

bool FExecutionLoop::EvalCondition(const FConditionArgs& Cond,
                                    const FExecutionContext& Ctx) const
{
    switch (Cond.Type)
    {
        case EConditionType::TotemHit:    return Ctx.HitTotems.Contains(Cond.TotemName);
        case EConditionType::TotemDone:   return Ctx.DoneTotems.Contains(Cond.TotemName);
        case EConditionType::TotemFizzle: return Ctx.FizzledTotems.Contains(Cond.TotemName);
        case EConditionType::VarBool:
        {
            if (const float* V = Ctx.InstanceVars.Find(Cond.BoolVar)) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::EvalCondition", false, "const_float_V_Ctx_InstanceVars_Find_Cond_BoolVar", TEXT("")); return *V != 0.f; }
            if (const float* V = Ctx.Globals->Vars.Find(Cond.BoolVar)) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::EvalCondition", false, "const_float_V_Ctx_Globals_Vars_Find_Cond_BoolVar", TEXT("")); return *V != 0.f; }
            return false;
        }
        default:
            return EvalCompare(Cond, Ctx);
    }
}

bool FExecutionLoop::EvalCompare(const FConditionArgs& Cond,
                                  const FExecutionContext& Ctx) const
{
    float L = ResolveNum(Cond.Left,  Ctx);
    float R = ResolveNum(Cond.Right, Ctx);
    FName Op = Cond.Op;
    if (Op == "==") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::EvalCompare", false, "Op", TEXT("")); return FMath::IsNearlyEqual(L, R, 0.0001f); }
    if (Op == "!=") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::EvalCompare", false, "Op", TEXT("")); return !FMath::IsNearlyEqual(L, R, 0.0001f); }
    if (Op == "<") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::EvalCompare", false, "Op", TEXT("")); return L < R; }
    if (Op == "<=") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::EvalCompare", false, "Op", TEXT("")); return L <= R; }
    if (Op == ">") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::EvalCompare", false, "Op", TEXT("")); return L > R; }
    if (Op == ">=") { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::EvalCompare", false, "Op", TEXT("")); return L >= R; }
    return false;
}

// ── FormatTraceParams（對應 Godot ExecutionLoop.FormatTraceParams）────

FString FExecutionLoop::FormatTraceParams(int32 PC, const FInstruction& Instr)
{
    const UEnum* OpEnum = StaticEnum<EOpCode>();
    FString OpName = OpEnum
        ? OpEnum->GetNameStringByValue(static_cast<int64>(Instr.OpCode))
        : FString::Printf(TEXT("Op%d"), static_cast<int32>(Instr.OpCode));

    FString PayloadStr = TEXT("-");
    if (Instr.Payload.IsValid())
    {
        const UScriptStruct* S = Instr.Payload.GetScriptStruct();
        PayloadStr = S ? S->GetName() : TEXT("?");

        // 常見 payload 的關鍵欄位格式化
        if (const FWaitArgs* W = Instr.Payload.GetPtr<FWaitArgs>())
        {
            PayloadStr += W->Duration.Var.IsNone()
                ? FString::Printf(TEXT("(%.2fs)"), W->Duration.Val)
                : FString::Printf(TEXT("($%s)"), *W->Duration.Var.ToString());
        }
        else if (const FJumpArgs* J = Instr.Payload.GetPtr<FJumpArgs>())
            PayloadStr += FString::Printf(TEXT("(%d)"), J->TargetPC);
        else if (const FSetVarArgs* V = Instr.Payload.GetPtr<FSetVarArgs>())
            PayloadStr += FString::Printf(TEXT("(%s)"), *V->VarName.ToString());
    }

    return FString::Printf(TEXT("PC=%d | %-24s | %s"), PC, *OpName, *PayloadStr);
}

// ── Step（對應 Godot ExecutionLoop.Step）────────────────────────

bool FExecutionLoop::Step(FExecutionContext& Ctx, float DeltaTime)
{
    if (Ctx.IsFinished()) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::Step", false, "Ctx_IsFinished", TEXT("")); return true; }
    Ctx.ElapsedSeconds += DeltaTime;

    // Wait 計時
    if (Ctx.State == EExecutionState::Waiting)
    {
        Ctx.WaitRemaining -= DeltaTime;
        if (Ctx.WaitRemaining > 0.f) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::Step", false, "Ctx_WaitRemaining_0_f", TEXT("")); return true; }
        Ctx.State = EExecutionState::Running;
        ++Ctx.PC;
    }

    // SleepFrames 計幀
    if (Ctx.State == EExecutionState::WaitingFrames)
    {
        --Ctx.WaitFramesRemaining;
        if (Ctx.WaitFramesRemaining > 0) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::Step", false, "Ctx_WaitFramesRemaining_0", TEXT("")); return true; }
        Ctx.State = EExecutionState::Running;
        ++Ctx.PC;
    }

    // 〔選擇〕：等玩家選（ResolveChoice 會把狀態改回 Running）
    if (Ctx.State == EExecutionState::WaitingChoice) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::Step", false, "Ctx_State_EExecutionState_WaitingChoice", TEXT("")); return true; }
    // 詠唱：等玩家詠唱（遊戲端通過後把狀態改回 Running 並跳過這條指令；取消就移除整個執行）
    if (Ctx.State == EExecutionState::WaitingChant) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::Step", false, "Ctx_State_EExecutionState_WaitingChant", TEXT("")); return true; }

    // OnReceive 訊號
    if (Ctx.State == EExecutionState::WaitingSignal)
    {
        bool bHas = Ctx.HasSignalFn && Ctx.HasSignalFn(Ctx.WaitingSignalName);
        if (!bHas) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::Step", false, "bHas", TEXT("")); return true; }
        Ctx.State = EExecutionState::Running;
        Ctx.WaitingSignalName = NAME_None;
        ++Ctx.PC;
    }

    // WaitCondition
    if (Ctx.State == EExecutionState::WaitingCondition)
    {
        bool bMet = false;
        FName Key = Ctx.WaitingConditionKey;
        if (Key == "damaged")
            bMet = Ctx.TookDamageThisTickFn && Ctx.TookDamageThisTickFn();
        else if (Key == "entityInRange")
            bMet = Ctx.EntityQuery &&
                   Ctx.EntityQuery(Ctx.WaitingConditionThreshold).Num() > 0;
        else if (Ctx.PlayerStatsQuery)
            bMet = Ctx.PlayerStatsQuery(Key) < Ctx.WaitingConditionThreshold;
        else
            bMet = true;  // 無代理（同步路徑）→ 直接通過，對應 Godot ExecutionLoop.cs:65

        if (!bMet) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::Step", false, "bMet", TEXT("")); return true; }
        Ctx.WaitingConditionKey = NAME_None;
        Ctx.State = EExecutionState::Running;
        ++Ctx.PC;
    }

    // 邊緣觸發（每幀頂部重新評估）
    if (Ctx.State == EExecutionState::WaitingRisingEdge ||
        Ctx.State == EExecutionState::WaitingFallingEdge)
    {
        int32 Epc = Ctx.WaitingEdgePC;
        if (Epc >= 0 && Epc < Ctx.Code.Num())
        {
            if (const FEdgeArgs* A = Ctx.Code[Epc].Payload.GetPtr<FEdgeArgs>())
            {
                bool Cur  = EvalCondition(A->Cond, Ctx);
                bool Prev = false;
                if (bool* P = Ctx.EdgeState.Find(Epc)) Prev = *P;
                Ctx.EdgeState.FindOrAdd(Epc) = Cur;
                bool bMet = (Ctx.State == EExecutionState::WaitingRisingEdge)
                    ? (!Prev && Cur)
                    : ( Prev && !Cur);
                if (bMet)
                {
                    Ctx.WaitingEdgePC = -1;
                    Ctx.State = EExecutionState::Running;
                    Ctx.PC = Epc + 1;
                }
            }
        }
        return true;
    }

    // 主執行迴圈
    while (Ctx.State == EExecutionState::Running && Ctx.PC < Ctx.Code.Num())
    {
        if (ExecutionsThisTick >= MaxOpcodeDispatchPerStep) { SC_DECISION_CHANGE(SpellExit, "FExecutionLoop::Step", false, "ExecutionsThisTick_MaxOpcodeDispatchPerStep", TEXT("")); return false; }

        if (Ctx.Globals->bTraceMode)
            SC_DIAG(VM, Info, TEXT("%s"), *FormatTraceParams(Ctx.PC, Ctx.Code[Ctx.PC]));
        Execute(Ctx.Code[Ctx.PC], Ctx);
        ++ExecutionsThisTick;

        if (Ctx.IsFinished()) { SC_EXIT(SpellExit, "FExecutionLoop::Step", "Ctx_IsFinished"); break; }
        if (Ctx.State != EExecutionState::Running) { SC_EXIT(SpellExit, "FExecutionLoop::Step", "Ctx_State_EExecutionState_Running"); break; }
        if (!Ctx.PendingInvokeSpell.IsNone() ||
            !Ctx.PendingInvokeTotem.IsNone() ||
            Ctx.PendingEntityDamageId >= 0   ||
            Ctx.PendingEntityMoveId   >= 0)               break;
    }

    if (Ctx.State == EExecutionState::Running && Ctx.PC >= Ctx.Code.Num())
        Ctx.State = EExecutionState::Completed;

    return true;
}

// ── Execute 指令分派 ──────────────────────────────────────────────

void FExecutionLoop::Execute(const FInstruction& Instr, FExecutionContext& Ctx)
{
    switch (Instr.OpCode)
    {
        // ── Wait / SleepFrames ────────────────────────────────────
        case EOpCode::Wait:
        {
            const FWaitArgs* A = Instr.Payload.GetPtr<FWaitArgs>();
            float Dur = A ? ResolveNum(A->Duration, Ctx) : 0.f;
            if (Dur > 0.f)
            {
                Ctx.WaitRemaining = Dur;
                Ctx.State = EExecutionState::Waiting;
                SC_EXIT(SpellExit, "FExecutionLoop::Execute", "Dur_0_f");
                return;  // PC 不前進
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::SleepFrames:
        {
            const FSleepArgs* A = Instr.Payload.GetPtr<FSleepArgs>();
            int32 F = A ? FMath::Max(1, (int32)ResolveNum(A->Frames, Ctx)) : 1;
            Ctx.WaitFramesRemaining = F;
            Ctx.State = EExecutionState::WaitingFrames;
            return;  // PC 不前進
        }

        // ── Jump ──────────────────────────────────────────────────
        case EOpCode::Jump:
        {
            const FJumpArgs* A = Instr.Payload.GetPtr<FJumpArgs>();
            Ctx.PC = A ? A->TargetPC : Ctx.PC + 1;
            break;
        }

        case EOpCode::JumpIfFalse:
        {
            const FJumpIfArgs* A = Instr.Payload.GetPtr<FJumpIfArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            Ctx.PC = EvalCondition(A->Cond, Ctx) ? Ctx.PC + 1 : A->TargetPC;
            break;
        }

        // ── SetVar ────────────────────────────────────────────────
        case EOpCode::SetVar:
        {
            const FSetVarArgs* A = Instr.Payload.GetPtr<FSetVarArgs>();
            if (A && !A->VarName.IsNone())
            {
                float Val = ResolveNum(A->Value, Ctx);
                if (A->bGlobal)
                    Ctx.Globals->Vars.FindOrAdd(A->VarName) = Val;
                else
                    Ctx.InstanceVars.FindOrAdd(A->VarName) = Val;
            }
            ++Ctx.PC;
            break;
        }

        // ── InvokeTotem / InvokeSpell ─────────────────────────────
        case EOpCode::InvokeTotem:
        {
            const FInvokeTotemArgs* A = Instr.Payload.GetPtr<FInvokeTotemArgs>();
            if (A) Ctx.PendingInvokeTotem = A->SlotRef;
            ++Ctx.PC;
            break;
        }

        case EOpCode::InvokeSpell:
        {
            const FInvokeSpellArgs* A = Instr.Payload.GetPtr<FInvokeSpellArgs>();
            if (A) Ctx.PendingInvokeSpell = A->SpellName;
            ++Ctx.PC;
            break;
        }

        // ── RepeatN ───────────────────────────────────────────────
        case EOpCode::RepeatPush:
        {
            const FRepeatPushArgs* A = Instr.Payload.GetPtr<FRepeatPushArgs>();
            int32 Count = A ? FMath::Clamp((int32)ResolveNum(A->Count, Ctx), 1, 20) : 1;
            Ctx.LoopCounters.Push(Count);
            Ctx.LoopIndexStack.Push(1);
            ++Ctx.PC;
            break;
        }

        case EOpCode::RepeatStep:
        {
            if (Ctx.LoopCounters.Num() == 0) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "Ctx_LoopCounters_Num_0"); ++Ctx.PC; break; }
            const FRepeatStepArgs* A = Instr.Payload.GetPtr<FRepeatStepArgs>();
            int32 Rem = Ctx.LoopCounters.Pop() - 1;
            if (Rem > 0)
            {
                Ctx.LoopCounters.Push(Rem);
                if (Ctx.LoopIndexStack.Num() > 0) ++Ctx.LoopIndexStack.Last();
                Ctx.PC = A ? A->LoopStartPC : Ctx.PC + 1;
            }
            else
            {
                if (Ctx.LoopIndexStack.Num() > 0) Ctx.LoopIndexStack.Pop();
                ++Ctx.PC;
            }
            break;
        }

        // ── WhileCheck ────────────────────────────────────────────
        case EOpCode::WhileCheck:
        {
            const FWhileArgs* A = Instr.Payload.GetPtr<FWhileArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            int32  WhilePc = Ctx.PC;
            int32& Iters   = Ctx.WhileIterCounters.FindOrAdd(WhilePc);
            if (++Iters > MaxWhileLoopIterations)
            {
                Ctx.WhileIterCounters.Remove(WhilePc);
                if (Ctx.LoopIndexStack.Num() > 0) Ctx.LoopIndexStack.Pop();
                Ctx.State = EExecutionState::Fizzled;
                SC_EXIT(SpellExit, "FExecutionLoop::Execute", "Iters_MaxWhileLoopIterations");
                break;
            }
            // 第 1 輪進入時推入索引，之後每輪加 1（條件不成立離開時才彈出）
            if (Iters == 1) Ctx.LoopIndexStack.Push(1);
            else if (Ctx.LoopIndexStack.Num() > 0) Ctx.LoopIndexStack.Last() = Iters;
            if (EvalCondition(A->Cond, Ctx))
                ++Ctx.PC;
            else
            {
                if (Ctx.LoopIndexStack.Num() > 0) Ctx.LoopIndexStack.Pop();
                Ctx.WhileIterCounters.Remove(WhilePc);
                Ctx.PC = A->LoopEndPC;
            }
            break;
        }

        // ── StoreCompare ──────────────────────────────────────────
        case EOpCode::StoreCompare:
        {
            const FStoreCompareArgs* A = Instr.Payload.GetPtr<FStoreCompareArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                FConditionArgs Cond;
                Cond.Type  = EConditionType::Compare;
                Cond.Left  = A->Left;
                Cond.Right = A->Right;
                Cond.Op    = A->Op;
                float Val  = EvalCondition(Cond, Ctx) ? 1.f : 0.f;
                if (A->bGlobal)
                    Ctx.Globals->Vars.FindOrAdd(A->ResultVar) = Val;
                else
                    Ctx.InstanceVars.FindOrAdd(A->ResultVar) = Val;
            }
            ++Ctx.PC;
            break;
        }

        // ── ForEachNearby ─────────────────────────────────────────
        case EOpCode::ForEachStart:
        {
            const FQueryArgs* A = Instr.Payload.GetPtr<FQueryArgs>();
            if (!A || !Ctx.EntityQuery)
            {
                Ctx.PC = A ? A->LoopEndPC : Ctx.PC + 1;
                SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_Ctx_EntityQuery");
                break;
            }
            TArray<FEntityInfo> Entities = Ctx.EntityQuery(ResolveNum(A->Radius, Ctx));
            if (Entities.Num() == 0)
            {
                Ctx.PC = A->LoopEndPC;
                SC_EXIT(SpellExit, "FExecutionLoop::Execute", "Entities_Num_0");
                break;
            }
            FEntityIterFrame Frame;
            Frame.Entities     = MoveTemp(Entities);
            Frame.CurrentIndex = 0;
            Ctx.EntityIterators.Push(MoveTemp(Frame));
            Ctx.LoopIndexStack.Push(1);
            Ctx.CurrentIterEntity = Ctx.EntityIterators.Last().Entities[0];
            SetEntityVars(Ctx, *Ctx.CurrentIterEntity);
            ++Ctx.PC;
            break;
        }

        case EOpCode::ForEachStep:
        {
            const FForEachStepArgs* A = Instr.Payload.GetPtr<FForEachStepArgs>();
            if (Ctx.EntityIterators.Num() == 0) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "Ctx_EntityIterators_Num_0"); ++Ctx.PC; break; }
            FEntityIterFrame& Frame = Ctx.EntityIterators.Last();
            int32 Next = Frame.CurrentIndex + 1;
            if (Next < Frame.Entities.Num())
            {
                Frame.CurrentIndex = Next;
                if (Ctx.LoopIndexStack.Num() > 0) Ctx.LoopIndexStack.Last() = Next + 1;
                Ctx.CurrentIterEntity = Frame.Entities[Next];
                SetEntityVars(Ctx, *Ctx.CurrentIterEntity);
                Ctx.PC = A ? A->LoopStartPC : Ctx.PC + 1;
            }
            else
            {
                Ctx.EntityIterators.Pop();
                if (Ctx.LoopIndexStack.Num() > 0) Ctx.LoopIndexStack.Pop();
                Ctx.CurrentIterEntity.Reset();
                ++Ctx.PC;
            }
            break;
        }

        // ── QueryNearest ─────────────────────────────────────────
        case EOpCode::QueryNearest:
        {
            const FQueryArgs* A = Instr.Payload.GetPtr<FQueryArgs>();
            if (A && Ctx.EntityQuery)
            {
                FName RV = A->ResultVar.IsNone() ? FName("nearest") : A->ResultVar;
                TArray<FEntityInfo> List = Ctx.EntityQuery(ResolveNum(A->Radius, Ctx));
                FString RVStr = RV.ToString();
                if (List.Num() > 0)
                {
                    const FEntityInfo& E = List[0];
                    Ctx.InstanceVars.FindOrAdd(FName(*(RVStr + ".found")))  = 1.f;
                    Ctx.InstanceVars.FindOrAdd(FName(*(RVStr + ".x")))      = (float)E.Position.X;
                    Ctx.InstanceVars.FindOrAdd(FName(*(RVStr + ".y")))      = (float)E.Position.Y;
                    Ctx.InstanceVars.FindOrAdd(FName(*(RVStr + ".z")))      = (float)E.Position.Z;
                    Ctx.InstanceVars.FindOrAdd(FName(*(RVStr + ".hp")))     = E.Hp;
                    Ctx.InstanceVars.FindOrAdd(FName(*(RVStr + ".maxhp")))  = E.MaxHp;
                }
                else
                {
                    Ctx.InstanceVars.FindOrAdd(FName(*(RVStr + ".found"))) = 0.f;
                }
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::QueryNearCount:
        {
            const FQueryArgs* A = Instr.Payload.GetPtr<FQueryArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                float Cnt = Ctx.EntityQuery
                    ? (float)Ctx.EntityQuery(ResolveNum(A->Radius, Ctx)).Num()
                    : 0.f;
                Ctx.InstanceVars.FindOrAdd(A->ResultVar) = Cnt;
            }
            ++Ctx.PC;
            break;
        }

        // ── GetEntityProp / StoreEntityProp ───────────────────────
        case EOpCode::GetEntityProp:
        {
            const FEntityPropArgs* A = Instr.Payload.GetPtr<FEntityPropArgs>();
            if (A && !A->ResultVar.IsNone() && Ctx.CurrentIterEntity.IsSet())
            {
                Ctx.InstanceVars.FindOrAdd(A->ResultVar) = ReadEntityProp(*Ctx.CurrentIterEntity, A->PropName);
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::StoreEntityProp:
        {
            const FEntityPropArgs* A = Instr.Payload.GetPtr<FEntityPropArgs>();
            if (!A || !Ctx.CurrentIterEntity.IsSet()) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_Ctx_CurrentIterEntity_IsSet"); ++Ctx.PC; break; }
            const FEntityInfo& E = *Ctx.CurrentIterEntity;
            StoreEntityPropTo(Ctx, E, A->PropName, ResolveNum(A->Value, Ctx));
            ++Ctx.PC;
            break;
        }

        // ── 實體變數（P1.5）──────────────────────────────────────
        case EOpCode::EntityStore:
        {
            const FEntityVarArgs* A = Instr.Payload.GetPtr<FEntityVarArgs>();
            if (A)
                WriteEntityVar(Ctx, A->EntityVar, A->bGlobal,
                               Ctx.CurrentIterEntity.IsSet() ? Ctx.CurrentIterEntity->Id : -1);
            ++Ctx.PC;
            break;
        }

        case EOpCode::EntityNearest:
        {
            const FEntityVarArgs* A = Instr.Payload.GetPtr<FEntityVarArgs>();
            if (A)
            {
                int32 Id = -1;
                if (Ctx.EntityQuery)
                {
                    const TArray<FEntityInfo> Found = Ctx.EntityQuery(ResolveNum(A->Radius, Ctx));
                    const int32 Idx = FMath::RoundToInt(ResolveNum(A->Index, Ctx));
                    if (Found.IsValidIndex(Idx)) Id = Found[Idx].Id;   // 查詢結果已依距離由近到遠排序
                }
                WriteEntityVar(Ctx, A->EntityVar, A->bGlobal, Id);
            }
            ++Ctx.PC;
            break;
        }

        // ── 2026-12-24：自己／投射物數量／狀態事件／面向 ──────────────
        // ── 2026-12-24：跳出／繼續迴圈 ───────────────────────────────
        case EOpCode::LoopBreak:
        {
            const FLoopBreakArgs* A = Instr.Payload.GetPtr<FLoopBreakArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            if (A->Kind == 1 && Ctx.LoopCounters.Num() > 0) Ctx.LoopCounters.Pop();
            if (Ctx.LoopIndexStack.Num() > 0) Ctx.LoopIndexStack.Pop();   // 三種迴圈跳出都要彈出索引
            if (A->Kind == 2 && Ctx.EntityIterators.Num() > 0)
            {
                Ctx.EntityIterators.Pop();
                Ctx.CurrentIterEntity.Reset();
            }
            Ctx.PC = A->TargetPC;
            break;
        }
        case EOpCode::LoopContinue:
            ++Ctx.PC;
            break;

        case EOpCode::EntitySelf:
        {
            const FEntityVarArgs* A = Instr.Payload.GetPtr<FEntityVarArgs>();
            if (A) WriteEntityVar(Ctx, A->EntityVar, A->bGlobal, Ctx.SelfEntityIdFn ? Ctx.SelfEntityIdFn() : -1);
            ++Ctx.PC;
            break;
        }

        case EOpCode::QueryProjectileCount:
        {
            const FQueryArgs* A = Instr.Payload.GetPtr<FQueryArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                const float Cnt = Ctx.ProjectileCountFn ? (float)Ctx.ProjectileCountFn(ResolveNum(A->Radius, Ctx)) : 0.f;
                Ctx.InstanceVars.FindOrAdd(A->ResultVar) = Cnt;
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::ReadStatusEvent:
        {
            const FStatusEventArgs* A = Instr.Payload.GetPtr<FStatusEventArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                const float Val = (Ctx.StatusEventFn && Ctx.StatusEventFn(A->StatusId, A->bApplied)) ? 1.f : 0.f;
                if (A->bGlobal) Ctx.Globals->Vars.FindOrAdd(A->ResultVar) = Val;
                else            Ctx.InstanceVars.FindOrAdd(A->ResultVar) = Val;
            }
            ++Ctx.PC;
            break;
        }

        // ── 2026-01-01：技能符文（docs/plan-技能符文.md R2）──────────────
        case EOpCode::ReadRune:
        {
            const FReadRuneArgs* A = Instr.Payload.GetPtr<FReadRuneArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                FRuneValue V;
                if (A->RuneId == FName(TEXT("rune_cast_time")))
                    V = FRuneValue::Num(Ctx.ElapsedSeconds);   // 引擎自己的資料，不必問遊戲端
                else if (A->RuneId == FName(TEXT("rune_loop_index")))
                    V = FRuneValue::Num(Ctx.LoopIndexStack.Num() > 0 ? Ctx.LoopIndexStack.Last() : 0);   // 不在迴圈裡＝0
                else if (A->RuneId == FName(TEXT("rune_anchor")))
                    V = FRuneValue::Vec(Ctx.LastAnchorPoint.IsSet() ? *Ctx.LastAnchorPoint : FVector::ZeroVector);   // 最近一次設錨點的位置
                else if (Ctx.RuneQueryFn)
                {
                    FRuneQuery Q;
                    Q.RuneId = A->RuneId; Q.Arg1 = A->Arg1; Q.Arg2 = A->Arg2; Q.Num1 = A->Num1; Q.Num2 = A->Num2;
                    const TOptional<FEntityInfo> E1 = ResolveEntityVar(Ctx, A->EntityVar);
                    const TOptional<FEntityInfo> E2 = ResolveEntityVar(Ctx, A->EntityVar2);
                    Q.EntityId  = E1.IsSet() ? E1->Id : -1;
                    Q.EntityId2 = E2.IsSet() ? E2->Id : -1;
                    V = Ctx.RuneQueryFn(Q);
                }
                auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
                switch (A->ResultKind)
                {
                case 1:   // 座標（寫成向量變數；沒有值就是 0,0,0）
                    if (V.Kind == FRuneValue::EKind::Vector) SetVec(Vars, A->ResultVar, (float)V.Vector.X, (float)V.Vector.Y, (float)V.Vector.Z);
                    else                                      SetVec(Vars, A->ResultVar, 0.f, 0.f, 0.f);
                    break;
                case 2:   // 條件（0／1）
                    Vars.FindOrAdd(A->ResultVar) = (V.Kind == FRuneValue::EKind::Bool && V.bBool) || (V.Kind == FRuneValue::EKind::Number && V.Number != 0.0) ? 1.f : 0.f;
                    break;
                case 3:   // 實體（存 Id + 1；沒有就是 0）
                    Vars.FindOrAdd(A->ResultVar) = (V.Kind == FRuneValue::EKind::Entity && V.EntityId >= 0) ? (float)(V.EntityId + 1) : 0.f;
                    break;
                default:  // 數值
                    Vars.FindOrAdd(A->ResultVar) = V.Kind == FRuneValue::EKind::Number ? (float)V.Number
                                                   : (V.Kind == FRuneValue::EKind::Bool ? (V.bBool ? 1.f : 0.f) : 0.f);
                    break;
                }
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::AnyEntityCond:
        {
            const FAnyEntityArgs* A = Instr.Payload.GetPtr<FAnyEntityArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                const FAnyEntityArgs Args = *A;   // 先複製：下面會暫時把 Ctx.Code 搬走，Instr／A 會失效
                bool bFound = false;
                if (Ctx.EntityCandidatesFn && Args.SubCode.Num() > 0)
                {
                    const TArray<FEntityInfo> Cands = Ctx.EntityCandidatesFn(Args.Filter);
                    if (Cands.Num() > 0)
                    {
                        // 子執行脈絡：複製目前的注入點與變數，但不複製主程式（暫時搬走 Code，複製完再搬回，避免每次都複製整份程式）
                        TArray<FInstruction> Saved = MoveTemp(Ctx.Code);
                        FExecutionContext Sub = Ctx;
                        Ctx.Code = MoveTemp(Saved);
                        Sub.Code = Args.SubCode;
                        Sub.EntityIterators.Reset();
                        for (const FEntityInfo& E : Cands)
                        {
                            Sub.PC = 0;
                            Sub.State = EExecutionState::Running;
                            Sub.InstanceVars = Ctx.InstanceVars;   // 每個候選從同樣的變數狀態開始，互不干擾
                            WriteEntityVar(Sub, Args.BindVar, false, E.Id);
                            if (EvaluateGuard(Sub)) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "EvaluateGuard_Sub"); bFound = true; break; }
                        }
                    }
                }
                Ctx.InstanceVars.FindOrAdd(Args.ResultVar) = bFound ? 1.f : 0.f;
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecFacingFromEntityVar:
        {
            const FEntityVarArgs* A = Instr.Payload.GetPtr<FEntityVarArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                const TOptional<FEntityInfo> E = ResolveEntityVar(Ctx, A->EntityVar);
                auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
                if (E.IsSet()) SetVec(Vars, A->ResultVar, (float)E->Facing.X, (float)E->Facing.Y, (float)E->Facing.Z);
                else           SetVec(Vars, A->ResultVar, 0.f, 0.f, 0.f);
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::GetEntityPropOf:
        {
            const FEntityVarArgs* A = Instr.Payload.GetPtr<FEntityVarArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                const TOptional<FEntityInfo> E = ResolveEntityVar(Ctx, A->EntityVar);
                const float Val = E.IsSet() ? ReadEntityProp(*E, A->PropName) : 0.f;   // 沒有實體讀 0
                if (A->bGlobal) Ctx.Globals->Vars.FindOrAdd(A->ResultVar) = Val;
                else            Ctx.InstanceVars.FindOrAdd(A->ResultVar) = Val;
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::StoreEntityPropOf:
        {
            const FEntityVarArgs* A = Instr.Payload.GetPtr<FEntityVarArgs>();
            if (A)
            {
                const TOptional<FEntityInfo> E = ResolveEntityVar(Ctx, A->EntityVar);
                if (E.IsSet()) StoreEntityPropTo(Ctx, *E, A->PropName, ResolveNum(A->Value, Ctx));   // 沒有實體：忽略
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecFromEntityVar:
        {
            const FEntityVarArgs* A = Instr.Payload.GetPtr<FEntityVarArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                const TOptional<FEntityInfo> E = ResolveEntityVar(Ctx, A->EntityVar);
                auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
                if (E.IsSet()) SetVec(Vars, A->ResultVar, (float)E->Position.X, (float)E->Position.Y, (float)E->Position.Z);
                else           SetVec(Vars, A->ResultVar, 0.f, 0.f, 0.f);
            }
            ++Ctx.PC;
            break;
        }

        // ── Broadcast / OnReceive ─────────────────────────────────
        case EOpCode::Broadcast:
        {
            const FBroadcastArgs* A = Instr.Payload.GetPtr<FBroadcastArgs>();
            if (A && Ctx.BroadcastFn) Ctx.BroadcastFn(A->SignalName);
            ++Ctx.PC;
            break;
        }

        case EOpCode::OnReceive:
        {
            const FBroadcastArgs* A = Instr.Payload.GetPtr<FBroadcastArgs>();
            bool bAlreadyFired = !A || A->SignalName.IsNone() ||
                                 (Ctx.HasSignalFn && Ctx.HasSignalFn(A->SignalName));
            if (bAlreadyFired)
                ++Ctx.PC;
            else
            {
                Ctx.WaitingSignalName = A->SignalName;
                Ctx.State = EExecutionState::WaitingSignal;
            }
            break;
        }

        // ── Die ───────────────────────────────────────────────────
        case EOpCode::Die:
            Ctx.State = EExecutionState::Completed;
            break;

        // ── List 操作 ─────────────────────────────────────────────
        case EOpCode::ListCreate:
        {
            const FListArgs* A = Instr.Payload.GetPtr<FListArgs>();
            if (A && !A->ListName.IsNone()) Ctx.GetOrCreateList(A->ListName, A->bGlobal);
            ++Ctx.PC;
            break;
        }

        case EOpCode::ListAppend:
        {
            const FListArgs* A = Instr.Payload.GetPtr<FListArgs>();
            if (A && !A->ListName.IsNone())
                Ctx.GetOrCreateList(A->ListName, A->bGlobal).Add(ResolveNum(A->Value, Ctx));
            ++Ctx.PC;
            break;
        }

        case EOpCode::ListPop:
        {
            const FListArgs* A = Instr.Payload.GetPtr<FListArgs>();
            if (A && !A->ListName.IsNone())
            {
                if (TArray<float>* L = Ctx.GetList(A->ListName, A->bGlobal))
                {
                    if (L->Num() > 0)
                    {
                        float V = L->Last(); L->Pop();
                        if (!A->ResultVar.IsNone())
                            Ctx.InstanceVars.FindOrAdd(A->ResultVar) = V;
                    }
                }
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::ListDequeue:
        {
            const FListArgs* A = Instr.Payload.GetPtr<FListArgs>();
            if (A && !A->ListName.IsNone())
            {
                if (TArray<float>* L = Ctx.GetList(A->ListName, A->bGlobal))
                {
                    if (L->Num() > 0)
                    {
                        float V = (*L)[0]; L->RemoveAt(0);
                        if (!A->ResultVar.IsNone())
                            Ctx.InstanceVars.FindOrAdd(A->ResultVar) = V;
                    }
                }
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::ListGet:
        {
            const FListArgs* A = Instr.Payload.GetPtr<FListArgs>();
            if (A && !A->ListName.IsNone() && !A->ResultVar.IsNone())
            {
                if (TArray<float>* L = Ctx.GetList(A->ListName, A->bGlobal))
                {
                    int32 Idx = (int32)ResolveNum(A->Index, Ctx) - 1;
                    if (L->IsValidIndex(Idx))
                        Ctx.InstanceVars.FindOrAdd(A->ResultVar) = (*L)[Idx];
                }
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::ListSet:
        {
            const FListArgs* A = Instr.Payload.GetPtr<FListArgs>();
            if (A && !A->ListName.IsNone())
            {
                if (TArray<float>* L = Ctx.GetList(A->ListName, A->bGlobal))
                {
                    int32 Idx = (int32)ResolveNum(A->Index, Ctx) - 1;
                    if (L->IsValidIndex(Idx)) (*L)[Idx] = ResolveNum(A->Value, Ctx);
                }
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::ListLength:
        {
            const FListArgs* A = Instr.Payload.GetPtr<FListArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                TArray<float>* L = Ctx.GetList(A->ListName, A->bGlobal);
                Ctx.InstanceVars.FindOrAdd(A->ResultVar) = L ? (float)L->Num() : 0.f;
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::ListContains:
        {
            const FListArgs* A = Instr.Payload.GetPtr<FListArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                float Search = ResolveNum(A->Value, Ctx);
                TArray<float>* L = Ctx.GetList(A->ListName, A->bGlobal);
                bool bFound = L && L->ContainsByPredicate([Search](float V)
                {
                    return FMath::IsNearlyEqual(V, Search, 0.0001f);
                });
                Ctx.InstanceVars.FindOrAdd(A->ResultVar) = bFound ? 1.f : 0.f;
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::ListRemoveAt:
        {
            const FListArgs* A = Instr.Payload.GetPtr<FListArgs>();
            if (A && !A->ListName.IsNone())
            {
                if (TArray<float>* L = Ctx.GetList(A->ListName, A->bGlobal))
                {
                    int32 Idx = (int32)ResolveNum(A->Index, Ctx) - 1;
                    if (L->IsValidIndex(Idx)) L->RemoveAt(Idx);
                }
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::ListClear:
        {
            const FListArgs* A = Instr.Payload.GetPtr<FListArgs>();
            if (A)
                if (TArray<float>* L = Ctx.GetList(A->ListName, A->bGlobal))
                    L->Empty();
            ++Ctx.PC;
            break;
        }

        // ── 任務計數器 ────────────────────────────────────────────
        case EOpCode::TaskCounterSet:
        {
            const FTaskCounterArgs* A = Instr.Payload.GetPtr<FTaskCounterArgs>();
            if (A && !A->CounterName.IsNone())
                Ctx.Globals->TaskCounters.FindOrAdd(A->CounterName) =
                    ResolveNum(A->Value, Ctx);
            ++Ctx.PC;
            break;
        }

        case EOpCode::TaskCounterAdd:
        {
            const FTaskCounterArgs* A = Instr.Payload.GetPtr<FTaskCounterArgs>();
            if (A && !A->CounterName.IsNone())
                Ctx.Globals->TaskCounters.FindOrAdd(A->CounterName) +=
                    ResolveNum(A->Value, Ctx);
            ++Ctx.PC;
            break;
        }

        case EOpCode::TaskCounterGet:
        {
            const FTaskCounterArgs* A = Instr.Payload.GetPtr<FTaskCounterArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                float Val = 0.f;
                if (const float* V = Ctx.Globals->TaskCounters.Find(A->CounterName))
                    Val = *V;
                if (A->bGlobal) Ctx.Globals->Vars.FindOrAdd(A->ResultVar) = Val;
                else            Ctx.InstanceVars.FindOrAdd(A->ResultVar) = Val;
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::TaskCounterOnReach:
        {
            const FTaskCounterArgs* A = Instr.Payload.GetPtr<FTaskCounterArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            float Threshold = ResolveNum(A->Value, Ctx);
            FName ReachedKey = FName(*(A->CounterName.ToString() +
                TEXT("_") + FString::SanitizeFloat(Threshold)));
            float Cur = 0.f;
            if (const float* V = Ctx.Globals->TaskCounters.Find(A->CounterName))
                Cur = *V;
            if (Cur >= Threshold &&
                !Ctx.Globals->TaskCounterReached.Contains(ReachedKey))
            {
                Ctx.Globals->TaskCounterReached.Add(ReachedKey);
                ++Ctx.PC;
            }
            else
            {
                Ctx.PC = A->TargetPC;
            }
            break;
        }

        case EOpCode::TaskCounterReset:
        {
            const FTaskCounterArgs* A = Instr.Payload.GetPtr<FTaskCounterArgs>();
            if (A && !A->CounterName.IsNone())
            {
                Ctx.Globals->TaskCounters.FindOrAdd(A->CounterName) = 0.f;
                FString Prefix = A->CounterName.ToString() + TEXT("_");
                TArray<FName> ToRemove;
                for (const FName& K : Ctx.Globals->TaskCounterReached)
                    if (K.ToString().StartsWith(Prefix)) ToRemove.Add(K);
                for (const FName& K : ToRemove)
                    Ctx.Globals->TaskCounterReached.Remove(K);
            }
            ++Ctx.PC;
            break;
        }

        // ── 向量運算 ─────────────────────────────────────────────

        case EOpCode::VecMake:
        {
            const FVecMakeArgs* A = Instr.Payload.GetPtr<FVecMakeArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            SetVec(Vars, A->ResultName,
                   ResolveNum(A->X, Ctx), ResolveNum(A->Y, Ctx), ResolveNum(A->Z, Ctx));
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecGetComp:
        {
            const FVecUnopArgs* A = Instr.Payload.GetPtr<FVecUnopArgs>();
            if (!A || A->Result.IsNone()) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_A_Result_IsNone"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            float X, Y, Z;
            GetVec(Vars, A->Vec, X, Y, Z);
            float Val = (A->Component == "y") ? Y : (A->Component == "z") ? Z : X;
            Ctx.InstanceVars.FindOrAdd(A->Result) = Val;
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecAdd:
        {
            const FVecBinopArgs* A = Instr.Payload.GetPtr<FVecBinopArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            float Ax, Ay, Az, Bx, By, Bz;
            GetVec(Vars, A->VecA, Ax, Ay, Az);
            GetVec(Vars, A->VecB, Bx, By, Bz);
            SetVec(Vars, A->Result, Ax+Bx, Ay+By, Az+Bz);
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecSub:
        {
            const FVecBinopArgs* A = Instr.Payload.GetPtr<FVecBinopArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            float Ax, Ay, Az, Bx, By, Bz;
            GetVec(Vars, A->VecA, Ax, Ay, Az);
            GetVec(Vars, A->VecB, Bx, By, Bz);
            SetVec(Vars, A->Result, Ax-Bx, Ay-By, Az-Bz);
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecScale:
        {
            const FVecScaleArgs* A = Instr.Payload.GetPtr<FVecScaleArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            float X, Y, Z;
            GetVec(Vars, A->Vec, X, Y, Z);
            float S = ResolveNum(A->Scalar, Ctx);
            SetVec(Vars, A->Result, X*S, Y*S, Z*S);
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecNegate:
        {
            const FVecUnopArgs* A = Instr.Payload.GetPtr<FVecUnopArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            float X, Y, Z;
            GetVec(Vars, A->Vec, X, Y, Z);
            SetVec(Vars, A->Result, -X, -Y, -Z);
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecNorm:
        {
            const FVecUnopArgs* A = Instr.Payload.GetPtr<FVecUnopArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            float X, Y, Z;
            GetVec(Vars, A->Vec, X, Y, Z);
            float Len = FMath::Sqrt(X*X + Y*Y + Z*Z);
            if (Len > 0.0001f) { X /= Len; Y /= Len; Z /= Len; }
            else               { X = Y = Z = 0.f; }
            SetVec(Vars, A->Result, X, Y, Z);
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecLength:
        {
            const FVecUnopArgs* A = Instr.Payload.GetPtr<FVecUnopArgs>();
            if (!A || A->Result.IsNone()) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_A_Result_IsNone"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            float X, Y, Z;
            GetVec(Vars, A->Vec, X, Y, Z);
            Ctx.InstanceVars.FindOrAdd(A->Result) = FMath::Sqrt(X*X + Y*Y + Z*Z);
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecDot:
        {
            const FVecBinopArgs* A = Instr.Payload.GetPtr<FVecBinopArgs>();
            if (!A || A->Result.IsNone()) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_A_Result_IsNone"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            float Ax, Ay, Az, Bx, By, Bz;
            GetVec(Vars, A->VecA, Ax, Ay, Az);
            GetVec(Vars, A->VecB, Bx, By, Bz);
            Ctx.InstanceVars.FindOrAdd(A->Result) = Ax*Bx + Ay*By + Az*Bz;
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecCross:
        {
            // Godot ExecutionLoop.cs:697-710: GetVec 只取 (ax,ay) 二維分量，
            // 結果 = ax*by - ay*bx（純量），存入 InstanceVars[resultVar]（非向量三鍵）。
            // 原 UE5 誤用 SetVec 存 3D 向量（Result.x/y/z），讀取端拿 Result 純量時永遠得 0。
            const FVecBinopArgs* A = Instr.Payload.GetPtr<FVecBinopArgs>();
            if (!A || A->Result.IsNone()) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_A_Result_IsNone"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            float Ax, Ay, Az, Bx, By, Bz;
            GetVec(Vars, A->VecA, Ax, Ay, Az);
            GetVec(Vars, A->VecB, Bx, By, Bz);
            Vars.FindOrAdd(A->Result) = Ax*By - Ay*Bx;
            ++Ctx.PC;
            break;
        }

        case EOpCode::VecFromEntity:
        {
            const FVecFromEntityArgs* A = Instr.Payload.GetPtr<FVecFromEntityArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            if (Ctx.CurrentIterEntity.IsSet())
            {
                const FEntityInfo& E = *Ctx.CurrentIterEntity;
                SetVec(Vars, A->ResultVec,
                       (float)E.Position.X, (float)E.Position.Y, (float)E.Position.Z);
            }
            else
            {
                float Ex = 0.f, Ey = 0.f, Ez = 0.f;
                if (const float* V = Ctx.InstanceVars.Find("_e.x")) Ex = *V;
                if (const float* V = Ctx.InstanceVars.Find("_e.y")) Ey = *V;
                if (const float* V = Ctx.InstanceVars.Find("_e.z")) Ez = *V;
                SetVec(Vars, A->ResultVec, Ex, Ey, Ez);
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::GetFocalPoint:
        {
            const FGetFocalPointArgs* A = Instr.Payload.GetPtr<FGetFocalPointArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            FVector Fp = Ctx.FocalPointQuery ? Ctx.FocalPointQuery() : FVector::ZeroVector;
            SetVec(Vars, A->ResultVec, (float)Fp.X, (float)Fp.Y, (float)Fp.Z);
            ++Ctx.PC;
            break;
        }

        case EOpCode::Raycast:
        {
            const FRaycastArgs* A = Instr.Payload.GetPtr<FRaycastArgs>();
            if (!A || !Ctx.RaycastQuery) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_Ctx_RaycastQuery"); ++Ctx.PC; break; }
            auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
            float Sx, Sy, Sz, Dx, Dy, Dz;
            GetVec(Vars, A->StartVec, Sx, Sy, Sz);
            GetVec(Vars, A->DirVec,   Dx, Dy, Dz);
            FRaycastResult R = Ctx.RaycastQuery(
                FVector(Sx, Sy, Sz),
                FVector(Dx, Dy, Dz),
                ResolveNum(A->MaxDist, Ctx));
            SetVec(Vars, A->ResultVec,
                   (float)R.HitPos.X, (float)R.HitPos.Y, (float)R.HitPos.Z);
            FString RV = A->ResultVec.ToString();
            Vars.FindOrAdd(FName(*(RV + ".hit"))) = R.bHit  ? 1.f : 0.f;
            Vars.FindOrAdd(FName(*(RV + ".kind"))) = (float)R.HitKind;
            // 舊技能相容：早期積木以 ".mat" 讀取命中材質，保留同值別名
            Vars.FindOrAdd(FName(*(RV + ".mat")))  = (float)R.HitKind;
            ++Ctx.PC;
            break;
        }

        // ── MoveSelfTo（P1.5）：瞬移施法者到向量變數的座標 ─────────
        case EOpCode::MoveSelfTo:
        {
            const FMoveSelfToArgs* A = Instr.Payload.GetPtr<FMoveSelfToArgs>();
            if (A && Ctx.MoveSelfToFn)
            {
                auto& Vars = A->bGlobal ? Ctx.Globals->Vars : Ctx.InstanceVars;
                float X, Y, Z;
                GetVec(Vars, A->Vec, X, Y, Z);
                Ctx.MoveSelfToFn(FVector(X, Y, Z));
            }
            ++Ctx.PC;
            break;
        }

        // ── MathOp（P1.5）：結果 = A 運算 B；除以 0 → 0 ────────────
        case EOpCode::MathOp:
        {
            const FMathOpArgs* A = Instr.Payload.GetPtr<FMathOpArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                const float L = ResolveNum(A->A, Ctx);
                const float R = ResolveNum(A->B, Ctx);
                float Val = 0.f;
                switch (A->Op)
                {
                case 0: Val = L + R; break;
                case 1: Val = L - R; break;
                case 2: Val = L * R; break;
                case 3: Val = (R == 0.f) ? 0.f : L / R; break;
                default: break;   // 未知運算：結果 0
                }
                if (A->bGlobal) Ctx.Globals->Vars.FindOrAdd(A->ResultVar) = Val;
                else            Ctx.InstanceVars.FindOrAdd(A->ResultVar) = Val;
            }
            ++Ctx.PC;
            break;
        }

        // ── ReadPlayerStat / ReadTookDamage（P1.5）────────────────
        // 沒有注入對應函式時讀 0（與 ReadBattleStat 一致）。
        case EOpCode::ReadPlayerStat:
        case EOpCode::ReadTookDamage:
        {
            const FReadStatArgs* A = Instr.Payload.GetPtr<FReadStatArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                float Val = 0.f;
                if (Instr.OpCode == EOpCode::ReadPlayerStat)
                    Val = Ctx.PlayerStatsQuery ? Ctx.PlayerStatsQuery(A->StatName) : 0.f;
                else
                    Val = (Ctx.TookDamageThisTickFn && Ctx.TookDamageThisTickFn()) ? 1.f : 0.f;
                if (A->bGlobal) Ctx.Globals->Vars.FindOrAdd(A->ResultVar) = Val;
                else            Ctx.InstanceVars.FindOrAdd(A->ResultVar) = Val;
            }
            ++Ctx.PC;
            break;
        }

        // ── ReadBattleStat / ReadExecStat ─────────────────────────
        case EOpCode::ReadBattleStat:
        {
            const FReadStatArgs* A = Instr.Payload.GetPtr<FReadStatArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                float Val = Ctx.BattleStatFn ? Ctx.BattleStatFn(A->StatName) : 0.f;
                if (A->bGlobal) Ctx.Globals->Vars.FindOrAdd(A->ResultVar) = Val;
                else            Ctx.InstanceVars.FindOrAdd(A->ResultVar) = Val;
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::ReadExecStat:
        {
            const FReadStatArgs* A = Instr.Payload.GetPtr<FReadStatArgs>();
            if (A && !A->ResultVar.IsNone())
            {
                float Val = 0.f;
                if (A->StatName == "loopcastIndex")
                    Val = (float)Ctx.LoopcastIndex;
                else if (A->StatName == "successCount" || A->StatName == "comboCount")
                    Val = (float)Ctx.HitTotems.Num();
                if (A->bGlobal) Ctx.Globals->Vars.FindOrAdd(A->ResultVar) = Val;
                else            Ctx.InstanceVars.FindOrAdd(A->ResultVar) = Val;
            }
            ++Ctx.PC;
            break;
        }

        // ── WaitCondition ─────────────────────────────────────────
        case EOpCode::WaitCondition:
        {
            const FWaitConditionArgs* A = Instr.Payload.GetPtr<FWaitConditionArgs>();
            if (A)
            {
                Ctx.WaitingConditionKey       = A->CondKey;
                Ctx.WaitingConditionThreshold = A->Threshold;
                Ctx.State = EExecutionState::WaitingCondition;
                // PC 不前進：Step 頂部條件成立後 PC++
            }
            break;
        }

        // ── Edge triggers ─────────────────────────────────────────
        case EOpCode::EdgeRising:
        {
            const FEdgeArgs* A = Instr.Payload.GetPtr<FEdgeArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            Ctx.EdgeState.FindOrAdd(Ctx.PC) = EvalCondition(A->Cond, Ctx);
            Ctx.WaitingEdgePC = Ctx.PC;
            Ctx.State = EExecutionState::WaitingRisingEdge;
            break;
        }

        case EOpCode::EdgeFalling:
        {
            const FEdgeArgs* A = Instr.Payload.GetPtr<FEdgeArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            Ctx.EdgeState.FindOrAdd(Ctx.PC) = EvalCondition(A->Cond, Ctx);
            Ctx.WaitingEdgePC = Ctx.PC;
            Ctx.State = EExecutionState::WaitingFallingEdge;
            break;
        }

        case EOpCode::EdgeSinglePulse:
        {
            const FEdgeArgs* A = Instr.Payload.GetPtr<FEdgeArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            int32 Pc = Ctx.PC;
            bool  bCur   = EvalCondition(A->Cond, Ctx);
            bool  bArmed = Ctx.PulseArmed.Contains(Pc);
            if (!bCur)
            {
                Ctx.PulseArmed.Add(Pc);
                Ctx.PC = A->TargetPC;
            }
            else if (bArmed)
            {
                Ctx.PulseArmed.Remove(Pc);
                ++Ctx.PC;
            }
            else
            {
                Ctx.PC = A->TargetPC;
            }
            break;
        }

        // ── RandomJump ────────────────────────────────────────────
        case EOpCode::RandomJump:
        {
            const FRandomJumpArgs* A = Instr.Payload.GetPtr<FRandomJumpArgs>();
            if (A && A->Targets.Num() > 0)
                Ctx.PC = A->Targets[FMath::RandRange(0, A->Targets.Num() - 1)];
            else
                ++Ctx.PC;
            break;
        }

        // ── AlternateJump ─────────────────────────────────────────
        case EOpCode::AlternateJump:
        {
            const FAlternateJumpArgs* A = Instr.Payload.GetPtr<FAlternateJumpArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            int32& Calls = Ctx.AlternateCounts.FindOrAdd(Ctx.PC);
            Ctx.PC = ((Calls++ % 2) == 0) ? A->EvenPC : A->OddPC;
            break;
        }

        // ── SequentialJump ────────────────────────────────────────
        case EOpCode::SequentialJump:
        {
            const FSequentialJumpArgs* A = Instr.Payload.GetPtr<FSequentialJumpArgs>();
            if (!A || A->Targets.Num() == 0) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_A_Targets_Num_0"); ++Ctx.PC; break; }
            int32& Calls = Ctx.AlternateCounts.FindOrAdd(Ctx.PC);
            Ctx.PC = A->Targets[Calls % A->Targets.Num()];
            ++Calls;
            break;
        }

        // ── EdgeTest（P1.5）：不卡住的邊緣判斷 ─────────────────────
        case EOpCode::EdgeTest:
        {
            const FEdgeTestArgs* A = Instr.Payload.GetPtr<FEdgeTestArgs>();
            if (!A) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A"); ++Ctx.PC; break; }
            const bool bCur  = EvalCondition(A->Cond, Ctx);
            bool&      bPrev = Ctx.EdgeState.FindOrAdd(Ctx.PC);   // 最初為假
            const bool bWas  = bPrev;
            bPrev = bCur;
            bool bFire = false;
            switch (A->Mode)
            {
            case 0: bFire = !bWas && bCur; break;
            case 1: bFire = bWas && !bCur; break;
            case 2: bFire = bCur && !Ctx.EdgeFired.Contains(Ctx.PC); if (bFire) Ctx.EdgeFired.Add(Ctx.PC); break;
            default: break;
            }
            Ctx.PC = bFire ? Ctx.PC + 1 : A->TargetPC;
            break;
        }

        // ── SpendMp（P1.5）：被動形態每次執行效果才扣 ────────────────
        case EOpCode::SpendMp:
        {
            const FSpendMpArgs* A = Instr.Payload.GetPtr<FSpendMpArgs>();
            if (A && A->Cost > 0.f && Ctx.SpendMpFn && !Ctx.SpendMpFn(A->Cost))
            {
                Ctx.State = EExecutionState::Fizzled;   // MP 不足：不退還，被動關閉
                SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_A_Cost_0_f_Ctx_SpendMpFn_Ctx_SpendMpFn_A_Cost");
                break;
            }
            ++Ctx.PC;
            break;
        }

        // ── ChoiceJump（P1.5）：等玩家挑一支 ───────────────────────
        case EOpCode::ChoiceJump:
        {
            const FSequentialJumpArgs* A = Instr.Payload.GetPtr<FSequentialJumpArgs>();
            if (!A || A->Targets.Num() == 0) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_A_Targets_Num_0"); ++Ctx.PC; break; }
            if (!Ctx.RequestChoiceFn)
            {
                Ctx.PC = A->Targets[0];   // 沒有選擇介面：不卡住，走第 1 支
                SC_EXIT(SpellExit, "FExecutionLoop::Execute", "Ctx_RequestChoiceFn");
                break;
            }
            Ctx.PendingChoiceTargets = A->Targets;
            Ctx.State = EExecutionState::WaitingChoice;
            Ctx.RequestChoiceFn(A->Targets.Num());
            break;
        }

        // ── ChantWait：執行到詠唱刻印才要求詠唱（2026-12-27）──────────
        case EOpCode::ChantWait:
        {
            const FChantWaitArgs* A = Instr.Payload.GetPtr<FChantWaitArgs>();
            if (!A || A->Text.IsEmpty() || !Ctx.RequestChantFn) { SC_EXIT(SpellExit, "FExecutionLoop::Execute", "A_A_Text_IsEmpty_Ctx_RequestChantFn"); ++Ctx.PC; break; }
            Ctx.PendingChantMode = A->Mode;
            Ctx.PendingChantText = A->Text;
            Ctx.bChantAsked = false;
            Ctx.State = EExecutionState::WaitingChant;
            Ctx.RequestChantFn();
            break;
        }

        // ── SetActivationMode ─────────────────────────────────────
        case EOpCode::SetActivationMode:
        {
            const FSetActivationModeArgs* A = Instr.Payload.GetPtr<FSetActivationModeArgs>();
            if (A && Ctx.SetActivationModeFn) Ctx.SetActivationModeFn(A->Mode);
            ++Ctx.PC;
            break;
        }

        // ── RegisterFilter ────────────────────────────────────────
        case EOpCode::RegisterFilter:
        {
            const FRegisterFilterArgs* A = Instr.Payload.GetPtr<FRegisterFilterArgs>();
            if (A && Ctx.RegisterFilterFn)
                Ctx.RegisterFilterFn(A->FilterType, A->Mode,
                                     A->bOneShot, A->Threshold, A->CapValue);
            ++Ctx.PC;
            break;
        }

        // ── Snapshot ─────────────────────────────────────────────
        case EOpCode::AnchorSnapshot:
        {
            const FSnapshotArgs* A = Instr.Payload.GetPtr<FSnapshotArgs>();
            if (Ctx.AnchorAction)
                Ctx.AnchorAction(A ? FMath::RoundToInt(ResolveNum(A->Radius, Ctx)) : 10);
            if (Ctx.SelfEntityIdFn && Ctx.EntityByIdFn)   // 順便記下錨點的座標（以施法者當時的位置為準），給「錨點」符文用
            {
                const TOptional<FEntityInfo> Me = Ctx.EntityByIdFn(Ctx.SelfEntityIdFn());
                if (Me.IsSet()) Ctx.LastAnchorPoint = Me->Position;
            }
            ++Ctx.PC;
            break;
        }

        case EOpCode::RollbackSnapshot:
        {
            if (Ctx.RollbackAction) Ctx.RollbackAction();
            ++Ctx.PC;
            break;
        }

        // 套用狀態：由遊戲端 ApplyStatusFn 實作（遊戲端目前以 GAS 實作）
        case EOpCode::ApplyStatus:
        {
            const FApplyGasEffectArgs* A = Instr.Payload.GetPtr<FApplyGasEffectArgs>();
            if (A && Ctx.ApplyStatusFn)
            {
                int32 EntityId = -1;  // -1 == caster (self)
                if (!A->bSelf && Ctx.CurrentIterEntity.IsSet())
                    EntityId = Ctx.CurrentIterEntity.GetValue().Id;
                Ctx.ApplyStatusFn(A->StatusTagLeaf, A->Level, EntityId);
            }
            ++Ctx.PC;
            break;
        }

        default:
            SC_DIAG(ExecutionLoop, Warn, TEXT("Unknown OpCode %d at PC=%d — instruction skipped"),
                (int32)Instr.OpCode, Ctx.PC);
            ++Ctx.PC;
            break;
    }
}
