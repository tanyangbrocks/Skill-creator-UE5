// 捕捉模型測試（docs/plan-生物捕捉系統.md；完整版在 Source/SkillCreatorCore/Tests/capture_tests.cpp，可用 g++ 跑）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "CaptureModel.h"
#include "CompanionSpace.h"
#include "ToolPower.h"
#include "ItemRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCaptureModelTest, "SkillCreatorCore.Capture.Model",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FCaptureModelTest::RunTest(const FString&)
{
    Capture::FInput In; In.Power = 0.30f; In.Limit = 0.30f;
    TestFalse(TEXT("捕捉力必須大於捕捉限制"), Capture::Evaluate(In).bCanAttempt);
    In.Power = 0.45f; In.HpFrac = 0.5f;
    TestTrue(TEXT("半血、捕捉力 0.45 對限制 0.30 約 34%"), FMath::IsNearlyEqual(Capture::Evaluate(In).Chance, 0.345f, 0.01f));
    TestTrue(TEXT("天災限制 1.05"), Capture::FindTier("tier_8") && FMath::IsNearlyEqual(Capture::FindTier("tier_8")->Limit, 1.05f));
    TestFalse(TEXT("網不能捕獸"), Capture::DeviceAccepts(Capture::Device::Net, Capture::Target::Beast));
    TestTrue(TEXT("捆繩能捕 NPC"), Capture::DeviceAccepts(Capture::Device::Rope, Capture::Target::Npc));
    Companion::FSpace S; TestEqual(TEXT("眷屬空間預設容量 100"), S.Capacity, 100);
    ToolPower::FContext C; C.Weather = "light_rain";
    TestTrue(TEXT("雨天捕捉力 ×0.9"), FMath::IsNearlyEqual(ToolPower::Apply("capture", 0.5f, C), 0.45f, 0.001f));
    const FItemData& R = FItemRegistry::Get(EItemId::CaptureRopeLeather);
    TestTrue(TEXT("皮革捆繩：消耗品、指向 rope_leather"), R.bIsConsumable && R.CaptureDeviceId == FName(TEXT("rope_leather")));
    return true;
}
#endif
