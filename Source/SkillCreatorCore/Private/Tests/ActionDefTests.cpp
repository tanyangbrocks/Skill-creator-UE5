// 動作表測試（2026-12-31；docs/plan-角色動作與手持.md P2）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ActionDef.h"
using namespace Action;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActionDefTest, "SkillCreatorCore.Action.Table",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FActionDefTest::RunTest(const FString&)
{
    TSet<FName> Ids;
    for (const FActionDef& D : Action::All())
    {
        TestFalse(*FString::Printf(TEXT("%s Id 不重複"), *D.Id.ToString()), Ids.Contains(D.Id));
        Ids.Add(D.Id);
        TestTrue(*FString::Printf(TEXT("%s 淡入淡出為非負"), *D.Id.ToString()), D.BlendIn >= 0.f && D.BlendOut >= 0.f);
    }
    TestTrue(TEXT("基礎動作都在表裡"), Find(TEXT("roll")) && Find(TEXT("slide")) && Find(TEXT("wave")) && Find(TEXT("attack_light")) && Find(TEXT("death")) && Find(TEXT("eat")));
    TestEqual(TEXT("翻滾播全身"), Find(TEXT("roll"))->Slot, ESlot::FullBody);
    TestEqual(TEXT("招手播上半身"), Find(TEXT("wave"))->Slot, ESlot::UpperBody);
    TestEqual(TEXT("目前只有 Punch 有動畫"), Find(TEXT("attack_basic"))->AnimKey, FName(TEXT("Punch")));
    TestTrue(TEXT("找不到動作回 nullptr"), Find(TEXT("no_such")) == nullptr);
    TestEqual(TEXT("沒有武器變體時用通用版"), FindForWeapon(TEXT("attack_light"), TEXT("gun")), Find(TEXT("attack_light")));
    TestTrue(TEXT("有武器變體時用變體（sword）"), FindForWeapon(TEXT("attack_light"), TEXT("sword")) == Find(TEXT("attack_light.sword")) && Find(TEXT("attack_light.sword")) != nullptr);
    TestEqual(TEXT("插槽名稱"), SlotName(ESlot::UpperBody), FName(TEXT("UpperBody")));
    return true;
}
#endif
