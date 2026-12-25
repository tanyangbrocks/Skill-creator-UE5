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
    FWorldNoise(int32 InSeed, int32 InWorldHeight);

    // 高度 noise 原始值（-1..1）
    float RawHeight(float WX, float WZ) const { return HN.GetNoise(WX, WZ); }
    // 自然地表 Y（Y 向下增大；與 ComputeChunkData 的 SurfaceY 同一個公式）
    int32 SurfaceY(int32 WX, int32 WZ) const;
    // 溫度、濕度（-1..1）；品種噪聲（-1..1，同一氣候下區分群系品種，例如橡木森林與櫻花木森林）
    float Temperature(float WX, float WZ) const { return TN.GetNoise(WX, WZ); }
    float Humidity(float WX, float WZ) const    { return HN2.GetNoise(WX, WZ); }
    float Variant(float WX, float WZ) const     { return VN.GetNoise(WX, WZ); }

    int32 GetSeed() const { return Seed; }
    int32 GetWorldHeight() const { return WorldHeight; }

private:
    FastNoiseLite HN, TN, HN2, VN;
    int32 Seed = 0;
    int32 WorldHeight = 64;
};
