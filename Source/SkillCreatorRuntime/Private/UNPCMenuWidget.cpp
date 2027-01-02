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
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Image.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "UiStyleAssets.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "BroadcastHooks.h"
#include "Engine/Engine.h"
#include "DiagLog.h"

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
    if (!Player || !NPC) { SC_DECISION_CHANGE(UiExit, "UNPCMenuWidget::Open", false, "Player_NPC", TEXT("")); return nullptr; }
    APlayerController* PC = Cast<APlayerController>(Player->GetController());
    if (!PC) { SC_DECISION_CHANGE(UiExit, "UNPCMenuWidget::Open", false, "PC", TEXT("")); return nullptr; }
    CloseCurrent(/*bEndTalk=*/false);
    UNPCMenuWidget* W = CreateWidget<UNPCMenuWidget>(PC, UNPCMenuWidget::StaticClass());
    if (!W) { SC_DECISION_CHANGE(UiExit, "UNPCMenuWidget::Open", false, "W", TEXT("")); return nullptr; }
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

// 圓盤版面（B_NPC_basis.png）：全部用 960×960 設計像素；素材尺寸與孔位見 asset/ui-proc-samples/gpt-parts/B 的 layout／QA。
namespace NPCRing
{
    constexpr float Canvas      = 960.f;
    constexpr float RingRadius  = 320.f;   // 按鈕圓心到盤心的距離
    constexpr float ButtonSize  = 160.f;   // 按鈕貼圖畫布（512 內主體約 80%，可見直徑約 128）
    constexpr float CenterSize  = 380.f;   // 中央圓框貼圖畫布（1024 內可見約 90%，孔半徑 360/1024）
    constexpr float OrbitSize   = 740.f;   // 軌道裝飾貼圖畫布（可見直徑約 90%）
    constexpr float HoleSide    = 250.f;   // 中央孔內放文字的方框邊長
}

// 能量層（2026-12-29）：GPT 的框是「孔位全透明、不含能量填充」，孔裡的玻璃球填色要由程式畫。
// 這裡先用圓形半透明填色（RoundedBox 半徑＝半徑）近似示意圖的玻璃感；之後可換成帶圓形遮罩的流動材質。
static UImage* MakeEnergyDisc(UWidgetTree* Tree, float Diameter, const FLinearColor& Fill, const FLinearColor& Edge)
{
    FSlateBrush B;
    B.DrawAs = ESlateBrushDrawType::RoundedBox;
    B.TintColor = FSlateColor(Fill);
    B.OutlineSettings.CornerRadii = FVector4(Diameter * 0.5f, Diameter * 0.5f, Diameter * 0.5f, Diameter * 0.5f);
    B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
    B.OutlineSettings.Color = FSlateColor(Edge);
    B.OutlineSettings.Width = 1.5f;
    B.ImageSize = FVector2D(Diameter, Diameter);
    UImage* Img = Tree->ConstructWidget<UImage>();
    Img->SetBrush(B);
    Img->SetVisibility(ESlateVisibility::HitTestInvisible);
    return Img;
}

void UNPCMenuWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);

    USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(NPCRing::Canvas);
    Size->SetHeightOverride(NPCRing::Canvas);
    WidgetTree->RootWidget = Size;

    UOverlay* Stack = WidgetTree->ConstructWidget<UOverlay>();
    Size->AddChild(Stack);

    auto AddCentered = [&](UWidget* W, float Px)
    {
        USizeBox* SB = WidgetTree->ConstructWidget<USizeBox>();
        SB->SetWidthOverride(Px); SB->SetHeightOverride(Px);
        SB->AddChild(W);
        if (UOverlaySlot* S = Stack->AddChildToOverlay(SB)) { S->SetHorizontalAlignment(HAlign_Center); S->SetVerticalAlignment(VAlign_Center); }
    };

    // ① 軌道裝飾（最底，不擋點擊）② 中央圓框（不擋點擊）；貼圖找不到就略過，選單仍可用
    if (UImage* Orbit = UiStyle::TexImage(WidgetTree, TEXT("B_npc_orbit_decoration_v2"), FVector2D(NPCRing::OrbitSize)))
    { Orbit->SetVisibility(ESlateVisibility::HitTestInvisible); AddCentered(Orbit, NPCRing::OrbitSize); }
    {
        const float D = NPCRing::CenterSize * 0.70f;   // 中央孔直徑約 0.703 倍畫布
        AddCentered(MakeEnergyDisc(WidgetTree, D, FLinearColor(0.30f, 0.34f, 0.50f, 0.42f), FLinearColor(0.70f, 0.60f, 0.90f, 0.35f)), D);
    }
    if (UImage* Frame = UiStyle::TexImage(WidgetTree, TEXT("B_npc_center_frame_v1"), FVector2D(NPCRing::CenterSize)))
    { Frame->SetVisibility(ESlateVisibility::HitTestInvisible); AddCentered(Frame, NPCRing::CenterSize); }

    // ③ 中央孔內的文字：名稱、訊息、委託的接受／拒絕
    USizeBox* Hole = WidgetTree->ConstructWidget<USizeBox>();
    Hole->SetWidthOverride(NPCRing::HoleSide);
    Hole->SetMaxDesiredHeight(NPCRing::HoleSide);
    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
    Hole->AddChild(Col);
    TitleText = MakeMenuText(WidgetTree, TEXT(""), 20, FLinearColor(0.95f, 0.85f, 0.5f));
    TitleText->SetJustification(ETextJustify::Center);
    Col->AddChildToVerticalBox(TitleText)->SetHorizontalAlignment(HAlign_Center);
    MessageText = MakeMenuText(WidgetTree, TEXT(""), 13, FLinearColor(0.95f, 0.92f, 0.8f));
    MessageText->SetJustification(ETextJustify::Center);
    Col->AddChildToVerticalBox(MessageText)->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
    ConfirmBox = WidgetTree->ConstructWidget<UVerticalBox>();
    Col->AddChildToVerticalBox(ConfirmBox)->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
    if (UOverlaySlot* S = Stack->AddChildToOverlay(Hole)) { S->SetHorizontalAlignment(HAlign_Center); S->SetVerticalAlignment(VAlign_Center); }

    // ④ 周圍一圈按鈕（最上層，Rebuild 時重建）
    RingPanel = WidgetTree->ConstructWidget<UCanvasPanel>();
    if (UOverlaySlot* S = Stack->AddChildToOverlay(RingPanel)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }

    SetAnchorsInViewport(FAnchors(0.5f, 0.5f));
    SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
}

void UNPCMenuWidget::FitToViewport()
{
    // 畫面（扣掉 DPI 縮放後）比 960 小就整盤縮小；縮放中心在盤心，點擊判定跟著縮
    FVector2D VS(1920.f, 1080.f);
    if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(VS);
    const float Dpi = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), 0.01f);
    const float Fit = FMath::Clamp(FMath::Min(VS.X, VS.Y) / Dpi * 0.94f / NPCRing::Canvas, 0.35f, 1.f);
    SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
    SetRenderScale(FVector2D(Fit));
    SC_DIAG(NPCUiDiag, Info, TEXT("圓盤縮放 viewport=%.0fx%.0f dpi=%.2f fit=%.2f"), VS.X, VS.Y, Dpi, Fit);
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
    FitToViewport();
    Rebuild();
}

void UNPCMenuWidget::Rebuild()
{
    if (!RingPanel) { SC_DECISION_CHANGE(UiExit, "UNPCMenuWidget::Rebuild", false, "RingPanel", TEXT("")); return; }
    RingPanel->ClearChildren();
    ANPCCharacter* N = NPC.Get();
    if (!N) { SC_DECISION_CHANGE(UiExit, "UNPCMenuWidget::Rebuild", false, "N", TEXT("")); return; }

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

    // 先收集可顯示的選項（順序＝資料裡的順序），再沿圓環等角排列，第一個在正上方、順時針
    struct FEntry { FName Id; FString Label; FString Reason; bool bEnabled; };
    TArray<FEntry> Entries;
    for (const FName& Id : N->Behavior.MenuOptions)
    {
        const FNPCMenuOptionDef* Def = NPCMenu::Find(Id);
        if (!Def) { SC_EXIT(UiExit, "UNPCMenuWidget::Rebuild", "Def"); continue; }
        const NPCMenu::FAvail Av = NPCMenu::Availability(Id, Ctx);
        FString Label = Def->Label.ToString();
        if (Id == TEXT("Recruit") && N->IsCompanionOf(Player.Get())) Label = TEXT("解散同行");
        Entries.Add({ Id, Label, (!Av.bEnabled && !Av.Reason.IsEmpty()) ? Av.Reason.ToString() : FString(), Av.bEnabled });
    }

    // 三態貼圖（外觀一致，疊換即可）；找不到貼圖退回純色，仍可點
    UTexture2D* TexN = UiStyle::Tex(TEXT("B_npc_button_normal_v1"));
    UTexture2D* TexH = UiStyle::Tex(TEXT("B_npc_button_hover_v1"));
    UTexture2D* TexD = UiStyle::Tex(TEXT("B_npc_button_disabled_v1"));
    const FVector2D BS(NPCRing::ButtonSize);
    auto Brush = [&](UTexture2D* T, const FLinearColor& Fallback) { return T ? UiStyle::ImageBrush(T, BS) : MakeSolidBrush(Fallback); };

    const int32 Count = Entries.Num();
    for (int32 i = 0; i < Count; ++i)
    {
        const FEntry& E = Entries[i];
        UCallbackButton* Btn = WidgetTree->ConstructWidget<UCallbackButton>();
        FButtonStyle St;
        St.SetNormal(Brush(TexN, FLinearColor(0.10f, 0.12f, 0.18f, 0.9f)));
        St.SetHovered(Brush(TexH, FLinearColor(0.18f, 0.20f, 0.30f, 0.95f)));
        St.SetPressed(Brush(TexH, FLinearColor(0.22f, 0.24f, 0.34f, 0.95f)));
        St.SetDisabled(Brush(TexD, FLinearColor(0.08f, 0.08f, 0.10f, 0.8f)));
        St.SetNormalPadding(FMargin(0.f)); St.SetPressedPadding(FMargin(0.f));
        Btn->SetStyle(St);

        UVerticalBox* Txt = WidgetTree->ConstructWidget<UVerticalBox>();
        UTextBlock* L1 = MakeMenuText(WidgetTree, E.Label, 18, E.bEnabled ? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.55f));
        L1->SetJustification(ETextJustify::Center);
        Txt->AddChildToVerticalBox(L1)->SetHorizontalAlignment(HAlign_Center);
        if (!E.Reason.IsEmpty())
        {
            UTextBlock* L2 = MakeMenuText(WidgetTree, E.Reason, 11, FLinearColor(0.6f, 0.6f, 0.65f));
            L2->SetJustification(ETextJustify::Center);
            Txt->AddChildToVerticalBox(L2)->SetHorizontalAlignment(HAlign_Center);
        }
        Btn->AddChild(Txt);
        if (UPanelSlot* PS = Btn->GetContentSlot())
            if (UButtonSlot* BSl = Cast<UButtonSlot>(PS)) { BSl->SetHorizontalAlignment(HAlign_Center); BSl->SetVerticalAlignment(VAlign_Center); }
        Btn->SetIsEnabled(E.bEnabled);
        const FName OptionId = E.Id;
        Btn->Init([this, OptionId]() { HandleOption(OptionId); });

        const float Ang = -HALF_PI + 2.f * PI * static_cast<float>(i) / static_cast<float>(FMath::Max(Count, 1));
        const FVector2D Pos(NPCRing::Canvas * 0.5f + NPCRing::RingRadius * FMath::Cos(Ang),
                            NPCRing::Canvas * 0.5f + NPCRing::RingRadius * FMath::Sin(Ang));
        {
            const float D = NPCRing::ButtonSize * 0.78f;   // 按鈕框孔徑
            const FLinearColor Fill = E.bEnabled ? FLinearColor(0.32f, 0.36f, 0.52f, 0.45f) : FLinearColor(0.18f, 0.19f, 0.24f, 0.40f);
            if (UImage* Disc = MakeEnergyDisc(WidgetTree, D, Fill, FLinearColor(0.75f, 0.62f, 0.92f, E.bEnabled ? 0.40f : 0.15f)))
                if (UCanvasPanelSlot* DS = RingPanel->AddChildToCanvas(Disc))
                {
                    DS->SetAnchors(FAnchors(0.f, 0.f)); DS->SetAlignment(FVector2D(0.5f, 0.5f));
                    DS->SetPosition(Pos); DS->SetSize(FVector2D(D, D));
                }
        }
        if (UCanvasPanelSlot* CS = RingPanel->AddChildToCanvas(Btn))
        {
            CS->SetAnchors(FAnchors(0.f, 0.f));
            CS->SetAlignment(FVector2D(0.5f, 0.5f));
            CS->SetPosition(Pos);
            CS->SetSize(BS);
        }
    }
    SC_DIAG(NPCUiDiag, Info, TEXT("圓盤選單 %d 個選項 貼圖 normal=%d hover=%d disabled=%d"), Count, TexN != nullptr, TexH != nullptr, TexD != nullptr);
}

void UNPCMenuWidget::ClearOfferButtons()
{
    if (ConfirmBox) ConfirmBox->ClearChildren();
}

void UNPCMenuWidget::ShowOfferButtons()
{
    if (!ConfirmBox) { SC_DECISION_CHANGE(UiExit, "UNPCMenuWidget::ShowOfferButtons", false, "ConfirmBox", TEXT("")); return; }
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
        if (!N || !P || !QS || !QS->bHasOffer || QS->PendingOffer.GiverId != N->Identity.NPCId) { SC_EXIT(UiExit, "UNPCMenuWidget::ShowOfferButtons", "N_P_QS_QS_bHasOffer_QS_PendingOffer_GiverId_N_Identity_N"); ClearOfferButtons(); return; }
        auto Bag = [P](EItemId I) { return UQuestSubsystem::CountInBag(P, I); };
        const FQuestInstance Offer = QS->PendingOffer;
        if (QS->Accept(Offer, QS->NowTick())) SetMessage(TEXT("已接取任務：\n") + Quest::Describe(Offer, Bag), FLinearColor(0.7f, 1.f, 0.7f));
        else SetMessage(TEXT("這個委託你已經接過了。"));
        QS->bHasOffer = false;
        ClearOfferButtons();
        SC_DIAG(NPCUiDiag, Info, TEXT("按下「接受委託」"));
    });
    AddBtn(TEXT("拒絕"), FLinearColor(1.f, 0.8f, 0.6f), [this]()
    {
        if (UQuestSubsystem* QS = UQuestSubsystem::Get(this)) QS->bHasOffer = false;
        SetMessage(TEXT("好吧，需要的話再來找我。"));
        ClearOfferButtons();
        SC_DIAG(NPCUiDiag, Info, TEXT("按下「拒絕委託」"));
    });
}

void UNPCMenuWidget::SetMessage(const FString& Text, const FLinearColor& Color)
{
    if (!MessageText) { SC_DECISION_CHANGE(UiExit, "UNPCMenuWidget::SetMessage", false, "MessageText", TEXT("")); return; }
    MessageText->SetText(FText::FromString(Text));
    MessageText->SetColorAndOpacity(FSlateColor(Color));
}

void UNPCMenuWidget::HandleOption(FName Id)
{
    ANPCCharacter* N = NPC.Get();
    ASkillCreatorCharacter* P = Player.Get();
    SC_DIAG(NPCUiDiag, Info, TEXT("選單選項「%s」 NPC=%s 對話中=%d"), *Id.ToString(), N ? *N->GetName() : TEXT("無"), N ? (int32)N->bTalking : -1);
    if (!N || !P) { SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "N_P"); CloseCurrent(); return; }
    if (Id != TEXT("Quest")) ClearOfferButtons();

    if (Id == TEXT("Leave")) { SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT_Leave"); CloseCurrent(); return; }
    if (Id == TEXT("Talk"))
    {
        CloseCurrent(/*bEndTalk=*/false);
        UNPCDialogueWidget::Open(P, N);
        SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT");
        return;
    }
    if (Id == TEXT("Trade"))
    {
        CloseCurrent(/*bEndTalk=*/false);
        UTradeWidget::Open(P, N);
        SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT");
        return;
    }
    if (Id == TEXT("Inspect"))
    {
        bool bOk = false;
        const FString Text = N->DoInspect(P, bOk);
        SetMessage(Text, bOk ? FLinearColor(0.7f, 0.9f, 1.f) : FLinearColor(1.f, 0.8f, 0.5f));
        Rebuild();
        SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT");
        return;
    }
    if (Id == TEXT("Spar"))
    {
        bool bStarted = false;
        const FString Line = N->TrySpar(P, bStarted);
        if (bStarted)
        {
            { TMap<FString, FString> A; A.Add(TEXT("who"), N->Identity.Name); A.Add(TEXT("line"), Line); BroadcastHooks::Send(this, TEXT("spar_start"), A); }   // 事件播報：附近發生的事
            N->EndTalk();
            CloseCurrent(/*bEndTalk=*/false);
            SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "bStarted");
            return;
        }
        SetMessage(Line);
        SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT");
        return;
    }
    if (Id == TEXT("Threaten"))
    {
        const FString Line = N->DoThreaten(P);
        SetMessage(Line, FLinearColor(1.f, 0.85f, 0.6f));
        Rebuild();   // 嚇退或激怒後選項會變灰
        SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT");
        return;
    }
    if (Id == TEXT("Gift"))
    {
        bool bOk = false;
        SetMessage(N->DoGift(P, bOk), bOk ? FLinearColor(0.7f, 1.f, 0.7f) : FLinearColor(1.f, 0.85f, 0.6f));
        SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT");
        return;
    }
    if (Id == TEXT("Steal"))
    {
        SetMessage(N->DoSteal(P), FLinearColor(1.f, 0.85f, 0.6f));
        Rebuild();   // 被抓到後 NPC 敵對，選項會變灰
        SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT");
        return;
    }
    if (Id == TEXT("Recruit"))
    {
        SetMessage(N->DoRecruit(P), FLinearColor(0.85f, 0.95f, 1.f));
        Rebuild();
        SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT");
        return;
    }
    if (Id == TEXT("Info"))
    {
        SetMessage(N->DoInfo(P), FLinearColor(0.85f, 0.95f, 1.f));
        SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT");
        return;
    }
    if (Id == TEXT("Quest"))
    {
        UQuestSubsystem* QS = UQuestSubsystem::Get(this);
        if (!QS) { SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "QS"); SetMessage(TEXT("（任務系統沒有啟動）")); return; }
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
            SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "FQuestInstance_Active_QS_FindActiveFrom_Giver");
            return;
        }
        // ② 有邀約（上一次按「任務」看過）：重新顯示內容與按鈕（接受要按「接受委託」，不是再按一次）
        if (QS->bHasOffer && QS->PendingOffer.GiverId == Giver)
        {
            SetMessage(TEXT("我有個委託：\n") + Quest::Describe(QS->PendingOffer, Bag), FLinearColor(0.85f, 0.95f, 1.f));
            ShowOfferButtons();
            SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "QS_bHasOffer_QS_PendingOffer_GiverId_Giver");
            return;
        }
        // ③ 產生今天的委託（同一天同一個 NPC 發同一個任務）
        const int64 Day = N->GetGameDay();
        const int32 Tier = FMath::Clamp(1 + P->Level / 10, 1, 5);
        FQuestInstance Offer = Quest::Generate(Giver, Day, Tier, FIntVector(N->GridPosition.X, N->GridPosition.Y, N->GridPosition.Z));
        if (const FQuestInstance* Old = QS->Find(Offer.Id))
            if (Old->State != EQuestState::Abandoned) { SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Old_State_EQuestState_Abandoned"); SetMessage(TEXT("今天沒有新的委託了，明天再來吧。")); return; }
        QS->PendingOffer = Offer; QS->bHasOffer = true;
        SetMessage(TEXT("我有個委託：\n") + Quest::Describe(Offer, Bag), FLinearColor(0.85f, 0.95f, 1.f));
        ShowOfferButtons();
        SC_EXIT(UiExit, "UNPCMenuWidget::HandleOption", "Id_TEXT");
        return;
    }
    SetMessage(TEXT("（尚未開放）"), FLinearColor(0.7f, 0.7f, 0.75f));
}

void UNPCMenuWidget::NativeTick(const FGeometry& Geo, float Delta)
{
    Super::NativeTick(Geo, Delta);
    // NPC 端結束對話（走太遠、受傷、死亡）→ 關掉選單
    ANPCCharacter* N = NPC.Get();
    if (!N || !N->IsAlive()) { SC_EXIT(UiExit, "UNPCMenuWidget::NativeTick", "N_N_IsAlive"); CloseCurrent(false); return; }
    if (!N->bTalking && !N->bSparring) CloseCurrent(false);
}

FReply UNPCMenuWidget::NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key)
{
    if (Key.GetKey() == EKeys::Escape) { SC_EXIT(UiExit, "UNPCMenuWidget::NativeOnKeyDown", "Key_GetKey_EKeys_Escape"); CloseCurrent(); return FReply::Handled(); }
    return Super::NativeOnKeyDown(Geo, Key);
}
