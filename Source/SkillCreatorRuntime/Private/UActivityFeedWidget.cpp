#include "UActivityFeedWidget.h"
#include "DiagLog.h"
#include "ActivityHooks.h"
#include "BroadcastModel.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/EditableTextBox.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/SizeBox.h"

namespace
{
    // 事件播報（2027-01-02）：每行的文字與顏色——前面加頻道標記，顏色依頻道（訊息可自訂顏色）
    FString LineOf(const Activity::FEvent& E)
    {
        const Broadcast::Channel C = static_cast<Broadcast::Channel>(E.Channel);
        return FString::Printf(TEXT("〔%s〕%s"), UTF8_TO_TCHAR(Broadcast::ChannelTag(C)), *Activity::Describe(E));
    }
    FLinearColor ColorOf(const Activity::FEvent& E, float Alpha = 1.f)
    {
        if (E.Color.A > 0) { SC_EXIT(RuntimeExit, "檔案", "E_Color_A_0"); return FLinearColor(E.Color.R / 255.f, E.Color.G / 255.f, E.Color.B / 255.f, Alpha); }
        const Broadcast::FRGB C = Broadcast::ChannelColor(static_cast<Broadcast::Channel>(E.Channel));
        return FLinearColor(C.R, C.G, C.B, Alpha);
    }
    float SecondsOf(const Activity::FEvent& E) { return E.Seconds > 0.f ? E.Seconds : Broadcast::ChannelSeconds(static_cast<Broadcast::Channel>(E.Channel)); }

    UTextBlock* MakeText(UWidgetTree* Tree, const FString& Text, int32 Size, FLinearColor Col)
    {
        UTextBlock* T = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        FSlateFontInfo F = T->GetFont(); F.Size = Size; T->SetFont(F);
        T->SetText(FText::FromString(Text));
        T->SetColorAndOpacity(FSlateColor(Col));
        return T;
    }
    UButton* MakeButton(UWidgetTree* Tree, const FString& Label)
    {
        UButton* B = Tree->ConstructWidget<UButton>(UButton::StaticClass());
        B->AddChild(MakeText(Tree, Label, 12, FLinearColor::Black));
        return B;
    }
}

void UActivityFeedWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    Panel->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.5f));
    Panel->SetPadding(FMargin(8.f));
    WidgetTree->RootWidget = Panel;
    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    Panel->SetContent(Col);

    // 標題列（只有展開時顯示）：標題＋載入更早的＋回到最新＋收起
    Head = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Head"));
    UTextBlock* Title = MakeText(WidgetTree, TEXT("事件播報／聊天室（系統、附近、世界；按 Enter 打字）"), 13, FLinearColor(1.f, 0.85f, 0.4f));
    if (UHorizontalBoxSlot* S = Head->AddChildToHorizontalBox(Title)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); }
    EarlierButton = MakeButton(WidgetTree, TEXT("載入更早的"));
    EarlierButton->OnClicked.AddDynamic(this, &UActivityFeedWidget::OnLoadEarlierClicked);
    LatestButton = MakeButton(WidgetTree, TEXT("回到最新"));
    LatestButton->OnClicked.AddDynamic(this, &UActivityFeedWidget::OnJumpLatestClicked);
    CloseButton = MakeButton(WidgetTree, TEXT("收起"));
    CloseButton->OnClicked.AddDynamic(this, &UActivityFeedWidget::OnCloseClicked);
    for (UButton* B : { EarlierButton.Get(), LatestButton.Get(), CloseButton.Get() })
        if (UHorizontalBoxSlot* S = Head->AddChildToHorizontalBox(B)) S->SetPadding(FMargin(4.f, 0.f, 0.f, 0.f));
    Head->SetVisibility(ESlateVisibility::Collapsed);
    Col->AddChildToVerticalBox(Head);

    // 篩選列（只有展開時顯示）：類別核取方塊（名稱來自動作表的類別資料）＋名稱篩選
    FilterRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("FilterRow"));
    for (const Activity::FCategoryInfo& C : Activity::CategoryTable())
    {
        UCheckBox* Ck = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass());
        Ck->SetCheckedState(ECheckBoxState::Checked);
        Ck->SetContent(MakeText(WidgetTree, C.DisplayName, 11, FLinearColor::White));
        if (UHorizontalBoxSlot* S = FilterRow->AddChildToHorizontalBox(Ck)) S->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
        CategoryChecks.Add(Ck);
    }
    NameFilter = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass());
    NameFilter->SetHintText(FText::FromString(TEXT("名稱篩選")));
    if (UHorizontalBoxSlot* S = FilterRow->AddChildToHorizontalBox(NameFilter)) S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    FilterRow->SetVisibility(ESlateVisibility::Collapsed);
    if (UVerticalBoxSlot* S = Col->AddChildToVerticalBox(FilterRow)) S->SetPadding(FMargin(0.f, 4.f));

    // 行（虛擬化：固定 ViewLines 個文字方塊，內容隨捲動位置換）
    Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Lines"));
    for (int32 i = 0; i < MaxViewLines; ++i)
    {
        UTextBlock* T = MakeText(WidgetTree, FString(), 13, FLinearColor::White);
        T->SetShadowOffset(FVector2D(1.f, 1.f));
        T->SetVisibility(ESlateVisibility::Collapsed);
        if (UVerticalBoxSlot* S = Lines->AddChildToVerticalBox(T)) S->SetPadding(FMargin(0.f, 1.f));
        LineTexts.Add(T);
    }
    if (UVerticalBoxSlot* S = Col->AddChildToVerticalBox(Lines)) S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

    FooterText = MakeText(WidgetTree, FString(), 11, FLinearColor(0.75f, 0.75f, 0.8f));
    FooterText->SetVisibility(ESlateVisibility::Collapsed);
    Col->AddChildToVerticalBox(FooterText);

    // 輸入列（只有展開時顯示）：輸入框（Enter 送出）＋送出鈕
    InputRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("InputRow"));
    InputBox = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("ChatInput"));
    InputBox->SetHintText(FText::FromString(TEXT("按 Enter 輸入訊息，再按 Enter 送出（Esc 取消）")));
    InputBox->OnTextCommitted.AddDynamic(this, &UActivityFeedWidget::OnInputCommitted);
    if (UHorizontalBoxSlot* S = InputRow->AddChildToHorizontalBox(InputBox)) S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    SendButton = MakeButton(WidgetTree, TEXT("送出"));
    SendButton->OnClicked.AddDynamic(this, &UActivityFeedWidget::OnSendClicked);
    if (UHorizontalBoxSlot* S = InputRow->AddChildToHorizontalBox(SendButton)) S->SetPadding(FMargin(4.f, 0.f, 0.f, 0.f));
    InputRow->SetVisibility(ESlateVisibility::Collapsed);
    if (UVerticalBoxSlot* S = Col->AddChildToVerticalBox(InputRow)) S->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));

    // 拖曳把手（只有展開時顯示）：按住往下拖＝拉高、往上拖＝縮短
    ResizeHandle = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ResizeHandle"));
    ResizeHandle->SetBrushColor(FLinearColor(0.6f, 0.62f, 0.7f, 0.55f));
    ResizeHandle->SetPadding(FMargin(0.f, 3.f));
    ResizeHandle->SetContent(MakeText(WidgetTree, TEXT("═══  拖曳伸縮  ═══"), 9, FLinearColor(0.1f, 0.1f, 0.15f)));
    ResizeHandle->SetHorizontalAlignment(HAlign_Center);
    ResizeHandle->SetVisibility(ESlateVisibility::Collapsed);
    if (UVerticalBoxSlot* S = Col->AddChildToVerticalBox(ResizeHandle)) S->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));

    // 注意：不把自己設成 Collapsed（收合的 widget 不會再 Tick，就永遠醒不來）；要藏就藏內層 Panel，自己維持「穿透滑鼠」
    Panel->SetVisibility(ESlateVisibility::Collapsed);
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UActivityFeedWidget::SetExpanded(bool bInExpanded)
{
    bExpanded = bInExpanded;
    const ESlateVisibility V = bExpanded ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
    Head->SetVisibility(V);
    FilterRow->SetVisibility(V);
    FooterText->SetVisibility(V);
    InputRow->SetVisibility(V);
    ResizeHandle->SetVisibility(V);
    Panel->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, bExpanded ? 0.75f : 0.5f));
    if (!bExpanded) { bResizing = false; bTyping = false; PendingFocusFrames = 0; }
    ApplyHeight();
    ScrollFromEnd = 0;
    LastVersion = 0;
    if (bExpanded) RefreshExpanded(true); else RefreshCompact();
}

// 視窗大小：平常 560×140；展開 560×ExpandedHeight（錨點在頂端中央，長高時往下長）。顯示行數由高度決定
void UActivityFeedWidget::ApplyHeight()
{
    const APlayerController* PC = GetOwningPlayer();
    int32 VX = 0, VY = 0; if (PC) PC->GetViewportSize(VX, VY);
    const float Scale = FMath::Max(0.01f, UWidgetLayoutLibrary::GetViewportScale(this));
    const float MaxH = VY > 0 ? FMath::Max(MinExpandedHeight, float(VY) / Scale * 0.8f) : 700.f;   // 最高不超過畫面的 80%
    ExpandedHeight = FMath::Clamp(ExpandedHeight, MinExpandedHeight, MaxH);
    const float H = bExpanded ? ExpandedHeight : CompactHeight;
    SetDesiredSizeInViewport(FVector2D(PanelWidth, H));
    VisibleLines = bExpanded ? FMath::Clamp(FMath::FloorToInt((H - ChromeHeight) / LineHeight), 3, MaxViewLines) : CompactLines;
    for (int32 i = 0; i < LineTexts.Num(); ++i) if (i >= VisibleLines) LineTexts[i]->SetVisibility(ESlateVisibility::Collapsed);
    LastVersion = 0;
}

TSharedPtr<SWidget> UActivityFeedWidget::GetInputSlateWidget() const { return InputBox ? InputBox->TakeWidget() : TSharedPtr<SWidget>(); }
void UActivityFeedWidget::FocusInput() { if (bExpanded) PendingFocusFrames = 2; }

void UActivityFeedWidget::OnSendClicked() { SubmitInput(); }
void UActivityFeedWidget::OnInputCommitted(const FText&, ETextCommit::Type CommitMethod)
{
    if (CommitMethod == ETextCommit::OnEnter) { SC_EXIT(RuntimeExit, "UActivityFeedWidget::OnInputCommitted", "CommitMethod_ETextCommit_OnEnter"); SubmitInput(); return; }
    // Esc（OnCleared）與點別處（OnUserMovedFocus）：不送出、文字保留；通知控制器把焦點還給遊戲
    bTyping = false;
    OnChatFocus.ExecuteIfBound(false);
}
void UActivityFeedWidget::SubmitInput()
{
    if (!InputBox) { SC_EXIT(RuntimeExit, "UActivityFeedWidget::SubmitInput", "InputBox"); return; }
    const FString T = InputBox->GetText().ToString().TrimStartAndEnd();
    InputBox->SetText(FText::GetEmpty());
    if (!T.IsEmpty()) OnChatSend.ExecuteIfBound(T);
    bTyping = false;   // 送出後把焦點還給遊戲（控制器處理輸入模式）
    OnChatFocus.ExecuteIfBound(false);
}

void UActivityFeedWidget::OnCloseClicked() { OnToggleRequested.ExecuteIfBound(); }
void UActivityFeedWidget::OnJumpLatestClicked() { ScrollFromEnd = 0; RefreshExpanded(true); }

void UActivityFeedWidget::OnLoadEarlierClicked()
{
    const Activity::FEntityActionLog& Log = Activity::FEntityActionLog::Get();
    const double Oldest = Log.Num() > 0 ? Log.At(0).Time : ActivityHooks::NowSeconds(GetWorld());
    if (!ActivityHooks::LoadArchive(Oldest, ArchiveMax, Archive)) Archive.Reset();
    LastVersion = 0;
    RefreshExpanded(true);
}

FReply UActivityFeedWidget::NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Ev)
{
    if (!bExpanded && Ev.GetEffectingButton() == EKeys::LeftMouseButton)   // 平常模式點一下動態區＝展開
    {
        OnToggleRequested.ExecuteIfBound();
        SC_EXIT(RuntimeExit, "UActivityFeedWidget::NativeOnMouseButtonDown", "bExpanded_Ev_GetEffectingButton_EKeys_LeftMouseButton");
        return FReply::Handled();
    }
    // 展開時：按在底部把手上開始拖曳伸縮
    if (bExpanded && Ev.GetEffectingButton() == EKeys::LeftMouseButton && ResizeHandle && ResizeHandle->GetCachedGeometry().IsUnderLocation(Ev.GetScreenSpacePosition()))
    {
        bResizing = true;
        ResizeStartScreenY = Ev.GetScreenSpacePosition().Y;
        ResizeStartHeight = ExpandedHeight;
        SC_EXIT(RuntimeExit, "UActivityFeedWidget::NativeOnMouseButtonDown", "bExpanded_Ev_GetEffectingButton_EKeys_LeftMouseButton_Re");
        return FReply::Handled().CaptureMouse(TakeWidget());
    }
    return Super::NativeOnMouseButtonDown(Geo, Ev);
}

FReply UActivityFeedWidget::NativeOnMouseMove(const FGeometry& Geo, const FPointerEvent& Ev)
{
    if (bResizing)
    {
        const float Scale = FMath::Max(0.01f, UWidgetLayoutLibrary::GetViewportScale(this));
        ExpandedHeight = ResizeStartHeight + (Ev.GetScreenSpacePosition().Y - ResizeStartScreenY) / Scale;   // 往下拖＝拉高
        ApplyHeight();
        RefreshExpanded(true);
        SC_EXIT(RuntimeExit, "UActivityFeedWidget::NativeOnMouseMove", "bResizing");
        return FReply::Handled();
    }
    return Super::NativeOnMouseMove(Geo, Ev);
}

FReply UActivityFeedWidget::NativeOnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& Ev)
{
    if (bResizing && Ev.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        bResizing = false;
        SC_EXIT(RuntimeExit, "UActivityFeedWidget::NativeOnMouseButtonUp", "bResizing_Ev_GetEffectingButton_EKeys_LeftMouseButton");
        return FReply::Handled().ReleaseMouseCapture();
    }
    return Super::NativeOnMouseButtonUp(Geo, Ev);
}

FReply UActivityFeedWidget::NativeOnMouseWheel(const FGeometry& Geo, const FPointerEvent& Ev)
{
    if (!bExpanded) { SC_EXIT(RuntimeExit, "UActivityFeedWidget::NativeOnMouseWheel", "bExpanded"); return Super::NativeOnMouseWheel(Geo, Ev); }
    const int32 Step = Ev.IsShiftDown() ? VisibleLines : 3;   // 滾輪一格 3 行；按住 Shift＝一頁
    ScrollFromEnd = FMath::Clamp(ScrollFromEnd + (Ev.GetWheelDelta() > 0.f ? Step : -Step), 0, FMath::Max(0, Filtered.Num() - VisibleLines));
    RefreshExpanded(true);
    return FReply::Handled();
}

const Activity::FEvent& UActivityFeedWidget::EventAt(int32 Combined) const
{
    return Combined < Archive.Num() ? Archive[Combined] : Activity::FEntityActionLog::Get().At(Combined - Archive.Num());
}

bool UActivityFeedWidget::Passes(const Activity::FEvent& E) const
{
    int32 Idx = 0;
    for (const Activity::FCategoryInfo& C : Activity::CategoryTable()) { if (C.Id == E.Category) break; ++Idx; }
    if (Idx < 32 && !(CategoryMask & (1u << Idx))) { SC_EXIT(RuntimeExit, "UActivityFeedWidget::Passes", "Idx_32_CategoryMask_1u_Idx"); return false; }
    if (!NameFilterText.IsEmpty() && !E.WhoName.Contains(NameFilterText) && !E.TargetName.Contains(NameFilterText)) { SC_EXIT(RuntimeExit, "UActivityFeedWidget::Passes", "NameFilterText_IsEmpty_E_WhoName_Contains_NameFilterText"); return false; }
    return true;
}

bool UActivityFeedWidget::FilterChanged()
{
    uint32 Mask = 0;
    for (int32 i = 0; i < CategoryChecks.Num(); ++i) if (CategoryChecks[i]->IsChecked()) Mask |= (1u << i);
    const FString Name = NameFilter ? NameFilter->GetText().ToString() : FString();
    if (Mask == CategoryMask && Name == NameFilterText) { SC_EXIT(RuntimeExit, "UActivityFeedWidget::FilterChanged", "Mask_CategoryMask_Name_NameFilterText"); return false; }
    CategoryMask = Mask; NameFilterText = Name;
    ScrollFromEnd = 0;
    return true;
}

void UActivityFeedWidget::RefreshCompact()
{
    const Activity::FEntityActionLog& Log = Activity::FEntityActionLog::Get();
    const double Now = ActivityHooks::NowSeconds(GetWorld());
    const bool bHist = ActivityHooks::IsHistoryEnabled();
    TArray<Activity::FEvent> Ev = Log.Recent(CompactLines * 4);   // 多取一些：活動紀錄關閉時，附近的事被濾掉後仍要湊滿行數
    Ev.RemoveAll([Now, bHist](const Activity::FEvent& E) { return (E.Channel == 0 && !bHist) || Now - E.Time > SecondsOf(E); });
    if (Ev.Num() > CompactLines) Ev.RemoveAt(0, Ev.Num() - CompactLines);
    for (int32 i = 0; i < LineTexts.Num(); ++i)
    {
        UTextBlock* T = LineTexts[i];
        if (i >= Ev.Num() || i >= CompactLines) { SC_EXIT(RuntimeExit, "UActivityFeedWidget::RefreshCompact", "i_Ev_Num_i_CompactLines"); T->SetVisibility(ESlateVisibility::Collapsed); continue; }
        T->SetVisibility(ESlateVisibility::HitTestInvisible);
        T->SetText(FText::FromString(LineOf(Ev[i])));
        const float Age = float(Now - Ev[i].Time);
        T->SetColorAndOpacity(FSlateColor(ColorOf(Ev[i], FMath::Clamp((SecondsOf(Ev[i]) - Age) / 2.f, 0.f, 1.f))));   // 最後 2 秒淡出；顏色依頻道
    }
    LastShown = Ev.Num();
}

void UActivityFeedWidget::RefreshExpanded(bool bForce)
{
    const Activity::FEntityActionLog& Log = Activity::FEntityActionLog::Get();
    const double Now = ActivityHooks::NowSeconds(GetWorld());
    const bool bFilterChanged = FilterChanged();
    // 重建篩選清單（遍歷整份歷史，最多 20000 筆）：紀錄有變動時最多每 0.25 秒一次；篩選或載入檔案變動時立刻
    const bool bDirty = bForce || bFilterChanged || (LastVersion != Log.Version() && FPlatformTime::Seconds() - LastRebuildTime > 0.25);
    if (!bDirty) { SC_EXIT(RuntimeExit, "UActivityFeedWidget::RefreshExpanded", "bDirty"); return; }
    LastRebuildTime = FPlatformTime::Seconds();
    const int32 OldNum = Filtered.Num();
    Filtered.Reset();
    const int32 Total = Archive.Num() + Log.Num();
    for (int32 i = 0; i < Total; ++i) if (Passes(EventAt(i))) Filtered.Add(i);
    LastVersion = Log.Version();
    if (ScrollFromEnd > 0) ScrollFromEnd += FMath::Max(0, Filtered.Num() - OldNum);   // 往上看歷史時，新事件進來不要把畫面擠走
    ScrollFromEnd = FMath::Clamp(ScrollFromEnd, 0, FMath::Max(0, Filtered.Num() - VisibleLines));

    const int32 End = Filtered.Num() - ScrollFromEnd;         // 顯示區間 [Start, End)
    const int32 Start = FMath::Max(0, End - VisibleLines);
    for (int32 i = 0; i < LineTexts.Num(); ++i)
    {
        UTextBlock* T = LineTexts[i];
        const int32 F = Start + i;
        if (i >= VisibleLines || F >= End) { SC_EXIT(RuntimeExit, "UActivityFeedWidget::RefreshExpanded", "i_VisibleLines_F_End"); T->SetVisibility(ESlateVisibility::Collapsed); continue; }
        T->SetVisibility(ESlateVisibility::HitTestInvisible);
        T->SetText(FText::FromString(LineOf(EventAt(Filtered[F]))));
        T->SetColorAndOpacity(FSlateColor(ColorOf(EventAt(Filtered[F]))));
    }
    FString Foot = Filtered.Num() == 0 ? FString(TEXT("沒有符合的紀錄")) : FString::Printf(TEXT("第 %d–%d 筆／共 %d 筆（滾輪上下捲，Shift＝一頁）"), Start + 1, End, Filtered.Num());
    if (Archive.Num() > 0) Foot += FString::Printf(TEXT("　已載入檔案中的 %d 筆舊紀錄"), Archive.Num());
    else if (ActivityHooks::IsFileLogEnabled()) Foot += TEXT("　更早的可按「載入更早的」");
    else Foot += TEXT("　要保留更久請開「寫入檔案」");
    FooterText->SetText(FText::FromString(Foot));
    (void)Now;
}

void UActivityFeedWidget::NativeTick(const FGeometry& Geo, float Dt)
{
    Super::NativeTick(Geo, Dt);
    // 活動紀錄關閉：只顯示系統提示與世界事件（平常模式；附近的事不顯示）；展開模式需要活動紀錄保存歷史，所以關閉時不展開
    if (!ActivityHooks::IsHistoryEnabled() && bExpanded) SetExpanded(false);
    if (bExpanded)
    {
        if (PendingFocusFrames > 0 && --PendingFocusFrames == 0 && InputBox) InputBox->SetKeyboardFocus();
        const bool bNow = InputBox && InputBox->HasKeyboardFocus();
        if (bNow != bTyping) { bTyping = bNow; OnChatFocus.ExecuteIfBound(bNow); }
        RefreshExpanded(false);
    }
    else RefreshCompact();
    const bool bShow = bExpanded || LastShown > 0;   // 平常沒有要顯示的行就整塊藏起來
    Panel->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    const APlayerController* PC = GetOwningPlayer();
    // 展開：可互動；平常：有滑鼠游標時可點（點了展開），沒有游標就讓滑鼠穿透
    const bool bInteractive = bShow && (bExpanded || (PC && PC->bShowMouseCursor));
    const ESlateVisibility Want = bInteractive ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible;
    if (GetVisibility() != Want) SetVisibility(Want);
}
