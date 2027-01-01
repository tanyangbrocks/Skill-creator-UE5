#include "UActivityFeedWidget.h"
#include "ActivityHooks.h"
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

namespace
{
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
    UTextBlock* Title = MakeText(WidgetTree, TEXT("活動紀錄（附近的人做了什麼）"), 13, FLinearColor(1.f, 0.85f, 0.4f));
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
    for (int32 i = 0; i < ViewLines; ++i)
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
    Panel->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, bExpanded ? 0.75f : 0.5f));
    // 視窗大小：平常 420×140，展開 540×440（錨點在左下，長高時往上長）
    SetDesiredSizeInViewport(bExpanded ? FVector2D(540.f, 440.f) : FVector2D(420.f, 140.f));
    ScrollFromEnd = 0;
    LastVersion = 0;
    if (bExpanded) RefreshExpanded(true); else RefreshCompact();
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
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDown(Geo, Ev);
}

FReply UActivityFeedWidget::NativeOnMouseWheel(const FGeometry& Geo, const FPointerEvent& Ev)
{
    if (!bExpanded) return Super::NativeOnMouseWheel(Geo, Ev);
    const int32 Step = Ev.IsShiftDown() ? ViewLines : 3;   // 滾輪一格 3 行；按住 Shift＝一頁
    ScrollFromEnd = FMath::Clamp(ScrollFromEnd + (Ev.GetWheelDelta() > 0.f ? Step : -Step), 0, FMath::Max(0, Filtered.Num() - ViewLines));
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
    if (Idx < 32 && !(CategoryMask & (1u << Idx))) return false;
    if (!NameFilterText.IsEmpty() && !E.WhoName.Contains(NameFilterText) && !E.TargetName.Contains(NameFilterText)) return false;
    return true;
}

bool UActivityFeedWidget::FilterChanged()
{
    uint32 Mask = 0;
    for (int32 i = 0; i < CategoryChecks.Num(); ++i) if (CategoryChecks[i]->IsChecked()) Mask |= (1u << i);
    const FString Name = NameFilter ? NameFilter->GetText().ToString() : FString();
    if (Mask == CategoryMask && Name == NameFilterText) return false;
    CategoryMask = Mask; NameFilterText = Name;
    ScrollFromEnd = 0;
    return true;
}

void UActivityFeedWidget::RefreshCompact()
{
    const Activity::FEntityActionLog& Log = Activity::FEntityActionLog::Get();
    const double Now = ActivityHooks::NowSeconds(GetWorld());
    TArray<Activity::FEvent> Ev = Log.Recent(CompactLines);
    Ev.RemoveAll([Now](const Activity::FEvent& E) { return Now - E.Time > FadeSeconds; });
    for (int32 i = 0; i < LineTexts.Num(); ++i)
    {
        UTextBlock* T = LineTexts[i];
        if (i >= Ev.Num()) { T->SetVisibility(ESlateVisibility::Collapsed); continue; }
        T->SetVisibility(ESlateVisibility::HitTestInvisible);
        T->SetText(FText::FromString(Activity::Describe(Ev[i])));
        const float Age = float(Now - Ev[i].Time);
        T->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, FMath::Clamp((FadeSeconds - Age) / 2.f, 0.f, 1.f))));   // 最後 2 秒淡出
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
    if (!bDirty) return;
    LastRebuildTime = FPlatformTime::Seconds();
    const int32 OldNum = Filtered.Num();
    Filtered.Reset();
    const int32 Total = Archive.Num() + Log.Num();
    for (int32 i = 0; i < Total; ++i) if (Passes(EventAt(i))) Filtered.Add(i);
    LastVersion = Log.Version();
    if (ScrollFromEnd > 0) ScrollFromEnd += FMath::Max(0, Filtered.Num() - OldNum);   // 往上看歷史時，新事件進來不要把畫面擠走
    ScrollFromEnd = FMath::Clamp(ScrollFromEnd, 0, FMath::Max(0, Filtered.Num() - ViewLines));

    const int32 End = Filtered.Num() - ScrollFromEnd;         // 顯示區間 [Start, End)
    const int32 Start = FMath::Max(0, End - ViewLines);
    for (int32 i = 0; i < LineTexts.Num(); ++i)
    {
        UTextBlock* T = LineTexts[i];
        const int32 F = Start + i;
        if (F >= End) { T->SetVisibility(ESlateVisibility::Collapsed); continue; }
        T->SetVisibility(ESlateVisibility::HitTestInvisible);
        T->SetText(FText::FromString(Activity::Describe(EventAt(Filtered[F]))));
        T->SetColorAndOpacity(FSlateColor(FLinearColor::White));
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
    if (!ActivityHooks::IsHistoryEnabled())
    {
        if (Panel->GetVisibility() != ESlateVisibility::Collapsed) Panel->SetVisibility(ESlateVisibility::Collapsed);
        if (GetVisibility() != ESlateVisibility::SelfHitTestInvisible) SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        return;
    }
    if (bExpanded) RefreshExpanded(false); else RefreshCompact();
    const bool bShow = bExpanded || LastShown > 0;   // 平常沒有要顯示的行就整塊藏起來
    Panel->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    const APlayerController* PC = GetOwningPlayer();
    // 展開：可互動；平常：有滑鼠游標時可點（點了展開），沒有游標就讓滑鼠穿透
    const bool bInteractive = bShow && (bExpanded || (PC && PC->bShowMouseCursor));
    const ESlateVisibility Want = bInteractive ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible;
    if (GetVisibility() != Want) SetVisibility(Want);
}
