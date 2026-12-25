#pragma once
#include "CoreMinimal.h"
#include "StructureDef.h"
#include "WorldNoise.h"

// 結構規劃器（2026-12-25；docs/plan-biome-structure-generation.md P2-3、P2-4）。
// 純函數式：同一個 (定義表, 種子, 世界高度, 出生點, 區域) 永遠回同一份結果，任何 thread 都能呼叫（內部快取加鎖）。
// 流程（docs/設定-生物群系與地形.md §10-2）：
//   ① 硬條件篩選 → ② 間距抖動網格 → ③ 擲機率 → ④ 區域夾上下限（含出生點保證）→ ⑤ 跨類距離與占地不重疊（依優先序）。
// 區域＝1024×1024 格；單元＝間距（結構格）×128 格，每單元最多 1 座，中心在單元內側（四周留 1/4 空白）抖動。
class VOXELWORLD_API FStructurePlanner
{
public:
    static constexpr int32 CellSize   = (int32)(128.f * StructureScale::Linear);    // 1 結構格（放大前 128 格；2026-12-25 ×2＝256 格）
    static constexpr int32 RegionSize = (int32)(1024.f * StructureScale::Linear * StructureScale::BiomeMul);   // 1 區域＝16×16 結構格（Grain 16：結構 ×2、群系區域 ×2 → 4096 tile＝256 遊戲單位）
    static constexpr int32 MaxAttempts = 4;     // 與高優先結構衝突時，單元內重抖位置的次數

    struct FDiag { int32 Eligible = 0; int32 Rolled = 0; int32 Final = 0; };

    // Defs 會被複製並依 Priority 排序
    FStructurePlanner(const TArray<FStructureDef>& InDefs, int32 InSeed, int32 InWorldHeight, FIntPoint InSpawnXZ);

    static FIntPoint RegionOf(int32 WX, int32 WZ);

    // 這個區域的所有結構（所有定義）
    TArray<FStructurePlacement> PlanRegion(FIntPoint Region) const;
    // 這個區域某個定義（以排序後的索引）的結構
    TArray<FStructurePlacement> PlanRegionForDef(int32 DefIndex, FIntPoint Region, FDiag* OutDiag = nullptr) const;
    // 水平半徑內（含占地）所有結構
    TArray<FStructurePlacement> PlacementsNear(int32 WX, int32 WZ, int32 Radius) const;

    // 這個水平座標（加上 Margin 格）是否落在某座「地表層」結構的占地內（種樹等地表裝飾要避開）
    bool IsInsideSurfaceStructure(int32 WX, int32 WZ, int32 Margin = 0) const;

    const TArray<FStructureDef>& GetDefs() const { return Defs; }
    int32 FindDefIndex(FName Id) const;
    FIntPoint GetSpawn() const { return SpawnXZ; }
    int32 GetSeed() const { return Seed; }
    int32 GetWorldHeight() const { return WorldHeight; }

private:
    struct FCand
    {
        int32 UX = 0, UZ = 0;
        FIntVector Center = FIntVector::ZeroValue;
        int32 Radius = 0;
        uint32 Key = 0;
        bool bRolled = false;
        bool bForced = false;
    };
    struct FRegionResult
    {
        TArray<FStructurePlacement> Placements;
        FDiag Diag;
    };

    TArray<FStructureDef> Defs;
    int32 Seed = 0;
    int32 WorldHeight = WorldScale::DefaultWorldHeight;
    FIntPoint SpawnXZ = FIntPoint::ZeroValue;
    FWorldNoise Noise;

    mutable FCriticalSection Lock;
    mutable TMap<FIntVector, TSharedPtr<FRegionResult>> Cache;   // key＝(定義索引, 區域X, 區域Z)
    mutable TMap<int32, TSharedPtr<TOptional<FCand>>> GuaranteeCache;

    TSharedPtr<FRegionResult> GetResult(int32 DefIndex, FIntPoint Region) const;
    TSharedPtr<FRegionResult> Compute(int32 DefIndex, FIntPoint Region) const;
    bool PlaceUnit(int32 DefIndex, int32 UX, int32 UZ, bool bRelax, FCand& Out) const;
    bool Eligible(const FStructureDef& D, int32 CX, int32 CZ, int32 Radius, bool bRelax, int32& OutCenterY, float DepthFrac) const;
    TOptional<FCand> GetGuaranteed(int32 DefIndex) const;
    bool ConflictsWithHigher(int32 DefIndex, const FIntVector& C, int32 Radius, int32 HalfH) const;
    FName MakeStructureId(const FStructureDef& D, int32 UX, int32 UZ) const;
    static uint32 Hash(uint32 A, uint32 B, uint32 C, uint32 D, uint32 E);
    static int32 FloorDiv(int32 A, int32 B) { return A / B - (A % B != 0 && ((A ^ B) < 0) ? 1 : 0); }
};
