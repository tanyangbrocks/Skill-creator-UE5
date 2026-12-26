#pragma once
#include "CoreMinimal.h"

THIRD_PARTY_INCLUDES_START
#include "FastNoiseLite.h"
THIRD_PARTY_INCLUDES_END

// 世界的共用 noise（2026-12-25；docs/plan-biome-structure-generation.md P1-1）。
// 以前高度 noise 在 GetHeightAt() 與 ComputeChunkData() 各寫一份、群系 noise 在 ComputeChunkData() 與
// PlantTreesForChunk() 各寫一份，漏同步就出過 bug；現在全部走這裡，只有一份參數。
// 純資料、建構後唯讀：任何 thread 都可以各自建一個（建構很便宜），或共用一個 const 實例。
class VOXELWORLD_API FWorldNoise
{
public:
    FWorldNoise(int32 InSeed, int32 InWorldHeight, FIntPoint InSpawnXZ = FIntPoint(0, 0));
    void SetSpawn(FIntPoint InSpawnXZ) { SpawnXZ = InSpawnXZ; }

    // 高度 noise 原始值（-1..1）
    float RawHeight(float WX, float WZ) const { return HN.GetNoise(WX, WZ); }
    // 自然地表 Y（Y 向下增大；與 ComputeChunkData 的 SurfaceY 同一個公式）
    int32 SurfaceY(int32 WX, int32 WZ) const;
    // 溫度、濕度（-1..1）；品種噪聲（-1..1，同一氣候下區分群系品種，例如橡木森林與櫻花木森林）
    float Temperature(float WX, float WZ) const { return TN.GetNoise(WX, WZ); }
    float Humidity(float WX, float WZ) const    { return HN2.GetNoise(WX, WZ); }
    float Variant(float WX, float WZ) const     { return VN.GetNoise(WX, WZ); }

    // ── 海洋（熱帶海洋；2026-12-25，docs/plan-biome-structure-generation.md P4-6）──
    // 海洋區是「低頻噪聲 ＋ 溫度夠高」的區域；區內地表整體下沉，低於海平面的部分灌滿靜水。出生點 512 格內沒有海，512～1024 格漸入。
    int32 SeaLevelY() const { return (int32)(WorldHeight * 0.42f); }
    float OceanFactor(int32 WX, int32 WZ) const;            // 0～1（含出生點淡出）；0＝陸地
    int32 SeabedY(int32 WX, int32 WZ) const;                // 有海洋下沉後的地表（海床）Y；陸地＝SurfaceY
    int32 WaterDepth(int32 WX, int32 WZ) const;             // 水深（格）；< 4 視為陸地回 0

    // ── 浮空碎島（2026-12-25）──
    bool  IsSkyZone(int32 WX, int32 WZ) const;              // 這個欄在浮空碎島群範圍內
    float IslandRaw(int32 WX, int32 WZ) const { return IM.GetNoise((float)WX, (float)WZ); }
    bool  IsIsland(int32 WX, int32 WZ, float Threshold = 0.35f) const { return IsSkyZone(WX, WZ) && IslandRaw(WX, WZ) > Threshold; }
    int32 IslandTopY() const { return (int32)(WorldHeight * 0.12f); }
    int32 IslandBottomY(int32 WX, int32 WZ) const;          // 沒有島回 -1

    int32 GetSeed() const { return Seed; }
    int32 GetWorldHeight() const { return WorldHeight; }

private:
    FastNoiseLite HN, TN, HN2, VN, ON, SK, IM;
    FIntPoint SpawnXZ = FIntPoint(0, 0);
    int32 Seed = 0;
    int32 WorldHeight = 64;
};
