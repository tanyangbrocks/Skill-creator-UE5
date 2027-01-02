#include "UTradeWidget.h"
#include "DiagLog.h"
#include "EmotionHooks.h"
#include "UiAnimator.h"
#include "ANPCCharacter.h"
#include "ASkillCreatorCharacter.h"
#include "UInventoryComponent.h"
#include "UWalletComponent.h"
#include "UCallbackButton.h"
#include "UNPCMenuWidget.h"
#include "Trade.h"
#include "UGameClockSubsystem.h"
#include "BroadcastHooks.h"
#include "Engine/Engine.h"
#include "Currency.h"
#include "ItemRegistry.h"
#include "SlateBrushHelpers.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/EditableText.h"
#include "Components/ScrollBox.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

TWeakObjectPtr<UTradeWidget> UTradeWidget::Current;

static UTextBlock* MakeTradeText(UWidgetTree* Tree, const FString& S, int32 Size, const FLinearColor& Col)
{
    UTextBlock* T = Tree->ConstructWidget<UTextBlock>();
    T->SetText(FText::FromString(S));
    FSlateFontInfo F = T->GetFont(); F.Size = Size; T->SetFont(F);
    T->SetColorAndOpacity(FSlateColor(Col));
    T->SetAutoWrapText(true);
    return T;
}

UTradeWidget* UTradeWidget::Open(ASkillCreatorCharacter* Player, ANPCCharacter* NPC)
{
    if (!Player || !NPC) { SC_EXIT(RuntimeExit, "UTradeWidget::Open", "Player_NPC"); return nullptr; }
    APlayerController* PC = Cast<APlayerController>(Player->GetController());
    if (!PC) { SC_EXIT(RuntimeExit, "UTradeWidget::Open", "PC"); return nullptr; }
    CloseCurrent();
    if (!NPC->Behavior.MerchantId.IsNone())   // 商人營業時間
        if (const FMerchantDef* MD = FMerchantRegistry::Find(NPC->Behavior.MerchantId))
        {
            const float Hour = static_cast<float>(NPC->GetGameClockTicks() % UGameClockSubsystem::TicksPerDay) / UGameClockSubsystem::TicksPerHour;
            if (!TradePrice::IsOpen(MD->OpenHour, MD->CloseHour, Hour))
            {
                BroadcastHooks::Send1(Player, TEXT("shop_closed"), TEXT("hours"), TradePrice::HoursText(MD->OpenHour, MD->CloseHour));   // 事件播報：系統提示
                SC_EXIT(RuntimeExit, "UTradeWidget::Open", "TradePrice_IsOpen_MD_OpenHour_MD_CloseHour_Hour");
                return nullptr;
            }
        }
    UTradeWidget* W = CreateWidget<UTradeWidget>(PC, UTradeWidget::StaticClass());
    if (!W) { SC_EXIT(RuntimeExit, "UTradeWidget::Open", "W"); return nullptr; }
    W->AddToViewport(60);
    UiPop::Open(W);
    W->Bind(Player, NPC);
    Current = W;
    PC->SetShowMouseCursor(true);
    FInputModeGameAndUI Mode;
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PC->SetInputMode(Mode);
    if (UGameViewportClient* GVC = W->GetWorld() ? W->GetWorld()->GetGameViewport() : nullptr)
        GVC->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
    return W;
}

void UTradeWidget::CloseCurrent()
{
    if (UTradeWidget* W = Current.Get())
    {
        W->ReleaseInput();
        if (ANPCCharacter* N = W->NPC.Get()) N->EndTalk();
        if (W->IsInViewport()) UiPop::Close(W);
    }
    Current.Reset();
}

void UTradeWidget::ReleaseInput()
{
    if (APlayerController* PC = GetOwningPlayer())
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

const FMerchantDef& UTradeWidget::Def() const
{
    if (const ANPCCharacter* N = NPC.Get())
        if (!N->Behavior.MerchantId.IsNone())
            if (const FMerchantDef* D = FMerchantRegistry::Find(N->Behavior.MerchantId)) { SC_EXIT(RuntimeExit, "UTradeWidget::Def", "const_FMerchantDef_D_FMerchantRegistry_Find_N_Behavior_M"); return *D; }
    return FMerchantRegistry::Personal();
}

void UTradeWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);

    UBorder* Root = WidgetTree->ConstructWidget<UBorder>();
    Root->SetBrush(MakeSolidBrush(FLinearColor(0.04f, 0.05f, 0.08f, 0.95f)));
    Root->SetPadding(FMargin(14.f));
    WidgetTree->RootWidget = Root;

    USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(900.f);
    Root->SetContent(Size);
    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
    Size->AddChild(Col);

    TitleText = MakeTradeText(WidgetTree, TEXT("交易"), 20, FLinearColor(0.95f, 0.85f, 0.5f));
    Col->AddChildToVerticalBox(TitleText);

    UHorizontalBox* Lists = WidgetTree->ConstructWidget<UHorizontalBox>();
    Col->AddChildToVerticalBox(Lists)->SetPadding(FMargin(0.f, 8.f));
    auto AddList = [&](TObjectPtr<UScrollBox>& Out, const TCHAR* Header)
    {
        UVerticalBox* V = WidgetTree->ConstructWidget<UVerticalBox>();
        V->AddChildToVerticalBox(MakeTradeText(WidgetTree, Header, 15, FLinearColor(0.7f, 0.85f, 1.f)));
        Out = WidgetTree->ConstructWidget<UScrollBox>();
        USizeBox* SB = WidgetTree->ConstructWidget<USizeBox>();
        SB->SetHeightOverride(280.f);
        SB->AddChild(Out);
        V->AddChildToVerticalBox(SB);
        UHorizontalBoxSlot* S = Lists->AddChildToHorizontalBox(V);
        S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        S->SetPadding(FMargin(4.f));
    };
    AddList(BuyList,  TEXT("對方的貨（點選＝想買）"));
    AddList(SellList, TEXT("我的背包（點選＝想賣）"));

    DetailText = MakeTradeText(WidgetTree, TEXT("點選一件物品"), 14, FLinearColor::White);
    Col->AddChildToVerticalBox(DetailText);

    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    Col->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 6.f));
    auto AddBtn = [&](const TCHAR* Label, TFunction<void()> Fn)
    {
        UCallbackButton* B = WidgetTree->ConstructWidget<UCallbackButton>();
        B->AddChild(MakeTradeText(WidgetTree, Label, 15, FLinearColor::White));
        B->Init(MoveTemp(Fn));
        Row->AddChildToHorizontalBox(B)->SetPadding(FMargin(3.f, 0.f));
    };
    AddBtn(TEXT("－10"), [this]() { ChangeQty(-10); });
    AddBtn(TEXT("－1"),  [this]() { ChangeQty(-1); });
    AddBtn(TEXT("＋1"),  [this]() { ChangeQty(+1); });
    AddBtn(TEXT("＋10"), [this]() { ChangeQty(+10); });
    AddBtn(TEXT("成交（按現價）"), [this]()
    {
        const FItemStack S = SelectedStack();
        if (S.IsEmpty()) { SC_EXIT(RuntimeExit, "UTradeWidget::NativeOnInitialized", "S_IsEmpty"); return; }
        DoDeal(bSelBuy ? TotalBuyPrice(S.ItemId, Qty) : TotalSellPrice(S.ItemId, Qty));
    });
    AddBtn(TEXT("還價"), [this]() { OnHaggleClicked(); });
    AddBtn(TEXT("離開"), [this]() { CloseCurrent(); });

    // 兌換（商人才有；手續費 5%，匯率每 3 遊戲日浮動 ±3%）：把錢袋裡其他貨幣全換成選的貨幣
    UHorizontalBox* Ex = WidgetTree->ConstructWidget<UHorizontalBox>();
    Col->AddChildToVerticalBox(Ex)->SetPadding(FMargin(0.f, 2.f));
    Ex->AddChildToHorizontalBox(MakeTradeText(WidgetTree, TEXT("兌換（手續費 5%）→ 全換成："), 14, FLinearColor(0.8f, 0.8f, 0.85f)));
    const TCHAR* Cur[] = { TEXT("copper"), TEXT("mana"), TEXT("spirit"), TEXT("tech") };
    const TCHAR* CurName[] = { TEXT("銅錢"), TEXT("魔晶"), TEXT("靈石"), TEXT("泰克幣") };
    for (int32 i = 0; i < 4; ++i)
    {
        UCallbackButton* B = WidgetTree->ConstructWidget<UCallbackButton>();
        B->AddChild(MakeTradeText(WidgetTree, CurName[i], 14, FLinearColor::White));
        const FName C(Cur[i]);
        B->Init([this, C]() { OnExchange(C); });
        Ex->AddChildToHorizontalBox(B)->SetPadding(FMargin(3.f, 0.f));
    }

    UHorizontalBox* Haggle = WidgetTree->ConstructWidget<UHorizontalBox>();
    Col->AddChildToVerticalBox(Haggle);
    Haggle->AddChildToHorizontalBox(MakeTradeText(WidgetTree, TEXT("我出的總價（VP，最小銅錢單位）："), 14, FLinearColor(0.8f, 0.8f, 0.85f)));
    OfferBox = WidgetTree->ConstructWidget<UEditableText>();
    OfferBox->SetHintText(FText::FromString(TEXT("例如 80")));
    USizeBox* OB = WidgetTree->ConstructWidget<USizeBox>();
    OB->SetWidthOverride(140.f);
    OB->AddChild(OfferBox);
    Haggle->AddChildToHorizontalBox(OB)->SetPadding(FMargin(6.f, 0.f));
    {
        UCallbackButton* B = WidgetTree->ConstructWidget<UCallbackButton>();
        B->AddChild(MakeTradeText(WidgetTree, TEXT("出價"), 15, FLinearColor::White));
        B->Init([this]() { OnOfferClicked(); });
        Haggle->AddChildToHorizontalBox(B)->SetPadding(FMargin(3.f, 0.f));
        UCallbackButton* B2 = WidgetTree->ConstructWidget<UCallbackButton>();
        B2->AddChild(MakeTradeText(WidgetTree, TEXT("接受還價"), 15, FLinearColor::White));
        B2->Init([this]() { OnAcceptCounter(); });
        Haggle->AddChildToHorizontalBox(B2)->SetPadding(FMargin(3.f, 0.f));
    }

    MessageText = MakeTradeText(WidgetTree, TEXT(""), 15, FLinearColor(0.95f, 0.92f, 0.8f));
    Col->AddChildToVerticalBox(MessageText)->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
    WalletText = MakeTradeText(WidgetTree, TEXT(""), 14, FLinearColor(0.9f, 0.85f, 0.5f));
    Col->AddChildToVerticalBox(WalletText);

    SetAnchorsInViewport(FAnchors(0.5f, 0.5f));
    SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
}

void UTradeWidget::Bind(ASkillCreatorCharacter* P, ANPCCharacter* N)
{
    Player = P; NPC = N;
    N->BeginTalk(P);
    N->RefreshTradeStateDay();
    if (TitleText) TitleText->SetText(FText::FromString(FString::Printf(TEXT("與 %s 交易"), *N->Identity.Name)));
    SetMessage(N->GetAffection() <= -50.f ? TEXT("不想跟你做生意。") : TEXT("要買點什麼？"));
    RebuildLists();
}

void UTradeWidget::SetMessage(const FString& S, const FLinearColor& C)
{
    if (!MessageText) { SC_EXIT(RuntimeExit, "UTradeWidget::SetMessage", "MessageText"); return; }
    MessageText->SetText(FText::FromString(S));
    MessageText->SetColorAndOpacity(FSlateColor(C));
}

// ── 價格與規則 ─────────────────────────────────────────────────────────────
int64 UTradeWidget::UnitBuyPrice(EItemId Item) const
{
    const ANPCCharacter* N = NPC.Get();
    if (!N) { SC_EXIT(RuntimeExit, "UTradeWidget::UnitBuyPrice", "N"); return 0; }
    const float Event = ((N->TradeDiscountDay == N->GetGameDay()) ? 0.7f : 1.f) * EmotionHooks::Mods(N).TradeMul;   // 被威脅屈服的商人：本日七折；商人的情緒（幸福較優惠、愛恨交織較貴）
    return TradePrice::BuyPrice(ItemPrice::BaseVP(Item), Def().Markup, N->GetAffection(), 1.f, Event);
}
int64 UTradeWidget::TotalBuyPrice(EItemId Item, int32 Qn) const { return UnitBuyPrice(Item) * Qn; }

int64 UTradeWidget::TotalSellPrice(EItemId Item, int32 Qn) const
{
    const ANPCCharacter* N = NPC.Get();
    if (!N) { SC_EXIT(RuntimeExit, "UTradeWidget::TotalSellPrice", "N"); return 0; }
    int64 Total = 0;
    const int32* Sold = N->SoldToNpc.Find(Item);
    const int32 Already = Sold ? *Sold : 0;
    for (int32 k = 0; k < Qn; ++k)
        Total += TradePrice::SellPrice(ItemPrice::BaseVP(Item), Def().BuyBack, N->GetAffection(), Already + k);
    return Total;
}

bool UTradeWidget::NpcWillBuy(EItemId Item) const
{
    if (ItemPrice::BaseVP(Item) <= 0) { SC_EXIT(RuntimeExit, "UTradeWidget::NpcWillBuy", "ItemPrice_BaseVP_Item_0"); return false; }
    const FMerchantDef& D = Def();
    if (D.BuyCategories.IsEmpty()) { SC_EXIT(RuntimeExit, "UTradeWidget::NpcWillBuy", "D_BuyCategories_IsEmpty"); return true; }
    return D.BuyCategories.Contains(ItemPrice::Category(Item));
}

bool UTradeWidget::NpcWillSell(EItemId Item, int32 Count) const
{
    if (ItemPrice::BaseVP(Item) <= 0) { SC_EXIT(RuntimeExit, "UTradeWidget::NpcWillSell", "ItemPrice_BaseVP_Item_0"); return false; }
    const ANPCCharacter* N = NPC.Get();
    // 個人交易：不賣唯一一份食物（留著自己吃）
    if (N && N->Behavior.MerchantId.IsNone() && FItemRegistry::Get(Item).bIsFood && Count <= 1) { SC_EXIT(RuntimeExit, "UTradeWidget::NpcWillSell", "N_N_Behavior_MerchantId_IsNone_FItemRegistry_Get_Item_bI"); return false; }
    return true;
}

FItemStack UTradeWidget::SelectedStack() const
{
    const ANPCCharacter* N = NPC.Get();
    const ASkillCreatorCharacter* P = Player.Get();
    const UInventoryComponent* Inv = bSelBuy ? (N ? N->InventoryComp.Get() : nullptr) : (P ? P->InventoryComp.Get() : nullptr);
    if (!Inv || !Inv->Slots.IsValidIndex(SelSlot)) { SC_EXIT(RuntimeExit, "UTradeWidget::SelectedStack", "Inv_Inv_Slots_IsValidIndex_SelSlot"); return FItemStack(); }
    return Inv->Slots[SelSlot];
}

// ── 列表 ───────────────────────────────────────────────────────────────────
void UTradeWidget::RebuildLists()
{
    ANPCCharacter* N = NPC.Get();
    ASkillCreatorCharacter* P = Player.Get();
    if (!N || !P || !BuyList || !SellList) { SC_EXIT(RuntimeExit, "UTradeWidget::RebuildLists", "N_P_BuyList_SellList"); return; }
    BuyList->ClearChildren(); SellList->ClearChildren();

    auto Row = [this](UScrollBox* Box, const FString& Text, TFunction<void()> Fn)
    {
        UCallbackButton* B = WidgetTree->ConstructWidget<UCallbackButton>();
        B->AddChild(MakeTradeText(WidgetTree, Text, 14, FLinearColor::White));
        B->Init(MoveTemp(Fn));
        Box->AddChild(B);
    };

    if (N->InventoryComp)
        for (int32 i = 0; i < N->InventoryComp->Slots.Num(); ++i)
        {
            const FItemStack& S = N->InventoryComp->Slots[i];
            if (S.IsEmpty() || !NpcWillSell(S.ItemId, S.Count)) { SC_EXIT(RuntimeExit, "UTradeWidget::RebuildLists", "S_IsEmpty_NpcWillSell_S_ItemId_S_Count"); continue; }
            const int64 U = UnitBuyPrice(S.ItemId);
            if (U <= 0) { SC_EXIT(RuntimeExit, "UTradeWidget::RebuildLists", "U_0"); continue; }
            Row(BuyList, FString::Printf(TEXT("%s ×%d　%s／個"), *FItemRegistry::Get(S.ItemId).DisplayName.ToString(), S.Count, *FCurrencyRegistry::Describe(U, Def().CurrencyId)),
                [this, i]() { Select(true, i); });
        }
    if (P->InventoryComp)
        for (int32 i = 0; i < P->InventoryComp->Slots.Num(); ++i)
        {
            const FItemStack& S = P->InventoryComp->Slots[i];
            if (S.IsEmpty() || !NpcWillBuy(S.ItemId)) { SC_EXIT(RuntimeExit, "UTradeWidget::RebuildLists", "S_IsEmpty_NpcWillBuy_S_ItemId"); continue; }
            const int64 U = TradePrice::SellPrice(ItemPrice::BaseVP(S.ItemId), Def().BuyBack, N->GetAffection(), 0);
            if (U <= 0) { SC_EXIT(RuntimeExit, "UTradeWidget::RebuildLists", "U_0"); continue; }
            Row(SellList, FString::Printf(TEXT("%s ×%d　收購 %s／個"), *FItemRegistry::Get(S.ItemId).DisplayName.ToString(), S.Count, *FCurrencyRegistry::Describe(U, Def().CurrencyId)),
                [this, i]() { Select(false, i); });
        }
    if (WalletText && P->WalletComp)
        WalletText->SetText(FText::FromString(FString::Printf(TEXT("我的錢：%s　　對方的錢：%s"),
            *FCurrencyRegistry::Describe(P->WalletComp->TotalVP(), Def().CurrencyId),
            *FCurrencyRegistry::Describe(N->WalletComp ? N->WalletComp->TotalVP() : 0, Def().CurrencyId))
            + FString::Printf(TEXT("\n今日匯率：1 魔晶白 ≈ %.0f 銅錢小、1 靈石(下) ≈ %.0f 銅錢小"),
                CoinExchange::ValueInCopper(EItemId::CoinMana1, TEXT("default"), N->GetGameDay()), CoinExchange::ValueInCopper(EItemId::CoinSpirit1, TEXT("default"), N->GetGameDay()))));
    RefreshDetail();
}

void UTradeWidget::Select(bool bBuy, int32 SlotIdx)
{
    bSelBuy = bBuy; SelSlot = SlotIdx; Qty = 1; PendingCounter = 0;
    RefreshDetail();
}

void UTradeWidget::ChangeQty(int32 Delta)
{
    const FItemStack S = SelectedStack();
    if (S.IsEmpty()) { SC_EXIT(RuntimeExit, "UTradeWidget::ChangeQty", "S_IsEmpty"); return; }
    Qty = FMath::Clamp(Qty + Delta, 1, S.Count);
    PendingCounter = 0;
    RefreshDetail();
}

void UTradeWidget::RefreshDetail()
{
    if (!DetailText) { SC_EXIT(RuntimeExit, "UTradeWidget::RefreshDetail", "DetailText"); return; }
    const FItemStack S = SelectedStack();
    if (S.IsEmpty()) { SC_EXIT(RuntimeExit, "UTradeWidget::RefreshDetail", "S_IsEmpty"); DetailText->SetText(FText::FromString(TEXT("點選一件物品"))); return; }
    Qty = FMath::Clamp(Qty, 1, S.Count);
    const int64 Total = bSelBuy ? TotalBuyPrice(S.ItemId, Qty) : TotalSellPrice(S.ItemId, Qty);
    DetailText->SetText(FText::FromString(FString::Printf(TEXT("%s：%s ×%d　總價 %s（%lld VP）"),
        bSelBuy ? TEXT("買") : TEXT("賣"), *FItemRegistry::Get(S.ItemId).DisplayName.ToString(), Qty,
        *FCurrencyRegistry::Describe(Total, Def().CurrencyId), Total)));
}

// ── 成交 ───────────────────────────────────────────────────────────────────
void UTradeWidget::DoDeal(int64 Total)
{
    ANPCCharacter* N = NPC.Get();
    ASkillCreatorCharacter* P = Player.Get();
    const FItemStack S = SelectedStack();
    if (!N || !P || S.IsEmpty() || Total <= 0 || !P->WalletComp || !N->WalletComp || !P->InventoryComp || !N->InventoryComp)
    { SetMessage(TEXT("不能成交。")); return; }
    if (N->GetAffection() <= -50.f) { SC_EXIT(RuntimeExit, "UTradeWidget::DoDeal", "N_GetAffection_50_f"); SetMessage(TEXT("不想跟你做生意。")); return; }
    const EItemId Item = S.ItemId;
    const int32 Count = FMath::Min(Qty, S.Count);

    if (bSelBuy)
    {
        const WalletPay::FResult Chk = WalletPay::CanPay(P->WalletComp->Wallet, N->WalletComp->Wallet, Total);
        if (!Chk.bOk) { SC_EXIT(RuntimeExit, "UTradeWidget::DoDeal", "Chk_bOk"); SetMessage(Chk.Reason.ToString(), FLinearColor(1.f, 0.6f, 0.5f)); return; }
        // 背包放得下才扣錢：先試放，放不完就退回
        const int32 Placed = P->InventoryComp->TryAdd(Item, Count);
        if (Placed < Count)
        {
            // 還原放進去的部分（從後往前扣）
            int32 ToUndo = Placed;
            for (int32 i = P->InventoryComp->Slots.Num() - 1; i >= 0 && ToUndo > 0; --i)
                if (P->InventoryComp->Slots[i].ItemId == Item)
                { const int32 U = FMath::Min(ToUndo, P->InventoryComp->Slots[i].Count); P->InventoryComp->Consume(i, U); ToUndo -= U; }
            SetMessage(TEXT("背包放不下。"), FLinearColor(1.f, 0.6f, 0.5f));
            SC_EXIT(RuntimeExit, "UTradeWidget::DoDeal", "Placed_Count");
            return;
        }
        WalletPay::Pay(P->WalletComp->Wallet, N->WalletComp->Wallet, Total);
        N->InventoryComp->Consume(SelSlot, Count);
        SetMessage(FString::Printf(TEXT("成交：買了 %s ×%d，花 %s。"), *FItemRegistry::Get(Item).DisplayName.ToString(), Count, *FCurrencyRegistry::Describe(Total, Def().CurrencyId)), FLinearColor(0.7f, 1.f, 0.7f));
    }
    else
    {
        const WalletPay::FResult Chk = WalletPay::CanPay(N->WalletComp->Wallet, P->WalletComp->Wallet, Total);
        if (!Chk.bOk) { SC_EXIT(RuntimeExit, "UTradeWidget::DoDeal", "Chk_bOk"); SetMessage(Chk.Reason.ToString() == TEXT("錢不夠") ? TEXT("我手頭不夠，換個價吧。") : Chk.Reason.ToString(), FLinearColor(1.f, 0.6f, 0.5f)); return; }
        if (N->InventoryComp->TryAdd(Item, Count) < Count) { SC_EXIT(RuntimeExit, "UTradeWidget::DoDeal", "N_InventoryComp_TryAdd_Item_Count_Count"); SetMessage(TEXT("對方的包包放不下了。"), FLinearColor(1.f, 0.6f, 0.5f)); return; }
        WalletPay::Pay(N->WalletComp->Wallet, P->WalletComp->Wallet, Total);
        P->InventoryComp->Consume(SelSlot, Count);
        N->SoldToNpc.FindOrAdd(Item) += Count;   // 飽和度：今天賣得越多收購價越低
        SetMessage(FString::Printf(TEXT("成交：賣了 %s ×%d，收 %s。"), *FItemRegistry::Get(Item).DisplayName.ToString(), Count, *FCurrencyRegistry::Describe(Total, Def().CurrencyId)), FLinearColor(0.7f, 1.f, 0.7f));
    }
    PendingCounter = 0; Qty = 1; SelSlot = -1;
    RebuildLists();
}

// ── 砍價 ───────────────────────────────────────────────────────────────────
void UTradeWidget::OnHaggleClicked()
{
    if (SelectedStack().IsEmpty()) { SC_EXIT(RuntimeExit, "UTradeWidget::OnHaggleClicked", "SelectedStack_IsEmpty"); SetMessage(TEXT("先點選一件物品。")); return; }
    SetMessage(TEXT("在下面輸入你想出的總價，按「出價」。"), FLinearColor(0.8f, 0.9f, 1.f));
    if (OfferBox) OfferBox->SetKeyboardFocus();
}

void UTradeWidget::OnOfferClicked()
{
    ANPCCharacter* N = NPC.Get();
    ASkillCreatorCharacter* P = Player.Get();
    const FItemStack S = SelectedStack();
    if (!N || !P || S.IsEmpty() || !OfferBox) { SC_EXIT(RuntimeExit, "UTradeWidget::OnOfferClicked", "N_P_S_IsEmpty_OfferBox"); SetMessage(TEXT("先點選一件物品。")); return; }
    const int64 Offer = FCString::Atoi64(*OfferBox->GetText().ToString());
    const FMerchantDef& D = Def();
    N->RefreshTradeStateDay();
    const int32 Key = static_cast<int32>(S.ItemId) * 2 + (bSelBuy ? 0 : 1);
    if (N->HaggleLocked.Contains(Key))
    { SetMessage(Haggle::PickLine(D.PersonalityId, Haggle::EReply::Locked, static_cast<uint32>(Key))); return; }
    int32& Used = N->HaggleAttempts.FindOrAdd(Key);
    const float Charm = static_cast<float>(P->GetStats().CharismaPoints);
    const uint32 Seed = FCrc::StrCrc32(*N->Identity.NPCId.ToString()) + static_cast<uint32>(Used) + static_cast<uint32>(Key);

    Haggle::FResult R;
    if (bSelBuy)
    {
        const float Eff = Haggle::EffectiveRate(D.MaxDiscount, N->GetAffection(), Charm);
        R = Haggle::EvaluateBuy(TotalBuyPrice(S.ItemId, Qty), Offer, Eff, Used, D.HaggleAttemptsPerDay);
    }
    else
    {
        const float Eff = Haggle::EffectiveRate(D.MaxBuyBonus, N->GetAffection(), Charm);
        const int64 Cash = N->WalletComp ? N->WalletComp->TotalVP() : 0;
        R = Haggle::EvaluateSell(TotalSellPrice(S.ItemId, Qty), Offer, Eff, Used, D.HaggleAttemptsPerDay, Cash);
    }
    if (R.Reply == Haggle::EReply::Invalid) { SC_EXIT(RuntimeExit, "UTradeWidget::OnOfferClicked", "R_Reply_Haggle_EReply_Invalid"); SetMessage(TEXT("請輸入大於 0 的價錢。")); return; }
    if (R.Reply != Haggle::EReply::Locked) ++Used;
    if (R.AffectionDelta != 0) N->AddAffection(static_cast<float>(R.AffectionDelta));
    if (R.bLockItem) N->HaggleLocked.Add(Key);

    // 話術（資料表；之後可交給 LLM 潤飾，只改說法不改結果）
    FString Line = Haggle::PickLine(D.PersonalityId, R.Reply, Seed);
    switch (R.Reply)
    {
    case Haggle::EReply::Accept:
        SetMessage(Line, FLinearColor(0.7f, 1.f, 0.7f));
        DoDeal(R.Price);
        break;
    case Haggle::EReply::Counter:
        PendingCounter = R.Price;
        SetMessage(FString::Printf(TEXT("%s（還價：%s，總價 %lld VP；按「接受還價」成交）"), *Line, *FCurrencyRegistry::Describe(R.Price, D.CurrencyId), R.Price), FLinearColor(1.f, 0.9f, 0.5f));
        break;
    default:
        PendingCounter = 0;
        SetMessage(Line, FLinearColor(1.f, 0.7f, 0.6f));
        break;
    }
}

void UTradeWidget::OnExchange(FName ToCurrency)
{
    ANPCCharacter* N = NPC.Get();
    ASkillCreatorCharacter* P = Player.Get();
    if (!N || !P || !P->WalletComp) { SC_EXIT(RuntimeExit, "UTradeWidget::OnExchange", "N_P_P_WalletComp"); return; }
    if (N->Behavior.MerchantId.IsNone()) { SC_EXIT(RuntimeExit, "UTradeWidget::OnExchange", "N_Behavior_MerchantId_IsNone"); SetMessage(TEXT("只有商人才幫人兌換錢。")); return; }
    const CoinExchange::FResult R = CoinExchange::ConvertAll(P->WalletComp->Wallet, ToCurrency, TEXT("default"), N->GetGameDay());
    if (!R.bOk) { SC_EXIT(RuntimeExit, "UTradeWidget::OnExchange", "R_bOk"); SetMessage(R.Reason.ToString(), FLinearColor(1.f, 0.7f, 0.6f)); return; }
    SetMessage(FString::Printf(TEXT("兌換完成：價值約 %lld VP 的貨幣換成 %s。"), R.FromVP, *FCurrencyRegistry::Describe(R.ToVP, ToCurrency)), FLinearColor(0.7f, 1.f, 0.7f));
    RebuildLists();
}

void UTradeWidget::OnAcceptCounter()
{
    if (PendingCounter <= 0) { SC_EXIT(RuntimeExit, "UTradeWidget::OnAcceptCounter", "PendingCounter_0"); SetMessage(TEXT("目前沒有還價。")); return; }
    const int64 P = PendingCounter;
    PendingCounter = 0;
    DoDeal(P);
}

void UTradeWidget::NativeTick(const FGeometry& Geo, float Delta)
{
    Super::NativeTick(Geo, Delta);
    ANPCCharacter* N = NPC.Get();
    if (!N || !N->IsAlive() || !N->bTalking) CloseCurrent();   // NPC 端結束（走太遠、受傷、死亡）
}

FReply UTradeWidget::NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key)
{
    if (Key.GetKey() == EKeys::Escape) { SC_EXIT(RuntimeExit, "UTradeWidget::NativeOnKeyDown", "Key_GetKey_EKeys_Escape"); CloseCurrent(); return FReply::Handled(); }
    return Super::NativeOnKeyDown(Geo, Key);
}
