#include "UChainSubsystem.h"
#include "GameFramework/Actor.h"
#include "WorldScale.h"
#include "DiagLog.h"

UChainSubsystem* UChainSubsystem::Get(const UObject* WorldContext)
{
    const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
    return W ? W->GetSubsystem<UChainSubsystem>() : nullptr;
}

UChainSubsystem::EJoin UChainSubsystem::CanJoin(const AActor* Caster) const
{
    if (Stack.IsResolving()) { SC_DECISION_CHANGE(ItemExit, "UChainSubsystem::CanJoin", false, "Stack_IsResolving", TEXT("")); return EJoin::Refuse; }
    if (!Stack.IsOpen()) { SC_DECISION_CHANGE(ItemExit, "UChainSubsystem::CanJoin", false, "Stack_IsOpen", TEXT("")); return EJoin::Open; }
    const float MaxCm = WorldScale::Units(ChainRangeUnits) * WorldScale::TileSizeCm;
    bool bNear = false;
    for (const TWeakObjectPtr<AActor>& P : Participants)
        if (const AActor* A = P.Get())
            if (Caster && FVector::Dist(A->GetActorLocation(), Caster->GetActorLocation()) <= MaxCm) { SC_EXIT(ItemExit, "UChainSubsystem::CanJoin", "Caster_FVector_Dist_A_GetActorLocation_Caster_GetActorLo"); bNear = true; break; }
    if (!bNear) { SC_DECISION_CHANGE(ItemExit, "UChainSubsystem::CanJoin", false, "bNear", TEXT("")); return EJoin::OutOfRange; }
    return Stack.CanDeclare() ? EJoin::Join : EJoin::Refuse;
}

void UChainSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Stack.OnLayerFinished = [this](const FChainLayer& L, EChainOutcome Out)
    {
        FResultLine R;
        R.Outcome = Out; R.bOwnerIsPlayer = L.bOwnerIsPlayer; R.TimeLeft = ResultShowSec;
        const TCHAR* What = Out == EChainOutcome::Resolved ? TEXT("結算") : (Out == EChainOutcome::Negated ? TEXT("被無效化或打斷") : TEXT("被更高優先級壓制"));
        R.Text = FString::Printf(TEXT("%s的「%s」%s"), *L.OwnerName, *L.DisplayName, What);
        Results.Add(R);
        if (Results.Num() > 8) Results.RemoveAt(0);
    };
}

int32 UChainSubsystem::Declare(AActor* Owner, FChainLayer Layer)
{
    const bool bWasOpen = Stack.IsOpen();
    const int32 Id = Stack.Declare(MoveTemp(Layer));
    if (Id == INDEX_NONE) { SC_DECISION_CHANGE(ItemExit, "UChainSubsystem::Declare", false, "Id_INDEX_NONE", TEXT("")); return INDEX_NONE; }
    if (!bWasOpen) Participants.Reset();
    Participants.Add(Owner);
    SC_DIAG(Chain, Info, TEXT("%s 宣告：堆疊 %d 層，窗口剩 %.2f 秒"), *GetNameSafe(Owner), Stack.Depth(), Stack.WindowRemaining());
    return Id;
}

void UChainSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    for (int32 i = Results.Num() - 1; i >= 0; --i)
    {
        Results[i].TimeLeft -= DeltaTime;
        if (Results[i].TimeLeft <= 0.f) Results.RemoveAt(i);
    }
    if (!Stack.IsOpen()) { SC_DECISION_CHANGE(ItemExit, "UChainSubsystem::Tick", false, "Stack_IsOpen", TEXT("")); return; }
    const int32 Before = Stack.Depth();
    Stack.Tick(DeltaTime);
    if (!Stack.IsOpen() && Before > 0) SC_DIAG(Chain, Info, TEXT("窗口到期，%d 層已結算（由頂端往底部）"), Before);
}
