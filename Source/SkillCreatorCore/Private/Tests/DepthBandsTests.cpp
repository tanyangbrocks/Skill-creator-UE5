// 地下深度帶測試（docs/plan-地下管理.md；完整版在 Source/SkillCreatorCore/Tests/depth_tests.cpp，可用 g++ 跑）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "DepthBands.h"
using namespace Depth;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDepthBandsTest, "SkillCreatorCore.Depth.Bands",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FDepthBandsTest::RunTest(const FString&)
{
    const FTable T = DefaultTable();
    TestTrue(TEXT("0.40 是礦坑帶"), T.Bands[size_t(BandAt(T, 0.40f))].Id == "mine");
    TestTrue(TEXT("0.50 地下水層蓋過礦坑帶"), T.Bands[size_t(BandAt(T, 0.50f))].Id == "aquifer");
    TestTrue(TEXT("範圍外查不到"), BandAt(T, 1.5f) < 0);
    auto Rd = [](float Y, bool bSky) { FReading R; R.BodyY = Y; R.WorldHeight = 192.f; R.SurfaceY = 48.f; R.UnitTiles = 6.f; R.bSkyExposed = bSky; return R; };
    FTracker K; double Now = 0; K.Update(T, Rd(40.f, true), Now);
    for (int i = 0; i < 10; ++i) { Now += 0.1; K.Update(T, Rd(90.f, true), Now); }
    TestFalse(TEXT("開放深坑（頭頂沒遮蔽）不算在地下"), K.IsUnderground());
    for (int i = 0; i < 12; ++i) { Now += 0.1; K.Update(T, Rd(90.f, false), Now); }
    TestTrue(TEXT("持續有遮蔽就進入地下，並在地下水層"), K.IsUnderground() && K.GetBand() >= 0 && T.Bands[size_t(K.GetBand())].Id == "aquifer");
    return true;
}
#endif
