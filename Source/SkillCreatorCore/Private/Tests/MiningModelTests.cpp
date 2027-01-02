// 採掘模型測試（docs/plan-採掘系統.md；完整版在 Source/SkillCreatorCore/Tests/mining_tests.cpp，可用 g++ 跑）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "MiningModel.h"
#include "GearData.h"
#include "ItemRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMiningModelTest, "SkillCreatorCore.Mining.Model",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FMiningModelTest::RunTest(const FString&)
{
    auto One = [](const char* Mat, Mining::Cat C, float H, Mining::Tool K, float E)
    {
        std::vector<Mining::FCell> V(216); for (Mining::FCell& X : V) { X.Mat = Mat; X.C = C; X.Hardness = H; }
        Mining::FToolInfo T; T.Kind = K; T.Efficiency = E;
        return Mining::Evaluate(V, T, 216.f, 1.f);
    };
    TestTrue(TEXT("徒手挖泥土約 2 秒"), FMath::IsNearlyEqual(One("Dirt_Dry", Mining::Cat::Soil, 1.f, Mining::Tool::Hand, 1.f).TimeSec, 2.f, 0.02f));
    TestTrue(TEXT("鐵鎬挖圓石約 1.36 秒"), FMath::IsNearlyEqual(One("Stone_Cobble", Mining::Cat::Stone, 3.f, Mining::Tool::Pickaxe, 2.2f).TimeSec, 1.36f, 0.02f));
    TestTrue(TEXT("鐵斧砍樹比鐵鎬砍樹快"), One("Wood", Mining::Cat::Wood, 1.5f, Mining::Tool::Axe, 2.2f).TimeSec < One("Wood", Mining::Cat::Wood, 1.5f, Mining::Tool::Pickaxe, 2.2f).TimeSec);
    std::vector<Mining::FCell> Blocked(10); Blocked[3].bHarvestable = false;
    TestTrue(TEXT("範圍內有一格採集力不夠＝整個不能採"), Mining::Evaluate(Blocked, Mining::FToolInfo(), 216.f, 1.f).bBlocked);
    TestTrue(TEXT("鑽石工具效率最高、木最低"), GearData::Efficiency(EGearMaterial::Diamond) > GearData::Efficiency(EGearMaterial::Iron) && GearData::Efficiency(EGearMaterial::Iron) > GearData::Efficiency(EGearMaterial::Wood));
    const FItemData& Sh = FItemRegistry::Get(EItemId::ToolShearsIron);
    TestTrue(TEXT("鐵剪：工具、剪刀類別、效率 2.2"), Sh.bIsTool && Sh.ToolCategory == EToolCategory::Shears && FMath::IsNearlyEqual(Sh.MiningEfficiency, 2.2f));
    TestTrue(TEXT("鐵鎬（舊 ID）補上效率 2.2"), FMath::IsNearlyEqual(FItemRegistry::Get(EItemId::ToolIronPick).MiningEfficiency, 2.2f));
    return true;
}
#endif
