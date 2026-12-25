// 群系與共用 noise 測試（2026-12-25；docs/plan-biome-structure-generation.md P1-5）
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "BiomeRegistry.h"
#include "WorldNoise.h"
#include "MapGenerator3D.h"
#include "StructureRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBiomeCoverageTest, "VoxelWorld.Biome.Coverage",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FBiomeCoverageTest::RunTest(const FString&)
{
    FBiomeRegistry::Initialize();
    const TArray<FBiomeDef>& All = FBiomeRegistry::GetAll();
    TestTrue(TEXT("群系表有 10 個"), All.Num() == 10);

    TSet<FName> Ids;
    for (const FBiomeDef& B : All)
    {
        TestFalse(TEXT("群系 Id 不重複"), Ids.Contains(B.BiomeId));
        Ids.Add(B.BiomeId);
    }

    // 溫度、濕度、品種噪聲整個 [-1,1] 網格：每一點都要查得到群系，且該群系的範圍確實包含此點（後備除外）
    for (float T = -1.f; T <= 1.f; T += 0.05f)
    for (float H = -1.f; H <= 1.f; H += 0.05f)
    for (float V = -1.f; V <= 1.f; V += 0.25f)
    {
        const FBiomeDef& B = FBiomeRegistry::Query(T, H, V);
        const bool bFallback = (&B == &FBiomeRegistry::GetDefault());
        if (!bFallback)
        {
            TestTrue(TEXT("查到的群系範圍包含該點"),
                T >= B.TempMin && T < B.TempMax && H >= B.HumidMin && H < B.HumidMax && V >= B.VariantMin && V < B.VariantMax);
        }
    }

    // 幾個代表點
    TestTrue(TEXT("低溫＝雪原"), FBiomeRegistry::Query(-0.6f, 0.f, 0.f).BiomeId == FName("SnowField"));
    TestTrue(TEXT("高溫低濕＝沙漠"), FBiomeRegistry::Query(0.8f, -0.5f, 0.f).BiomeId == FName("Desert"));
    TestTrue(TEXT("高溫中濕＝惡地"), FBiomeRegistry::Query(0.8f, 0.45f, 0.f).BiomeId == FName("Badlands"));
    TestTrue(TEXT("高溫高濕＝叢林"), FBiomeRegistry::Query(0.8f, 0.8f, 0.f).BiomeId == FName("Jungle"));
    TestTrue(TEXT("中溫高濕＝沼澤"), FBiomeRegistry::Query(0.3f, 0.8f, 0.f).BiomeId == FName("Swamp"));
    TestTrue(TEXT("森林氣候品種高＝櫻花木"), FBiomeRegistry::Query(0.3f, 0.4f, 0.5f).BiomeId == FName("CherryForest"));
    TestTrue(TEXT("森林氣候品種低＝橡木"), FBiomeRegistry::Query(0.3f, 0.4f, -0.5f).BiomeId == FName("OakForest"));
    TestTrue(TEXT("櫻花木森林用櫻花木"), FBiomeRegistry::Query(0.3f, 0.4f, 0.5f).TrunkMat == EMaterialType::Wood_Cherry);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldNoiseTest, "VoxelWorld.WorldNoise.HeightConsistent",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FWorldNoiseTest::RunTest(const FString&)
{
    // 生成器的 GetHeightAt 與 FWorldNoise::SurfaceY 必須一致（以前兩份參數漏同步出過 bug）；同種子同座標永遠同值
    FMapGenerator3D Gen;
    Gen.InitTerrainParams(0, WorldScale::DefaultWorldHeight, 0, 4242);
    const FWorldNoise N(4242, WorldScale::DefaultWorldHeight);
    for (int32 x = -500; x <= 500; x += 97)
    for (int32 z = -500; z <= 500; z += 89)
    {
        TestEqual(TEXT("GetHeightAt == SurfaceY"), Gen.GetHeightAt(x, z), N.SurfaceY(x, z));
        const int32 Y = N.SurfaceY(x, z);
        TestTrue(TEXT("地表在 15%～45% 深度"), Y >= (int32)(WorldScale::DefaultWorldHeight * 0.15f) && Y <= (int32)(WorldScale::DefaultWorldHeight * 0.45f));
    }
    const FWorldNoise N2(4242, WorldScale::DefaultWorldHeight);
    TestEqual(TEXT("同種子同座標同值"), N.Temperature(123.f, -456.f), N2.Temperature(123.f, -456.f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOceanIsleTest, "VoxelWorld.WorldNoise.OceanAndIslands",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FOceanIsleTest::RunTest(const FString&)
{
    FBiomeRegistry::Initialize();
    int32 OceanCols = 0, IsleCols = 0;
    for (int32 si = 0; si < 10; ++si)
    {
        const FWorldNoise N(2000 + si * 131, WorldScale::DefaultWorldHeight, FIntPoint(0, 0));
        for (int32 x = -4000; x <= 4000; x += 160)
        for (int32 z = -4000; z <= 4000; z += 160)
        {
            const int32 W = N.WaterDepth(x, z);
            TestTrue(TEXT("海床不會比自然地表高"), N.SeabedY(x, z) >= N.SurfaceY(x, z));
            if (W > 0)
            {
                ++OceanCols;
                TestTrue(TEXT("水深 ≥ 4"), W >= 4);
                TestTrue(TEXT("水深＝海床 − 海平面"), W == N.SeabedY(x, z) - N.SeaLevelY());
                TestTrue(TEXT("海洋欄的群系是 Ocean"), &FBiomeRegistry::QueryAt(N, x, z) == &FBiomeRegistry::GetOcean());
            }
            else TestFalse(TEXT("陸地欄的群系不是 Ocean"), &FBiomeRegistry::QueryAt(N, x, z) == &FBiomeRegistry::GetOcean());
            const double D = FMath::Sqrt((double)x * x + (double)z * z);
            if (D < 512.0) TestEqual(TEXT("出生點 512 格內沒有海"), W, 0);
            const int32 Bot = N.IslandBottomY(x, z);
            if (Bot >= 0)
            {
                ++IsleCols;
                TestTrue(TEXT("島底在島頂之下（Y 較大）至少 2 格"), Bot >= N.IslandTopY() + 2);
                TestTrue(TEXT("島厚度 ≤ 14 格"), Bot <= N.IslandTopY() + 14);
            }
        }
    }
    AddInfo(FString::Printf(TEXT("取樣：海洋欄 %d、浮空島欄 %d（0 代表這個取樣範圍內沒有，不算失敗）"), OceanCols, IsleCols));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
