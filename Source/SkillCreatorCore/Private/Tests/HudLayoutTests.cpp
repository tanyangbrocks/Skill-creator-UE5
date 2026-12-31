// HUD 版面計算測試（2026-12-31；docs/plan-hud-ui-layout.md）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "HudLayout.h"
namespace HL = HudLayout;   // 不用 using namespace：unity build 下與 Emotion::FParams 衝突

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHudLayoutTest, "SkillCreatorCore.HudLayout.Compute",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FHudLayoutTest::RunTest(const FString&)
{
    const float Sizes[][2] = { {1280,720}, {1920,1080}, {2560,1440}, {2560,1080}, {3440,1440} };
    for (const auto& Sz : Sizes)
    {
        const HL::FParams P; const HL::FResult R = HL::Compute(Sz[0], Sz[1], P);
        const FString Tag = FString::Printf(TEXT("%dx%d "), (int32)Sz[0], (int32)Sz[1]);
        TestEqual(*(Tag + TEXT("環與小地圖同大小")), R.Ring.W, R.Map.W);
        TestEqual(*(Tag + TEXT("環離上緣＝離左緣")), R.Ring.X, R.Ring.Y);
        TestEqual(*(Tag + TEXT("小地圖離上緣＝離右緣")), Sz[0] - R.Map.Right(), R.Map.Y);
        TestEqual(*(Tag + TEXT("環與小地圖邊距相同")), R.Ring.Y, R.Map.Y);
        TestEqual(*(Tag + TEXT("任務面板寬＝環")), R.Quest.W, R.Ring.W);
        TestEqual(*(Tag + TEXT("裝備欄寬＝小地圖")), R.Equip.W, R.Map.W);
        TestEqual(*(Tag + TEXT("任務面板與環間距＝G")), R.Quest.Y - R.Ring.Bottom(), P.G);
        TestEqual(*(Tag + TEXT("裝備欄與小地圖間距同上")), R.Equip.Y - R.Map.Bottom(), P.G);
        TestEqual(*(Tag + TEXT("任務面板與生存條間距＝G")), (Sz[1] - P.SurvivalTopFromBottom) - R.Quest.Bottom(), P.G);
        TestEqual(*(Tag + TEXT("左右面板同高同位置")), R.Quest.H, R.Equip.H);
        TestEqual(*(Tag + TEXT("左右面板上緣相同")), R.Quest.Y, R.Equip.Y);
        TestTrue(*(Tag + TEXT("物品欄與左右面板間距＝G")), FMath::IsNearlyEqual(R.Inventory.X - R.Quest.Right(), P.G, 0.01f) && FMath::IsNearlyEqual(R.Equip.X - R.Inventory.Right(), P.G, 0.01f));
        TestTrue(*(Tag + TEXT("物品欄＋小間距＋加工面板＝面板高度並對齊")), FMath::IsNearlyEqual(R.Inventory.H + P.g + R.Crafting.H, R.Quest.H, 0.01f) && FMath::IsNearlyEqual(R.Inventory.Y, R.Quest.Y, 0.01f) && FMath::IsNearlyEqual(R.Crafting.Bottom(), R.Quest.Bottom(), 0.01f));
        TestTrue(*(Tag + TEXT("格子數為整數、容納全部格子")), R.InvCols >= 1 && R.InvRows >= 1 && R.InvCols * R.InvRows >= P.TotalSlots);
        TestTrue(*(Tag + TEXT("格子區放得進物品欄")), R.InvCols * R.InvCell <= R.Inventory.W + 0.01f && R.InvRows * R.InvCell + P.HeaderH <= R.Inventory.H + 0.01f);
        TestTrue(*(Tag + TEXT("物品欄與加工面板高度相同")), FMath::IsNearlyEqual(R.Inventory.H, R.Crafting.H, 0.01f));
        TestFalse(*(Tag + TEXT("物品欄不壓到加工面板")), R.Inventory.Overlaps(R.Crafting));
        TestFalse(*(Tag + TEXT("面板彼此不重疊")), R.Quest.Overlaps(R.Inventory) || R.Equip.Overlaps(R.Inventory) || R.Quest.Overlaps(R.Ring) || R.Equip.Overlaps(R.Map));
        TestTrue(*(Tag + TEXT("收起位置在螢幕外")), R.QuestHidden.Right() <= 0.f && R.EquipHidden.X >= Sz[0] && R.InventoryHidden.Bottom() <= 0.f && R.CraftingHidden.Y >= Sz[1]);
        TestTrue(*(Tag + TEXT("加工面板夠高")), R.Crafting.H >= P.MinCraftH - 0.01f);
    }
    return true;
}
#endif
