#pragma once
#include "CoreMinimal.h"
#include "MaterialType.h"

class FWorldNoise;

// 群系定義（溫度/濕度定義範圍，地表/次表材質，樹木密度）
struct VOXELWORLD_API FBiomeDef
{
    FName          BiomeId;
    float          TempMin, TempMax;     // 溫度範圍 -1..1
    float          HumidMin, HumidMax;   // 濕度範圍 -1..1
    EMaterialType  SurfaceMat    = EMaterialType::Grass;
    EMaterialType  SubsurfaceMat = EMaterialType::Dirt_Dry;
    float          TreeDensityMult = 1.0f;  // 乘上基礎 20% 種樹機率
    // 2026-12-25（docs/plan-biome-structure-generation.md P1-3）
    float          VariantMin = -1.f, VariantMax = 1.01f;   // 品種噪聲範圍（同氣候下區分群系品種，例如橡木森林／櫻花木森林）
    EMaterialType  TrunkMat = EMaterialType::Wood;          // 樹幹材質
    EMaterialType  LeafMat  = EMaterialType::Leaves;        // 樹葉材質
    const TCHAR*   DisplayName = TEXT("");                  // 顯示名稱（之後走資料，可翻譯）
};

// 純靜態登錄表（thread-safe 讀取：Initialize() 在世界初始化完成，此後只有 Query()）
// 新增群系 SOP：在 BiomeRegistry.cpp 的 Initialize() 加一行 Biomes.Add({...}) → Live Coding Build
class VOXELWORLD_API FBiomeRegistry
{
public:
    static void Initialize();
    static const FBiomeDef& Query(float Temperature, float Humidity, float Variant = 0.f);
    static const FBiomeDef& GetDefault();  // 青綠草原（Plain）fallback
    static const TArray<FBiomeDef>& GetAll() { return Biomes; }
    // 海洋群系（不看氣候，由 FWorldNoise::WaterDepth ≥ 4 決定；不在 Query 的比對表裡）
    static const FBiomeDef& GetOcean();
    // 這個欄的群系：先看是不是海洋，否則依氣候 Query。地形生成、種樹、結構規劃都用它。
    static const FBiomeDef& QueryAt(const FWorldNoise& Noise, int32 WX, int32 WZ);

private:
    static TArray<FBiomeDef> Biomes;
    static FBiomeDef OceanBiome;
    static bool bInitialized;
};
