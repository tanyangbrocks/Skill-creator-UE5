#include "SpellRunner.h"
#include "DiagLog.h"
#include "ExecutionLoop.h"
#include "SafetyGuard.h"

FSpellRunner::FSpellRunner()
    : Loop(MakeUnique<FExecutionLoop>())
{}

FSpellRunner::~FSpellRunner() = default;

void FSpellRunner::Submit(TUniquePtr<FExecutionContext> Ctx, float MpCost)
{
    FActiveEntry Entry;
    Entry.Ctx    = MoveTemp(Ctx);
    Entry.MpCost = MpCost;
    ActiveContexts.Add(MoveTemp(Entry));
}

void FSpellRunner::PruneAll()
{
    ChantCtx = nullptr;
    ActiveContexts.Empty();
}

bool FSpellRunner::PopChantRequest(FChantRequest& Out)
{
    if (ChantCtx) { SC_EXIT(SpellExit, "FSpellRunner::PopChantRequest", "ChantCtx"); return false; }
    for (FActiveEntry& E : ActiveContexts)
    {
        if (!E.Ctx || E.Ctx->State != EExecutionState::WaitingChant || E.Ctx->bChantAsked) { SC_EXIT(SpellExit, "FSpellRunner::PopChantRequest", "E_Ctx_E_Ctx_State_EExecutionState_WaitingChant_E_Ctx_bCh"); continue; }
        E.Ctx->bChantAsked = true;
        ChantCtx = E.Ctx.Get();
        Out.Mode = E.Ctx->PendingChantMode;
        Out.Text = E.Ctx->PendingChantText;
        Out.OwnerTag = E.Ctx->OwnerTag;
        return true;
    }
    return false;
}

void FSpellRunner::ResolveChant(bool bSuccess)
{
    FExecutionContext* Target = ChantCtx;
    ChantCtx = nullptr;
    if (!Target) { SC_EXIT(SpellExit, "FSpellRunner::ResolveChant", "Target"); return; }
    for (int32 i = 0; i < ActiveContexts.Num(); ++i)
    {
        if (ActiveContexts[i].Ctx.Get() != Target) { SC_EXIT(SpellExit, "FSpellRunner::ResolveChant", "ActiveContexts_i_Ctx_Get_Target"); continue; }
        if (bSuccess)
        {
            Target->State = EExecutionState::Running;
            Target->bChantAsked = false;
            ++Target->PC;   // 跳過詠唱這條指令
        }
        else ActiveContexts.RemoveAt(i);   // 取消：整個執行直接移除，不退 MP
        return;
    }
}

void FSpellRunner::PruneExceptTags(const TSet<FName>& KeepTags)
{
    for (int32 i = ActiveContexts.Num() - 1; i >= 0; --i)
    {
        if (ActiveContexts[i].Ctx && KeepTags.Contains(ActiveContexts[i].Ctx->OwnerTag)) { SC_EXIT(SpellExit, "FSpellRunner::PruneExceptTags", "ActiveContexts_i_Ctx_KeepTags_Contains_ActiveContexts_i_"); continue; }
        if (ActiveContexts[i].Ctx.Get() == ChantCtx) ChantCtx = nullptr;
        ActiveContexts.RemoveAt(i);
    }
}

int32 FSpellRunner::PruneByTag(FName Tag, bool bRefund)
{
    int32 Removed = 0;
    for (int32 i = ActiveContexts.Num() - 1; i >= 0; --i)
    {
        if (!ActiveContexts[i].Ctx || ActiveContexts[i].Ctx->OwnerTag != Tag) { SC_EXIT(SpellExit, "FSpellRunner::PruneByTag", "ActiveContexts_i_Ctx_ActiveContexts_i_Ctx_OwnerTag_Tag"); continue; }
        if (ActiveContexts[i].Ctx.Get() == ChantCtx) ChantCtx = nullptr;
        if (bRefund && ActiveContexts[i].MpCost > 0.f && OnMpRefund) OnMpRefund(ActiveContexts[i].MpCost);
        ActiveContexts.RemoveAt(i);
        ++Removed;
    }
    return Removed;
}

FExecutionContext* FSpellRunner::FindByTag(FName Tag) const
{
    for (const FActiveEntry& E : ActiveContexts)
        if (E.Ctx && E.Ctx->OwnerTag == Tag && !E.Ctx->IsFinished()) { SC_EXIT(SpellExit, "FSpellRunner::FindByTag", "E_Ctx_E_Ctx_OwnerTag_Tag_E_Ctx_IsFinished"); return E.Ctx.Get(); }
    return nullptr;
}

int32 FSpellRunner::CountByTag(FName Tag) const
{
    int32 N = 0;
    for (const FActiveEntry& E : ActiveContexts)
        if (E.Ctx && E.Ctx->OwnerTag == Tag && !E.Ctx->IsFinished()) ++N;
    return N;
}

void FSpellRunner::PruneAfter(float MaxAgeSeconds)
{
    for (int32 i = ActiveContexts.Num() - 1; i >= 0; --i)
    {
        if (ActiveContexts[i].ElapsedTime >= MaxAgeSeconds)
        {
            // C-5 修正：退還已扣除 MP（對應 Godot SpellRunner.cs:118 s.Player.Mp += s.MpCost）
            if (ActiveContexts[i].MpCost > 0.f && OnMpRefund)
                OnMpRefund(ActiveContexts[i].MpCost);
            if (ActiveContexts[i].Ctx.Get() == ChantCtx) ChantCtx = nullptr;
            ActiveContexts.RemoveAt(i);
        }
    }
}

bool FSpellRunner::ResolveChoice(int32 Index)
{
    for (FActiveEntry& E : ActiveContexts)
        if (E.Ctx && E.Ctx->State == EExecutionState::WaitingChoice)
            { SC_EXIT(SpellExit, "FSpellRunner::ResolveChoice", "E_Ctx_E_Ctx_State_EExecutionState_WaitingChoice"); return E.Ctx->ResolveChoice(Index); }
    return false;
}

void FSpellRunner::Tick(float DeltaTime)
{
    if (ActiveContexts.Num() == 0) { SC_EXIT(SpellExit, "FSpellRunner::Tick", "ActiveContexts_Num_0"); return; }
    Loop->ResetTick();

    for (int32 i = ActiveContexts.Num() - 1; i >= 0; --i)
    {
        ActiveContexts[i].ElapsedTime += DeltaTime;
        Advance(ActiveContexts[i], DeltaTime);
        if (ActiveContexts[i].Ctx->IsFinished())
        {
            TFunction<void()> Done = MoveTemp(ActiveContexts[i].Ctx->OnFinished);   // 先取出再移除；回呼可能提交新的執行
            if (ActiveContexts[i].Ctx->State == EExecutionState::Completed && Done) Done();
            if (ActiveContexts.IsValidIndex(i) && ActiveContexts[i].Ctx && ActiveContexts[i].Ctx->IsFinished())
                ActiveContexts.RemoveAt(i);
        }
    }
}

void FSpellRunner::Advance(FActiveEntry& Entry, float DeltaTime)
{
    FExecutionContext& Ctx = *Entry.Ctx;
    // 在 ActiveContexts.Add() 可能重新分配陣列之前先快照 ComboDepth
    // 以免 Entry 引用在 Add() 後懸空，後續迭代存取 Entry.ComboDepth 是 UB
    const int32 ComboDepth = Entry.ComboDepth;
    float StepDelta = DeltaTime;

    for (int32 Safety = 0; !Ctx.IsFinished() && Safety < FSafetyGuard::MaxStepsPerCast; ++Safety)
    {
        Loop->Step(Ctx, StepDelta);
        StepDelta = 0.f;

        // 等待狀態：本幀停止推進，下幀繼續
        if (Ctx.State == EExecutionState::Waiting           ||
            Ctx.State == EExecutionState::WaitingFrames      ||
            Ctx.State == EExecutionState::WaitingSignal      ||
            Ctx.State == EExecutionState::WaitingChoice      ||
            Ctx.State == EExecutionState::WaitingChant       ||
            Ctx.State == EExecutionState::WaitingCondition   ||
            Ctx.State == EExecutionState::WaitingRisingEdge  ||
            Ctx.State == EExecutionState::WaitingFallingEdge) break;

        if (!Ctx.PendingInvokeTotem.IsNone())
        {
            if (Ctx.InvokeTotemFn) Ctx.InvokeTotemFn(Ctx, Ctx.PendingInvokeTotem);
            else if (OnInvokeTotem) OnInvokeTotem(Ctx, Ctx.PendingInvokeTotem);
            Ctx.PendingInvokeTotem = NAME_None;
            SC_EXIT(SpellExit, "FSpellRunner::Advance", "Ctx_PendingInvokeTotem_IsNone");
            continue;
        }

        if (!Ctx.PendingInvokeSpell.IsNone())
        {
            FName NextSpell = Ctx.PendingInvokeSpell;
            Ctx.PendingInvokeSpell = NAME_None;
            if (OnBuildComboContext && ComboDepth < FSafetyGuard::MaxComboDepth)
            {
                auto ComboCtx = OnBuildComboContext(NextSpell);
                if (ComboCtx)
                {
                    FActiveEntry ComboEntry;
                    ComboEntry.Ctx        = MoveTemp(ComboCtx);
                    ComboEntry.ComboDepth = ComboDepth + 1;
                    ActiveContexts.Add(MoveTemp(ComboEntry));
                }
            }
            SC_EXIT(SpellExit, "FSpellRunner::Advance", "Ctx_PendingInvokeSpell_IsNone");
            continue;
        }

        if (Ctx.PendingEntityDamageId >= 0)
        {
            if (OnEntityDamage)
                OnEntityDamage(Ctx.PendingEntityDamageId, Ctx.PendingEntityDamageAmount);
            Ctx.PendingEntityDamageId     = -1;
            Ctx.PendingEntityDamageAmount = 0.f;
            SC_EXIT(SpellExit, "FSpellRunner::Advance", "Ctx_PendingEntityDamageId_0");
            continue;
        }

        if (Ctx.PendingEntityMoveId >= 0)
        {
            if (OnEntityMove)
                OnEntityMove(Ctx.PendingEntityMoveId, Ctx.PendingEntityMovePos);
            Ctx.PendingEntityMoveId = -1;
            SC_EXIT(SpellExit, "FSpellRunner::Advance", "Ctx_PendingEntityMoveId_0");
            continue;
        }
    }
}
