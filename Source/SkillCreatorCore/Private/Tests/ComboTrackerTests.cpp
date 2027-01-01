// 連擊追蹤器測試（docs/plan-連擊系統.md）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ComboTracker.h"
using namespace Combo;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FComboTrackerBasicTest, "SkillCreatorCore.Combo.Basic",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FComboTrackerBasicTest::RunTest(const FString&)
{
    FComboTracker T;
    TestEqual(TEXT("第一擊間隔 0"), T.RegisterHit(10.0), 0.f);
    TestEqual(TEXT("連擊 1"), T.CountAt(10.0), 1);
    TestEqual(TEXT("第二擊間隔 0.5"), T.RegisterHit(10.5), 0.5f, 1e-4f);
    TestEqual(TEXT("連擊 2"), T.CountAt(10.5), 2);
    TestTrue(TEXT("120 BPM 準拍"), T.LastOnBeat(10.5, 120.f, 15.f));
    TestFalse(TEXT("100 BPM 不準拍"), T.LastOnBeat(10.5, 100.f, 10.f));
    TestTrue(TEXT("0.05 秒內重複登記被忽略"), T.RegisterHit(10.52) < 0.f);
    TestEqual(TEXT("被忽略後連擊不變"), T.CountAt(10.52), 2);
    T.RegisterHit(11.0); T.RegisterHit(11.52);
    TestEqual(TEXT("連續準拍 3"), T.BeatStreakAt(11.52, 120.f, 15.f), 3);
    T.RegisterHit(12.3);
    TestEqual(TEXT("斷拍後連續準拍歸 0"), T.BeatStreakAt(12.3, 120.f, 15.f), 0);
    TestEqual(TEXT("2.9 秒內還在"), T.CountAt(15.2), 5);
    TestEqual(TEXT("超過 3 秒歸零"), T.CountAt(15.4), 0);
    TestEqual(TEXT("逾時後重新起算"), T.RegisterHit(16.0), 0.f);
    T.RegisterHit(16.5); T.RegisterHurt();
    TestEqual(TEXT("被打中斷"), T.CountAt(16.5), 0);
    FComboTracker U; U.bBreakOnHurt = false; U.RegisterHit(1.0); U.RegisterHurt();
    TestEqual(TEXT("關閉被打中斷時不中斷"), U.CountAt(1.0), 1);
    FComboTracker W; W.WindowSeconds = 99.f;
    TestEqual(TEXT("視窗上限 3 秒"), W.EffectiveWindow(), 3.f);
    TestTrue(TEXT("預設：隔一拍（休止）1 秒算準拍"), FComboTracker::IsOnBeat(1.f, 120.f, 15.f));
    TestFalse(TEXT("限制只算剛好一拍時隔一拍不算"), FComboTracker::IsOnBeat(1.f, 120.f, 15.f, 1));
    TestFalse(TEXT("隔三拍不算"), FComboTracker::IsOnBeat(1.5f, 120.f, 15.f));
    return true;
}
#endif
