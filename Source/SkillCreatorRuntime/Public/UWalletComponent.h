#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Currency.h"
#include "UWalletComponent.generated.h"

// 錢袋組件（2026-12-27；docs/設定-貨幣與交易.md §三）：玩家與 NPC 共用。
// 貨幣是物品（有 EItemId），但不占背包格，進錢袋專用欄；撿到貨幣自動進這裡。邏輯在 Core 的 FWallet。
UCLASS(ClassGroup=SkillCreator, meta=(BlueprintSpawnableComponent))
class SKILLCREATORRUNTIME_API UWalletComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UWalletComponent() { PrimaryComponentTick.bCanEverTick = false; }

    FWallet Wallet;

    int64 TotalVP() const { return Wallet.TotalVP(); }
    // 撿到貨幣進錢袋；放不下的部分回傳（呼叫端轉成掉落物）
    int32 AddCoins(EItemId Item, int32 Count);
    // 存檔：用面額 Id（FName）當 key，改名或改數值不壞檔
    void  FillSave(TMap<FName, int32>& Out) const;
    void  ApplySave(const TMap<FName, int32>& In);
};
