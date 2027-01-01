// 天體模型測試（docs/plan-天體系統.md；完整版在 Source/SkillCreatorCore/Tests/celestial_tests.cpp，可用 g++ 跑）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "CelestialModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCelestialModelTest, "SkillCreatorCore.Celestial.Model",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FCelestialModelTest::RunTest(const FString&)
{
    const Celestial::FTable T = Celestial::DefaultTable();
    TestEqual(TEXT("七顆太陽"), int32(T.Suns.size()), 7);
    TestEqual(TEXT("十位主神＋三位魔神"), int32(T.Gods.size()), 13);
    const int64 Night = 3 * Celestial::TicksPerDay + Celestial::TicksPerDay * 21 / 24;
    const Celestial::FSample N = Celestial::Query(T, Night);
    TestTrue(TEXT("夜晚沒有太陽、有主星座"), N.bNight && N.SunCount == 0 && N.MainGod >= 0);
    const Celestial::FSample Noon = Celestial::Query(T, 3 * Celestial::TicksPerDay + Celestial::TicksPerDay / 2);
    TestTrue(TEXT("正午至少一顆太陽"), Noon.SunCount >= 1 && Noon.Daylight > 0.f);
    return true;
}
#endif
