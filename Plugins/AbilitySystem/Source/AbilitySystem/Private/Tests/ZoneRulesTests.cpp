#include "Misc/AutomationTest.h"
#include "ZoneRules.h"
#include "TotemLibrary.h"
#include "ManaPriority.h"

#if WITH_DEV_AUTOMATION_TESTS

// 領域規則（docs/plan-zone-container.md P2）：設定讀取、進入／離開差集、每隔 N 秒累積、壽命、輪流上限

namespace
{
    FZoneState MakeState(EZoneWhen When, float Interval, float Seconds = 10.f)
    {
        FZoneConfig C; C.When = When; C.Interval = Interval; C.Seconds = Seconds;
        FZoneState S; S.Init(C);
        return S;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZoneRulesConfigTest, "AbilitySystem.Zone.Config",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FZoneRulesConfigTest::RunTest(const FString&)
{
    const FZoneConfig D = FZoneConfig::FromEngravings({});
    TestTrue(TEXT("預設：半徑 8、限時 10 秒、敵人、每 1 秒、固定在放置處、不封鎖"),
        FMath::IsNearlyEqual(D.RadiusUnits, 8.f) && D.Life == EZoneLife::Timed && FMath::IsNearlyEqual(D.Seconds, 10.f) && D.Targets == EZoneTargets::Enemy
        && D.When == EZoneWhen::Tick && FMath::IsNearlyEqual(D.Interval, 1.f) && D.Anchor == EZoneAnchor::Place && D.BlockKey.IsNone());

    TArray<FEngraveData> E;
    FEngraveData R = *FTotemLibrary::FindEngraving(TEXT("zone_range")); R.Params.Add(TEXT("radius"), TEXT("12")); E.Add(R);
    FEngraveData L = *FTotemLibrary::FindEngraving(TEXT("zone_lifetime")); L.Params.Add(TEXT("mode"), TEXT("toggle")); E.Add(L);
    FEngraveData T = *FTotemLibrary::FindEngraving(TEXT("zone_trigger")); T.Params.Add(TEXT("when"), TEXT("enter")); E.Add(T);
    FEngraveData G = *FTotemLibrary::FindEngraving(TEXT("zone_target")); G.Params.Add(TEXT("target"), TEXT("ally")); E.Add(G);
    FEngraveData A = *FTotemLibrary::FindEngraving(TEXT("zone_anchor")); A.Params.Add(TEXT("anchor"), TEXT("caster")); E.Add(A);
    FEngraveData B = *FTotemLibrary::FindEngraving(TEXT("zone_block")); B.Points = 3; E.Add(B);
    const FZoneConfig C = FZoneConfig::FromEngravings(E);
    TestTrue(TEXT("讀回：半徑 12、開關、進入時、友方、跟著施放者"),
        FMath::IsNearlyEqual(C.RadiusUnits, 12.f) && C.Life == EZoneLife::Toggle && C.When == EZoneWhen::Enter && C.Targets == EZoneTargets::Ally && C.Anchor == EZoneAnchor::Caster);
    TestTrue(TEXT("持續封鎖：預設封鎖所有技能、優先級加成 3"), C.BlockKey == FName(TEXT("all")) && C.PriorityBonus == 3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZoneRulesStepTest, "AbilitySystem.Zone.Step",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FZoneRulesStepTest::RunTest(const FString&)
{
    {   // 進入時／離開時：只報差集
        FZoneState S = MakeState(EZoneWhen::Enter, 1.f);
        FZoneEvents Ev;
        FZoneRules::Step(S, 0.1f, { 1, 2 }, Ev);
        TestEqual(TEXT("第一幀 2 人進入"), Ev.Enter.Num(), 2);
        Ev = FZoneEvents(); FZoneRules::Step(S, 0.1f, { 1, 2, 3 }, Ev);
        TestTrue(TEXT("只有新來的 3 進入"), Ev.Enter.Num() == 1 && Ev.Enter[0] == 3);
        Ev = FZoneEvents(); FZoneRules::Step(S, 0.1f, { 1, 2, 3 }, Ev);
        TestEqual(TEXT("沒變化不報"), Ev.Enter.Num(), 0);
        FZoneState X = MakeState(EZoneWhen::Exit, 1.f);
        Ev = FZoneEvents(); FZoneRules::Step(X, 0.1f, { 1, 2 }, Ev);
        TestEqual(TEXT("離開模式：進入不報"), Ev.Exit.Num() + Ev.Enter.Num(), 0);
        Ev = FZoneEvents(); FZoneRules::Step(X, 0.1f, { 2 }, Ev);
        TestTrue(TEXT("1 離開"), Ev.Exit.Num() == 1 && Ev.Exit[0] == 1);
    }
    {   // 每隔 N 秒：累積、跨多個間隔
        FZoneState S = MakeState(EZoneWhen::Tick, 1.f);
        FZoneEvents Ev;
        FZoneRules::Step(S, 0.6f, { 1, 2 }, Ev);
        TestEqual(TEXT("0.6 秒還沒到"), Ev.Tick.Num(), 0);
        FZoneRules::Step(S, 0.5f, { 1, 2 }, Ev);
        TestEqual(TEXT("累積到 1.1 秒：2 人各一次"), Ev.Tick.Num(), 2);
        Ev = FZoneEvents(); FZoneRules::Step(S, 2.5f, { 1 }, Ev);
        TestEqual(TEXT("一幀 2.5 秒＋剩 0.1：跨 2 個間隔，1 人各一次"), Ev.Tick.Num(), 2);
        Ev = FZoneEvents(); FZoneRules::Step(S, 100.f, { 1 }, Ev);
        TestEqual(TEXT("一幀補跑上限 4 次"), Ev.Tick.Num(), FZoneRules::MaxTickRunsPerStep);
    }
    {   // 上限 20、輪流
        FZoneState S = MakeState(EZoneWhen::Tick, 1.f);
        TArray<int32> Many; for (int32 i = 0; i < 30; ++i) Many.Add(i);
        FZoneEvents Ev; FZoneRules::Step(S, 1.f, Many, Ev);
        TestEqual(TEXT("一次最多 20 個目標"), Ev.Tick.Num(), FZoneRules::MaxTargetsPerTrigger);
        TestTrue(TEXT("第一輪從 0 開始"), Ev.Tick[0] == 0 && Ev.Tick.Last() == 19);
        Ev = FZoneEvents(); FZoneRules::Step(S, 1.f, Many, Ev);
        TestTrue(TEXT("第二輪接著 20，繞回 0～9"), Ev.Tick[0] == 20 && Ev.Tick[10] == 0 && Ev.Tick.Last() == 9);
    }
    {   // 壽命
        FZoneState S = MakeState(EZoneWhen::Tick, 1.f, 3.f);
        FZoneEvents Ev;
        TestTrue(TEXT("2 秒還活著"), FZoneRules::Step(S, 2.f, {}, Ev));
        TestFalse(TEXT("再 1.5 秒到期"), FZoneRules::Step(S, 1.5f, {}, Ev));
        FZoneConfig C; C.Life = EZoneLife::Toggle; C.Seconds = 1.f;
        FZoneState T; T.Init(C);
        TestTrue(TEXT("開關式不會自己到期"), FZoneRules::Step(T, 99.f, {}, Ev));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZoneRulesBlockTest, "AbilitySystem.Zone.Block",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FZoneRulesBlockTest::RunTest(const FString&)
{
    auto Rule = [](uint64 Owner, int32 Serial, int32 Prio, const TCHAR* Key) { FZoneBlockRule R; R.OwnerKey = Owner; R.Serial = Serial; R.Priority = Prio; R.Key = FName(Key); return R; };
    {   // 技能的元素／法則 Id
        const TArray<FName> K = FZoneRules::SkillKeysFromEngraveIds({ TEXT("elem_fire"), TEXT("law_time"), TEXT("white_dmg"), TEXT("elem_fire") });
        TestTrue(TEXT("取出 fire、time，重複與其他刻印不算"), K.Num() == 2 && K.Contains(FName(TEXT("fire"))) && K.Contains(FName(TEXT("time"))));
        TestTrue(TEXT("all 涵蓋沒有元素的技能；fire 不涵蓋沒元素的技能"), FZoneRules::KeyCovers(TEXT("all"), {}) && !FZoneRules::KeyCovers(TEXT("fire"), {}) && FZoneRules::KeyCovers(TEXT("fire"), K));
    }
    {   // 封鎖 MP：所有 MP、某一種 MP 類型
        FSpellArray Sp; Sp.BaseMpCost = 5.f; FSpellSlot S1; S1.ManaTypeKey = TEXT("mo_fa"); Sp.Slots.Add(S1);
        const TArray<FName> K = FZoneRules::MpKeysFromSpell(Sp);
        TestTrue(TEXT("技能用魔法：mp:mo_fa、mp_any"), K.Contains(FName(TEXT("mp:mo_fa"))) && K.Contains(FName(TEXT("mp_any"))));
        TestTrue(TEXT("所有 MP 涵蓋用到 MP 的技能；某一種 MP 只涵蓋用那種的"),
            FZoneRules::KeyCovers(TEXT("mp_all"), K) && FZoneRules::KeyCovers(TEXT("mp:mo_fa"), K) && !FZoneRules::KeyCovers(TEXT("mp:wu_dao"), K));
        TestFalse(TEXT("沒有 MP 消耗的技能不被「所有 MP」涵蓋"), FZoneRules::KeyCovers(TEXT("mp_all"), {}));
    }
    {   // 封鎖 MP 改比 MP 類型優先級：領域者的 MP 至少等於對象技能的 MP 才封得住；技能優先級不影響
        FZoneBlockRule R; R.OwnerKey = 1; R.Serial = 1; R.Priority = 0; R.Key = TEXT("mp_all"); R.ManaPrio = 2;
        const TArray<FZoneBlockRule> Rules = { R };
        const TArray<FName> K = { FName(TEXT("mp_any")) };
        TestEqual(TEXT("領域 MP 2 封得住 MP 2 的技能（技能優先級再高也一樣）"), FZoneRules::FindBlocking(Rules, K, 9, 2), 0);
        TestEqual(TEXT("封得住 MP 1 的技能"), FZoneRules::FindBlocking(Rules, K, 9, 1), 0);
        TestEqual(TEXT("封不住 MP 3 的技能"), FZoneRules::FindBlocking(Rules, K, 0, 3), INDEX_NONE);
        TestTrue(TEXT("mp 開頭的 Key 才算封鎖 MP"), FZoneRules::IsMpKey(TEXT("mp:mo_fa")) && FZoneRules::IsMpKey(TEXT("mp_all")) && !FZoneRules::IsMpKey(TEXT("fire")) && !FZoneRules::IsMpKey(TEXT("all")));
    }
    {   // 優先級：技能優先級「不高於」領域才被擋（設計稿 §11.3）
        const TArray<FZoneBlockRule> R = { Rule(1, 1, 2, TEXT("fire")) };
        const TArray<FName> Fire = { FName(TEXT("fire")) };
        TestEqual(TEXT("優先級 1 的火技能被優先級 2 的領域擋住"), FZoneRules::FindBlocking(R, Fire, 1), 0);
        TestEqual(TEXT("同級也擋（不高於）"), FZoneRules::FindBlocking(R, Fire, 2), 0);
        TestEqual(TEXT("更高優先級無視封鎖"), FZoneRules::FindBlocking(R, Fire, 3), INDEX_NONE);
        TestEqual(TEXT("水技能不在封鎖對象裡"), FZoneRules::FindBlocking(R, { FName(TEXT("water")) }, 1), INDEX_NONE);
    }
    {   // 領域對領域：高的壓制低的、同級後生效的優先、同一個人的不互相壓制
        TArray<FZoneBlockRule> R = { Rule(1, 1, 2, TEXT("fire")), Rule(2, 2, 3, TEXT("all")) };
        TestTrue(TEXT("優先級高的壓制低的"), FZoneRules::IsSuppressed(R, 0) && !FZoneRules::IsSuppressed(R, 1));
        TestEqual(TEXT("被壓制的封鎖不生效，只剩 all"), FZoneRules::FindBlocking(R, { FName(TEXT("fire")) }, 1), 1);
        R = { Rule(1, 1, 2, TEXT("fire")), Rule(2, 2, 2, TEXT("fire")) };
        TestTrue(TEXT("同級：後生效的壓制先生效的"), FZoneRules::IsSuppressed(R, 0) && !FZoneRules::IsSuppressed(R, 1));
        R = { Rule(1, 1, 2, TEXT("fire")), Rule(1, 2, 5, TEXT("water")) };
        TestFalse(TEXT("同一個擁有者的領域不互相壓制"), FZoneRules::IsSuppressed(R, 0));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZoneManaPriorityTest, "AbilitySystem.Zone.ManaPriority",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FZoneManaPriorityTest::RunTest(const FString&)
{
    FManaPriority::LoadDefaults();
    TestTrue(TEXT("預設層次：武道 1、仙道 2、奧術 3、星能 4、概念 5、神力 6、尋能 7"),
        FManaPriority::Of(TEXT("wu_dao")) == 1 && FManaPriority::Of(TEXT("fa_dao")) == 1 && FManaPriority::Of(TEXT("xian_dao")) == 2 && FManaPriority::Of(TEXT("mo_fa")) == 2
        && FManaPriority::Of(TEXT("ao_shu")) == 3 && FManaPriority::Of(TEXT("xing_neng")) == 4 && FManaPriority::Of(TEXT("gai_nian")) == 5 && FManaPriority::Of(TEXT("shen_li")) == 6 && FManaPriority::Of(TEXT("xun_neng")) == 7 && FManaPriority::Of(TEXT("gui_dao")) == 1 && FManaPriority::Of(TEXT("ji_neng")) == 1);
    TestEqual(TEXT("多個 MP 類型混用取最高層"), FManaPriority::MaxOf({ FName(TEXT("wu_dao")), FName(TEXT("ao_shu")), FName(TEXT("mo_fa")) }), 3);
    TestEqual(TEXT("沒有 MP 類型＝0"), FManaPriority::MaxOf({}), 0);
    FManaPriority::Reset();
    TestTrue(TEXT("清空後沒有資料：所有 MP 類型都是 0，彼此至少相等"), FManaPriority::Of(TEXT("mo_fa")) == 0 && FManaPriority::AtLeast(FManaPriority::Of(TEXT("mo_fa")), FManaPriority::Of(TEXT("wu_dao"))));
    FManaPriority::Set(TEXT("wu_dao"), 3);
    TestTrue(TEXT("低的解不了高的，同級與更高可以"), !FManaPriority::AtLeast(FManaPriority::Of(TEXT("mo_fa")), FManaPriority::Of(TEXT("wu_dao")))
        && FManaPriority::AtLeast(FManaPriority::Of(TEXT("wu_dao")), FManaPriority::Of(TEXT("wu_dao"))) && FManaPriority::AtLeast(5, FManaPriority::Of(TEXT("wu_dao"))));
    FManaPriority::LoadDefaults();
    const FEngraveData* R = FTotemLibrary::FindEngraving(TEXT("green_zone_resist"));
    TestTrue(TEXT("抵擋領域是綠色修飾刻印"), R && R->Category == EEngraveCategory::Modifier && R->Color == EEngraveColor::Green);
    const FEngraveData* D = FTotemLibrary::FindEngraving(TEXT("act_zone_dispel"));
    TestTrue(TEXT("解除領域是動作刻印，領域圖騰 domain_dispel 對應它"), D && D->Category == EEngraveCategory::Action && FTotemLibrary::DefaultActionEngraveId().FindRef(TEXT("domain_dispel")) == FName(TEXT("act_zone_dispel")));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
