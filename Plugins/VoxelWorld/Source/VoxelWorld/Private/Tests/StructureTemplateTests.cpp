// 結構模板測試（2026-12-25；docs/plan-biome-structure-generation.md P3-3、P4）
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "StructureTemplate.h"
#include "StructureRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStructureTemplateTest, "VoxelWorld.Structure.Templates",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FStructureTemplateTest::RunTest(const FString&)
{
    // 第一批要有模板：岩漿湖、礦脈大洞、哥布林據點、城邦；定義表裡的模板 Id 要對得上
    for (const TCHAR* Id : { TEXT("LavaLake"), TEXT("OreCavern"), TEXT("GoblinStronghold"), TEXT("CityState"), TEXT("CrystalCave"), TEXT("SpiderNest"), TEXT("StalactiteCave"), TEXT("VerdantCave"), TEXT("IceGrotto"), TEXT("Volcano"), TEXT("GiantTree"), TEXT("DesertTemple"), TEXT("Shipwreck"), TEXT("SkyTower") })
        TestNotNull(*FString::Printf(TEXT("模板 %s 存在"), Id), FStructureTemplateRegistry::Find(FName(Id)));
    for (const FName DefId : { FName("LavaLake"), FName("OreCavern"), FName("GoblinStronghold"), FName("CityState"), FName("CrystalCave"), FName("SpiderNest"), FName("StalactiteCave"), FName("VerdantCave"), FName("IceGrotto"), FName("Volcano"), FName("GiantTree"), FName("DesertTemple"), FName("Shipwreck"), FName("SkyTower") })
    {
        const FStructureDef* D = FStructureRegistry::Find(DefId);
        TestNotNull(TEXT("定義存在"), D);
        if (D) TestNotNull(TEXT("定義的 TemplateId 找得到模板"), FStructureTemplateRegistry::Find(D->TemplateId));
    }

    // 岩漿湖：中心被挖空、下層是熔岩、占地外不動
    const FStructureTemplate* Lake = FStructureTemplateRegistry::Find(FName("LavaLake"));
    if (Lake)
    {
        FStructurePlacement P; P.Center = FIntVector(1000, 150, -2000); P.Radius = 30; P.HalfHeight = 12;
        EMaterialType Out = EMaterialType::Stone_Cobble;
        TestTrue(TEXT("中心有變化"), EvalStructureCell(*Lake, P, 1000, 150 - 6, -2000, EMaterialType::Stone_Cobble, 1u, Out));
        TestTrue(TEXT("中心上方被挖空"), Out == EMaterialType::Air);
        TestTrue(TEXT("中心下層是熔岩"), EvalStructureCell(*Lake, P, 1005, 150 + 8, -2005, EMaterialType::Stone_Cobble, 1u, Out) && Out == EMaterialType::Lava);
        TestFalse(TEXT("占地外不動"), EvalStructureCell(*Lake, P, 1000 + 45, 150, -2000, EMaterialType::Stone_Cobble, 1u, Out));
        // 純函數：同輸入同輸出（相鄰 chunk 各自求值，接縫才會連續）
        EMaterialType A = EMaterialType::Air, B = EMaterialType::Air;
        const bool bA = EvalStructureCell(*Lake, P, 1013, 153, -1990, EMaterialType::Stone_Cobble, 7u, A);
        const bool bB = EvalStructureCell(*Lake, P, 1013, 153, -1990, EMaterialType::Stone_Cobble, 7u, B);
        TestTrue(TEXT("求值可重現"), bA == bB && A == B);
    }

    // 水晶洞窟：中心挖空；蜘蛛洞穴：空腔裡有蛛網；鐘乳石洞穴：頂部鐘乳
    {
        EMaterialType Out = EMaterialType::Stone_Cobble;
        if (const FStructureTemplate* Cry = FStructureTemplateRegistry::Find(FName("CrystalCave")))
        {
            FStructurePlacement P; P.Center = FIntVector(500, 120, 500); P.Radius = 36; P.HalfHeight = 16;
            TestTrue(TEXT("水晶洞窟中心挖空"), EvalStructureCell(*Cry, P, 500, 120 - 4, 500, EMaterialType::Stone_Cobble, 1u, Out) && Out == EMaterialType::Air);
            // 洞壁殼層（水平 35、dy 0）有機會是水晶或魔晶礦；掃一圈統計至少出現一格水晶
            int32 CrystalCount = 0;
            for (int32 x = -36; x <= 36; ++x) for (int32 z = -36; z <= 36; ++z)
                if (EvalStructureCell(*Cry, P, 500 + x, 120, 500 + z, EMaterialType::Stone_Cobble, 3u, Out) && Out == EMaterialType::Crystal) ++CrystalCount;
            TestTrue(TEXT("洞壁長出水晶"), CrystalCount > 0);
        }
        if (const FStructureTemplate* Web = FStructureTemplateRegistry::Find(FName("SpiderNest")))
        {
            FStructurePlacement P; P.Center = FIntVector(0, 120, 0); P.Radius = 40; P.HalfHeight = 12;
            int32 Webs = 0;
            for (int32 x = -30; x <= 30; ++x) for (int32 z = -30; z <= 30; ++z) for (int32 y = -8; y <= 8; ++y)
                if (EvalStructureCell(*Web, P, x, 120 + y, z, EMaterialType::Stone_Cobble, 5u, Out) && Out == EMaterialType::Cobweb) ++Webs;
            TestTrue(TEXT("蜘蛛洞穴有蛛網"), Webs > 20);
        }
        if (const FStructureTemplate* Cave = FStructureTemplateRegistry::Find(FName("StalactiteCave")))
        {
            FStructurePlacement P; P.Center = FIntVector(0, 150, 0); P.Radius = 50; P.HalfHeight = 24;
            int32 Stalactites = 0;
            for (int32 x = -50; x <= 50; ++x) for (int32 z = -50; z <= 50; ++z) for (int32 y = -24; y <= 0; ++y)
                if (EvalStructureCell(*Cave, P, x, 150 + y, z, EMaterialType::Stone_Cobble, 9u, Out) && Out == EMaterialType::Stalactite) ++Stalactites;
            TestTrue(TEXT("鐘乳石洞穴有鐘乳石"), Stalactites > 20);
        }
    }

    // 沉船允許覆蓋水體；火山火山口有熔岩；浮空塔的塔身是石頭
    {
        const FStructureTemplate* Ship = FStructureTemplateRegistry::Find(FName("Shipwreck"));
        TestTrue(TEXT("沉船模板允許覆蓋水體"), Ship && Ship->bOverwriteWater);
        EMaterialType Out = EMaterialType::Air;
        if (const FStructureTemplate* Vol = FStructureTemplateRegistry::Find(FName("Volcano")))
        {
            FStructurePlacement P; P.Center = FIntVector(0, 100, 0); P.Radius = 100; P.HalfHeight = 60;
            TestTrue(TEXT("火山口有熔岩"), EvalStructureCell(*Vol, P, 0, 100 - 36, 0, EMaterialType::Air, 1u, Out) && Out == EMaterialType::Lava);
            TestTrue(TEXT("火山山腳是石頭"), EvalStructureCell(*Vol, P, 80, 100 - 3, 0, EMaterialType::Air, 1u, Out) && Out == EMaterialType::Stone_Cobble);
        }
        if (const FStructureTemplate* Tower = FStructureTemplateRegistry::Find(FName("SkyTower")))
        {
            FStructurePlacement P; P.Center = FIntVector(0, 30, 0); P.Radius = 12; P.HalfHeight = 24;
            TestTrue(TEXT("浮空塔牆是石頭"), EvalStructureCell(*Tower, P, 12, 30 - 10, 3, EMaterialType::Air, 1u, Out) && Out == EMaterialType::Stone_Cobble);
        }
    }

    // 城邦：城牆環在半徑上、牆內地面有磚路
    const FStructureTemplate* City = FStructureTemplateRegistry::Find(FName("CityState"));
    if (City)
    {
        FStructurePlacement P; P.Center = FIntVector(0, 100, 0); P.Radius = 150; P.HalfHeight = 24;
        EMaterialType Out = EMaterialType::Air;
        TestTrue(TEXT("城牆（斜 45° 半徑約 147、高 10 格）是石頭"), EvalStructureCell(*City, P, 104, 100 - 10, 104, EMaterialType::Air, 1u, Out) && Out == EMaterialType::Stone_Cobble);
        TestTrue(TEXT("牆內路面是磚"), EvalStructureCell(*City, P, 40, 100, 0, EMaterialType::Dirt_Dry, 1u, Out) && Out == EMaterialType::Brick);
        TestFalse(TEXT("城外不動"), EvalStructureCell(*City, P, 400, 100, 0, EMaterialType::Grass, 1u, Out));
    }
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
