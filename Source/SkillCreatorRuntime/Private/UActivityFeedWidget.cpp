#include "UActivityFeedWidget.h"
#include "ActivityHooks.h"
#include "EntityActionLog.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/SizeBox.h"
#include "GameFramework/PlayerController.h"

void UActivityFeedWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    Panel->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.45f));
    Panel->SetPadding(FMargin(8.f));
    WidgetTree->RootWidget = Panel;

    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    Panel->SetContent(Col);

    // 標題列（只有展開時顯示）：標題＋收起按鈕
    UHorizontalBox* Head = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Head"));
    UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    Title->SetText(FText::FromString(TEXT("活動紀錄（附近的人做了什麼）")));
    FSlateFontInfo F = Title->GetFont(); F.Size = 13; Title->SetFont(F);
    Title->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.85f, 0.4f)));
    if (UHorizontalBoxSlot* S = Head->AddChildToHorizontalBox(Title)) { S->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); S->SetVerticalAlignment(VAlign_Center); }
    CloseButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("Close"));
    UTextBlock* CloseText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    CloseText->SetText(FText::FromString(TEXT("收起")));
    CloseButton->AddChild(CloseText);
    CloseButton->OnClicked.AddDynamic(this, &UActivityFeedWidget::OnCloseClicked);
    Head->AddChildToHorizontalBox(CloseButton);
    Head->SetVisibility(ESlateVisibility::Collapsed);
    Col->AddChildToVerticalBox(Head);

    Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("Scroll"));
    Scroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);   // 平常不要捲軸；展開時改成可見
    Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Lines"));
    Scroll->AddChild(Lines);
    if (UVerticalBoxSlot* S = Col->AddChildToVerticalBox(Scroll)) S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

    // 注意：不把自己設成 Collapsed（收合的 widget 不會再 Tick，就永遠醒不來）；要藏就藏內層 Panel，自己維持「穿透滑鼠」
    Panel->SetVisibility(ESlateVisibility::Collapsed);
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UActivityFeedWidget::SetExpanded(bool bInExpanded)
{
    bExpanded = bInExpanded;
    if (UWidget* Head = WidgetTree->FindWidget(TEXT("Head")))
        Head->SetVisibility(bExpanded ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (Scroll) Scroll->SetScrollBarVisibility(bExpanded ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    // 視窗大小：平常 420×140，展開 480×320（錨點在左下，長高時往上長）
    SetDesiredSizeInViewport(bExpanded ? FVector2D(480.f, 320.f) : FVector2D(420.f, 140.f));
    Refresh(true);
    if (bExpanded && Scroll) Scroll->ScrollToEnd();
}

void UActivityFeedWidget::OnCloseClicked() { OnToggleRequested.ExecuteIfBound(); }

FReply UActivityFeedWidget::NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Ev)
{
    if (!bExpanded && Ev.GetEffectingButton() == EKeys::LeftMouseButton)   // 平常模式點一下動態區＝展開
    {
        OnToggleRequested.ExecuteIfBound();
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDown(Geo, Ev);
}

void UActivityFeedWidget::Refresh(bool bForce)
{
    const Activity::FEntityActionLog& Log = Activity::FEntityActionLog::Get();
    const double Now = ActivityHooks::NowSeconds(GetWorld());
    const int32 Want = bExpanded ? ExpandedMaxLines : CompactLines;
    TArray<Activity::FEvent> Ev = Log.Recent(Want);
    if (!bExpanded) Ev.RemoveAll([Now](const Activity::FEvent& E) { return Now - E.Time > FadeSeconds; });

    // 平常模式每幀都要更新淡出；展開模式只在紀錄有變動（Version 變）時重建
    if (bExpanded && !bForce && LastVersion == Log.Version()) return;
    const bool bWasAtEnd = bExpanded && Scroll && (Scroll->GetScrollOffset() >= Scroll->GetScrollOffsetOfEnd() - 4.f);

    while (LineTexts.Num() < Ev.Num())
    {
        UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        FSlateFontInfo F = T->GetFont(); F.Size = 13; T->SetFont(F);
        T->SetShadowOffset(FVector2D(1.f, 1.f));
        if (UVerticalBoxSlot* S = Lines->AddChildToVerticalBox(T)) S->SetPadding(FMargin(0.f, 1.f));
        LineTexts.Add(T);
    }
    for (int32 i = 0; i < LineTexts.Num(); ++i)
    {
        UTextBlock* T = LineTexts[i];
        if (i >= Ev.Num()) { T->SetVisibility(ESlateVisibility::Collapsed); continue; }
        T->SetVisibility(ESlateVisibility::HitTestInvisible);
        T->SetText(FText::FromString(Activity::Describe(Ev[i])));
        const float Age = float(Now - Ev[i].Time);
        const float Alpha = bExpanded ? 1.f : FMath::Clamp((FadeSeconds - Age) / 2.f, 0.f, 1.f);   // 最後 2 秒淡出
        T->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, Alpha)));
    }
    LastVersion = Log.Version();
    LastShown = Ev.Num();
    if (bExpanded && bWasAtEnd && Scroll) Scroll->ScrollToEnd();   // 原本就在最底才自動跟著捲；往上看歷史時不打斷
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
    Refresh(false);
    const bool bShow = bExpanded || LastShown > 0;   // 平常沒有要顯示的行就整塊藏起來
    Panel->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    const APlayerController* PC = GetOwningPlayer();
    // 展開：可互動；平常：有滑鼠游標時可點（點了展開），沒有游標就讓滑鼠穿透
    const bool bInteractive = bShow && (bExpanded || (PC && PC->bShowMouseCursor));
    const ESlateVisibility Want = bInteractive ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible;
    if (GetVisibility() != Want) SetVisibility(Want);
}
