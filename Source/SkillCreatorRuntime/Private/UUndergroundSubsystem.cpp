#include "UUndergroundSubsystem.h"
#include "DiagLog.h"
#include "UCombatantRegistrySubsystem.h"
#include "ICombatant.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldNoise.h"
#include "MapGenerator3D.h"
#include "StructurePlanner.h"
#include "WorldScale.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogUnderground, Log, All);

bool UUndergroundSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* W = Cast<UWorld>(Outer);
    return W && W->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UUndergroundSubsystem::Deinitialize() { Noise.Reset(); Super::Deinitialize(); }

AVoxelWorldActor* UUndergroundSubsystem::Voxel()
{
    if (!VoxelCache.IsValid()) { VoxelCache = AVoxelWorldActor::FindInWorld(GetWorld()); Noise.Reset(); }
    return VoxelCache.Get();
}

bool UUndergroundSubsystem::GetPlayerTile(FIntVector& Out) const
{
    UWorld* W = GetWorld();
    APawn* P = W ? UGameplayStatics::GetPlayerPawn(W, 0) : nullptr;
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    ICombatant* C = (Reg && P) ? Reg->FindByActor(P) : nullptr;
    if (!C) { SC_EXIT(RuntimeExit, "UUndergroundSubsystem::GetPlayerTile", "C"); return false; }
    const FGridPos G = C->GetPosition();
    Out = FIntVector(G.X, G.Y, G.Z);
    return true;
}

UUndergroundSubsystem::UUndergroundSubsystem() = default;
UUndergroundSubsystem::~UUndergroundSubsystem() = default;

FName UUndergroundSubsystem::IdOf(int32 BandIdx) const
{
    return (BandIdx >= 0 && BandIdx < int32(Table.Bands.size())) ? FName(UTF8_TO_TCHAR(Table.Bands[size_t(BandIdx)].Id.c_str())) : FName(TEXT("surface"));
}
FName UUndergroundSubsystem::GetBandId() const { return IdOf(Tracker.GetBand()); }
FString UUndergroundSubsystem::GetBandName() const
{
    const int32 B = Tracker.GetBand();
    return (B >= 0 && B < int32(Table.Bands.size())) ? FString(UTF8_TO_TCHAR(Table.Bands[size_t(B)].Name.c_str())) : FString(TEXT("地表"));
}
bool UUndergroundSubsystem::BandHasTag(FName Tag) const
{
    const int32 B = Tracker.GetBand();
    return (B >= 0 && B < int32(Table.Bands.size())) && Table.Bands[size_t(B)].HasTag(std::string(TCHAR_TO_UTF8(*Tag.ToString())));
}
void UUndergroundSubsystem::GetTransition(FName& OutFrom, FName& OutTo, float& OutAlpha) const
{
    OutFrom = IdOf(Tracker.GetPrevBand()); OutTo = IdOf(Tracker.GetBand()); OutAlpha = Tracker.GetTransitionAlpha();
}

// 量測（約 4 Hz）：身體中心 Y、自然地表 Y（噪聲算的，不受挖掘與結構影響）、頭頂有沒有遮蔽、所在結構
void UUndergroundSubsystem::Sample(const FIntVector& PT)
{
    AVoxelWorldActor* V = Voxel();
    FTileWorld3D* TW = V ? V->GetTileWorld() : nullptr;
    if (!V || !TW) { SC_EXIT(RuntimeExit, "UUndergroundSubsystem::Sample", "V_TW"); return; }
    const FStructurePlanner* Planner = V->GetMapGenerator().GetStructurePlanner();
    if (!Noise)
    {
        Noise = MakeUnique<FWorldNoise>(V->WorldSeed, V->WorldHeight);
        if (Planner) Noise->SetSpawn(Planner->GetSpawn());
    }
    Depth::FReading R;
    R.BodyY = float(PT.Y) - float(WorldScale::PlayerH) * 0.5f;   // Y 向下增大：腳在 PT.Y，身體中心在上方半個身高
    R.WorldHeight = float(V->WorldHeight);
    R.SurfaceY = float(Noise->SurfaceY(PT.X, PT.Z));
    R.UnitTiles = float(WorldScale::GrainCurrent);
    R.bSkyExposed = TW->IsSkyExposed(PT.X, FMath::Max(0, PT.Y - WorldScale::PlayerH), PT.Z);
    LastReading = R;
    LastDepthUnits = Depth::DepthUnits(R);
    LastFraction = Depth::Fraction(R);
    // 所在結構：水平在占地半徑內、垂直在半高內
    FName Found = NAME_None;
    if (Planner)
        for (const FStructurePlacement& P : Planner->PlacementsNear(PT.X, PT.Z, 0))
        {
            const double DX = double(PT.X - P.Center.X), DZ = double(PT.Z - P.Center.Z);
            if (DX * DX + DZ * DZ <= double(P.Radius) * double(P.Radius) && FMath::Abs(PT.Y - P.Center.Y) <= P.HalfHeight) { SC_EXIT(RuntimeExit, "UUndergroundSubsystem::Sample", "DX_DX_DZ_DZ_double_P_Radius_double_P_Radius_FMath_Abs_PT"); Found = P.DefId; break; }
        }
    if (Found != CurrentStructure) { const FName Old = CurrentStructure; CurrentStructure = Found; OnStructureChanged.Broadcast(Found, Old); }
}

void UUndergroundSubsystem::Tick(float Dt)
{
    Super::Tick(Dt);
    FIntVector PT;
    if (!GetPlayerTile(PT)) { SC_EXIT(RuntimeExit, "UUndergroundSubsystem::Tick", "GetPlayerTile_PT"); return; }
    SampleTimer -= Dt;
    if (SampleTimer <= 0.f) { SampleTimer = 0.25f; Sample(PT); }
    if (LastReading.WorldHeight <= 1.f) { SC_EXIT(RuntimeExit, "UUndergroundSubsystem::Tick", "LastReading_WorldHeight_1_f"); return; }
    const int32 OldBand = Tracker.GetBand();
    Tracker.Update(Table, LastReading, GetWorld()->GetTimeSeconds());   // 每幀推進：去彈跳與轉場進度才平滑；量測值沿用最近一次
    if (Tracker.ChangedUnderground()) { OnUndergroundChanged.Broadcast(Tracker.IsUnderground()); UE_LOG(LogUnderground, Log, TEXT("[Depth] %s地下"), Tracker.IsUnderground() ? TEXT("進入") : TEXT("離開")); }
    if (Tracker.ChangedBand()) { OnBandChanged.Broadcast(GetBandId(), IdOf(OldBand)); UE_LOG(LogUnderground, Log, TEXT("[Depth] 換層：%s → %s（深 %.1f 格、比例 %.2f）"), *IdOf(OldBand).ToString(), *GetBandId().ToString(), LastDepthUnits, LastFraction); }
}

static FAutoConsoleCommandWithWorldAndArgs GDepthDumpCmd(TEXT("Depth.Dump"), TEXT("列出目前地下深度帶、深度、結構與各層範圍"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
    {
        const UUndergroundSubsystem* S = W ? W->GetSubsystem<UUndergroundSubsystem>() : nullptr;
        if (!S) { SC_EXIT(RuntimeExit, "UUndergroundSubsystem::Tick", "S"); UE_LOG(LogUnderground, Log, TEXT("[Depth] 沒有地下子系統")); return; }
        FName From, To; float A = 0.f; S->GetTransition(From, To, A);
        UE_LOG(LogUnderground, Log, TEXT("[Depth] 層：%s（%s）｜在地下：%d｜深 %.1f 格｜比例 %.2f｜頭頂遮蔽：%d｜地下混合 %.2f｜轉場 %s→%s %.2f｜所在結構：%s"),
            *S->GetBandId().ToString(), *S->GetBandName(), S->IsUnderground() ? 1 : 0, S->GetDepthUnits(), S->GetFraction(), S->IsSkyExposed() ? 0 : 1, S->GetUndergroundBlend(), *From.ToString(), *To.ToString(), A, *S->GetStructureDefId().ToString());
        for (const Depth::FBandDef& B : S->GetTable().Bands)
            UE_LOG(LogUnderground, Log, TEXT("[Depth]   %s（%s） %.0f%%～%.0f%% 優先序 %d"), UTF8_TO_TCHAR(B.Id.c_str()), UTF8_TO_TCHAR(B.Name.c_str()), B.Min01 * 100.f, FMath::Min(1.f, B.Max01) * 100.f, B.Priority);
    }));
