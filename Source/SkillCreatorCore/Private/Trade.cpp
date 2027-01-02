#include "Trade.h"
#include "DiagLog.h"
#include "ItemRegistry.h"
#include "Currency.h"

// ── 基準價 ─────────────────────────────────────────────────────────────────
static const TMap<EItemId, int64>& PriceTable()
{
    static const TMap<EItemId, int64> T = []()
    {
        TMap<EItemId, int64> M;
        // docs/設定-貨幣與交易.md §四（數值【我補的，待確認】）
        M.Add(EItemId::BlockDirt, 1);  M.Add(EItemId::BlockSand, 1);  M.Add(EItemId::BlockAsh, 1);
        M.Add(EItemId::MaterialStick, 1); M.Add(EItemId::BlockStone, 2);
        M.Add(EItemId::ConsumableBerry, 2); M.Add(EItemId::OakFruit, 3);
        M.Add(EItemId::MaterialPlank, 3); M.Add(EItemId::ConsumableTorch, 4);
        M.Add(EItemId::OreCoal, 6); M.Add(EItemId::OreCopperRaw, 8); M.Add(EItemId::OreTinRaw, 10); M.Add(EItemId::OreIronRaw, 15);
        M.Add(EItemId::MaterialGlass, 12); M.Add(EItemId::ToolFlintSteel, 25); M.Add(EItemId::MaterialFlint, 6);
        M.Add(EItemId::IngotCopper, 20); M.Add(EItemId::IngotTin, 25); M.Add(EItemId::IngotIron, 45);
        M.Add(EItemId::OreLeadRaw, 12); M.Add(EItemId::IngotLead, 30);
        M.Add(EItemId::OreSilverRaw, 40); M.Add(EItemId::IngotSilver, 100);
        M.Add(EItemId::OreTungstenRaw, 60); M.Add(EItemId::IngotTungsten, 140);
        M.Add(EItemId::OrePlatinumRaw, 120); M.Add(EItemId::IngotPlatinum, 400);
        M.Add(EItemId::OreGoldRaw, 80); M.Add(EItemId::IngotGold, 250);
        M.Add(EItemId::OreMagicCrystal, 600); M.Add(EItemId::OreDiamond, 300);
        M.Add(EItemId::OreSulfur, 12); M.Add(EItemId::OreMagnetite, 25);
        M.Add(EItemId::MaterialCharcoal, 5); M.Add(EItemId::MaterialCrystal, 60);
        M.Add(EItemId::WeaponWoodSword, 40); M.Add(EItemId::WeaponStoneSword, 90);
        M.Add(EItemId::EquipLeatherHelmet, 60); M.Add(EItemId::EquipLeatherPants, 90);
        M.Add(EItemId::EquipLeatherBoots, 60);  M.Add(EItemId::EquipLeatherArmor, 140);
        M.Add(EItemId::ToolWoodShovel, 30); M.Add(EItemId::ToolIronPick, 220);
        M.Add(EItemId::PlaceableFurnace, 90); M.Add(EItemId::PlaceableAnvil, 150);
        // 2026-12-27 新物品
        M.Add(EItemId::MaterialHide, 5); M.Add(EItemId::MaterialLeather, 10);
        M.Add(EItemId::MaterialGrassRope, 3); M.Add(EItemId::MaterialRope, 6); M.Add(EItemId::MaterialBottle, 6);
        M.Add(EItemId::MaterialGunpowder, 10); M.Add(EItemId::ConsumableBomb, 60); M.Add(EItemId::BlockCrystalLamp, 80);
        M.Add(EItemId::PlaceableBed, 120); M.Add(EItemId::BlockIce, 3); M.Add(EItemId::MaterialSpiderSilk, 4); M.Add(EItemId::Weed, 1);
        return M;
    }();
    return T;
}

namespace ItemPrice
{
    static int64 FromFormula(EItemId Item)
    {
        const FItemData& D = FItemRegistry::Get(Item);
        if (D.Id == EItemId::None) { SC_EXIT(CoreExit, "PriceTable", "D_Id_EItemId_None"); return 0; }
        if (D.bIsFood && D.FoodSatiety > 0.f) { SC_EXIT(CoreExit, "PriceTable", "D_bIsFood_D_FoodSatiety_0_f"); return FMath::Max<int64>(1, FMath::RoundToInt(D.FoodSatiety * 0.35f)); }
        if (D.bIsWeapon) { SC_EXIT(CoreExit, "PriceTable", "D_bIsWeapon"); return FMath::Max<int64>(1, FMath::RoundToInt(D.AtkMult * 40.f)); }
        if (D.bIsTool)
        {
            const float Power = FMath::Max3(D.PickPower, D.AxePower, D.DrillPower);
            SC_EXIT(CoreExit, "PriceTable", "D_bIsTool");
            return FMath::RoundToInt(20.f + 400.f * Power);
        }
        if (!D.EquipSlot.IsNone()) { SC_EXIT(CoreExit, "PriceTable", "D_EquipSlot_IsNone"); return FMath::Max<int64>(10, FMath::RoundToInt(D.DefFlat * 40.f)); }
        if (D.bIsPlaceable) { SC_EXIT(CoreExit, "PriceTable", "D_bIsPlaceable"); return 2; }
        return 0;
    }

    int64 BaseVP(EItemId Item)
    {
        if (Item == EItemId::None || FCurrencyRegistry::IsCoin(Item)) { SC_EXIT(CoreExit, "PriceTable", "Item_EItemId_None_FCurrencyRegistry_IsCoin_Item"); return 0; }
        if (const int64* P = PriceTable().Find(Item)) { SC_EXIT(CoreExit, "PriceTable", "const_int64_P_PriceTable_Find_Item"); return *P; }
        return FromFormula(Item);
    }

    FName Category(EItemId Item)
    {
        if (Item == EItemId::None || FCurrencyRegistry::IsCoin(Item) || BaseVP(Item) <= 0) { SC_EXIT(CoreExit, "PriceTable", "Item_EItemId_None_FCurrencyRegistry_IsCoin_Item_BaseVP_I"); return NAME_None; }
        const FItemData& D = FItemRegistry::Get(Item);
        if (D.bIsFood) { SC_EXIT(CoreExit, "PriceTable", "D_bIsFood"); return TEXT("Food"); }
        if (D.bIsWeapon || D.bIsTool || !D.EquipSlot.IsNone()) { SC_EXIT(CoreExit, "PriceTable", "D_bIsWeapon_D_bIsTool_D_EquipSlot_IsNone"); return TEXT("Gear"); }
        const FString N = D.DisplayName.ToString();
        if (N.Contains(TEXT("礦")) || N.Contains(TEXT("錠")) || N.Contains(TEXT("鑽石")) || N.Contains(TEXT("硫磺")) || N.Contains(TEXT("煤"))) { SC_EXIT(CoreExit, "PriceTable", "N_Contains_TEXT_N_Contains_TEXT_N_Contains_TEXT_N_Contai"); return TEXT("Ore"); }
        if (D.bIsPlaceable) { SC_EXIT(CoreExit, "PriceTable", "D_bIsPlaceable"); return TEXT("Block"); }
        return TEXT("Misc");
    }
}

// ── 商人資料 ───────────────────────────────────────────────────────────────
const TArray<FMerchantDef>& FMerchantRegistry::All()
{
    static const TArray<FMerchantDef> T = []()
    {
        TArray<FMerchantDef> Out;
        auto Add = [&Out](const TCHAR* Id) -> FMerchantDef& { FMerchantDef& D = Out.AddDefaulted_GetRef(); D.Id = FName(Id); return D; };
        { FMerchantDef& D = Add(TEXT("CartMerchant"));    D.StockSlots = 12; D.Markup = 1.4f;  D.BuyBack = 0.5f; D.MaxDiscount = 0.25f; D.MaxBuyBonus = 0.15f;
          D.BuyCategories = { TEXT("Ore"), TEXT("Block"), TEXT("Food"), TEXT("Gear") }; }
        { FMerchantDef& D = Add(TEXT("WalkingMerchant")); D.StockSlots = 8;  D.Markup = 1.4f;  D.BuyBack = 0.4f; D.MaxDiscount = 0.30f; D.MaxBuyBonus = 0.20f;
          D.BuyCategories = { TEXT("Food"), TEXT("Misc") }; }
        { FMerchantDef& D = Add(TEXT("CityShop"));        D.bFixedShop = true; D.StockSlots = 20; D.Markup = 1.25f; D.BuyBack = 0.5f; D.MaxDiscount = 0.10f; D.MaxBuyBonus = 0.10f;
          D.BuyCategories = { TEXT("Ore"), TEXT("Block"), TEXT("Food"), TEXT("Gear") }; }
        return Out;
    }();
    return T;
}

const FMerchantDef* FMerchantRegistry::Find(FName Id)
{
    for (const FMerchantDef& D : All()) if (D.Id == Id) return &D;
    return nullptr;
}

const FMerchantDef& FMerchantRegistry::Personal()
{
    static const FMerchantDef P = []()
    {
        FMerchantDef D; D.Id = TEXT("Personal"); D.StockSlots = 30; D.Markup = 1.6f; D.BuyBack = 0.3f;
        D.MaxDiscount = 0.15f; D.MaxBuyBonus = 0.10f; D.CashFactor = 0.5f;
        D.OpenHour = 0.f; D.CloseHour = 0.f;   // 個人交易不受營業時間限制
        return D;
    }();
    return P;
}

// ── 價格公式 ───────────────────────────────────────────────────────────────
bool TradePrice::IsOpen(float Open, float Close, float Hour)
{
    if (FMath::IsNearlyEqual(Open, Close)) { SC_EXIT(CoreExit, "TradePrice::IsOpen", "FMath_IsNearlyEqual_Open_Close"); return true; }
    if (Open < Close) { SC_EXIT(CoreExit, "TradePrice::IsOpen", "Open_Close"); return Hour >= Open && Hour < Close; }
    return Hour >= Open || Hour < Close;                                // 跨午夜（例如 18:00～04:00）
}

FString TradePrice::HoursText(float Open, float Close)
{
    if (FMath::IsNearlyEqual(Open, Close)) { SC_EXIT(CoreExit, "TradePrice::HoursText", "FMath_IsNearlyEqual_Open_Close"); return TEXT("全天營業"); }
    auto Fmt = [](float H) { const int32 M = FMath::RoundToInt(H * 60.f) % 1440; return FString::Printf(TEXT("%02d:%02d"), M / 60, M % 60); };
    return Fmt(Open) + TEXT("～") + Fmt(Close);
}

float TradePrice::RelationFactor(float Affection)
{
    if (Affection <= -50.f) { SC_EXIT(CoreExit, "TradePrice::RelationFactor", "Affection_50_f"); return -1.f; }
    if (Affection >= 50.f) { SC_EXIT(CoreExit, "TradePrice::RelationFactor", "Affection_50_f"); return 0.95f; }
    return 1.f;
}

float TradePrice::Saturation(int32 N)
{
    return FMath::Max(0.6f, 1.f - 0.02f * static_cast<float>(FMath::Max(0, N)));
}

int64 TradePrice::BuyPrice(int64 Base, float Markup, float Affection, float Region, float Event)
{
    const float Rel = RelationFactor(Affection);
    if (Base <= 0 || Rel < 0.f) { SC_EXIT(CoreExit, "TradePrice::BuyPrice", "Base_0_Rel_0_f"); return 0; }
    return static_cast<int64>(FMath::CeilToDouble(static_cast<double>(Base) * Region * Markup * Rel * Event));
}

int64 TradePrice::SellPrice(int64 Base, float BuyBack, float Affection, int32 AlreadySoldCount, float Region, float Event)
{
    if (Base <= 0 || RelationFactor(Affection) < 0.f) { SC_EXIT(CoreExit, "TradePrice::SellPrice", "Base_0_RelationFactor_Affection_0_f"); return 0; }
    const double V = static_cast<double>(Base) * Region * BuyBack * Event * Saturation(AlreadySoldCount);
    return static_cast<int64>(FMath::FloorToDouble(V));
}

int64 TradePrice::InitialCash(int64 StockValueVP, float CashFactor)
{
    return static_cast<int64>(static_cast<double>(StockValueVP) * CashFactor);
}

// ── 砍價 ───────────────────────────────────────────────────────────────────
float Haggle::EffectiveRate(float BaseRate, float Affection, float Charm)
{
    float R = BaseRate;
    if (Affection >= 50.f) R += 0.05f;
    else if (Affection <= -20.f) R *= 0.5f;
    R += FMath::Min(0.10f, 0.002f * FMath::Max(0.f, Charm));
    return FMath::Clamp(R, 0.f, 0.5f);
}

Haggle::FResult Haggle::EvaluateBuy(int64 Listed, int64 Offer, float EffMaxDiscount, int32 AttemptsUsed, int32 MaxAttempts)
{
    FResult R;
    if (Listed <= 0 || Offer <= 0) { SC_EXIT(CoreExit, "Haggle::EvaluateBuy", "Listed_0_Offer_0"); R.Reply = EReply::Invalid; return R; }
    if (AttemptsUsed >= MaxAttempts) { SC_EXIT(CoreExit, "Haggle::EvaluateBuy", "AttemptsUsed_MaxAttempts"); R.Reply = EReply::Locked; return R; }
    if (Offer >= Listed) { SC_EXIT(CoreExit, "Haggle::EvaluateBuy", "Offer_Listed"); R.Reply = EReply::Accept; R.Price = Listed; return R; }
    const int64 Floor = static_cast<int64>(FMath::CeilToDouble(static_cast<double>(Listed) * (1.0 - EffMaxDiscount)));
    const int64 AgreeLine = Floor + static_cast<int64>(FMath::CeilToDouble(static_cast<double>(Listed - Floor) * AgreeShare));
    if (Offer < static_cast<int64>(FMath::CeilToDouble(static_cast<double>(Floor) * 0.5)))
    { R.Reply = EReply::Insult; R.AffectionDelta = -2; R.bLockItem = true; return R; }
    if (Offer < Floor) { SC_EXIT(CoreExit, "Haggle::EvaluateBuy", "Offer_Floor"); R.Reply = EReply::Reject; return R; }
    if (Offer >= AgreeLine) { SC_EXIT(CoreExit, "Haggle::EvaluateBuy", "Offer_AgreeLine"); R.Reply = EReply::Accept; R.Price = Offer; return R; }
    R.Reply = EReply::Counter; R.Price = AgreeLine; return R;
}

Haggle::FResult Haggle::EvaluateSell(int64 Listed, int64 Offer, float EffMaxBonus, int32 AttemptsUsed, int32 MaxAttempts, int64 MerchantCash)
{
    FResult R;
    if (Listed <= 0 || Offer <= 0) { SC_EXIT(CoreExit, "Haggle::EvaluateSell", "Listed_0_Offer_0"); R.Reply = EReply::Invalid; return R; }
    if (AttemptsUsed >= MaxAttempts) { SC_EXIT(CoreExit, "Haggle::EvaluateSell", "AttemptsUsed_MaxAttempts"); R.Reply = EReply::Locked; return R; }
    if (Offer <= Listed) { SC_EXIT(CoreExit, "Haggle::EvaluateSell", "Offer_Listed"); R.Reply = EReply::Accept; R.Price = Listed; return R; }
    const int64 Ceil = static_cast<int64>(FMath::FloorToDouble(static_cast<double>(Listed) * (1.0 + EffMaxBonus)));
    const int64 AgreeLine = Ceil - static_cast<int64>(FMath::CeilToDouble(static_cast<double>(Ceil - Listed) * AgreeShare));
    if (Offer > Ceil * 2) { SC_EXIT(CoreExit, "Haggle::EvaluateSell", "Offer_Ceil_2"); R.Reply = EReply::Insult; R.AffectionDelta = -2; R.bLockItem = true; return R; }
    if (Offer > Ceil) { SC_EXIT(CoreExit, "Haggle::EvaluateSell", "Offer_Ceil"); R.Reply = EReply::Reject; return R; }
    if (Offer <= AgreeLine)
    {
        if (MerchantCash < Offer) { SC_EXIT(CoreExit, "Haggle::EvaluateSell", "MerchantCash_Offer"); R.Reply = EReply::NoCash; return R; }
        R.Reply = EReply::Accept; R.Price = Offer; return R;
    }
    if (MerchantCash < AgreeLine) { SC_EXIT(CoreExit, "Haggle::EvaluateSell", "MerchantCash_AgreeLine"); R.Reply = EReply::NoCash; return R; }
    R.Reply = EReply::Counter; R.Price = AgreeLine; return R;
}

// ── 話術 ───────────────────────────────────────────────────────────────────
const TArray<FString>& Haggle::Lines(FName Personality, EReply Reply)
{
    // 資料（世界觀相關・之後會調整）：性格 Id＋回應種類 → 句子。找不到性格用 plain。
    static const TMap<FName, TMap<uint8, TArray<FString>>> T = []()
    {
        TMap<FName, TMap<uint8, TArray<FString>>> M;
        TMap<uint8, TArray<FString>>& P = M.Add(TEXT("plain"));
        P.Add((uint8)EReply::Accept,  TArray<FString>{ TEXT("好吧，看你誠意十足，就這個價。"), TEXT("成交，下次再來。") });
        P.Add((uint8)EReply::Counter, TArray<FString>{ TEXT("再加一點，我就賣你。"), TEXT("這個價我還能談。") });
        P.Add((uint8)EReply::Reject,  TArray<FString>{ TEXT("這價錢我要虧本了。"), TEXT("不行，太低了。") });
        P.Add((uint8)EReply::Insult,  TArray<FString>{ TEXT("你是來搶劫的嗎？"), TEXT("別開玩笑了。") });
        P.Add((uint8)EReply::Locked,  TArray<FString>{ TEXT("今天這件不二價。"), TEXT("別再討價還價了。") });
        P.Add((uint8)EReply::NoCash,  TArray<FString>{ TEXT("我手頭不夠，換個價吧。") });
        P.Add((uint8)EReply::Invalid, TArray<FString>{ TEXT("……") });
        return M;
    }();
    static const TArray<FString> Empty;
    const TMap<uint8, TArray<FString>>* Per = T.Find(Personality);
    if (!Per) Per = T.Find(TEXT("plain"));
    const TArray<FString>* L = Per ? Per->Find((uint8)Reply) : nullptr;
    return L ? *L : Empty;
}

FString Haggle::PickLine(FName Personality, EReply Reply, uint32 Seed)
{
    const TArray<FString>& L = Lines(Personality, Reply);
    return L.IsEmpty() ? FString() : L[Seed % static_cast<uint32>(L.Num())];
}

// ── 兌換與匯率 ─────────────────────────────────────────────────────────────
float CoinExchange::RateMult(FName Region, FName Currency, int64 Day)
{
    if (Currency == TEXT("tech")) { SC_EXIT(CoreExit, "CoinExchange::RateMult", "Currency_TEXT_tech"); return 1.f; }
    const int64 Steps = FMath::Max<int64>(0, Day) / StepDays;
    const uint32 Base = FCrc::StrCrc32(*Region.ToString()) ^ (FCrc::StrCrc32(*Currency.ToString()) * 31u);
    float V = 1.f;
    for (int64 k = 1; k <= Steps; ++k)
    {
        const uint32 H = (Base + static_cast<uint32>(k) * 2654435761u) ^ (static_cast<uint32>(k) >> 3);
        const int32 Delta = static_cast<int32>((H >> 7) % 7) - 3;   // −3～+3
        V = FMath::Clamp(V + static_cast<float>(Delta) * 0.01f, 0.85f, 1.15f);
    }
    return V;
}

double CoinExchange::ValueInCopper(EItemId Coin, FName Region, int64 Day)
{
    const FDenomination* D = FCurrencyRegistry::FindByItem(Coin);
    return D ? static_cast<double>(D->VP) * RateMult(Region, D->CurrencyId, Day) : 0.0;
}

CoinExchange::FResult CoinExchange::ConvertAll(FWallet& W, FName To, FName Region, int64 Day)
{
    FResult R;
    double Sum = 0.0;
    TArray<TPair<EItemId, int32>> Take;
    for (const TPair<EItemId, int32>& P : W.Counts)
    {
        const FDenomination* D = FCurrencyRegistry::FindByItem(P.Key);
        if (!D || D->CurrencyId == To) { SC_EXIT(CoreExit, "CoinExchange::ConvertAll", "D_D_CurrencyId_To"); continue; }
        Sum += static_cast<double>(D->VP) * P.Value * RateMult(Region, D->CurrencyId, Day);
        Take.Add(TPair<EItemId, int32>(P.Key, P.Value));
    }
    if (Take.IsEmpty()) { SC_EXIT(CoreExit, "CoinExchange::ConvertAll", "Take_IsEmpty"); R.Reason = FText::FromString(TEXT("沒有可兌換的貨幣")); return R; }
    const double ToRate = FMath::Max(0.01f, RateMult(Region, To, Day));
    const int64 Out = static_cast<int64>(FMath::FloorToDouble(Sum * (1.0 - Fee) / ToRate + 1e-9));
    if (Out <= 0) { SC_EXIT(CoreExit, "CoinExchange::ConvertAll", "Out_0"); R.Reason = FText::FromString(TEXT("數額太小，換不出任何東西")); return R; }
    FWallet Test = W;
    for (const TPair<EItemId, int32>& P : Take) Test.Remove(P.Key, P.Value);
    if (!Test.AddVP(Out, To)) { SC_EXIT(CoreExit, "CoinExchange::ConvertAll", "Test_AddVP_Out_To"); R.Reason = FText::FromString(TEXT("錢袋放不下")); return R; }
    W = Test;
    R.bOk = true; R.FromVP = static_cast<int64>(Sum); R.ToVP = Out;
    return R;
}
