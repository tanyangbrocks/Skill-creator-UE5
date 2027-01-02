// 事件播報測試（docs/plan-事件播報系統.md；完整版在 Source/SkillCreatorCore/Tests/broadcast_tests.cpp，可用 g++ 跑）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "BroadcastModel.h"
#include "EntityActionLog.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBroadcastModelTest, "SkillCreatorCore.Broadcast.Model",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FBroadcastModelTest::RunTest(const FString&)
{
    const Broadcast::FMessageDef* S = Broadcast::Find("soul_descent");
    TestTrue(TEXT("世界事件：最璀璨的靈魂降臨"), S && S->Ch == Broadcast::Channel::World && S->bBanner);
    TestEqual(TEXT("樣板填入"), FString(UTF8_TO_TCHAR(Broadcast::Format("已收攤（營業時間 {hours}）", { { "hours", "08:00" } }).c_str())), FString(TEXT("已收攤（營業時間 08:00）")));
    Broadcast::FCooldown C;
    TestTrue(TEXT("冷卻：第一次放行"), C.Allow("mine_slow", 10.0, 3.f));
    TestFalse(TEXT("冷卻：3 秒內不重複"), C.Allow("mine_slow", 11.0, 3.f));

    // 紀錄庫：播報訊息不受活動紀錄開關影響、不算實體行為
    Activity::FEntityActionLog& Log = Activity::FEntityActionLog::Get();
    const bool bOld = Log.Settings.bHistoryEnabled;
    Log.Clear(); Log.Settings.bHistoryEnabled = false;
    Activity::FEvent E; E.Time = 100.0; E.Channel = 1; E.Action = TEXT("eat_full"); E.Text = TEXT("吃不下");
    Log.EmitMessage(E);
    Activity::FEvent Far; Far.Time = 110.0; Far.Action = TEXT("jump"); Far.EntityKey = 5;
    Log.Emit(Far, FVector::ZeroVector);   // 觸發修剪：活動紀錄關閉時 2 秒前的附近事件會被丟掉，但系統訊息還在
    TestTrue(TEXT("關閉活動紀錄：系統訊息 10 秒後還在"), Log.Num() >= 1 && Log.At(0).Channel == 1);
    TestEqual(TEXT("系統訊息用文字顯示"), Activity::Describe(Log.At(0)), FString(TEXT("吃不下")));
    TestFalse(TEXT("播報訊息不算實體行為"), Log.Did(0, NAME_None, 100.5, 5.f));
    Log.Clear(); Log.Settings.bHistoryEnabled = bOld;
    return true;
}
#endif
