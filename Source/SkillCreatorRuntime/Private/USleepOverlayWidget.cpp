#include "USleepOverlayWidget.h"
#include "SlateBrushHelpers.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"

void USleepOverlayWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UBorder* Root = WidgetTree->ConstructWidget<UBorder>();
    Root->SetBrush(MakeSolidBrush(FLinearColor(0.f, 0.f, 0.03f, 0.55f)));   // 畫面變暗
    Root->SetHorizontalAlignment(HAlign_Center);
    Root->SetVerticalAlignment(VAlign_Center);
    WidgetTree->RootWidget = Root;

    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
    Root->SetContent(Col);
    auto Add = [this, Col](const FString& S, int32 Size, const FLinearColor& C, float PadY)
    {
        UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>();
        T->SetText(FText::FromString(S));
        FSlateFontInfo F = T->GetFont(); F.Size = Size; T->SetFont(F);
        T->SetColorAndOpacity(FSlateColor(C));
        T->SetJustification(ETextJustify::Center);
        Col->AddChildToVerticalBox(T)->SetPadding(FMargin(0.f, PadY));
    };
    Add(TEXT("睡眠中……時間正在加速流逝"), 28, FLinearColor(0.8f, 0.85f, 1.f), 6.f);
    Add(TEXT("按「S」直接跳過晚上，睡到隔天清晨"), 24, FLinearColor(1.f, 0.9f, 0.5f), 6.f);
    Add(TEXT("按 W / A / D / 空白鍵 起床"), 16, FLinearColor(0.7f, 0.7f, 0.75f), 4.f);
}
