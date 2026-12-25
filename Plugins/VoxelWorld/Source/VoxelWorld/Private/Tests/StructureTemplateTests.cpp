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
    for (const TCHAR* Id : { TEXT("LavaLake"), TEXT("OreCavern"), TEXT("GoblinStronghold"), TEXT("CityState") })
        TestNotNull(*FString::Printf(TEXT("模板 %s 存在"), Id), FStructureTemplateRegistry::Find(FName(Id)));
    for (const FName DefId : { FName("LavaLake"), FName("OreCavern"), FName("GoblinStronghold"), FName("CityState") })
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
