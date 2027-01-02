#include "ADestructibleMeshActor.h"
#include "DiagLog.h"
#include "Components/StaticMeshComponent.h"
#include "FVoxelInjector.h"
#include "VoxParser.h"
#include "AVoxelWorldActor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/World.h"

ADestructibleMeshActor::ADestructibleMeshActor()
{
    VoxelizationMode = EVoxelizationMode::ForceMeshWithVoxel;

    DisplayMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DisplayMesh"));
    RootComponent = DisplayMesh;
    DisplayMesh->SetSimulatePhysics(false);
}

void ADestructibleMeshActor::BeginPlay()
{
    Super::BeginPlay();
}

bool ADestructibleMeshActor::LoadCells(TArray<FVoxelCell>& OutCells) const
{
    // 備用路徑：Editor 預建的 UVoxelAsset
    if (VoxelAssetDirect && VoxelAssetDirect->Cells.Num() > 0)
    {
        OutCells = VoxelAssetDirect->Cells;
        SC_EXIT(RuntimeExit, "ADestructibleMeshActor::LoadCells", "VoxelAssetDirect_VoxelAssetDirect_Cells_Num_0");
        return true;
    }

    // 主要路徑：查登記表
    if (const UVoxelAsset* Asset = UVoxelAssetRegistry::Find(VoxelAssetId))
    {
        OutCells = Asset->Cells;
        return OutCells.Num() > 0;
    }
    UE_LOG(LogTemp, Warning, TEXT("ADestructibleMeshActor: 登記表找不到體素資產 Id=%s"), *VoxelAssetId.ToString());
    return false;
}

void ADestructibleMeshActor::TriggerDestruction(EDestroyReason Reason, float Intensity,
                                                  FVector SlashDirection)
{
    TArray<FVoxelCell> Cells;
    if (!LoadCells(Cells))
    {
        SC_DIAG(DestructibleMeshActor, Warn, TEXT("ADestructibleMeshActor '%s': 無體素資料，直接銷毀"),
               *GetName());
        Destroy();
        SC_EXIT(RuntimeExit, "ADestructibleMeshActor::TriggerDestruction", "LoadCells_Cells");
        return;
    }

    if (DisplayMesh) DisplayMesh->SetVisibility(false);

    AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(GetWorld());
    if (!VW) { SC_EXIT(RuntimeExit, "ADestructibleMeshActor::TriggerDestruction", "VW"); Destroy(); return; }

    FTileWorld3D* World = VW->GetTileWorld();
    const int32   WorldH = VW->WorldHeight;

    FIntVector BoundsMin, BoundsMax;
    TArray<FIntVector> Placed;   // 只清這次實際寫入的格子，不掃包圍盒（否則會挖到周圍地形）
    FVoxelInjector::Inject(Cells, GetActorTransform(), World, WorldH, BoundsMin, BoundsMax, &Placed);

    UE_LOG(LogTemp, Log, TEXT("[VoxelDiag] %s Id=%s 格數=%d 實際寫入=%d Actor=%s 格=%s"),
           *GetName(), *VoxelAssetId.ToString(), Cells.Num(), Placed.Num(),
           *GetActorLocation().ToString(), *WorldScale::WorldToTile(GetActorLocation(), WorldH).ToString());
    VW->TriggerVoxelDestructionTiles(Placed, Reason, Intensity, SlashDirection);
    Destroy();
}
