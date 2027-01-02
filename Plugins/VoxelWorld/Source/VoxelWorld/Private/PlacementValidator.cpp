#include "PlacementValidator.h"
#include "DiagLog.h"
#include "TileWorld3D.h"
#include "PlacedObjectRegistry.h"

bool FPlacementValidator::CanPlace(const FTileWorld3D& World,
                                   const TArray<FIntVector>& Tiles,
                                   EMaterialType Material,
                                   const FPlacedObjectRegistry* Registry)
{
    if (Tiles.IsEmpty() || Material == EMaterialType::Air) { SC_EXIT(VoxelExit, "FPlacementValidator::CanPlace", "Tiles_IsEmpty_Material_EMaterialType_Air"); return false; }

    for (const FIntVector& T : Tiles)
    {
        // 在世界邊界內
        if (!World.InBounds(T.X, T.Y, T.Z)) { SC_EXIT(VoxelExit, "FPlacementValidator::CanPlace", "World_InBounds_T_X_T_Y_T_Z"); return false; }

        // 目標位置必須是 Air
        if (World.GetTile(T.X, T.Y, T.Z) != EMaterialType::Air) { SC_EXIT(VoxelExit, "FPlacementValidator::CanPlace", "World_GetTile_T_X_T_Y_T_Z_EMaterialType_Air"); return false; }

        // 不能與已登記的 PlacedUnit 重疊
        if (Registry && Registry->OccupiedByPlaced(T)) { SC_EXIT(VoxelExit, "FPlacementValidator::CanPlace", "Registry_Registry_OccupiedByPlaced_T"); return false; }
    }
    return true;
}
