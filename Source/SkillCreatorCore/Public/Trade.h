#pragma once
#include "CoreMinimal.h"
#include "ItemId.h"
#include "NPCBehavior.h"

// 交易：物品基準價、商人資料表、買賣價格公式、砍價（docs/設定-貨幣與交易.md §四、§五、§十一）
// 世界觀相關・之後會調整：商人種類、倍率、營業型態、話術性格都是資料；演算法不認得具體商人。
// 數值皆【我補的，待確認】（你已確認：底價比例、35% 同意線、魅力影響、個人交易倍率）。

namespace ItemPrice
{
    // 基準價 VP（0＝不能買賣）。先查資料表，再用公式（食物＝飽足×0.35、武器＝攻擊倍率×40、工具＝20＋400×採集力、
    // 防具＝防禦×40），都沒有就 0（碎片不能買賣）。
    SKILLCREATORCORE_API int64 BaseVP(EItemId Item);
    // 收購類別：Ore（礦與錠）／Food／Gear（武器、工具、裝備）／Block（可放置方塊）／Misc；貨幣與不可買賣回 NAME_None
    SKILLCREATORCORE_API FName Category(EItemId Item);
}

struct SKILLCREATORCORE_API FMerchantDef
{
    FName  Id;
    bool   bFixedShop      = false;     // 固定店鋪（城邦）／流動
    int32  StockSlots      = 12;        // 販售格數
    float  Markup          = 1.4f;      // 賣給玩家
    float  BuyBack         = 0.5f;      // 向玩家收購
    float  MaxDiscount     = 0.25f;     // 砍價：買價最多折掉幾成（底價）
    float  MaxBuyBonus     = 0.15f;     // 砍價：賣給商人時最多多要幾成
    int32  HaggleAttemptsPerDay = 3;
    FName  PersonalityId   = TEXT("plain");   // 話術性格（FHaggleLines 的 key）
    FName  CurrencyId      = TEXT("copper");  // 偏好貨幣（標價與找零用）
    TArray<FName> BuyCategories;        // 收購哪些類別；空＝全收（個人交易用「需求」另算）
    // 營業時間（你定：預設 06:00～20:00，但每個商人個別調、不寫死）；Close ＜ Open 代表跨午夜；Open＝Close＝全天營業。個人交易（沒有商人資料的 NPC）不受限
    float  OpenHour        = 6.f;
    float  CloseHour       = 20.f;
    float  CashFactor      = 0.5f;      // 初始現金＝庫存總價值 × 此值
    float  SpecialSlotChance = 0.15f;   // 有特殊物品的機率
    TArray<FNPCLoadoutPick> StockPicks; // 販售池（沿用 NPC 隨機池）
};

struct SKILLCREATORCORE_API FMerchantRegistry
{
    static const FMerchantDef* Find(FName Id);
    static const TArray<FMerchantDef>& All();
    // 沒有商人資料的 NPC 的「個人交易」資料（賣 ×1.6、收 ×0.3、可砍價 15%）
    static const FMerchantDef& Personal();
};

namespace TradePrice
{
    // 現在（HourOfDay：0～24）這個商人有沒有營業
    SKILLCREATORCORE_API bool IsOpen(float OpenHour, float CloseHour, float HourOfDay);
    SKILLCREATORCORE_API FString HoursText(float OpenHour, float CloseHour);   // 例如「06:00～20:00」
    // 玩家買：ceil(Base × Region × Markup × Relation × Event)
    SKILLCREATORCORE_API int64 BuyPrice(int64 Base, float Markup, float Affection, float Region = 1.f, float Event = 1.f);
    // 玩家賣：floor(Base × Region × BuyBack × Relation × Event × Saturation)
    SKILLCREATORCORE_API int64 SellPrice(int64 Base, float BuyBack, float Affection, int32 AlreadySoldCount, float Region = 1.f, float Event = 1.f);
    // 好感度係數：≥50 → 0.95（買）；−50～50 → 1.0；≤−50 → 拒絕（回 <0）
    SKILLCREATORCORE_API float RelationFactor(float Affection);
    // 飽和度：連賣第 n 件 ×(1 − 0.02(n−1))，下限 0.6；AlreadySoldCount＝這次之前已賣了幾件
    SKILLCREATORCORE_API float Saturation(int32 AlreadySoldCount);
    // 商人現金上限：不夠就只收付得起的
    SKILLCREATORCORE_API int64 InitialCash(int64 StockValueVP, float CashFactor);
}

namespace Haggle
{
    enum class EReply : uint8 { Accept, Counter, Reject, Insult, Locked, NoCash, Invalid };

    struct FResult
    {
        EReply Reply        = EReply::Invalid;
        int64  Price        = 0;    // Accept＝成交價；Counter＝商人報價
        int32  AffectionDelta = 0;  // 不屑 −2
        bool   bLockItem    = false;// 不屑後該商品本次不能再砍
    };

    // 有效的最大折扣：好感 ≥50 ＋5 個百分點、≤−20 ×0.5；再加魅力（每點 0.2 個百分點，最多 ＋10 個百分點）；上限 50%
    SKILLCREATORCORE_API float EffectiveRate(float BaseRate, float Affection, float Charm);

    // 玩家買：ListedPrice＝現價（總價）、Offer＝出價（總價）
    SKILLCREATORCORE_API FResult EvaluateBuy(int64 ListedPrice, int64 Offer, float EffMaxDiscount, int32 AttemptsUsed, int32 MaxAttempts);
    // 玩家賣：ListedPrice＝收購價（總價）、Offer＝想要的價（總價）；MerchantCash＝商人現金
    SKILLCREATORCORE_API FResult EvaluateSell(int64 ListedPrice, int64 Offer, float EffMaxBonus, int32 AttemptsUsed, int32 MaxAttempts, int64 MerchantCash);

    constexpr float AgreeShare = 0.35f;   // 你已確認：同意線＝底價＋35% 價差

    // 話術：性格 Id＋回應種類 → 若干句（資料；世界觀相關，之後會調整；LLM 之後只改寫說法，不改種類與價格）
    SKILLCREATORCORE_API const TArray<FString>& Lines(FName PersonalityId, EReply Reply);
    // 用 Seed 挑一句（穩定）
    SKILLCREATORCORE_API FString PickLine(FName PersonalityId, EReply Reply, uint32 Seed);
}

#include "Currency.h"
namespace CoinExchange
{
    constexpr float Fee = 0.05f;                 // 手續費 5%
    constexpr int32 StepDays = 3;                // 每 3 遊戲日走一步（±3%）
    // 地區對某貨幣的匯率倍率 0.85～1.15（泰克幣固定 1）；以地區 Id＋貨幣＋步數當種子，同一天同一地區結果穩定，存檔不用記
    SKILLCREATORCORE_API float RateMult(FName RegionId, FName CurrencyId, int64 Day);
    struct FResult { bool bOk = false; int64 FromVP = 0; int64 ToVP = 0; FText Reason; };
    // 把錢袋裡「不是 ToCurrency」的所有貨幣換成 ToCurrency：價值 ＝ 面額 VP × 當日匯率；扣手續費；對方（兌換商）視為有足夠存貨
    SKILLCREATORCORE_API FResult ConvertAll(FWallet& Wallet, FName ToCurrency, FName RegionId, int64 Day);
    // 顯示用：1 個某面額相當於幾個最小銅錢（含當日匯率）
    SKILLCREATORCORE_API double ValueInCopper(EItemId Coin, FName RegionId, int64 Day);
}
