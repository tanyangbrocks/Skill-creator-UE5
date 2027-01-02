#include "BiomeRegistry.h"
#include "DiagLog.h"
#include "WorldNoise.h"

TArray<FBiomeDef> FBiomeRegistry::Biomes;
bool FBiomeRegistry::bInitialized = false;
FBiomeDef FBiomeRegistry::OceanBiome;

// ============================================================
// BIO-1：初始群系表（5 種）
// 新增群系 SOP：
//   1. 在此函式加一行 Biomes.Add({...}) 並調整 Temp/Humid 範圍
//   2. Build（.cpp 改，可 Live Coding）
// ============================================================

void FBiomeRegistry::Initialize()
{
    if (bInitialized) { SC_EXIT(VoxelExit, "FBiomeRegistry::Initialize", "bInitialized"); return; }
    bInitialized = true;
    Biomes.Empty();

    using M = EMaterialType;
    // 熱帶海洋：不看氣候（FWorldNoise::WaterDepth 決定）；海床沙、次表砂岩，沒有樹
    OceanBiome = FBiomeDef{ "Ocean", -1.f, 1.01f, -1.f, 1.01f, M::Sand, M::Sandstone, 0.f, -1.f, 1.01f, M::Wood, M::Leaves, TEXT("熱帶海洋") };
    // 欄位：Id, 溫度範圍, 濕度範圍, 地表, 次表, 樹木密度, [品種噪聲範圍, 樹幹材質, 樹葉材質, 顯示名稱]
    // 第一個符合的生效；範圍上限用 1.01 以涵蓋噪聲最大值 1.0。設計見 docs/設定-生物群系與地形.md §二。
    // 只列「純氣候」群系；尖鋒山地（高度振幅）、海洋、浮空碎島、地下群系不看氣候，另案（計畫 P6）。

    // 平坦雪原（原「凍原」）：低溫；地表圓石上方由生成器鋪積雪 1～3 格，次表永凍土
    Biomes.Add({ "SnowField", -1.0f, -0.2f, -1.0f, 1.01f, M::Stone_Cobble, M::Permafrost, 0.1f,
                 -1.f, 1.01f, M::Wood, M::Leaves, TEXT("平坦雪原") });

    // 灰燼高地（原「高地」）：火山外圍，灰燼地表
    Biomes.Add({ "AshHighland", -0.2f, 0.1f, 0.15f, 0.6f, M::Ash, M::Stone_Cobble, 0.2f,
                 -1.f, 1.01f, M::Wood, M::Leaves, TEXT("灰燼高地") });

    // 黃土沙漠：高溫低濕；地表沙、次表砂岩
    Biomes.Add({ "Desert", 0.45f, 1.01f, -1.0f, 0.35f, M::Sand, M::Sandstone, 0.05f,
                 -1.f, 1.01f, M::Wood, M::Leaves, TEXT("黃土沙漠") });

    // 紅土惡地：高溫、濕度在沙漠與沼澤之間；紅土
    Biomes.Add({ "Badlands", 0.45f, 1.01f, 0.35f, 0.55f, M::Red_Clay, M::Red_Clay, 0.05f,
                 -1.f, 1.01f, M::Wood, M::Leaves, TEXT("紅土惡地") });

    // 漿果叢林：高溫高濕，樹木 ×2.0（要在沼澤之前）
    Biomes.Add({ "Jungle", 0.5f, 1.01f, 0.55f, 1.01f, M::Grass, M::Dirt_Dry, 2.0f,
                 -1.f, 1.01f, M::Wood, M::Leaves, TEXT("漿果叢林") });

    // 沼澤濕地：中溫高濕；地表由生成器混入泥與苔蘚
    Biomes.Add({ "Swamp", 0.1f, 0.5f, 0.55f, 1.01f, M::Grass, M::Dirt_Dry, 0.6f,
                 -1.f, 1.01f, M::Wood, M::Leaves, TEXT("沼澤濕地") });

    // 蒼莽草原：偏冷偏乾的開闊草地，幾乎沒樹
    Biomes.Add({ "Steppe", -0.2f, 0.4f, -1.0f, -0.1f, M::Grass, M::Dirt_Dry, 0.1f,
                 -1.f, 1.01f, M::Wood, M::Leaves, TEXT("蒼莽草原") });

    // 櫻花木森林：與橡木森林同氣候，品種噪聲 ≥ 0.2 的成塊區域（粉色樹）
    Biomes.Add({ "CherryForest", 0.2f, 0.5f, 0.3f, 0.55f, M::Grass, M::Dirt_Dry, 1.2f,
                 0.2f, 1.01f, M::Wood_Cherry, M::Leaves_Cherry, TEXT("櫻花木森林") });

    // 橡木森林：溫和偏濕，樹木 ×1.5
    Biomes.Add({ "OakForest", 0.0f, 0.5f, 0.3f, 0.55f, M::Grass, M::Dirt_Dry, 1.5f,
                 -1.f, 1.01f, M::Wood, M::Leaves, TEXT("橡木森林") });

    // 青綠草原：最後的後備，覆蓋其餘所有未匹配區域；樹木 ×0.3（零星橡木）
    Biomes.Add({ "Plain", -1.0f, 1.01f, -1.0f, 1.01f, M::Grass, M::Dirt_Dry, 0.3f,
                 -1.f, 1.01f, M::Wood, M::Leaves, TEXT("青綠草原") });
}

// 查詢（const，thread-safe，無鎖）：遍歷找第一個 Temp/Humid 範圍都符合的群系
const FBiomeDef& FBiomeRegistry::Query(float T, float H, float V)
{
    for (const FBiomeDef& B : Biomes)
        if (T >= B.TempMin && T < B.TempMax && H >= B.HumidMin && H < B.HumidMax && V >= B.VariantMin && V < B.VariantMax)
            { SC_EXIT(VoxelExit, "FBiomeRegistry::Query", "T_B_TempMin_T_B_TempMax_H_B_HumidMin_H_B_HumidMax_V_B_Va"); return B; }
    return GetDefault();
}

const FBiomeDef& FBiomeRegistry::GetDefault()
{
    check(!Biomes.IsEmpty());
    return Biomes.Last();  // Plain（最後一個，全範圍 fallback）
}

const FBiomeDef& FBiomeRegistry::GetOcean() { return OceanBiome; }

const FBiomeDef& FBiomeRegistry::QueryAt(const FWorldNoise& Noise, int32 WX, int32 WZ)
{
    if (Noise.WaterDepth(WX, WZ) > 0) { SC_EXIT(VoxelExit, "FBiomeRegistry::QueryAt", "Noise_WaterDepth_WX_WZ_0"); return OceanBiome; }
    const float X = (float)WX, Z = (float)WZ;
    return Query(Noise.Temperature(X, Z), Noise.Humidity(X, Z), Noise.Variant(X, Z));
}
