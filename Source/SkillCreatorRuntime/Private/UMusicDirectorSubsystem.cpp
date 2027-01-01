#include "UMusicDirectorSubsystem.h"
#include "UAudioSubsystem.h"
#include "UGameClockSubsystem.h"
#include "UUndergroundSubsystem.h"
#include "AVoxelWorldActor.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

namespace
{
    const FName GDay(TEXT("Music.Grassland.Day"));
    const FName GNight(TEXT("Music.Grassland.Night"));
    const FName GUnderground(TEXT("Music.Underground"));
}

bool UMusicDirectorSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* W = Cast<UWorld>(Outer);
    return W && W->IsGameWorld();
}

FName UMusicDirectorSubsystem::GetWorldMusicId() const
{
    UWorld* W = GetWorld();
    if (!W) return GDay;
    if (const UUndergroundSubsystem* U = W->GetSubsystem<UUndergroundSubsystem>())
        if (U->IsUnderground()) return GUnderground;
    if (UGameInstance* GI = W->GetGameInstance())
        if (const UGameClockSubsystem* Clock = GI->GetSubsystem<UGameClockSubsystem>())
            if (!Clock->IsDay()) return GNight;
    return GDay;
}

void UMusicDirectorSubsystem::Evaluate(float FadeSec)
{
    UWorld* W = GetWorld();
    UAudioSubsystem* Audio = W ? UAudioSubsystem::Get(W) : nullptr;
    if (!Audio) return;

    FName Want;
    if (Panels.Num() > 0) Want = Panels.Last().Id;
    else
    {
        if (!AVoxelWorldActor::FindInWorld(W)) return;   // 還沒進世界（標題畫面）：不管
        Want = GetWorldMusicId();
    }
    if (Want == LastApplied) return;
    const FName Prev = LastApplied;
    LastApplied = Want;
    if (Audio->GetCurrentMusicId() == Want)
    {
        UE_LOG(LogTemp, Log, TEXT("[MusicDir] 該播 %s，已在播放（前次=%s）"), *Want.ToString(), *Prev.ToString());
        return;
    }
    UE_LOG(LogTemp, Log, TEXT("[MusicDir] 切換 %s → %s（面板數=%d 目前播放=%s 淡入=%.1fs）"), *Prev.ToString(), *Want.ToString(), Panels.Num(), *Audio->GetCurrentMusicId().ToString(), FadeSec);
    Audio->PlayMusic(Want, FadeSec);
}

void UMusicDirectorSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Accum += DeltaTime;
    if (Accum < 0.5f) return;
    Accum = 0.f;
    if (Panels.Num() > 0) return;   // 面板開著：音樂由面板決定，世界音樂等面板關閉時再評估
    const FName Want = GetWorldMusicId();
    // 日夜、地下的切換用較長的交叉淡化
    Evaluate(Want == GUnderground || LastApplied == GUnderground ? 2.5f : 4.f);
}

void UMusicDirectorSubsystem::PanelOn(const UObject* WorldCtx, FName Key, FName MusicId, float FadeSec)
{
    UWorld* W = WorldCtx ? WorldCtx->GetWorld() : nullptr;
    UMusicDirectorSubsystem* D = W ? W->GetSubsystem<UMusicDirectorSubsystem>() : nullptr;
    if (!D)
    {
        UE_LOG(LogTemp, Warning, TEXT("[MusicDir] 找不到導演，面板音樂 %s 直接播放（關閉時不會還原）"), *MusicId.ToString());
        if (UAudioSubsystem* A = UAudioSubsystem::Get(W)) A->PlayMusic(MusicId, FadeSec);
        return;
    }
    D->Panels.RemoveAll([Key](const FPanelMusic& P) { return P.Key == Key; });
    D->Panels.Add({ Key, MusicId });
    D->Evaluate(FadeSec);
}

void UMusicDirectorSubsystem::PanelOff(const UObject* WorldCtx, FName Key, float FadeSec)
{
    UWorld* W = WorldCtx ? WorldCtx->GetWorld() : nullptr;
    UMusicDirectorSubsystem* D = W ? W->GetSubsystem<UMusicDirectorSubsystem>() : nullptr;
    if (!D) return;
    const int32 Removed = D->Panels.RemoveAll([Key](const FPanelMusic& P) { return P.Key == Key; });
    if (Removed > 0) D->Evaluate(FadeSec);
}
