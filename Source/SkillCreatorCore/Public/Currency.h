#pragma once
#include "CoreMinimal.h"
#include "ItemId.h"

// 貨幣與錢袋（2026-12-27；docs/設定-貨幣與交易.md §二、§三）
// 世界觀相關・之後會調整：貨幣名稱、階名、各階價值全是資料（Currency.cpp），演算法只認「面額＝物品 Id＋VP」，不知道「靈石」「魔晶」。
// 內部記帳用價值點 VP（int64），玩家看不到。數值皆【我補的，待確認】。

struct FDenomination
{
    FName   Id;            // 面額 Id（存檔用），例如 Coin_Copper_1
    FName   CurrencyId;    // 所屬貨幣（copper／mana／spirit／tech）
    EItemId Item = EItemId::None;
    int64   VP   = 1;      // 單枚價值點
    float   WeightKg = 0.005f;
    int32   Tier = 1;      // 該貨幣內的階（1 起）
    FText   Name;          // 顯示名稱（暫名，世界觀相關）
};

struct SKILLCREATORCORE_API FCurrencyRegistry
{
    static const TArray<FDenomination>& All();                       // 依 VP 由小到大
    static const FDenomination* FindByItem(EItemId Item);
    static bool  IsCoin(EItemId Item) { return FindByItem(Item) != nullptr; }
    static int64 ValueOf(EItemId Item);                              // 非貨幣回 0
    // 把 VP 換成「某貨幣的最高整除階」顯示，例如「3 銅錢(中) 20 銅錢(小)」；CurrencyId 為空用 copper
    static FString Describe(int64 VP, FName CurrencyId = NAME_None);
    static constexpr int32 MaxPerSlot = 9999;                        // 錢袋單格上限
    static constexpr float WalletWeightFactor = 0.1f;                // 錢袋內貨幣重量折 10%
};

// 錢袋：每個面額一格；不占背包格。純資料，玩家與 NPC 共用（UWalletComponent 持有一個）。
struct SKILLCREATORCORE_API FWallet
{
    TMap<EItemId, int32> Counts;

    int64 TotalVP() const;
    int32 CountOf(EItemId Item) const { const int32* C = Counts.Find(Item); return C ? *C : 0; }
    bool  Add(EItemId Item, int32 N);                 // 只收貨幣；超過單格上限回 false（不加）
    bool  Remove(EItemId Item, int32 N);
    // 把 VP 拆成實際硬幣放進來（由大到小，只用 CurrencyId 這個貨幣；預設銅錢）；回傳是否全部放得進（超過上限就放到能放的最高階）
    bool  AddVP(int64 VP, FName CurrencyId = NAME_None);
    float WeightKg() const;                           // 已含折 10%
};

namespace WalletPay
{
    struct FResult { bool bOk = false; FText Reason; int64 ChangeVP = 0; };
    // 玩家（Payer）付 AmountVP 給對方（Payee）：
    //   ① 先用剛好夠的最低面額組合（由大到小取整，剩下的用最小的夠大單枚），避免拆大錢；
    //   ② 超付的差額由 Payee 用自己錢袋實際的面額找零，找不開就失敗（「對方找不開」）；
    //   ③ 全部成功才一次性改兩邊錢袋（原子）。Payer 錢不夠回「錢不夠」。
    SKILLCREATORCORE_API FResult Pay(FWallet& Payer, FWallet& Payee, int64 AmountVP);
    // 只算不改（UI 預覽）
    SKILLCREATORCORE_API FResult CanPay(const FWallet& Payer, const FWallet& Payee, int64 AmountVP);
}
