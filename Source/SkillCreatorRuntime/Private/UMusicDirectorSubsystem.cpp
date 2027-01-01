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
    constexpr float GStructureDebounceSec = 2.f;
}

FName UMusicDirectorSubsystem::MusicForStructure(FName StructureDefId)
{
    // 結構定義 Id（StructureRegistry）→ 音樂 Id。世界觀之後調整時改這張表，不動其他程式
    if (StructureDefId == FName("CityState")) return FName("Music.Village");
    return NAME_None;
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
    {
        const FName SM = MusicForStructure(StableStructure);
        if (!SM.IsNone()) return SM;
    }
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
        AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W);
        if (!VW) return;                 // 還沒進世界（標題／選單畫面）：不管
        if (!VW->IsTerrainReady()) return;   // 地形還沒載入完成：維持目前的選單音樂，載入完成後才換成當前地形的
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
    // 結構去彈跳：回報的結構穩定 2 秒才採用
    if (const UUndergroundSubsystem* U = GetWorld() ? GetWorld()->GetSubsystem<UUndergroundSubsystem>() : nullptr)
    {
        const FName Now = U->GetStructureDefId();
        if (Now != PendingStructure) { PendingStructure = Now; PendingStructureSec = 0.f; }
        if (LastApplied.IsNone()) StableStructure = Now;   // 剛進世界還沒起手播放：直接採用現況，不必等去彈跳（出生在城邦時第一首就是村莊曲）
        else PendingStructureSec += DeltaTime;
        if (PendingStructure != StableStructure && PendingStructureSec >= GStructureDebounceSec)
        {
            UE_LOG(LogTemp, Log, TEXT("[MusicDir] 所在結構 %s → %s"), *StableStructure.ToString(), *PendingStructure.ToString());
            StableStructure = PendingStructure;
        }
    }
    if (Accum < 0.5f) return;
    Accum = 0.f;
    if (Panels.Num() > 0) return;   // 面板開著：音樂由面板決定，世界音樂等面板關閉時再評估
    const FName Want = GetWorldMusicId();
    // 日夜、地下的切換用較長的交叉淡化
    Evaluate(!MusicForStructure(StableStructure).IsNone() || Want == GUnderground || LastApplied == GUnderground ? 2.5f : 4.f);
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
