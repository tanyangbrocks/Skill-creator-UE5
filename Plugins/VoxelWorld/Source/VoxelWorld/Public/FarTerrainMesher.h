#pragma once
#include "CoreMinimal.h"
#include "RealtimeMeshSimple.h"
#include "SurfaceWaterPool.h"
#include "Misc/ScopeLock.h"

class FStructurePlanner;
class FStructureStateTable;
struct FStructurePlacement;

// 結構的遠景形狀：每個遠景格（世界座標中心）的最高實體 tile Y 與材質。
struct FFarStructCell { int32 Top = 0; uint8 Mat = 0; };
struct FFarStructShape
{
    TMap<uint64, FFarStructCell> Cells;
    static uint64 Key(int32 WX, int32 WZ) { return ((uint64)(uint32)WX << 32) | (uint32)WZ; }
};

// 結構精確快取（B）：背景用真正的 chunk 生成算出，記憶體＋磁碟（Saved/FarCache）。thread-safe。
class VOXELWORLD_API FFarStructCache
{
public:
    TSharedPtr<const FFarStructShape> Find(FName StructureId) const;
    void Add(FName StructureId, TSharedPtr<const FFarStructShape> Shape);
    int32 Num() const;
    // 先讀磁碟快取；沒有就用 ComputeChunkData 生成涵蓋結構範圍的所有 chunk，取每個遠景格的最高實體格，並存檔。
    static TSharedPtr<FFarStructShape> GenerateExact(const FStructurePlacement& P, int32 Seed, int32 WorldHeight, int32 StepTiles,
        const TArray<FSurfaceWaterPool::FPoolDesc>& Pools, const FStructurePlanner* Planner, const FStructureStateTable* States,
        double* OutChunkMs = nullptr, int32* OutChunks = nullptr);
private:
    static FString DiskPath(int32 Seed, const FStructurePlacement& P);
    static bool LoadFromDisk(int32 Seed, const FStructurePlacement& P, FFarStructShape& Out);
    static void SaveToDisk(int32 Seed, const FStructurePlacement& P, const FFarStructShape& Shape);
    mutable FCriticalSection Mutex;
    TMap<FName, TSharedPtr<const FFarStructShape>> Map;
};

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
                                                           const FStructurePlanner* Planner = nullptr,
                                                           const FFarStructCache* StructCache = nullptr);
};
