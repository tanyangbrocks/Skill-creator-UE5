#include "UNPCMenuWidget.h"
#include "UiAnimator.h"
#include "ANPCCharacter.h"
#include "ASkillCreatorCharacter.h"
#include "UNPCDialogueWidget.h"
#include "UTradeWidget.h"
#include "UCallbackButton.h"
#include "NPCInteract.h"
#include "Trade.h"
#include "UGameClockSubsystem.h"
#include "UQuestSubsystem.h"
#include "Quest.h"
#include "SlateBrushHelpers.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"

TWeakObjectPtr<UNPCMenuWidget> UNPCMenuWidget::Current;

static UTextBlock* MakeMenuText(UWidgetTree* Tree, const FString& S, int32 Size, const FLinearColor& Col)
{
    UTextBlock* T = Tree->ConstructWidget<UTextBlock>();
    T->SetText(FText::FromString(S));
    FSlateFontInfo F = T->GetFont(); F.Size = Size; T->SetFont(F);
    T->SetColorAndOpacity(FSlateColor(Col));
    T->SetAutoWrapText(true);
    return T;
}

UNPCMenuWidget* UNPCMenuWidget::Open(ASkillCreatorCharacter* Player, ANPCCharacter* NPC)
{
    if (!Player || !NPC) return nullptr;
    APlayerController* PC = Cast<APlayerController>(Player->GetController());
    if (!PC) return nullptr;
    CloseCurrent(/*bEndTalk=*/false);
    UNPCMenuWidget* W = CreateWidget<UNPCMenuWidget>(PC, UNPCMenuWidget::StaticClass());
    if (!W) return nullptr;
    W->AddToViewport(60);
    UiPop::Open(W);   // 中心縮放彈出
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

void UNPCMenuWidget::CloseCurrent(bool bEndTalk)
{
    if (UNPCMenuWidget* W = Current.Get())
    {
        W->ReleaseInput();
        if (bEndTalk) if (ANPCCharacter* N = W->NPC.Get()) N->EndTalk();
        if (W->IsInViewport()) UiPop::Close(W);   // 縮回後才移除（2026-12-31）
    }
    Current.Reset();
}

void UNPCMenuWidget::ReleaseInput()
{
    if (APlayerController* PC = GetOwningPlayer())
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

void UNPCMenuWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);

    UBorder* Root = WidgetTree->ConstructWidget<UBorder>();
    Root->SetBrush(MakeSolidBrush(FLinearColor(0.04f, 0.05f, 0.08f, 0.94f)));
    Root->SetPadding(FMargin(16.f));
    WidgetTree->RootWidget = Root;

    USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(360.f);
    Root->SetContent(Size);

    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
    Size->AddChild(Col);

    TitleText = MakeMenuText(WidgetTree, TEXT(""), 20, FLinearColor(0.95f, 0.85f, 0.5f));
    Col->AddChildToVerticalBox(TitleText);

    ButtonBox = WidgetTree->ConstructWidget<UVerticalBox>();
    Col->AddChildToVerticalBox(ButtonBox)->SetPadding(FMargin(0.f, 8.f));

    MessageText = MakeMenuText(WidgetTree, TEXT(""), 14, FLinearColor(0.95f, 0.92f, 0.8f));
    Col->AddChildToVerticalBox(MessageText)->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));

    ConfirmBox = WidgetTree->ConstructWidget<UVerticalBox>();
    Col->AddChildToVerticalBox(ConfirmBox)->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));

    SetAnchorsInViewport(FAnchors(0.5f, 0.5f));
    SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
}

void UNPCMenuWidget::Bind(ASkillCreatorCharacter* InPlayer, ANPCCharacter* InNPC)
{
    Player = InPlayer;
    NPC = InNPC;
    if (InNPC)
    {
        InNPC->BeginTalk(InPlayer);   // 選單開著時 NPC 站著不動
        if (TitleText)
        {
            FString T = InNPC->Identity.Name.IsEmpty() ? FString(TEXT("對方")) : InNPC->Identity.Name;
            if (!InNPC->Identity.Role.IsEmpty()) T += TEXT("（") + InNPC->Identity.Role + TEXT("）");
            TitleText->SetText(FText::FromString(T));
        }
    }
    Rebuild();
}

void UNPCMenuWidget::Rebuild()
{
    if (!ButtonBox) return;
    ButtonBox->ClearChildren();
    ANPCCharacter* N = NPC.Get();
    if (!N) return;

    NPCMenu::FContext Ctx;
    Ctx.bHostileOrFleeing = N->GetNPCState() == ENPCState::Combat || N->GetNPCState() == ENPCState::Flee || N->bSparring;
    Ctx.bUnconscious = N->bUnconscious;
    Ctx.Affection = N->GetAffection();
    Ctx.bGivesQuests = N->Behavior.bGivesQuests;
    if (!N->Behavior.MerchantId.IsNone())   // 商人才有營業時間（資料個別調）
        if (const FMerchantDef* MD = FMerchantRegistry::Find(N->Behavior.MerchantId))
        {
            const float Hour = static_cast<float>((N->GetGameClockTicks() % UGameClockSubsystem::TicksPerDay)) / UGameClockSubsystem::TicksPerHour;
            Ctx.bShopClosed = !TradePrice::IsOpen(MD->OpenHour, MD->CloseHour, Hour);
            Ctx.ShopHoursText = TradePrice::HoursText(MD->OpenHour, MD->CloseHour);
        }

    for (const FName& Id : N->Behavior.MenuOptions)   // 順序＝資料裡的順序
    {
        const FNPCMenuOptionDef* Def = NPCMenu::Find(Id);
        if (!Def) continue;
        const NPCMenu::FAvail Av = NPCMenu::Availability(Id, Ctx);
        FString Label = Def->Label.ToString();
        if (Id == TEXT("Recruit") && N->IsCompanionOf(Player.Get())) Label = TEXT("解散同行");
        if (!Av.bEnabled && !Av.Reason.IsEmpty()) Label += TEXT("　") + Av.Reason.ToString();
        UCallbackButton* Btn = WidgetTree->ConstructWidget<UCallbackButton>();
        Btn->AddChild(MakeMenuText(WidgetTree, Label, 16, Av.bEnabled ? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.55f)));
        Btn->SetIsEnabled(Av.bEnabled);
        const FName OptionId = Id;
        Btn->Init([this, OptionId]() { HandleOption(OptionId); });
        ButtonBox->AddChildToVerticalBox(Btn)->SetPadding(FMargin(0.f, 2.f));
    }
}

void UNPCMenuWidget::ClearOfferButtons()
{
    if (ConfirmBox) ConfirmBox->ClearChildren();
}

void UNPCMenuWidget::ShowOfferButtons()
{
    if (!ConfirmBox) return;
    ConfirmBox->ClearChildren();
    auto AddBtn = [this](const FString& Label, const FLinearColor& Col, TFunction<void()> Fn)
    {
        UCallbackButton* Btn = WidgetTree->ConstructWidget<UCallbackButton>();
        Btn->AddChild(MakeMenuText(WidgetTree, Label, 16, Col));
        Btn->Init(MoveTemp(Fn));
        ConfirmBox->AddChildToVerticalBox(Btn)->SetPadding(FMargin(0.f, 2.f));
    };
    AddBtn(TEXT("接受委託"), FLinearColor(0.7f, 1.f, 0.7f), [this]()
    {
        ANPCCharacter* N = NPC.Get(); ASkillCreatorCharacter* P = Player.Get();
        UQuestSubsystem* QS = UQuestSubsystem::Get(this);
        if (!N || !P || !QS || !QS->bHasOffer || QS->PendingOffer.GiverId != N->Identity.NPCId) { ClearOfferButtons(); return; }
        auto Bag = [P](EItemId I) { return UQuestSubsystem::CountInBag(P, I); };
        const FQuestInstance Offer = QS->PendingOffer;
        if (QS->Accept(Offer, QS->NowTick())) SetMessage(TEXT("已接取任務：\n") + Quest::Describe(Offer, Bag), FLinearColor(0.7f, 1.f, 0.7f));
        else SetMessage(TEXT("這個委託你已經接過了。"));
        QS->bHasOffer = false;
        ClearOfferButtons();
        UE_LOG(LogTemp, Log, TEXT("[NPCUiDiag] 按下「接受委託」"));
    });
    AddBtn(TEXT("拒絕"), FLinearColor(1.f, 0.8f, 0.6f), [this]()
    {
        if (UQuestSubsystem* QS = UQuestSubsystem::Get(this)) QS->bHasOffer = false;
        SetMessage(TEXT("好吧，需要的話再來找我。"));
        ClearOfferButtons();
        UE_LOG(LogTemp, Log, TEXT("[NPCUiDiag] 按下「拒絕委託」"));
    });
}

void UNPCMenuWidget::SetMessage(const FString& Text, const FLinearColor& Color)
{
    if (!MessageText) return;
    MessageText->SetText(FText::FromString(Text));
    MessageText->SetColorAndOpacity(FSlateColor(Color));
}

void UNPCMenuWidget::HandleOption(FName Id)
{
    ANPCCharacter* N = NPC.Get();
    ASkillCreatorCharacter* P = Player.Get();
    UE_LOG(LogTemp, Log, TEXT("[NPCUiDiag] 選單選項「%s」 NPC=%s 對話中=%d"), *Id.ToString(), N ? *N->GetName() : TEXT("無"), N ? (int32)N->bTalking : -1);
    if (!N || !P) { CloseCurrent(); return; }
    if (Id != TEXT("Quest")) ClearOfferButtons();

    if (Id == TEXT("Leave")) { CloseCurrent(); return; }
    if (Id == TEXT("Talk"))
    {
        CloseCurrent(/*bEndTalk=*/false);
        UNPCDialogueWidget::Open(P, N);
        return;
    }
    if (Id == TEXT("Trade"))
    {
        CloseCurrent(/*bEndTalk=*/false);
        UTradeWidget::Open(P, N);
        return;
    }
    if (Id == TEXT("Inspect"))
    {
        bool bOk = false;
        const FString Text = N->DoInspect(P, bOk);
        SetMessage(Text, bOk ? FLinearColor(0.7f, 0.9f, 1.f) : FLinearColor(1.f, 0.8f, 0.5f));
        Rebuild();
        return;
    }
    if (Id == TEXT("Spar"))
    {
        bool bStarted = false;
        const FString Line = N->TrySpar(P, bStarted);
        if (bStarted)
        {
            if (GEngine) GEngine->AddOnScreenDebugMessage(9911, 3.f, FColor::Yellow, FString::Printf(TEXT("%s：%s（切磋開始，HP 降到 20%% 就結束）"), *N->Identity.Name, *Line));
            N->EndTalk();
            CloseCurrent(/*bEndTalk=*/false);
            return;
        }
        SetMessage(Line);
        return;
    }
    if (Id == TEXT("Threaten"))
    {
        const FString Line = N->DoThreaten(P);
        SetMessage(Line, FLinearColor(1.f, 0.85f, 0.6f));
        Rebuild();   // 嚇退或激怒後選項會變灰
        return;
    }
    if (Id == TEXT("Gift"))
    {
        bool bOk = false;
        SetMessage(N->DoGift(P, bOk), bOk ? FLinearColor(0.7f, 1.f, 0.7f) : FLinearColor(1.f, 0.85f, 0.6f));
        return;
    }
    if (Id == TEXT("Steal"))
    {
        SetMessage(N->DoSteal(P), FLinearColor(1.f, 0.85f, 0.6f));
        Rebuild();   // 被抓到後 NPC 敵對，選項會變灰
        return;
    }
    if (Id == TEXT("Recruit"))
    {
        SetMessage(N->DoRecruit(P), FLinearColor(0.85f, 0.95f, 1.f));
        Rebuild();
        return;
    }
    if (Id == TEXT("Info"))
    {
        SetMessage(N->DoInfo(P), FLinearColor(0.85f, 0.95f, 1.f));
        return;
    }
    if (Id == TEXT("Quest"))
    {
        UQuestSubsystem* QS = UQuestSubsystem::Get(this);
        if (!QS) { SetMessage(TEXT("（任務系統沒有啟動）")); return; }
        const FName Giver = N->Identity.NPCId;
        auto Bag = [P](EItemId I) { return UQuestSubsystem::CountInBag(P, I); };
        QS->ExpireOverdue(QS->NowTick());
        // ① 這個 NPC 有進行中的任務：可交付就交付，否則顯示進度
        if (FQuestInstance* Active = QS->FindActiveFrom(Giver))
        {
            if (QS->CanComplete(Active->Id, P))
            {
                FString Msg;
                QS->Complete(Active->Id, P, N, Msg);
                SetMessage(Msg, FLinearColor(0.7f, 1.f, 0.7f));
            }
            else SetMessage(TEXT("還沒完成：\n") + Quest::Describe(*Active, Bag), FLinearColor(1.f, 0.9f, 0.6f));
            return;
        }
        // ② 有邀約（上一次按「任務」看過）：重新顯示內容與按鈕（接受要按「接受委託」，不是再按一次）
        if (QS->bHasOffer && QS->PendingOffer.GiverId == Giver)
        {
            SetMessage(TEXT("我有個委託：\n") + Quest::Describe(QS->PendingOffer, Bag), FLinearColor(0.85f, 0.95f, 1.f));
            ShowOfferButtons();
            return;
        }
        // ③ 產生今天的委託（同一天同一個 NPC 發同一個任務）
        const int64 Day = N->GetGameDay();
        const int32 Tier = FMath::Clamp(1 + P->Level / 10, 1, 5);
        FQuestInstance Offer = Quest::Generate(Giver, Day, Tier, FIntVector(N->GridPosition.X, N->GridPosition.Y, N->GridPosition.Z));
        if (const FQuestInstance* Old = QS->Find(Offer.Id))
            if (Old->State != EQuestState::Abandoned) { SetMessage(TEXT("今天沒有新的委託了，明天再來吧。")); return; }
        QS->PendingOffer = Offer; QS->bHasOffer = true;
        SetMessage(TEXT("我有個委託：\n") + Quest::Describe(Offer, Bag), FLinearColor(0.85f, 0.95f, 1.f));
        ShowOfferButtons();
        return;
    }
    SetMessage(TEXT("（尚未開放）"), FLinearColor(0.7f, 0.7f, 0.75f));
}

void UNPCMenuWidget::NativeTick(const FGeometry& Geo, float Delta)
{
    Super::NativeTick(Geo, Delta);
    // NPC 端結束對話（走太遠、受傷、死亡）→ 關掉選單
    ANPCCharacter* N = NPC.Get();
    if (!N || !N->IsAlive()) { CloseCurrent(false); return; }
    if (!N->bTalking && !N->bSparring) CloseCurrent(false);
}

FReply UNPCMenuWidget::NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key)
{
    if (Key.GetKey() == EKeys::Escape) { CloseCurrent(); return FReply::Handled(); }
    return Super::NativeOnKeyDown(Geo, Key);
}
