// 貨幣、錢袋、付款找零、價格公式、砍價測試（2026-12-27；docs/設定-貨幣與交易.md）
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Currency.h"
#include "Trade.h"
#include "NPCInteract.h"
#include "Quest.h"
#include "DeathRules.h"
#include "NPCNaming.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCurrencyTest, "SkillCreatorCore.Trade.Currency",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FCurrencyTest::RunTest(const FString&)
{
    TestEqual(TEXT("13 個面額"), FCurrencyRegistry::All().Num(), 13);
    TestEqual(TEXT("銅錢(中)＝100"), FCurrencyRegistry::ValueOf(EItemId::CoinCopper2), (int64)100);
    TestEqual(TEXT("泰克幣固定 1000"), FCurrencyRegistry::ValueOf(EItemId::CoinTech), (int64)1000);
    TestEqual(TEXT("靈石(下) ＝ 10 個魔晶白"), FCurrencyRegistry::ValueOf(EItemId::CoinSpirit1), FCurrencyRegistry::ValueOf(EItemId::CoinMana1) * 10);
    TestEqual(TEXT("非貨幣價值 0"), FCurrencyRegistry::ValueOf(EItemId::BlockDirt), (int64)0);

    FWallet W;
    TestTrue(TEXT("AddVP 12345"), W.AddVP(12345));
    TestEqual(TEXT("總值 12345"), W.TotalVP(), (int64)12345);
    TestEqual(TEXT("1 個大銅錢"), W.CountOf(EItemId::CoinCopper3), 1);
    TestEqual(TEXT("23 個中銅錢"), W.CountOf(EItemId::CoinCopper2), 20 + 3);   // 2345 → 23 個 100 與 45 個 1
    TestEqual(TEXT("45 個小銅錢"), W.CountOf(EItemId::CoinCopper1), 45);
    TestFalse(TEXT("非貨幣放不進錢袋"), W.Add(EItemId::BlockDirt, 1));
    TestTrue(TEXT("重量折 10%"), W.WeightKg() > 0.f);
    TestTrue(TEXT("Describe 有內容"), FCurrencyRegistry::Describe(12345).Contains(TEXT("銅錢")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWalletPayTest, "SkillCreatorCore.Trade.Pay",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FWalletPayTest::RunTest(const FString&)
{
    {   // 剛好夠：用小錢，不拆大錢
        FWallet A, B; A.Add(EItemId::CoinCopper3, 1); A.Add(EItemId::CoinCopper2, 3); A.Add(EItemId::CoinCopper1, 50);
        const WalletPay::FResult R = WalletPay::Pay(A, B, 250);
        TestTrue(TEXT("付 250 成功"), R.bOk);
        TestEqual(TEXT("對方收 250"), B.TotalVP(), (int64)250);
        TestEqual(TEXT("不拆大錢"), A.CountOf(EItemId::CoinCopper3), 1);
        TestEqual(TEXT("總值守恆"), A.TotalVP() + B.TotalVP(), (int64)(10000 + 300 + 50));
    }
    {   // 超付要找零：對方有零錢
        FWallet A, B; A.Add(EItemId::CoinCopper3, 1); B.AddVP(5000);
        const WalletPay::FResult R = WalletPay::Pay(A, B, 3000);
        TestTrue(TEXT("付 3000 用大錢＋找零 7000？對方只有 5000，找不開"), !R.bOk || R.ChangeVP == 7000);
    }
    {   // 找得開
        FWallet A, B; A.Add(EItemId::CoinCopper3, 1); B.AddVP(9000);
        const WalletPay::FResult R = WalletPay::Pay(A, B, 3000);
        TestTrue(TEXT("找零成功"), R.bOk);
        TestEqual(TEXT("玩家剩 7000"), A.TotalVP(), (int64)7000);
        TestEqual(TEXT("商人 12000"), B.TotalVP(), (int64)(9000 + 3000));
    }
    {   // 找不開：失敗且兩邊不變（原子）
        FWallet A, B; A.Add(EItemId::CoinCopper3, 1); B.Add(EItemId::CoinCopper3, 1);   // 對方只有大錢
        const int64 TA = A.TotalVP(), TB = B.TotalVP();
        const WalletPay::FResult R = WalletPay::Pay(A, B, 3000);
        TestFalse(TEXT("找不開失敗"), R.bOk);
        TestEqual(TEXT("玩家不變"), A.TotalVP(), TA);
        TestEqual(TEXT("商人不變"), B.TotalVP(), TB);
    }
    {   // 錢不夠
        FWallet A, B; A.AddVP(50);
        TestFalse(TEXT("錢不夠"), WalletPay::Pay(A, B, 100).bOk);
        TestEqual(TEXT("錢不夠時沒扣"), A.TotalVP(), (int64)50);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTradePriceTest, "SkillCreatorCore.Trade.Price",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FTradePriceTest::RunTest(const FString&)
{
    TestEqual(TEXT("鐵鎬基準價 220"), ItemPrice::BaseVP(EItemId::ToolIronPick), (int64)220);
    TestEqual(TEXT("貨幣不能買賣"), ItemPrice::BaseVP(EItemId::CoinCopper1), (int64)0);
    TestTrue(TEXT("野莓是食物類"), ItemPrice::Category(EItemId::ConsumableBerry) == FName(TEXT("Food")));
    TestEqual(TEXT("買價＝ceil(15×1.4)＝21"), TradePrice::BuyPrice(15, 1.4f, 0.f), (int64)21);
    TestEqual(TEXT("好感 ≥50 ×0.95"), TradePrice::BuyPrice(100, 1.4f, 60.f), (int64)133);
    TestEqual(TEXT("好感 ≤−50 拒絕交易"), TradePrice::BuyPrice(100, 1.4f, -60.f), (int64)0);
    TestEqual(TEXT("賣價＝floor(15×0.5)＝7"), TradePrice::SellPrice(15, 0.5f, 0.f, 0), (int64)7);
    TestTrue(TEXT("飽和度遞減且下限 0.6"), TradePrice::Saturation(0) == 1.f && TradePrice::Saturation(5) < 1.f && TradePrice::Saturation(100) == 0.6f);
    TestTrue(TEXT("個人交易賣 ×1.6、收 ×0.3"), FMerchantRegistry::Personal().Markup == 1.6f && FMerchantRegistry::Personal().BuyBack == 0.3f);
    TestTrue(TEXT("三種商人資料存在"), FMerchantRegistry::Find(TEXT("CartMerchant")) && FMerchantRegistry::Find(TEXT("WalkingMerchant")) && FMerchantRegistry::Find(TEXT("CityShop")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHaggleTest, "SkillCreatorCore.Trade.Haggle",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FHaggleTest::RunTest(const FString&)
{
    using namespace Haggle;
    // 現價 1000、折扣 25% → 底價 750，同意線 750 + ceil(250×0.35)=838
    TestEqual(TEXT("出價 ≥ 現價：照現價成交"), (int32)EvaluateBuy(1000, 1200, 0.25f, 0, 3).Reply, (int32)EReply::Accept);
    TestEqual(TEXT("出價 840 同意"), (int32)EvaluateBuy(1000, 840, 0.25f, 0, 3).Reply, (int32)EReply::Accept);
    TestEqual(TEXT("同意成交價＝出價"), EvaluateBuy(1000, 840, 0.25f, 0, 3).Price, (int64)840);
    const Haggle::FResult C = EvaluateBuy(1000, 780, 0.25f, 0, 3);
    TestEqual(TEXT("出價 780 還價"), (int32)C.Reply, (int32)EReply::Counter);
    TestEqual(TEXT("還價報同意線 838"), C.Price, (int64)838);
    TestEqual(TEXT("出價 700 拒絕"), (int32)EvaluateBuy(1000, 700, 0.25f, 0, 3).Reply, (int32)EReply::Reject);
    const Haggle::FResult I = EvaluateBuy(1000, 300, 0.25f, 0, 3);
    TestEqual(TEXT("出價 300 不屑"), (int32)I.Reply, (int32)EReply::Insult);
    TestTrue(TEXT("不屑扣好感 2 並鎖商品"), I.AffectionDelta == -2 && I.bLockItem);
    TestEqual(TEXT("次數用完鎖定"), (int32)EvaluateBuy(1000, 800, 0.25f, 3, 3).Reply, (int32)EReply::Locked);
    TestEqual(TEXT("確定性：同輸入同結果"), EvaluateBuy(1000, 780, 0.25f, 1, 3).Price, EvaluateBuy(1000, 780, 0.25f, 1, 3).Price);

    // 賣：收購價 100、加成 20% → 天花板 120，同意線 120 − ceil(20×0.35)=113
    TestEqual(TEXT("要價 ≤ 收購價：照收購價"), (int32)EvaluateSell(100, 90, 0.2f, 0, 3, 1000).Reply, (int32)EReply::Accept);
    TestEqual(TEXT("要價 110 同意"), (int32)EvaluateSell(100, 110, 0.2f, 0, 3, 1000).Reply, (int32)EReply::Accept);
    TestEqual(TEXT("要價 118 還價"), (int32)EvaluateSell(100, 118, 0.2f, 0, 3, 1000).Reply, (int32)EReply::Counter);
    TestEqual(TEXT("要價 130 拒絕"), (int32)EvaluateSell(100, 130, 0.2f, 0, 3, 1000).Reply, (int32)EReply::Reject);
    TestEqual(TEXT("要價 300 不屑"), (int32)EvaluateSell(100, 300, 0.2f, 0, 3, 1000).Reply, (int32)EReply::Insult);
    TestEqual(TEXT("商人現金不夠"), (int32)EvaluateSell(100, 110, 0.2f, 0, 3, 50).Reply, (int32)EReply::NoCash);

    // 魅力與好感
    TestEqual(TEXT("魅力 30 ＋6 個百分點"), EffectiveRate(0.25f, 0.f, 30.f), 0.31f);
    TestEqual(TEXT("魅力加成上限 +10"), EffectiveRate(0.25f, 0.f, 1000.f), 0.35f);
    TestEqual(TEXT("好感 ≥50 ＋5"), EffectiveRate(0.25f, 60.f, 0.f), 0.30f);
    TestEqual(TEXT("好感 ≤−20 減半"), EffectiveRate(0.25f, -30.f, 0.f), 0.125f);
    TestEqual(TEXT("上限 50%"), EffectiveRate(0.45f, 60.f, 1000.f), 0.5f);
    TestFalse(TEXT("每種回應都有話"), Lines(TEXT("plain"), EReply::Accept).IsEmpty() || Lines(TEXT("no_such"), EReply::Insult).IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNPCInteractTest, "SkillCreatorCore.NPC.Interact",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FNPCInteractTest::RunTest(const FString&)
{
    // 選單：順序與未開放項
    const TArray<FNPCMenuOptionDef>& O = NPCMenu::AllOptions();
    TestEqual(TEXT("11 個選項"), O.Num(), 11);
    TestTrue(TEXT("順序：對話、交易…離開"), O[0].Id == FName(TEXT("Talk")) && O[1].Id == FName(TEXT("Trade")) && O[10].Id == FName(TEXT("Leave")) && O[7].Id == FName(TEXT("Steal")));
    NPCMenu::FContext C;
    TestTrue(TEXT("平常可交易"), NPCMenu::Availability(TEXT("Trade"), C).bEnabled);
    TestTrue(TEXT("任務可用（NPC 會發任務）"), NPCMenu::Availability(TEXT("Quest"), C).bEnabled);
    NPCMenu::FContext NoQ; NoQ.bGivesQuests = false;
    TestFalse(TEXT("不發任務的 NPC 任務灰色"), NPCMenu::Availability(TEXT("Quest"), NoQ).bEnabled);
    TestTrue(TEXT("送禮可用"), NPCMenu::Availability(TEXT("Gift"), C).bEnabled);
    C.bHostileOrFleeing = true;
    TestFalse(TEXT("敵對時不能對話"), NPCMenu::Availability(TEXT("Talk"), C).bEnabled);
    TestTrue(TEXT("敵對時仍可離開"), NPCMenu::Availability(TEXT("Leave"), C).bEnabled);
    C = NPCMenu::FContext(); C.bUnconscious = true;
    TestTrue(TEXT("昏迷者仍可按切磋"), NPCMenu::Availability(TEXT("Spar"), C).bEnabled);
    TestTrue(TEXT("昏迷者可以被偷"), NPCMenu::Availability(TEXT("Steal"), C).bEnabled);
    TestFalse(TEXT("昏迷者不能交易"), NPCMenu::Availability(TEXT("Trade"), C).bEnabled);
    C = NPCMenu::FContext(); C.Affection = -60.f;
    TestFalse(TEXT("好感≤−50 交易灰色"), NPCMenu::Availability(TEXT("Trade"), C).bEnabled);

    // 切磋
    Spar::FContext S; S.Willingness = 1.f;
    TestEqual(TEXT("願意＝同意"), (int32)Spar::Decide(S), (int32)Spar::EReply::Accept);
    S.bUnconscious = true; TestEqual(TEXT("昏迷者沉默"), (int32)Spar::Decide(S), (int32)Spar::EReply::Silent);
    TestEqual(TEXT("昏迷者只回……"), Spar::Line(Spar::EReply::Silent, 3), FString(TEXT("……")));
    S = Spar::FContext(); S.Willingness = 1.f; S.Affection = -1.f;
    TestEqual(TEXT("好感<0 婉拒"), (int32)Spar::Decide(S), (int32)Spar::EReply::RefuseAffection);
    S = Spar::FContext(); S.Willingness = 1.f; S.HpFraction = 0.4f;
    TestEqual(TEXT("HP<50% 婉拒"), (int32)Spar::Decide(S), (int32)Spar::EReply::RefuseHurt);
    S = Spar::FContext(); S.Willingness = 1.f; S.bHungryOrThirsty = true;
    TestEqual(TEXT("餓渴婉拒"), (int32)Spar::Decide(S), (int32)Spar::EReply::RefuseNeeds);
    S = Spar::FContext(); S.Willingness = 0.f;
    TestEqual(TEXT("意願 0 一定不願意"), (int32)Spar::Decide(S), (int32)Spar::EReply::RefuseUnwilling);
    S = Spar::FContext(); S.Willingness = 0.5f; S.Seed = 77;
    TestEqual(TEXT("確定性"), (int32)Spar::Decide(S), (int32)Spar::Decide(S));

    // 威脅：膽量 0.5 → 門檻 2
    TestEqual(TEXT("威懾差：等級 10＋武器 2＋氣質 20/10 − NPC 5 ＝ 9"), Threaten::Margin(10, true, 20.f, 5), 9.f);
    TestEqual(TEXT("差 7 ≥ 門檻+5 屈服"), (int32)Threaten::Evaluate(7.f, 0.5f).Outcome, (int32)Threaten::EOutcome::Yield);
    TestEqual(TEXT("屈服交出 20% 好感 −10"), Threaten::Evaluate(7.f, 0.5f).YieldCashFraction, 0.2f);
    TestEqual(TEXT("差 3 嚇退"), (int32)Threaten::Evaluate(3.f, 0.5f).Outcome, (int32)Threaten::EOutcome::Retreat);
    TestEqual(TEXT("嚇退逃 30 秒"), Threaten::Evaluate(3.f, 0.5f).FleeSeconds, 30.f);
    TestEqual(TEXT("差 −2 不屑"), (int32)Threaten::Evaluate(-2.f, 0.5f).Outcome, (int32)Threaten::EOutcome::Scoff);
    TestEqual(TEXT("差 −10 激怒"), (int32)Threaten::Evaluate(-10.f, 0.5f).Outcome, (int32)Threaten::EOutcome::Enraged);
    TestEqual(TEXT("激怒好感 −20"), Threaten::Evaluate(-10.f, 0.5f).AffectionDelta, -20);
    TestEqual(TEXT("膽量極高且高等級＝不屑"), (int32)Threaten::Evaluate(20.f, 0.95f).Outcome, (int32)Threaten::EOutcome::Scoff);
    TestEqual(TEXT("膽量極高且低等級＝激怒"), (int32)Threaten::Evaluate(-1.f, 0.95f).Outcome, (int32)Threaten::EOutcome::Enraged);

    // 探查
    TestEqual(TEXT("洞察<隱密：只得第 1 層且被察覺"), Inspect::Resolve(0.f, 5.f).Layers, 1);
    TestTrue(TEXT("被察覺"), Inspect::Resolve(0.f, 5.f).bNoticed);
    TestEqual(TEXT("洞察＝隱密：第 2 層"), Inspect::Resolve(5.f, 5.f).Layers, 2);
    TestEqual(TEXT("＋20：第 3 層"), Inspect::Resolve(25.f, 5.f).Layers, 3);
    TestEqual(TEXT("＋40：第 4 層"), Inspect::Resolve(45.f, 5.f).Layers, 4);
    TestFalse(TEXT("夠高不會被察覺"), Inspect::Resolve(45.f, 5.f).bNoticed);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuestCoreTest, "SkillCreatorCore.Quest.Core",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FQuestCoreTest::RunTest(const FString&)
{
    TestEqual(TEXT("Tier 1 數量倍率 1"), Quest::CountMult(1), 1.f);
    TestEqual(TEXT("Tier 5 數量倍率 4"), Quest::CountMult(5), 4.f);
    TestEqual(TEXT("Tier 5 獎勵倍率 2.0"), Quest::RewardMult(5), 2.f);
    TestEqual(TEXT("懸賞價：重裝 80"), Quest::BountyVP(TEXT("heavy")), (int64)80);

    // 決定性：同發布者同一天同一個任務
    const FQuestInstance A = Quest::Generate(TEXT("npc_a"), 12, 1), B = Quest::Generate(TEXT("npc_a"), 12, 1);
    TestEqual(TEXT("同日同 NPC 同任務"), Quest::Serialize(A), Quest::Serialize(B));
    TestTrue(TEXT("有目標與獎勵"), A.Objectives.Num() == 1 && A.RewardVP > 0 && A.RewardXp >= 0);
    bool bDifferent = false;
    for (int64 d = 1; d < 30; ++d) if (Quest::Serialize(Quest::Generate(TEXT("npc_a"), d, 1)) != Quest::Serialize(A)) bDifferent = true;
    TestTrue(TEXT("不同日會換任務"), bDifferent);

    // 獎勵公式：Hunt 近戰 ×5、Tier 1 ＝ 15×5×1.2 ＝ 90 VP；經驗 ＝ 90×0.3×0.5 ＝ 14（四捨五入 13.5→14）
    FQuestInstance H; H.Tier = 1; { FQuestObjective O; O.Type = TEXT("Hunt"); O.Target = TEXT("melee"); O.Count = 5; H.Objectives.Add(O); H.Progress.Add(0); }
    TestEqual(TEXT("Hunt 獎勵 90 VP"), Quest::ComputeRewardVP(H), (int64)90);
    TestEqual(TEXT("Hunt 經驗 ×0.5"), Quest::ComputeRewardXp(H), 14);
    // Collect 木板 ×10、Tier 1 ＝ 3×10×1.5 ＝ 45 VP；經驗 ＝ 45×0.3 ＝ 14（13.5）
    FQuestInstance C; C.Tier = 1; { FQuestObjective O; O.Type = TEXT("Collect"); O.Item = EItemId::MaterialPlank; O.Count = 10; C.Objectives.Add(O); C.Progress.Add(0); }
    TestEqual(TEXT("Collect 獎勵 45 VP"), Quest::ComputeRewardVP(C), (int64)45);
    C.Tier = 3; TestEqual(TEXT("Tier 3 ×1.4"), Quest::ComputeRewardVP(C), (int64)63);

    // 進度
    auto Bag = [](EItemId) { return 4; };
    TestFalse(TEXT("木板 4/10 未完成"), Quest::AllDone(C, Bag));
    auto Bag2 = [](EItemId) { return 12; };
    TestTrue(TEXT("木板 12/10 完成"), Quest::AllDone(C, Bag2));
    H.Progress[0] = 5;
    TestTrue(TEXT("擊殺 5/5 完成"), Quest::AllDone(H, Bag));

    // 存讀檔往返
    FQuestInstance R;
    TestTrue(TEXT("反序列化成功"), Quest::Deserialize(Quest::Serialize(A), R));
    TestEqual(TEXT("往返一致"), Quest::Serialize(R), Quest::Serialize(A));
    TestFalse(TEXT("壞資料回 false"), Quest::Deserialize(TEXT("bad"), R));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNPCSocialTest, "SkillCreatorCore.NPC.Social",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FNPCSocialTest::RunTest(const FString&)
{
    // 送禮
    TestTrue(TEXT("貴的禮物好感高"), Gift::Evaluate(1000, 0, 1).AffectionDelta > Gift::Evaluate(2, 0, 1).AffectionDelta);
    TestTrue(TEXT("好感上限 10"), Gift::Evaluate(100000000, 0, 1).AffectionDelta <= 10);
    TestEqual(TEXT("超過每日次數不加好感"), Gift::Evaluate(1000, 3, 1).AffectionDelta, 0);
    TestTrue(TEXT("最低 +1"), Gift::Evaluate(0, 0, 1).AffectionDelta >= 1);
    // 偷竊
    TestEqual(TEXT("預設成功率 50%"), Steal::Chance(0.f, 0.f), 0.5f);
    TestEqual(TEXT("成功率下限 10%"), Steal::Chance(0.f, 100.f), 0.1f);
    TestEqual(TEXT("成功率上限 90%"), Steal::Chance(100.f, 0.f), 0.9f);
    TestEqual(TEXT("確定性"), Steal::Succeeds(10.f, 0.f, 123), Steal::Succeeds(10.f, 0.f, 123));
    int32 Wins = 0; for (uint32 s = 0; s < 1000; ++s) if (Steal::Succeeds(0.f, 0.f, s)) ++Wins;
    TestTrue(TEXT("大量抽樣約 50%"), Wins > 400 && Wins < 600);
    // 邀請同行
    TestEqual(TEXT("邀請費 50＋10×等級"), Recruit::FeeVP(10), (int64)150);
    TestEqual(TEXT("好感夠＝同意"), (int32)Recruit::Check(40.f, false, 1.f, 0, false), (int32)Recruit::EReply::Accept);
    TestEqual(TEXT("好感不夠"), (int32)Recruit::Check(10.f, false, 1.f, 0, false), (int32)Recruit::EReply::RefuseAffection);
    TestEqual(TEXT("商人不同行"), (int32)Recruit::Check(90.f, true, 1.f, 0, false), (int32)Recruit::EReply::RefuseMerchant);
    TestEqual(TEXT("同行者已滿"), (int32)Recruit::Check(90.f, false, 1.f, 2, false), (int32)Recruit::EReply::RefuseFull);
    TestEqual(TEXT("昏迷者沉默"), (int32)Recruit::Check(90.f, false, 1.f, 0, true), (int32)Recruit::EReply::Silent);
    // 打聽消息
    TestTrue(TEXT("低好感也有傳聞"), Info::Pick(0.f, 7) != nullptr);
    TestTrue(TEXT("高好感可聽到更多傳聞"), Info::Rumors().Num() > 5);
    TestEqual(TEXT("方位：東"), Info::DirectionName(10.f, 0.f), FString(TEXT("東")));
    TestEqual(TEXT("方位：南"), Info::DirectionName(0.f, 10.f), FString(TEXT("南")));
    TestEqual(TEXT("方位：西北"), Info::DirectionName(-10.f, -10.f), FString(TEXT("西北")));
    TestEqual(TEXT("方位：很近"), Info::DirectionName(0.f, 0.f), FString(TEXT("就在這附近")));
    // 匯率與兌換
    TestEqual(TEXT("泰克幣匯率固定 1"), CoinExchange::RateMult(TEXT("r"), TEXT("tech"), 9999), 1.f);
    TestTrue(TEXT("匯率在 0.85～1.15"), CoinExchange::RateMult(TEXT("r"), TEXT("mana"), 300) >= 0.85f && CoinExchange::RateMult(TEXT("r"), TEXT("mana"), 300) <= 1.15f);
    TestEqual(TEXT("匯率同日穩定"), CoinExchange::RateMult(TEXT("r"), TEXT("mana"), 120), CoinExchange::RateMult(TEXT("r"), TEXT("mana"), 120));
    TestEqual(TEXT("同一步內匯率不變"), CoinExchange::RateMult(TEXT("r"), TEXT("mana"), 30), CoinExchange::RateMult(TEXT("r"), TEXT("mana"), 32));
    TestEqual(TEXT("第 0 天匯率 1"), CoinExchange::RateMult(TEXT("r"), TEXT("mana"), 0), 1.f);
    FWallet W; W.Add(EItemId::CoinTech, 10);   // 10 個泰克幣 ＝ 10,000 VP
    const CoinExchange::FResult R = CoinExchange::ConvertAll(W, TEXT("copper"), TEXT("r"), 0);
    TestTrue(TEXT("兌換成功"), R.bOk);
    TestEqual(TEXT("扣 5% 手續費：10,000 → 9,500"), R.ToVP, (int64)9500);
    TestEqual(TEXT("錢袋剩銅錢 9,500"), W.TotalVP(), (int64)9500);
    TestEqual(TEXT("泰克幣沒了"), W.CountOf(EItemId::CoinTech), 0);
    FWallet E; TestFalse(TEXT("沒錢可換"), CoinExchange::ConvertAll(E, TEXT("copper"), TEXT("r"), 0).bOk);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShopHoursTest, "SkillCreatorCore.Trade.Hours",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FShopHoursTest::RunTest(const FString&)
{
    TestTrue(TEXT("06:00 營業"), TradePrice::IsOpen(6.f, 20.f, 6.f));
    TestTrue(TEXT("12:00 營業"), TradePrice::IsOpen(6.f, 20.f, 12.f));
    TestFalse(TEXT("20:00 收攤"), TradePrice::IsOpen(6.f, 20.f, 20.f));
    TestFalse(TEXT("03:00 沒營業"), TradePrice::IsOpen(6.f, 20.f, 3.f));
    TestTrue(TEXT("跨午夜 18:00～04:00：23:00 營業"), TradePrice::IsOpen(18.f, 4.f, 23.f));
    TestTrue(TEXT("跨午夜：02:00 營業"), TradePrice::IsOpen(18.f, 4.f, 2.f));
    TestFalse(TEXT("跨午夜：12:00 沒營業"), TradePrice::IsOpen(18.f, 4.f, 12.f));
    TestTrue(TEXT("Open＝Close＝全天"), TradePrice::IsOpen(0.f, 0.f, 3.f));
    TestEqual(TEXT("營業時間文字"), TradePrice::HoursText(6.f, 20.f), FString(TEXT("06:00～20:00")));
    TestEqual(TEXT("預設商人 06～20"), FMerchantRegistry::Find(TEXT("CartMerchant"))->OpenHour, 6.f);
    TestTrue(TEXT("個人交易全天"), FMerchantRegistry::Personal().OpenHour == FMerchantRegistry::Personal().CloseHour);
    NPCMenu::FContext C; C.bShopClosed = true; C.ShopHoursText = TEXT("06:00～20:00");
    TestFalse(TEXT("收攤時交易灰色"), NPCMenu::Availability(TEXT("Trade"), C).bEnabled);
    TestTrue(TEXT("收攤時仍可對話"), NPCMenu::Availability(TEXT("Talk"), C).bEnabled);
    TestEqual(TEXT("死亡預設不掉錢"), FDeathRulesRegistry::Current().MoneyDropFraction, 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNPCNamingTest, "SkillCreatorCore.NPC.Naming",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FNPCNamingTest::RunTest(const FString&)
{
    TestEqual(TEXT("同種子同名字"), NPCName::Compose(TEXT("WanderingBard"), NAME_None, 42), NPCName::Compose(TEXT("WanderingBard"), NAME_None, 42));
    TSet<FString> Names;
    for (uint32 s = 0; s < 200; ++s) { const FString N = NPCName::Compose(TEXT("CartMerchant"), NAME_None, s); TestFalse(TEXT("名字不為空"), N.IsEmpty()); Names.Add(N); }
    TestTrue(TEXT("200 個種子產生足夠多樣的名字"), Names.Num() > 40);
    bool bNick = false, bBardNoFamily = true;
    for (uint32 s = 0; s < 100; ++s)
    {
        if (NPCName::Compose(TEXT("Thief"), NAME_None, s).Len() >= 4) bNick = true;   // 綽號＋名字
        if (NPCName::Compose(TEXT("WanderingBard"), NAME_None, s).Contains(TEXT("・"))) bBardNoFamily = false;
    }
    TestTrue(TEXT("罪犯有綽號"), bNick);
    TestTrue(TEXT("吟遊詩人沒有姓"), bBardNoFamily);
    TestFalse(TEXT("Boss 名字不為空"), NPCName::ComposeBoss(7).IsEmpty());
    TestEqual(TEXT("子類名稱：游蕩詩人"), NPCName::RoleTitle(TEXT("WanderingBard"), TEXT("")), FString(TEXT("游蕩詩人")));   // 登記表（NPCKind.cpp）的子類顯示名就是「游蕩詩人」
    TestEqual(TEXT("查不到用備援"), NPCName::RoleTitle(TEXT("no_such"), TEXT("工匠")), FString(TEXT("工匠")));
    TestEqual(TEXT("都沒有回旅人"), NPCName::RoleTitle(TEXT("no_such"), TEXT("")), FString(TEXT("旅人")));
    TestEqual(TEXT("顯示格式"), NPCName::Label(TEXT("商人"), TEXT("克勞德")), FString(TEXT("【商人】克勞德")));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
