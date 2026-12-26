#pragma once
#include "CoreMinimal.h"
#include "RealtimeMeshSimple.h"

class FStructurePlanner;

// 遠圈地形（Distant Horizons 類做法，docs/plan-lod-terrain.md 階段 3）。
// 不讀任何 tile 資料：直接用共用噪聲 FWorldNoise 算每格的地表高度與群系地表材質，輸出階梯狀地表方塊。
// 純函數、可在任何執行緒呼叫（內部自己建 FWorldNoise；群系表要先 FBiomeRegistry::Initialize()）。
struct FFarPatchStats
{
    int32 Cells = 0;
    int32 Triangles = 0;
};

class VOXELWORLD_API FFarTerrainMesher
{
public:
    // 範圍：世界 tile X∈[PX*PatchTiles, (PX+1)*PatchTiles)、Z 同理。每 StepTiles 個 tile 一格。
    // DropTiles：整體往下沉幾個 tile，避免與中圈網格在重疊處共面閃爍。
    static RealtimeMesh::FRealtimeMeshStreamSet BuildPatch(int32 Seed, int32 WorldHeight, int32 PX, int32 PZ,
                                                           int32 PatchTiles, int32 StepTiles, int32 DropTiles,
                                                           FFarPatchStats* OutStats = nullptr,
                                                           const FStructurePlanner* Planner = nullptr);
};
