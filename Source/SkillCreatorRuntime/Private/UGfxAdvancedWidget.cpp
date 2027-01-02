#include "UGfxAdvancedWidget.h"
#include "DiagLog.h"
#include "SkillGraphicsSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/CheckBox.h"
#include "Components/Button.h"
#include "Components/SizeBox.h"
#include "Components/BorderSlot.h"
#include "GameFramework/PlayerController.h"

namespace
{
    TWeakObjectPtr<UGfxAdvancedWidget> GOpen;
    const FLinearColor GfxInk(0.92f, 0.90f, 0.86f);
    const FLinearColor GfxDim(0.62f, 0.60f, 0.58f);
}

UGfxAdvancedWidget* UGfxAdvancedWidget::Open(APlayerController* PC, TFunction<void()> OnClosed)
{
    if (GOpen.IsValid()) { SC_EXIT(RuntimeExit, "UGfxAdvancedWidget::Open", "GOpen_IsValid"); GOpen->OnCloseClicked(); return nullptr; }
    if (!PC) { SC_EXIT(RuntimeExit, "UGfxAdvancedWidget::Open", "PC"); return nullptr; }
    UGfxAdvancedWidget* W = CreateWidget<UGfxAdvancedWidget>(PC, UGfxAdvancedWidget::StaticClass());
    if (!W) { SC_EXIT(RuntimeExit, "UGfxAdvancedWidget::Open", "W"); return nullptr; }
    W->ClosedCb = MoveTemp(OnClosed);
    W->AddToViewport(10000);   // 比設定全版介面高
    W->SetAnchorsInViewport(FAnchors(0.5f, 0.5f));
    W->SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
    W->SetPositionInViewport(FVector2D::ZeroVector, false);
    W->SetDesiredSizeInViewport(FVector2D(760.f, 660.f));
    GOpen = W;
    return W;
}

void UGfxAdvancedWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();   // 版面必須在這裡建（不是 NativeConstruct）

    auto* Bg = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    Bg->SetBrushColor(FLinearColor(0.05f, 0.05f, 0.07f, 0.97f));
    Bg->SetPadding(FMargin(18.f));
    WidgetTree->RootWidget = Bg;

    auto* Col = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    Bg->SetContent(Col);

    auto AddText = [&](UVerticalBox* Box, const FString& T, int32 Size, const FLinearColor& C, const FMargin& Pad)
    {
        auto* L = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        L->SetText(FText::FromString(T));
        L->SetColorAndOpacity(FSlateColor(C));
        FSlateFontInfo F = L->GetFont(); F.Size = Size; L->SetFont(F);
        L->SetAutoWrapText(true);
        if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Box->AddChild(L))) S->SetPadding(Pad);
        return L;
    };

    AddText(Col, TEXT("進階畫面選項"), 20, FLinearColor(1.f, 0.78f, 0.45f), FMargin(0.f, 0.f, 0.f, 4.f));
    AddText(Col, TEXT("每一項可單獨開關。沒動過的項目照「低／中／高」預設檔處理；動過的項目以你的設定為準。按畫面設定裡的預設檔按鈕會清掉全部自訂。"), 12, GfxDim, FMargin(0.f, 0.f, 0.f, 6.f));
    SummaryText = AddText(Col, TEXT(""), 13, FLinearColor(0.6f, 0.85f, 1.f), FMargin(0.f, 0.f, 0.f, 8.f));

    auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass());
    if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Col->AddChild(Scroll))) S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    auto* List = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    Scroll->AddChild(List);

    FString LastGroup;
    for (const FSkillGraphics::FAdvOption& O : FSkillGraphics::AdvancedOptions())
    {
        if (LastGroup != O.Group)
        {
            LastGroup = O.Group;
            AddText(List, FString::Printf(TEXT("◎ %s"), O.Group), 15, FLinearColor(1.f, 0.78f, 0.45f), FMargin(0.f, 12.f, 0.f, 4.f));
        }
        auto* Cb = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass());
        auto* Lbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        Lbl->SetText(FText::FromString(O.Label));
        Lbl->SetColorAndOpacity(FSlateColor(GfxInk));
        FSlateFontInfo F = Lbl->GetFont(); F.Size = 14; Lbl->SetFont(F);
        Cb->SetContent(Lbl);
        Cb->OnCheckStateChanged.AddDynamic(this, &UGfxAdvancedWidget::OnAnyToggled);
        if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(List->AddChild(Cb))) S->SetPadding(FMargin(8.f, 3.f, 0.f, 0.f));
        AddText(List, O.Desc, 11, GfxDim, FMargin(34.f, 0.f, 12.f, 2.f));
        FRow R; R.Id = FName(O.Id); R.Check = Cb; Rows.Add(R);
        CheckObjs.Add(Cb);
    }

    auto* Btns = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
    if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Col->AddChild(Btns))) S->SetPadding(FMargin(0.f, 10.f, 0.f, 0.f));
    auto AddBtn = [&](const FString& T)
    {
        auto* B = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
        auto* L = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        L->SetText(FText::FromString(T));
        B->SetContent(L);
        if (UHorizontalBoxSlot* S = Cast<UHorizontalBoxSlot>(Btns->AddChild(B))) S->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
        return B;
    };
    AddBtn(TEXT("全部還原成預設檔"))->OnClicked.AddDynamic(this, &UGfxAdvancedWidget::OnResetClicked);
    AddBtn(TEXT("關閉"))->OnClicked.AddDynamic(this, &UGfxAdvancedWidget::OnCloseClicked);

    Refresh();
}

void UGfxAdvancedWidget::Refresh()
{
    bSyncing = true;
    const FSkillGraphics::FState S = FSkillGraphics::Load();
    for (const FRow& R : Rows)
        if (R.Check) R.Check->SetCheckedState(FSkillGraphics::AdvGet(S, R.Id) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked);
    if (SummaryText)
    {
        static const TCHAR* PN[4] = { TEXT("低"), TEXT("中"), TEXT("高"), TEXT("自訂") };
        SummaryText->SetText(FText::FromString(FString::Printf(TEXT("目前預設檔：%s；已自訂 %d 項（不含 TSR、陰影、體積雲三個主設定項）"), PN[FMath::Clamp(S.Preset, 0, 3)], FSkillGraphics::AdvOverrideCount(S))));
    }
    bSyncing = false;
}

void UGfxAdvancedWidget::OnAnyToggled(bool)
{
    if (bSyncing) { SC_EXIT(RuntimeExit, "UGfxAdvancedWidget::OnAnyToggled", "bSyncing"); return; }
    FSkillGraphics::FState S = FSkillGraphics::Load();
    for (const FRow& R : Rows)
    {
        if (!R.Check) { SC_EXIT(RuntimeExit, "UGfxAdvancedWidget::OnAnyToggled", "R_Check"); continue; }
        const bool bOn = R.Check->IsChecked();
        if (bOn != FSkillGraphics::AdvGet(S, R.Id)) FSkillGraphics::AdvSet(S, R.Id, bOn);
    }
    FSkillGraphics::Save(S);
    FSkillGraphics::Apply(S);
    Refresh();
}

void UGfxAdvancedWidget::OnResetClicked()
{
    FSkillGraphics::FState S = FSkillGraphics::Load();
    const FSkillGraphics::FState P = FSkillGraphics::PresetState(S.Preset);   // 預設檔本身的值（自訂視為高）
    S.Adv.Empty(); S.bTSR = P.bTSR; S.bShadows = P.bShadows; S.bClouds = P.bClouds;
    FSkillGraphics::Save(S);
    FSkillGraphics::Apply(S);
    Refresh();
}

void UGfxAdvancedWidget::OnCloseClicked()
{
    GOpen.Reset();
    if (ClosedCb) ClosedCb();
    RemoveFromParent();
}
