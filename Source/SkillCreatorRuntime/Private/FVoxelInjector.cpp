#include "FVoxelInjector.h"
#include "DiagLog.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "GridPos.h"

// 座標約定（2027-01-03 修正，舊版把 WorldH 混進局部偏移，結果差一個世界高度）：
//   Cell 的 X／Y／Z 是 tile 軸的有號偏移，(0,0,0) ＝ 物件原點所在的 tile；Y 向下為正（同 tile 軸）。
//   局部偏移（cm，UE 軸）＝ (X, Z, -Y) × TileSizeCm，套 Actor 變換後再 WorldToTile。
//   OutPlaced 只收「這次實際寫入的格子」，毀壞時只清這些，不動周圍地形。
static void InjectCells(const TArray<FVoxelCell>& Cells,
                        const FTransform& WorldTransform,
                        FTileWorld3D* World, int32 WorldH,
                        FIntVector& OutBoundsMin, FIntVector& OutBoundsMax,
                        TArray<FIntVector>* OutPlaced)
{
    if (!World || Cells.Num() == 0) { SC_EXIT(RuntimeExit, "InjectCells", "World_Cells_Num_0"); return; }

    OutBoundsMin = FIntVector(INT32_MAX, INT32_MAX, INT32_MAX);
    OutBoundsMax = FIntVector(INT32_MIN, INT32_MIN, INT32_MIN);

    for (const FVoxelCell& Cell : Cells)
    {
        const float TileSize = WorldScale::TileSizeCm;
        const FVector LocalVoxelCm(
            Cell.X * TileSize,
            Cell.Z * TileSize,
            -static_cast<float>(Cell.Y) * TileSize
        );
        const FVector WorldCm = WorldTransform.TransformPosition(LocalVoxelCm);
        const FGridPos Tile   = WorldScale::WorldToTile(WorldCm, WorldH);

        if (World->GetTile(Tile.X, Tile.Y, Tile.Z) != EMaterialType::Air) continue;   // 只寫空格，不覆蓋地形
        World->SetTile(Tile.X, Tile.Y, Tile.Z, Cell.Material);
        if (OutPlaced) OutPlaced->Add(FIntVector(Tile.X, Tile.Y, Tile.Z));

        OutBoundsMin.X = FMath::Min(OutBoundsMin.X, Tile.X);
        OutBoundsMin.Y = FMath::Min(OutBoundsMin.Y, Tile.Y);
        OutBoundsMin.Z = FMath::Min(OutBoundsMin.Z, Tile.Z);
        OutBoundsMax.X = FMath::Max(OutBoundsMax.X, Tile.X);
        OutBoundsMax.Y = FMath::Max(OutBoundsMax.Y, Tile.Y);
        OutBoundsMax.Z = FMath::Max(OutBoundsMax.Z, Tile.Z);
    }
}

void FVoxelInjector::Inject(const TArray<FVoxelCell>& Cells,
                             const FTransform& WorldTransform,
                             FTileWorld3D* World, int32 WorldH,
                             FIntVector& OutBoundsMin, FIntVector& OutBoundsMax,
                             TArray<FIntVector>* OutPlaced)
{
    InjectCells(Cells, WorldTransform, World, WorldH, OutBoundsMin, OutBoundsMax, OutPlaced);
}

void FVoxelInjector::Inject(const UVoxelAsset* Asset,
                             const FTransform& WorldTransform,
                             FTileWorld3D* World, int32 WorldH,
                             FIntVector& OutBoundsMin, FIntVector& OutBoundsMax,
                             TArray<FIntVector>* OutPlaced)
{
    if (!Asset) { SC_EXIT(RuntimeExit, "FVoxelInjector::Inject", "Asset"); return; }
    InjectCells(Asset->Cells, WorldTransform, World, WorldH, OutBoundsMin, OutBoundsMax, OutPlaced);
}
