#include "UChainSubsystem.h"
#include "GameFramework/Actor.h"
#include "WorldScale.h"

UChainSubsystem* UChainSubsystem::Get(const UObject* WorldContext)
{
    const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
    return W ? W->GetSubsystem<UChainSubsystem>() : nullptr;
}

UChainSubsystem::EJoin UChainSubsystem::CanJoin(const AActor* Caster) const
{
    if (Stack.IsResolving()) return EJoin::Refuse;
    if (!Stack.IsOpen()) return EJoin::Open;
    const float MaxCm = WorldScale::Units(ChainRangeUnits) * WorldScale::TileSizeCm;
    bool bNear = false;
    for (const TWeakObjectPtr<AActor>& P : Participants)
        if (const AActor* A = P.Get())
            if (Caster && FVector::Dist(A->GetActorLocation(), Caster->GetActorLocation()) <= MaxCm) { bNear = true; break; }
    if (!bNear) return EJoin::OutOfRange;
    return Stack.CanDeclare() ? EJoin::Join : EJoin::Refuse;
}

int32 UChainSubsystem::Declare(AActor* Owner, FChainLayer Layer)
{
    const bool bWasOpen = Stack.IsOpen();
    const int32 Id = Stack.Declare(MoveTemp(Layer));
    if (Id == INDEX_NONE) return INDEX_NONE;
    if (!bWasOpen) Participants.Reset();
    Participants.Add(Owner);
    UE_LOG(LogTemp, Log, TEXT("[Chain] %s 宣告：堆疊 %d 層，窗口剩 %.2f 秒"), *GetNameSafe(Owner), Stack.Depth(), Stack.WindowRemaining());
    return Id;
}

void UChainSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!Stack.IsOpen()) return;
    const int32 Before = Stack.Depth();
    Stack.Tick(DeltaTime);
    if (!Stack.IsOpen() && Before > 0) UE_LOG(LogTemp, Log, TEXT("[Chain] 窗口到期，%d 層已結算（由頂端往底部）"), Before);
}
