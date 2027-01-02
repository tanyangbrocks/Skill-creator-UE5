#include "USpellGroupWidget.h"
#include "DiagLog.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/Border.h"
#include "SlateBrushHelpers.h"
#include "UiStyleAssets.h"

static void PinCenterGroup(UWidget* W, FVector2D HalfSize)
{
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(W->Slot))
    {
        S->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
        S->SetPosition(-HalfSize);
        S->SetSize(HalfSize * 2.f);
        S->SetAlignment(FVector2D::ZeroVector);
    }
}

void USpellGroupWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;

    UBorder* ClickBlock = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    Root->AddChild(ClickBlock);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ClickBlock->Slot))
        S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
    ClickBlock->SetBrush(MakeSolidBrush(FLinearColor(0.f, 0.f, 0.f, 0.2f)));

    // Panel 240×auto
    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    Panel->SetBrush(FSlateNoResource());   // 灰底比外框大且錯位；外框九宮格自帶內底
    Panel->SetPadding(FMargin(14.f, 10.f));
    UWidget* Framed = UiStyle::FrameOverlay(WidgetTree, Panel, TEXT("B_shape_outer_nine_v1"), FVector2D(612.f, 852.f), FVector4(224.f, 158.f, 224.f, 90.f), 0.4f, 50.f);
    if (Framed != Panel) Panel->SetPadding(FMargin(40.f, 58.f, 48.f, 32.f));
    Root->AddChild(Framed);
    PinCenterGroup(Framed, FVector2D(120.f, 130.f));

    UVerticalBox* VBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
    // 內底：只鋪在外框內側（外框是純框、中間透明），顏色深藍黑、圓角，比外框小
    UBorder* Inner = WidgetTree->ConstructWidget<UBorder>();
    {
        FSlateBrush IB; IB.DrawAs = ESlateBrushDrawType::RoundedBox; IB.TintColor = FSlateColor(FLinearColor(0.02f, 0.025f, 0.06f, 0.92f));
        IB.OutlineSettings.CornerRadii = FVector4(10.f, 10.f, 10.f, 10.f); IB.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        Inner->SetBrush(IB); Inner->SetPadding(FMargin(8.f, 6.f));
    }
    Panel->AddChild(Inner);
    Inner->SetContent(VBox);

    UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    Title->SetText(FText::FromString(TEXT("切換技能組（V 關閉）")));
    {
        FSlateFontInfo F = Title->GetFont();
        F.Size = 12;
        Title->SetFont(F);
    }
    Title->SetColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.85f, 1.0f)));
    Title->SetJustification(ETextJustify::Center);
    if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(Title))
    {
        VS->SetHorizontalAlignment(HAlign_Fill);
        VS->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
    }

    for (int32 i = 0; i < MaxGroups; ++i)
    {
        UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());

        UTextBlock* BtnTxt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        BtnTxt->SetText(FText::FromString(FString::Printf(TEXT("技能組 %d"), i + 1)));
        {
            FSlateFontInfo F = BtnTxt->GetFont();
            F.Size = 13;
            BtnTxt->SetFont(F);
        }
        BtnTxt->SetJustification(ETextJustify::Center);
        Btn->AddChild(BtnTxt);

        if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(Btn))
        {
            VS->SetHorizontalAlignment(HAlign_Fill);
            VS->SetPadding(FMargin(0.f, 2.f));
        }
        GroupButtons[i]     = Btn;
        GroupButtonTexts[i] = BtnTxt;
    }

    GroupButtons[0]->OnClicked.AddDynamic(this, &USpellGroupWidget::OnGroup0Clicked);
    GroupButtons[1]->OnClicked.AddDynamic(this, &USpellGroupWidget::OnGroup1Clicked);
    GroupButtons[2]->OnClicked.AddDynamic(this, &USpellGroupWidget::OnGroup2Clicked);
    GroupButtons[3]->OnClicked.AddDynamic(this, &USpellGroupWidget::OnGroup3Clicked);
    GroupButtons[4]->OnClicked.AddDynamic(this, &USpellGroupWidget::OnGroup4Clicked);

    RefreshButtonHighlight();
}

void USpellGroupWidget::SetActiveGroup(int32 Idx)
{
    ActiveGroupIndex = Idx;
    RefreshButtonHighlight();
}

void USpellGroupWidget::SelectGroup(int32 Idx)
{
    ActiveGroupIndex = Idx;
    RefreshButtonHighlight();
    OnGroupSelected.ExecuteIfBound(Idx);
    OnCloseRequested.ExecuteIfBound();
}

void USpellGroupWidget::RefreshButtonHighlight()
{
    for (int32 i = 0; i < MaxGroups; ++i)
    {
        if (!GroupButtonTexts[i]) { SC_EXIT(RuntimeExit, "USpellGroupWidget::RefreshButtonHighlight", "GroupButtonTexts_i"); continue; }
        bool bActive = (i == ActiveGroupIndex);
        GroupButtonTexts[i]->SetColorAndOpacity(FSlateColor(
            bActive ? FLinearColor(0.40f, 0.85f, 1.00f) : FLinearColor(0.85f, 0.85f, 0.90f)));
    }
}

void USpellGroupWidget::OnGroup0Clicked() { SelectGroup(0); }
void USpellGroupWidget::OnGroup1Clicked() { SelectGroup(1); }
void USpellGroupWidget::OnGroup2Clicked() { SelectGroup(2); }
void USpellGroupWidget::OnGroup3Clicked() { SelectGroup(3); }
void USpellGroupWidget::OnGroup4Clicked() { SelectGroup(4); }
