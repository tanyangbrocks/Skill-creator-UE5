// 實體行為事件紀錄庫測試（docs/plan-實體行為事件.md A1）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "EntityActionLog.h"
using namespace Activity;

namespace
{
    Activity::FEvent Ev(uint32 Key, const TCHAR* Action, double T, FVector Loc = FVector::ZeroVector)
    {
        Activity::FEvent E; E.EntityKey = Key; E.Action = FName(Action); E.Time = T; E.Location = Loc; return E;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActivityLogBasicTest, "SkillCreatorCore.ActivityLog.Basic",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FActivityLogBasicTest::RunTest(const FString&)
{
    FEntityActionLog L;
    TestTrue(TEXT("記下第一筆"), L.Emit(Ev(1, TEXT("attack_basic"), 10.0), FVector::ZeroVector));
    TestTrue(TEXT("類別自動補上 attack"), L.Recent(1)[0].Category == FName(TEXT("attack")));
    TestTrue(TEXT("Did：動作 Id"), L.Did(1, FName(TEXT("attack_basic")), 10.2, 0.3f));
    TestTrue(TEXT("Did：類別"), L.Did(1, FName(TEXT("attack")), 10.2, 0.3f));
    TestTrue(TEXT("Did：任何動作（None）"), L.Did(1, NAME_None, 10.2, 0.3f));
    TestFalse(TEXT("Did：別的實體"), L.Did(2, FName(TEXT("attack")), 10.2, 0.3f));
    TestFalse(TEXT("Did：別的動作"), L.Did(1, FName(TEXT("roll")), 10.2, 0.3f));
    TestFalse(TEXT("Did：超過視窗"), L.Did(1, FName(TEXT("attack")), 10.5, 0.3f));
    TestTrue(TEXT("Did：剛好在視窗邊界內"), L.Did(1, FName(TEXT("attack")), 10.3, 0.3f));
    TestFalse(TEXT("Did：事件還沒發生（時間早於事件）"), L.Did(1, FName(TEXT("attack")), 9.0, 0.3f));
    // 未知動作：attack 前綴歸攻擊，其他歸 other
    TestTrue(TEXT("attack_heavy 依前綴歸攻擊"), CategoryOf(FName(TEXT("attack_heavy"))) == FName(TEXT("attack")));
    TestTrue(TEXT("move_start 歸移動"), CategoryOf(FName(TEXT("move_start"))) == FName(TEXT("move")));
    TestTrue(TEXT("pickup／mine／place_block／interact 歸互動"), CategoryOf(FName(TEXT("pickup"))) == FName(TEXT("interact")) && CategoryOf(FName(TEXT("mine"))) == FName(TEXT("interact")) && CategoryOf(FName(TEXT("place_block"))) == FName(TEXT("interact")) && CategoryOf(FName(TEXT("interact"))) == FName(TEXT("interact")));
    TestTrue(TEXT("未知動作歸 other"), CategoryOf(FName(TEXT("dance"))) == FName(TEXT("other")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActivityLogRulesTest, "SkillCreatorCore.ActivityLog.Rules",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FActivityLogRulesTest::RunTest(const FString&)
{
    {   // 節流：同一實體同一動作 0.1 秒內只記一筆，別的動作或別的實體不受影響
        FEntityActionLog L;
        TestTrue(TEXT("第一筆"), L.Emit(Ev(1, TEXT("roll"), 1.0), FVector::ZeroVector));
        TestFalse(TEXT("0.05 秒後同動作被節流"), L.Emit(Ev(1, TEXT("roll"), 1.05), FVector::ZeroVector));
        TestTrue(TEXT("別的動作照記"), L.Emit(Ev(1, TEXT("jump"), 1.05), FVector::ZeroVector));
        TestTrue(TEXT("別的實體照記"), L.Emit(Ev(2, TEXT("roll"), 1.05), FVector::ZeroVector));
        TestTrue(TEXT("0.2 秒後同動作可再記"), L.Emit(Ev(1, TEXT("roll"), 1.2), FVector::ZeroVector));
        TestEqual(TEXT("共 4 筆"), L.Num(), 4);
    }
    {   // 記錄範圍：40 格＝4000 cm
        FEntityActionLog L;
        TestTrue(TEXT("範圍內記下"), L.Emit(Ev(1, TEXT("roll"), 1.0, FVector(3900, 0, 0)), FVector::ZeroVector));
        TestFalse(TEXT("範圍外不記"), L.Emit(Ev(2, TEXT("roll"), 1.0, FVector(4100, 0, 0)), FVector::ZeroVector));
    }
    {   // 保留：關閉時只留短窗 2 秒；開啟時不限時間，只看筆數上限
        FEntityActionLog L;
        L.Emit(Ev(1, TEXT("roll"), 0.0), FVector::ZeroVector);
        L.Emit(Ev(2, TEXT("roll"), 5.0), FVector::ZeroVector);   // 這筆進來時會修剪掉 5 秒前的舊事件
        TestEqual(TEXT("關閉時舊事件被修剪"), L.Num(), 1);
        FEntityActionLog H;
        H.Settings.bHistoryEnabled = true;
        H.Emit(Ev(1, TEXT("roll"), 0.0), FVector::ZeroVector);
        H.Emit(Ev(2, TEXT("roll"), 100.0), FVector::ZeroVector);
        H.Emit(Ev(3, TEXT("roll"), 5000.0), FVector::ZeroVector);
        TestEqual(TEXT("開啟時不論過了多久都還在"), H.Num(), 3);
        TestEqual(TEXT("At(0) 是最舊的"), H.At(0).EntityKey, 1u);
        TestEqual(TEXT("At(Num-1) 是最新的"), H.At(H.Num() - 1).EntityKey, 3u);
    }
    {   // 筆數上限（活動紀錄開啟）
        FEntityActionLog L;
        L.Settings.bHistoryEnabled = true;
        L.Settings.MaxHistoryEvents = 5;
        for (int32 i = 0; i < 20; ++i) L.Emit(Ev(uint32(i + 1), TEXT("roll"), 1.0 + 0.2 * i), FVector::ZeroVector);
        TestEqual(TEXT("最多 5 筆"), L.Num(), 5);
        TestEqual(TEXT("留下的是最新的"), L.Recent(1)[0].EntityKey, 20u);
        TestEqual(TEXT("總共記過 20 筆"), (int32)L.TotalRecorded(), 20);
    }
    {   // 開啟後再關閉：下一筆進來時修剪回短窗
        FEntityActionLog L;
        L.Settings.bHistoryEnabled = true;
        L.Emit(Ev(1, TEXT("roll"), 0.0), FVector::ZeroVector);
        L.Emit(Ev(2, TEXT("roll"), 50.0), FVector::ZeroVector);
        TestEqual(TEXT("開著時 2 筆"), L.Num(), 2);
        L.Settings.bHistoryEnabled = false;
        L.Emit(Ev(3, TEXT("roll"), 51.0), FVector::ZeroVector);
        TestEqual(TEXT("關閉後只剩短窗內的"), L.Num(), 2);   // 50.0 與 51.0 都在 2 秒內
    }
    {   // 時間倒退（讀檔／換關）：比現在還晚的舊事件被清掉
        FEntityActionLog L;
        L.Emit(Ev(1, TEXT("roll"), 500.0), FVector::ZeroVector);
        L.Prune(3.0);
        TestEqual(TEXT("倒退後清掉"), L.Num(), 0);
    }
    {   // any 查詢
        FEntityActionLog L;
        L.Emit(Ev(7, TEXT("attack_melee"), 2.0), FVector::ZeroVector);
        L.Emit(Ev(8, TEXT("roll"), 2.05), FVector::ZeroVector);
        TestTrue(TEXT("有人做過攻擊類且通過條件"), L.AnyMatching(FName(TEXT("attack")), 2.1, 0.3f, [](const Activity::FEvent& E) { return E.EntityKey == 7; }));
        TestFalse(TEXT("條件不過"), L.AnyMatching(FName(TEXT("attack")), 2.1, 0.3f, [](const Activity::FEvent& E) { return E.EntityKey == 8; }));
        TestFalse(TEXT("超過視窗"), L.AnyMatching(FName(TEXT("attack")), 3.0, 0.3f, [](const Activity::FEvent&) { return true; }));
    }
    {   // 語句
        Activity::FEvent E = Ev(1, TEXT("attack_melee"), 1.0); E.WhoName = TEXT("哥布林"); E.TargetName = TEXT("你");
        TestEqual(TEXT("主詞＋動詞＋對象"), Describe(E), FString(TEXT("哥布林近戰攻擊 → 你")));
        Activity::FEvent C = Ev(1, TEXT("cast_skill"), 1.0); C.WhoName = TEXT("你"); C.Param = FName(TEXT("火球"));
        TestEqual(TEXT("放技能帶技能名"), Describe(C), FString(TEXT("你施放 火球")));
    }
    return true;
}
#endif
