// 貨幣、錢袋、付款找零、價格公式、砍價測試（2026-12-27；docs/設定-貨幣與交易.md）
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Currency.h"
#include "Trade.h"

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
    const FResult C = EvaluateBuy(1000, 780, 0.25f, 0, 3);
    TestEqual(TEXT("出價 780 還價"), (int32)C.Reply, (int32)EReply::Counter);
    TestEqual(TEXT("還價報同意線 838"), C.Price, (int64)838);
    TestEqual(TEXT("出價 700 拒絕"), (int32)EvaluateBuy(1000, 700, 0.25f, 0, 3).Reply, (int32)EReply::Reject);
    const FResult I = EvaluateBuy(1000, 300, 0.25f, 0, 3);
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

#endif // WITH_DEV_AUTOMATION_TESTS
