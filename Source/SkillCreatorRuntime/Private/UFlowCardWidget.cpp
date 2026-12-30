#include "UFlowCardWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"

void UFlowCardWidget::Setup(const FString& InId, const FText& InLabelText, const FLinearColor& CardColor,
                             TFunction<void(const FString&)> InOnClicked,
                             TFunction<void(const FString&)> InOnDeleteClicked,
                             bool bShowDeleteButton)
{
    Id              = InId;
    OnClicked       = MoveTemp(InOnClicked);
    OnDeleteClicked = MoveTemp(InOnDeleteClicked);

    // 整列固定 64px 高（對應 Godot CustomMinimumSize = new Vector2(750, 64)）
    USizeBox* RowSize = WidgetTree->ConstructWidget<USizeBox>();
    RowSize->SetHeightOverride(64.f);
    WidgetTree->RootWidget = RowSize;

    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    RowSize->SetContent(Row);

    // 卡片本體（點擊 → 選取/進入，對應 Godot card + clickBtn 疊在一起）
    UButton* CardBtn = WidgetTree->ConstructWidget<UButton>();
    {   // A 風格：暗靛膜底＋橘紫細邊圓角（示意圖 A_02 的角色列）；CardColor 僅保留參數相容
        FButtonStyle St = CardBtn->GetStyle();
        FSlateBrush B; B.DrawAs = ESlateBrushDrawType::RoundedBox;
        B.TintColor = FSlateColor(FLinearColor(0.07f, 0.05f, 0.24f, 0.85f));
        B.OutlineSettings.CornerRadii = FVector4(28.f, 28.f, 28.f, 28.f);
        B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        B.OutlineSettings.Color = FSlateColor(FLinearColor(1.f, 0.55f, 0.40f, 0.9f));
        B.OutlineSettings.Width = 1.5f;
        St.Normal = B; St.Hovered = B; St.Pressed = B;
        St.Hovered.TintColor = FSlateColor(FLinearColor(0.14f, 0.09f, 0.34f, 0.92f));
        CardBtn->SetStyle(St);
    }
    {
        UTextBlock* Lbl = WidgetTree->ConstructWidget<UTextBlock>();
        Lbl->SetText(InLabelText);
        CardBtn->AddChild(Lbl);
    }
    CardBtn->OnClicked.AddDynamic(this, &UFlowCardWidget::HandleCardClicked);
    if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(CardBtn))
    {
        S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        S->SetPadding(FMargin(0.f, 0.f, 4.f, 0.f));
    }

    // 🗑 刪除鈕（對應 Godot delBtn，GameFlowUI.cs:246-251 / 388-393）；W-10 角色創建精靈重用
    // 這個卡片類別時不需要刪除功能，bShowDeleteButton=false 直接跳過整個按鈕。
    if (bShowDeleteButton)
    {
        USizeBox* DelSize = WidgetTree->ConstructWidget<USizeBox>();
        DelSize->SetWidthOverride(52.f);
        UButton* DelBtn = WidgetTree->ConstructWidget<UButton>();
        DelBtn->SetBackgroundColor(FLinearColor(0.20f, 0.08f, 0.22f, 0.9f));
        {
            UTextBlock* Txt = WidgetTree->ConstructWidget<UTextBlock>();
            Txt->SetText(FText::FromString(TEXT("\U0001F5D1")));
            DelBtn->AddChild(Txt);
        }
        DelBtn->OnClicked.AddDynamic(this, &UFlowCardWidget::HandleDeleteClicked);
        DelSize->SetContent(DelBtn);
        if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(DelSize))
            S->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
    }
}

void UFlowCardWidget::HandleCardClicked()
{
    if (OnClicked) OnClicked(Id);
}

void UFlowCardWidget::HandleDeleteClicked()
{
    if (OnDeleteClicked) OnDeleteClicked(Id);
}
