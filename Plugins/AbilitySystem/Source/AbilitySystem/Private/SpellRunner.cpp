#include "SpellRunner.h"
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
    ActiveContexts.Empty();
}

int32 FSpellRunner::PruneByTag(FName Tag, bool bRefund)
{
    int32 Removed = 0;
    for (int32 i = ActiveContexts.Num() - 1; i >= 0; --i)
    {
        if (!ActiveContexts[i].Ctx || ActiveContexts[i].Ctx->OwnerTag != Tag) continue;
        if (bRefund && ActiveContexts[i].MpCost > 0.f && OnMpRefund) OnMpRefund(ActiveContexts[i].MpCost);
        ActiveContexts.RemoveAt(i);
        ++Removed;
    }
    return Removed;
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
            ActiveContexts.RemoveAt(i);
        }
    }
}

bool FSpellRunner::ResolveChoice(int32 Index)
{
    for (FActiveEntry& E : ActiveContexts)
        if (E.Ctx && E.Ctx->State == EExecutionState::WaitingChoice)
            return E.Ctx->ResolveChoice(Index);
    return false;
}

void FSpellRunner::Tick(float DeltaTime)
{
    if (ActiveContexts.Num() == 0) return;
    Loop->ResetTick();

    for (int32 i = ActiveContexts.Num() - 1; i >= 0; --i)
    {
        ActiveContexts[i].ElapsedTime += DeltaTime;
        Advance(ActiveContexts[i], DeltaTime);
        if (ActiveContexts[i].Ctx->IsFinished())
            ActiveContexts.RemoveAt(i);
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
            Ctx.State == EExecutionState::WaitingCondition   ||
            Ctx.State == EExecutionState::WaitingRisingEdge  ||
            Ctx.State == EExecutionState::WaitingFallingEdge) break;

        if (!Ctx.PendingInvokeTotem.IsNone())
        {
            if (Ctx.InvokeTotemFn) Ctx.InvokeTotemFn(Ctx, Ctx.PendingInvokeTotem);
            else if (OnInvokeTotem) OnInvokeTotem(Ctx, Ctx.PendingInvokeTotem);
            Ctx.PendingInvokeTotem = NAME_None;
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
            continue;
        }

        if (Ctx.PendingEntityDamageId >= 0)
        {
            if (OnEntityDamage)
                OnEntityDamage(Ctx.PendingEntityDamageId, Ctx.PendingEntityDamageAmount);
            Ctx.PendingEntityDamageId     = -1;
            Ctx.PendingEntityDamageAmount = 0.f;
            continue;
        }

        if (Ctx.PendingEntityMoveId >= 0)
        {
            if (OnEntityMove)
                OnEntityMove(Ctx.PendingEntityMoveId, Ctx.PendingEntityMovePos);
            Ctx.PendingEntityMoveId = -1;
            continue;
        }
    }
}
