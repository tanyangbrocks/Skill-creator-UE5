#include "UMusicDirectorSubsystem.h"
#include "UAudioSubsystem.h"
#include "UGameClockSubsystem.h"
#include "UUndergroundSubsystem.h"
#include "AVoxelWorldActor.h"
#include "WorldNoise.h"
#include "MapGenerator3D.h"
#include "StructurePlanner.h"
#include "WorldScale.h"
#include "UCombatantRegistrySubsystem.h"
#include "ICombatant.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "DiagLog.h"

namespace
{
    const FName GDay(TEXT("Music.Grassland.Day"));
    const FName GNight(TEXT("Music.Grassland.Night"));
    const FName GUnderground(TEXT("Music.Underground"));
    const FName GSeasideNight(TEXT("Music.SeasideNight"));
    const FName GSeasideDay(TEXT("Music.SeasideDay"));
    constexpr float GSeaRadiusUnits = 15.f;   // 靠海判定半徑（遊戲單位＝公尺）：周圍 8 個方向這個距離內有海就算海邊
    constexpr float GStructureDebounceSec = 2.f;
}

FName UMusicDirectorSubsystem::MusicForStructure(FName StructureDefId)
{
    // 結構定義 Id（StructureRegistry）→ 音樂 Id。世界觀之後調整時改這張表，不動其他程式
    if (StructureDefId == FName("CityState")) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::MusicForStructure", false, "StructureDefId_FName_CityState", TEXT("")); return FName("Music.Village"); }
    return NAME_None;
}

UMusicDirectorSubsystem::UMusicDirectorSubsystem() = default;
UMusicDirectorSubsystem::~UMusicDirectorSubsystem() = default;
void UMusicDirectorSubsystem::Deinitialize() { Noise.Reset(); Super::Deinitialize(); }

bool UMusicDirectorSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* W = Cast<UWorld>(Outer);
    return W && W->IsGameWorld();
}

FName UMusicDirectorSubsystem::GetWorldMusicId() const
{
    UWorld* W = GetWorld();
    if (!W) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::GetWorldMusicId", false, "W", TEXT("")); return GDay; }
    {
        const FName SM = MusicForStructure(StableStructure);
        if (!SM.IsNone()) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::GetWorldMusicId", false, "SM_IsNone", TEXT("")); return SM; }
    }
    if (const UUndergroundSubsystem* U = W->GetSubsystem<UUndergroundSubsystem>())
        if (U->IsUnderground()) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::GetWorldMusicId", false, "U_IsUnderground", TEXT("")); return GUnderground; }
    if (UGameInstance* GI = W->GetGameInstance())
        if (const UGameClockSubsystem* Clock = GI->GetSubsystem<UGameClockSubsystem>())
            if (!Clock->IsDay()) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::GetWorldMusicId", false, "Clock_IsDay", TEXT("")); return bNearSeaStable ? GSeasideNight : GNight; }
    return bNearSeaStable ? GSeasideDay : GDay;
}

// 玩家是否在海邊：以玩家所在格為中心，本人＋8 個方向（半徑 GSeaRadiusUnits 公尺）任一點有水深就算。FWorldNoise 與 UUndergroundSubsystem 同一套建法（種子、世界高度、出生點）
bool UMusicDirectorSubsystem::SampleNearSea()
{
    UWorld* W = GetWorld();
    AVoxelWorldActor* V = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
    APawn* P = W ? UGameplayStatics::GetPlayerPawn(W, 0) : nullptr;
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    ICombatant* C = (Reg && P) ? Reg->FindByActor(P) : nullptr;
    if (!V || !C) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::SampleNearSea", false, "V_C", TEXT("")); return false; }
    if (!Noise)
    {
        const FStructurePlanner* Planner = V->GetMapGenerator().GetStructurePlanner();
        Noise = MakeUnique<FWorldNoise>(V->WorldSeed, V->WorldHeight, Planner ? Planner->GetSpawn() : FIntPoint(0, 0));
    }
    const FGridPos G = C->GetPosition();
    const int32 R = FMath::RoundToInt(WorldScale::Units(GSeaRadiusUnits));
    const int32 Off[9][2] = { {0,0}, {R,0}, {-R,0}, {0,R}, {0,-R}, {R,R}, {R,-R}, {-R,R}, {-R,-R} };
    for (const auto& O : Off)
        if (Noise->WaterDepth(G.X + O[0], G.Z + O[1]) > 0) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::SampleNearSea", false, "Noise_WaterDepth_G_X_O_0_G_Z_O_1_0", TEXT("")); return true; }
    return false;
}

void UMusicDirectorSubsystem::Evaluate(float FadeSec)
{
    UWorld* W = GetWorld();
    UAudioSubsystem* Audio = W ? UAudioSubsystem::Get(W) : nullptr;
    if (!Audio) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::Evaluate", false, "Audio", TEXT("")); return; }

    FName Want;
    if (Panels.Num() > 0) Want = Panels.Last().Id;
    else
    {
        AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W);
        if (!VW) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::Evaluate", false, "VW", TEXT("")); return; }
        if (!VW->IsTerrainReady()) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::Evaluate", false, "VW_IsTerrainReady", TEXT("")); return; }
        Want = GetWorldMusicId();
    }
    if (Want == LastApplied) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::Evaluate", false, "Want_LastApplied", TEXT("")); return; }
    const FName Prev = LastApplied;
    LastApplied = Want;
    if (Audio->GetCurrentMusicId() == Want)
    {
        SC_DIAG(MusicDir, Info, TEXT("該播 %s，已在播放（前次=%s）"), *Want.ToString(), *Prev.ToString());
        return;
    }
    SC_DIAG(MusicDir, Info, TEXT("切換 %s → %s（面板數=%d 目前播放=%s 淡入=%.1fs）"), *Prev.ToString(), *Want.ToString(), Panels.Num(), *Audio->GetCurrentMusicId().ToString(), FadeSec);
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
            SC_DIAG(MusicDir, Info, TEXT("所在結構 %s → %s"), *StableStructure.ToString(), *PendingStructure.ToString());
            StableStructure = PendingStructure;
        }
    }
    // 海邊去彈跳（每 0.5 秒取樣一次，穩定 2 秒才採用；剛進世界直接採用現況）
    SeaSampleTimer += DeltaTime;
    if (SeaSampleTimer >= 0.5f)
    {
        SeaSampleTimer = 0.f;
        const bool Now = SampleNearSea();
        if (Now != bNearSeaPending) { bNearSeaPending = Now; PendingSeaSec = 0.f; }
        else PendingSeaSec += 0.5f;
        if (LastApplied.IsNone()) bNearSeaStable = Now;
        else if (bNearSeaPending != bNearSeaStable && PendingSeaSec >= GStructureDebounceSec)
        {
            SC_DIAG(MusicDir, Info, TEXT("靠海 %d → %d"), bNearSeaStable ? 1 : 0, bNearSeaPending ? 1 : 0);
            bNearSeaStable = bNearSeaPending;
        }
    }
    if (Accum < 0.5f) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::Tick", false, "Accum_0_5f", TEXT("")); return; }
    Accum = 0.f;
    if (Panels.Num() > 0) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::Tick", false, "Panels_Num_0", TEXT("")); return; }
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
        SC_DIAG(MusicDir, Warn, TEXT("找不到導演，面板音樂 %s 直接播放（關閉時不會還原）"), *MusicId.ToString());
        if (UAudioSubsystem* A = UAudioSubsystem::Get(W)) A->PlayMusic(MusicId, FadeSec);
        SC_EXIT(AudioExit, "UMusicDirectorSubsystem::PanelOn", "D");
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
    if (!D) { SC_DECISION_CHANGE(AudioExit, "UMusicDirectorSubsystem::PanelOff", false, "D", TEXT("")); return; }
    const int32 Removed = D->Panels.RemoveAll([Key](const FPanelMusic& P) { return P.Key == Key; });
    if (Removed > 0) D->Evaluate(FadeSec);
}
