#include "UShapeMenuWidget.h"
#include "DiagLog.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "UiStyleAssets.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/GridPanel.h"
#include "Components/GridSlot.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/Border.h"
#include "SlateBrushHelpers.h"

static void PinCenterShape(UWidget* W, FVector2D HalfSize)
{
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(W->Slot))
    {
        S->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
        S->SetPosition(-HalfSize);
        S->SetSize(HalfSize * 2.f);
        S->SetAlignment(FVector2D::ZeroVector);
    }
}

// 橘框膠囊按鈕樣式（B_12：按鈕為橘框圓角膠囊）
static FButtonStyle CapsuleStyle()
{
    auto Mk = [](const FLinearColor& Fill, const FLinearColor& Edge)
    {
        FSlateBrush B;
        B.DrawAs = ESlateBrushDrawType::RoundedBox;
        B.TintColor = FSlateColor(Fill);
        B.OutlineSettings.CornerRadii = FVector4(18.f, 18.f, 18.f, 18.f);
        B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        B.OutlineSettings.Color = FSlateColor(Edge);
        B.OutlineSettings.Width = 1.6f;
        return B;
    };
    FButtonStyle S;
    S.SetNormal(Mk(FLinearColor(0.05f, 0.05f, 0.10f, 0.55f), FLinearColor(0.85f, 0.55f, 0.25f, 0.9f)));
    S.SetHovered(Mk(FLinearColor(0.20f, 0.12f, 0.08f, 0.7f), FLinearColor(1.f, 0.72f, 0.38f, 1.f)));
    S.SetPressed(Mk(FLinearColor(0.30f, 0.16f, 0.08f, 0.8f), FLinearColor(1.f, 0.8f, 0.5f, 1.f)));
    S.SetNormalPadding(FMargin(8.f, 6.f)); S.SetPressedPadding(FMargin(8.f, 7.f));
    return S;
}

FString UShapeMenuWidget::ShapeName(EPlacementShape S)
{
    switch (S)
    {
        case EPlacementShape::Single:   return TEXT("單格");
        case EPlacementShape::Cube:     return TEXT("立方");
        case EPlacementShape::Sphere:   return TEXT("球形");
        case EPlacementShape::Cylinder: return TEXT("圓柱");
        case EPlacementShape::Flat:     return TEXT("平面");
        default:                        return TEXT("?");
    }
}

void UShapeMenuWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;

    // 攔截點擊
    UBorder* ClickBlock = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
    Root->AddChild(ClickBlock);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ClickBlock->Slot))
        S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
    ClickBlock->SetBrush(MakeSolidBrush(FLinearColor(0.f, 0.f, 0.f, 0.2f)));

    // 中央面板 210×280
    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    Panel->SetBrush(FSlateNoResource());   // 灰底比外框大且錯位；外框九宮格自帶內底
    Panel->SetPadding(FMargin(14.f, 12.f));
    // B 風格形狀面板外框（GPT 純外框，九宮格；layout.json：邊距 390/205/155/100、透明留邊約 55 px、縮 0.3 倍）
    UWidget* Framed = UiStyle::FrameOverlay(WidgetTree, Panel, TEXT("B_shape_outer_nine_v1"), FVector2D(612.f, 852.f), FVector4(224.f, 158.f, 224.f, 90.f), 0.4f, 50.f);
    if (Framed != Panel) Panel->SetPadding(FMargin(40.f, 66.f, 48.f, 32.f));
    Root->AddChild(Framed);
    PinCenterShape(Framed, FVector2D(180.f, 228.f));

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

    // 標題
    UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    Title->SetText(FText::FromString(TEXT("形狀選擇（N 關閉）")));
    {
        FSlateFontInfo F = Title->GetFont();
        F.Size = 13;
        Title->SetFont(F);
    }
    Title->SetColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.85f, 1.0f)));
    Title->SetJustification(ETextJustify::Center);
    if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(Title))
    {
        VS->SetHorizontalAlignment(HAlign_Fill);
        VS->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
    }

    // 2-column grid：5 shape buttons
    static const EPlacementShape Shapes[ShapeCount] = {
        EPlacementShape::Single, EPlacementShape::Cube,
        EPlacementShape::Sphere, EPlacementShape::Cylinder,
        EPlacementShape::Flat,
    };

    UGridPanel* Grid = WidgetTree->ConstructWidget<UGridPanel>(UGridPanel::StaticClass());
    Grid->SetColumnFill(0, 1.f); Grid->SetColumnFill(1, 1.f);   // 兩欄各佔一半，按鈕填滿
    if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(Grid))
        VS->SetHorizontalAlignment(HAlign_Fill);

    for (int32 i = 0; i < ShapeCount; ++i)
    {
        UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
        Btn->SetStyle(CapsuleStyle());

        UTextBlock* BtnTxt = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        BtnTxt->SetText(FText::FromString(ShapeName(Shapes[i])));
        {
            FSlateFontInfo F = BtnTxt->GetFont();
            F.Size = 13;
            BtnTxt->SetFont(F);
        }
        BtnTxt->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.88f, 0.95f)));
        BtnTxt->SetJustification(ETextJustify::Center);
        Btn->AddChild(BtnTxt);

        if (UGridSlot* GS = Grid->AddChildToGrid(Btn, i / 2, i % 2))
        {
            GS->SetPadding(FMargin(3.f));
            GS->SetHorizontalAlignment(HAlign_Fill);
        }
        ShapeButtons[i]     = Btn;
        ShapeButtonTexts[i] = BtnTxt;
    }

    ShapeButtons[0]->OnClicked.AddDynamic(this, &UShapeMenuWidget::OnShape0Clicked);
    ShapeButtons[1]->OnClicked.AddDynamic(this, &UShapeMenuWidget::OnShape1Clicked);
    ShapeButtons[2]->OnClicked.AddDynamic(this, &UShapeMenuWidget::OnShape2Clicked);
    ShapeButtons[3]->OnClicked.AddDynamic(this, &UShapeMenuWidget::OnShape3Clicked);
    ShapeButtons[4]->OnClicked.AddDynamic(this, &UShapeMenuWidget::OnShape4Clicked);

    // 大小（格）按鈕列
    {
        UTextBlock* SzTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        SzTitle->SetText(FText::FromString(TEXT("大小（格）")));
        SzTitle->SetColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.85f, 1.0f)));
        SzTitle->SetJustification(ETextJustify::Center);
        { FSlateFontInfo SF = SzTitle->GetFont(); SF.Size = 13; SzTitle->SetFont(SF); }
        if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(SzTitle))
            VS->SetPadding(FMargin(0.f, 10.f, 0.f, 4.f));
        UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
        if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(Row))
            VS->SetHorizontalAlignment(HAlign_Fill);
        for (int32 i = 0; i < SizeCount; ++i)
        {
            UButton* B = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
            B->SetStyle(CapsuleStyle());
            UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
            T->SetText(FText::FromString(FString::Printf(TEXT("%g"), SizeValue(i))));
            T->SetJustification(ETextJustify::Center);
            B->AddChild(T);
            if (UHorizontalBoxSlot* HS = Row->AddChildToHorizontalBox(B))
            {
                HS->SetPadding(FMargin(2.f));
                HS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            }
            SizeButtons[i] = B; SizeButtonTexts[i] = T;
        }
        SizeButtons[0]->OnClicked.AddDynamic(this, &UShapeMenuWidget::OnSize0Clicked);
        SizeButtons[1]->OnClicked.AddDynamic(this, &UShapeMenuWidget::OnSize1Clicked);
        SizeButtons[2]->OnClicked.AddDynamic(this, &UShapeMenuWidget::OnSize2Clicked);
        SizeButtons[3]->OnClicked.AddDynamic(this, &UShapeMenuWidget::OnSize3Clicked);
    }

    // 目前形狀顯示
    CurrentShapeLabel = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    {
        FSlateFontInfo F = CurrentShapeLabel->GetFont();
        F.Size = 11;
        CurrentShapeLabel->SetFont(F);
    }
    CurrentShapeLabel->SetColorAndOpacity(FSlateColor(FLinearColor(0.60f, 0.75f, 0.60f)));
    CurrentShapeLabel->SetJustification(ETextJustify::Center);
    if (UVerticalBoxSlot* VS = VBox->AddChildToVerticalBox(CurrentShapeLabel))
    {
        VS->SetHorizontalAlignment(HAlign_Fill);
        VS->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
    }

    RefreshButtonHighlight();
}

float UShapeMenuWidget::SizeValue(int32 I)
{
    static const float V[SizeCount] = { 0.5f, 1.f, 2.f, 3.f };
    return V[FMath::Clamp(I, 0, SizeCount - 1)];
}

void UShapeMenuWidget::SetActiveSize(float SizeUnits)
{
    ActiveSize = SizeUnits;
    RefreshButtonHighlight();
}

void UShapeMenuWidget::SelectSize(float S)
{
    ActiveSize = S;
    RefreshButtonHighlight();
    OnSizeSelected.ExecuteIfBound(S);
}

void UShapeMenuWidget::OnSize0Clicked() { SelectSize(SizeValue(0)); }
void UShapeMenuWidget::OnSize1Clicked() { SelectSize(SizeValue(1)); }
void UShapeMenuWidget::OnSize2Clicked() { SelectSize(SizeValue(2)); }
void UShapeMenuWidget::OnSize3Clicked() { SelectSize(SizeValue(3)); }

void UShapeMenuWidget::SetActiveShape(EPlacementShape Shape)
{
    ActiveShape = Shape;
    RefreshButtonHighlight();
}

void UShapeMenuWidget::SelectShape(EPlacementShape S)
{
    ActiveShape = S;
    RefreshButtonHighlight();
    OnShapeSelected.ExecuteIfBound(S);
    OnCloseRequested.ExecuteIfBound();
}

void UShapeMenuWidget::RefreshButtonHighlight()
{
    static const EPlacementShape Shapes[ShapeCount] = {
        EPlacementShape::Single, EPlacementShape::Cube,
        EPlacementShape::Sphere, EPlacementShape::Cylinder,
        EPlacementShape::Flat,
    };
    for (int32 i = 0; i < ShapeCount; ++i)
    {
        if (!ShapeButtonTexts[i]) { SC_EXIT(RuntimeExit, "UShapeMenuWidget::RefreshButtonHighlight", "ShapeButtonTexts_i"); continue; }
        bool bActive = (Shapes[i] == ActiveShape);
        ShapeButtonTexts[i]->SetColorAndOpacity(FSlateColor(
            bActive ? FLinearColor(0.40f, 0.85f, 1.00f) : FLinearColor(0.85f, 0.88f, 0.95f)));
    }
    for (int32 i = 0; i < SizeCount; ++i)
        if (SizeButtonTexts[i])
            SizeButtonTexts[i]->SetColorAndOpacity(FSlateColor(
                FMath::IsNearlyEqual(SizeValue(i), ActiveSize) ? FLinearColor(0.40f, 0.85f, 1.00f) : FLinearColor(0.85f, 0.88f, 0.95f)));
    if (CurrentShapeLabel)
        CurrentShapeLabel->SetText(FText::FromString(
            FString::Printf(TEXT("目前：%s　%g 格"), *ShapeName(ActiveShape), ActiveSize)));
}

void UShapeMenuWidget::OnShape0Clicked() { SelectShape(EPlacementShape::Single);   }
void UShapeMenuWidget::OnShape1Clicked() { SelectShape(EPlacementShape::Cube);     }
void UShapeMenuWidget::OnShape2Clicked() { SelectShape(EPlacementShape::Sphere);   }
void UShapeMenuWidget::OnShape3Clicked() { SelectShape(EPlacementShape::Cylinder); }
void UShapeMenuWidget::OnShape4Clicked() { SelectShape(EPlacementShape::Flat);     }
void UShapeMenuWidget::OnCloseClicked()  { OnCloseRequested.ExecuteIfBound();      }
