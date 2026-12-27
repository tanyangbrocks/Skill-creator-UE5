#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ItemId.h"
#include "ItemStack.h"
#include "UTradeWidget.generated.h"

class ANPCCharacter;
class ASkillCreatorCharacter;
class UVerticalBox;
class UScrollBox;
class UTextBlock;
class UEditableText;
struct FMerchantDef;

// 交易介面（2026-12-27；docs/設定-貨幣與交易.md §六、§十一）：左＝對方的貨架（買）、右＝玩家背包（賣）、
// 底部＝數量、〔購買／出售〕、〔還價〕（文明 6 式砍價）。UI 由 C++ 在 NativeOnInitialized() 建出。
// 有商人資料（行為資料的 MerchantId）走商人模式，沒有走個人交易（FMerchantRegistry::Personal）。
UCLASS()
class SKILLCREATORRUNTIME_API UTradeWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static UTradeWidget* Open(ASkillCreatorCharacter* Player, ANPCCharacter* NPC);
    static void CloseCurrent();

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Delta) override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key) override;

private:
    UPROPERTY() TObjectPtr<UScrollBox>    BuyList;
    UPROPERTY() TObjectPtr<UScrollBox>    SellList;
    UPROPERTY() TObjectPtr<UTextBlock>    TitleText;
    UPROPERTY() TObjectPtr<UTextBlock>    DetailText;
    UPROPERTY() TObjectPtr<UTextBlock>    MessageText;
    UPROPERTY() TObjectPtr<UTextBlock>    WalletText;
    UPROPERTY() TObjectPtr<UEditableText> OfferBox;

    TWeakObjectPtr<ANPCCharacter> NPC;
    TWeakObjectPtr<ASkillCreatorCharacter> Player;
    static TWeakObjectPtr<UTradeWidget> Current;

    // 選取狀態
    bool    bSelBuy   = true;       // 選的是對方貨架（買）還是我的背包（賣）
    int32   SelSlot   = -1;         // 該側物品欄的格子
    int32   Qty       = 1;
    int64   PendingCounter = 0;     // 商人還價的報價（總價）；0＝沒有
    bool    bHaggleOpen = false;

    const FMerchantDef& Def() const;
    void Bind(ASkillCreatorCharacter* P, ANPCCharacter* N);
    void RebuildLists();
    void RefreshDetail();
    void SetMessage(const FString& S, const FLinearColor& C = FLinearColor(0.95f, 0.92f, 0.8f));
    void Select(bool bBuy, int32 SlotIdx);
    void ChangeQty(int32 Delta);

    // 價格（總價；依數量）
    int64 UnitBuyPrice(EItemId Item) const;
    int64 TotalBuyPrice(EItemId Item, int32 N) const;
    int64 TotalSellPrice(EItemId Item, int32 N) const;
    bool  NpcWillBuy(EItemId Item) const;
    bool  NpcWillSell(EItemId Item, int32 Count) const;
    FItemStack SelectedStack() const;

    // 成交
    void DoDeal(int64 TotalPrice);
    void OnHaggleClicked();
    void OnOfferClicked();
    void OnAcceptCounter();
    void OnExchange(FName ToCurrency);
    void ReleaseInput();
};
