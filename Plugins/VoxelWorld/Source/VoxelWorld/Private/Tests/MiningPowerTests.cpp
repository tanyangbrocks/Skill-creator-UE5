// 採集力判定測試（2026-12-25；docs/設定-地形材質與物品.md §三、§八、§九）
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "MaterialRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMiningPowerTest, "VoxelWorld.Mining.Power",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FMiningPowerTest::RunTest(const FString&)
{
    using M = EMaterialType;
    // 徒手：不能挖石與礦，可挖土、沙、礫石、玻璃、煤，可砍樹
    TestFalse(TEXT("徒手不能挖圓石"), FMaterialRegistry::CanHarvest(M::Stone_Cobble, 0.f, 0.f, 0.f));
    TestFalse(TEXT("徒手不能挖銅礦"), FMaterialRegistry::CanHarvest(M::Ore_Copper, 0.f, 0.f, 0.f));
    TestTrue(TEXT("徒手可挖土"),   FMaterialRegistry::CanHarvest(M::Dirt_Dry, 0.f, 0.f, 0.f));
    TestTrue(TEXT("徒手可挖煤"),   FMaterialRegistry::CanHarvest(M::Ore_Coal, 0.f, 0.f, 0.f));
    TestTrue(TEXT("徒手可砍樹"),   FMaterialRegistry::CanHarvest(M::Wood, 0.f, 0.f, 0.f));
    TestTrue(TEXT("徒手可挖礫石"), FMaterialRegistry::CanHarvest(M::Gravel, 0.f, 0.f, 0.f));
    // 木鎬 20% 恰好能挖圓石、燒磚、砂岩、永凍土，不能挖銅
    TestTrue(TEXT("木鎬挖圓石"), FMaterialRegistry::CanHarvest(M::Stone_Cobble, 0.20f, 0.f, 0.f));
    TestFalse(TEXT("木鎬不能挖銅"), FMaterialRegistry::CanHarvest(M::Ore_Copper, 0.20f, 0.f, 0.f));
    TestTrue(TEXT("石鎬 35% 挖銅"), FMaterialRegistry::CanHarvest(M::Ore_Copper, 0.35f, 0.f, 0.f));
    // 鑽力與鎬力取大
    TestTrue(TEXT("鑽力 70% 可挖黑曜石"), FMaterialRegistry::CanHarvest(M::Obsidian, 0.f, 0.f, 0.70f));
    TestTrue(TEXT("金鎬 75% 夠挖鑽石（需 70%）"), FMaterialRegistry::CanHarvest(M::Ore_Diamond, 0.75f, 0.f, 0.f));
    TestFalse(TEXT("銀鎬 65% 不能挖鑽石"), FMaterialRegistry::CanHarvest(M::Ore_Diamond, 0.65f, 0.f, 0.f));
    TestEqual(TEXT("磁鐵礦 45%"), FMaterialRegistry::GetRequiredPickPower(M::Ore_Magnetite), 0.45f);
    TestEqual(TEXT("魔晶礦 55%"), FMaterialRegistry::GetRequiredPickPower(M::Ore_MagicCrystal), 0.55f);
    TestEqual(TEXT("硫磺礦 10%"), FMaterialRegistry::GetRequiredPickPower(M::Ore_Sulfur), 0.10f);
    TestEqual(TEXT("古岩 60%"), FMaterialRegistry::GetRequiredPickPower(M::Ancient_Stone), 0.60f);
    // 新材質有資料
    TestEqual(TEXT("玻璃塊半透明 Opacity 40"), (int32)FMaterialRegistry::Get(M::Glass).Opacity, 40);
    TestTrue(TEXT("礫石是粉末"), FMaterialRegistry::GetPhysics((uint8)M::Gravel) == EPhysicsCategory::Powder);
    TestEqual(TEXT("礫石掉落 2 項（礫石 90%／燧石 10%）"), FMaterialRegistry::GetDefaultDrops(M::Gravel).Num(), 2);
    // 第二批材質
    TestTrue(TEXT("靜水也是水"), FMaterialRegistry::IsWater(M::Water_Still) && FMaterialRegistry::IsWater(M::Water) && !FMaterialRegistry::IsWater(M::Mud));
    TestTrue(TEXT("泥是半流體"), FMaterialRegistry::IsSemiFluid(M::Mud));
    TestTrue(TEXT("熔岩是半流體"), FMaterialRegistry::IsSemiFluid(M::Lava));
    TestFalse(TEXT("水不是半流體"), FMaterialRegistry::IsSemiFluid(M::Water));
    TestEqual(TEXT("泥黏度 0.95"), FMaterialRegistry::Get(M::Mud).LiquidViscosity, 0.95f);
    TestEqual(TEXT("泥流速 0.10"), FMaterialRegistry::Get(M::Mud).LiquidFlowSpeed, 0.10f);
    TestEqual(TEXT("靜水流速 0"), FMaterialRegistry::Get(M::Water_Still).LiquidFlowSpeed, 0.f);
    TestEqual(TEXT("靜水黏度 0"), FMaterialRegistry::Get(M::Water_Still).LiquidViscosity, 0.f);
    TestEqual(TEXT("火把亮度 14"), (int32)FMaterialRegistry::Get(M::Torch).LuminanceLevel, 14);
    TestEqual(TEXT("火把可穿越"), (int32)FMaterialRegistry::Get(M::Torch).PlatformType, 1);
    TestTrue(TEXT("紅土火燒成燒磚"), FMaterialRegistry::Get(M::Red_Clay).MeltToMaterial == M::Brick);
    TestTrue(TEXT("雪融成水"), FMaterialRegistry::Get(M::Snow).MeltToMaterial == M::Water);
    TestTrue(TEXT("靜水結冰成冰"), FMaterialRegistry::Get(M::Water_Still).FreezeToMaterial == M::Ice);
    TestTrue(TEXT("新材質有碎片"), FMaterialRegistry::GetFragmentItem(M::Ore_Diamond) == EItemId::FragmentDiamond && FMaterialRegistry::GetFragmentItem(M::Snow) == EItemId::FragmentSnow);
    TestTrue(TEXT("液體氣體免碎片：泥、靜水、火把沒有碎片"), FMaterialRegistry::GetFragmentItem(M::Mud) == EItemId::None && FMaterialRegistry::GetFragmentItem(M::Water_Still) == EItemId::None);
    // 洞窟材質
    TestEqual(TEXT("水晶亮度 8"), (int32)FMaterialRegistry::Get(M::Crystal).LuminanceLevel, 8);
    TestEqual(TEXT("蛛網可穿越"), (int32)FMaterialRegistry::Get(M::Cobweb).PlatformType, 1);
    TestEqual(TEXT("蛛網黏滯 0.9"), FMaterialRegistry::Get(M::Cobweb).Stickyness, 0.9f);
    TestTrue(TEXT("鐘乳石破壞留礫石"), FMaterialRegistry::Get(M::Stalactite).BreakToMaterial == M::Gravel);
    TestFalse(TEXT("徒手不能挖石灰岩"), FMaterialRegistry::CanHarvest(M::Limestone, 0.f, 0.f, 0.f));
    TestTrue(TEXT("木鎬能挖石灰岩"), FMaterialRegistry::CanHarvest(M::Limestone, 0.2f, 0.f, 0.f));
    TestFalse(TEXT("木鎬不能挖水晶"), FMaterialRegistry::CanHarvest(M::Crystal, 0.2f, 0.f, 0.f));
    TestTrue(TEXT("水晶有碎片"), FMaterialRegistry::GetFragmentItem(M::Crystal) == EItemId::FragmentCrystal);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
