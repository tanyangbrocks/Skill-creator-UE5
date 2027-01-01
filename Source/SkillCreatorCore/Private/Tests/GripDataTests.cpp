// 握法資料表測試（2026-12-31；docs/plan-角色動作與手持.md P1）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "GripData.h"
using namespace Grip;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGripDataTest, "SkillCreatorCore.Grip.Table",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGripDataTest::RunTest(const FString&)
{
    TSet<FName> Ids;
    for (const FGripDef& D : Grip::All())
    {
        TestFalse(*FString::Printf(TEXT("%s Id 不重複"), *D.Id.ToString()), Ids.Contains(D.Id));
        Ids.Add(D.Id);
        if (D.Id != TEXT("none"))   // none＝空手，本來就沒有持握姿勢
            TestFalse(*FString::Printf(TEXT("%s 有待機持握姿勢"), *D.Id.ToString()), D.HoldPose.IsNone());
        if (D.bTwoHanded) TestFalse(*FString::Printf(TEXT("%s 雙手要有第二握點"), *D.Id.ToString()), D.SecondGripPoint.IsNearlyZero());
    }
    // 22 個武器類別（不含 None）都有自己的握法
    int32 N = 0;
    for (uint8 i = 1; i <= uint8(EWeaponCategory::Gun); ++i)
    {
        const FName Id = ClassIdOf(EWeaponCategory(i));
        TestTrue(*FString::Printf(TEXT("類別 %d 有握法（%s）"), int32(i), *Id.ToString()), Ids.Contains(Id) && Id != FName(TEXT("other")));
        ++N;
    }
    TestEqual(TEXT("22 個武器類別"), N, 22);
    TestEqual(TEXT("沒有類別＝none"), ClassIdOf(EWeaponCategory::None), FName(TEXT("none")));
    // 物品 → 握法
    FItemData Sword; Sword.WeaponCategories = { EWeaponCategory::Sword };
    TestEqual(TEXT("劍"), ForItem(Sword).Id, FName(TEXT("sword")));
    FItemData Halberd; Halberd.WeaponCategories = { EWeaponCategory::Halberd, EWeaponCategory::Blade };   // 戟兼具長槍與刀：取第一個
    TestTrue(TEXT("戟＝雙手"), ForItem(Halberd).bTwoHanded);
    FItemData Axe; Axe.ToolCategory = EToolCategory::Axe;
    TestEqual(TEXT("斧頭（工具）"), ForItem(Axe).Id, FName(TEXT("axe")));
    FItemData ToolHammer; ToolHammer.ToolCategory = EToolCategory::Hammer;
    TestEqual(TEXT("工具的錘≠武器的鎚"), ForItem(ToolHammer).Id, FName(TEXT("tool_hammer")));
    FItemData Bread; Bread.bIsFood = true; Bread.bIsConsumable = true;
    TestEqual(TEXT("食物"), ForItem(Bread).Id, FName(TEXT("consumable")));
    TestEqual(TEXT("其他"), ForItem(FItemData()).Id, FName(TEXT("default")));
    FItemData Shield; Shield.WeaponCategories = { EWeaponCategory::Shield };
    TestTrue(TEXT("盾用左手"), ForItem(Shield).bLeftHand);
    TestEqual(TEXT("查不到退回 default"), ForClass(TEXT("no_such")).Id, FName(TEXT("default")));
    return true;
}
#endif
