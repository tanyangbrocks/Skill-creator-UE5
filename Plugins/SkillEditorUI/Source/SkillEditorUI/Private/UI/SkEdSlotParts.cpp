#include "UI/SkEdSlotParts.h"
#include "DiagLog.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "UI/SkEdDragDrop.h"
#include "UI/SkEdPaint.h"

using namespace SkEdUI;

void SSkEdNumBox::Construct(const FArguments& InArgs)
{
	const FOnText OnCommit = InArgs._OnCommit;
	ChildSlot
	[
		SNew(SBox).WidthOverride(InArgs._Width)
		[
			SNew(SBorder).BorderImage(RoundBrush(5.f)).BorderBackgroundColor(Rgb(0xFFFFFF, 0.1f)).Padding(FMargin(5.f, 1.f))
			[
				SNew(SEditableText)
					.Text(FText::FromString(InArgs._Value))
					.HintText(FText::FromString(InArgs._Hint))
					.Font(Font(12))
					.ColorAndOpacity(FSlateColor(FLinearColor::White))
					.SelectAllTextWhenFocused(true)
					.OnTextCommitted_Lambda([OnCommit](const FText& NewText, ETextCommit::Type CommitType)
					{
						if (CommitType == ETextCommit::OnEnter || CommitType == ETextCommit::OnUserMovedFocus)
						{
							OnCommit.ExecuteIfBound(NewText.ToString());
						}
					})
			]
		]
	];
}

void SSkEdHoverRemove::Construct(const FArguments& InArgs)
{
	const FSimpleDelegate OnRemove = InArgs._OnRemove;
	const float RemoveWidth = InArgs._Width;
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot().Padding(FMargin(0.f, 0.f, RemoveWidth, 0.f))
		[
			InArgs._Content.Widget
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Fill)
		[
			SNew(SBox).WidthOverride(RemoveWidth)
				.Visibility_Lambda([this]() { return IsHovered() ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					SNew(SBorder).BorderImage(RoundBrush(InArgs._Radius)).BorderBackgroundColor(Rgb(0x14000A, 0.55f)).Padding(0.f)
						.HAlign(HAlign_Center).VAlign(VAlign_Center)
						[
							SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(FMargin(2.f))
								.OnClicked_Lambda([OnRemove]() { OnRemove.ExecuteIfBound(); return FReply::Handled(); })
								[
									SNew(STextBlock).Text(FText::FromString(TEXT("✕"))).Font(Font(11)).ColorAndOpacity(FSlateColor(Rgb(0xFFD0D0)))
								]
						]
				]
		]
	];
}

void SSkEdModCell::Construct(const FArguments& InArgs)
{
	OnDropModDelegate = InArgs._OnDropMod;
	// 34×28 的虛線圓角空格（虛線用半透明實線替代）；放得下去時變白
	ChildSlot
	[
		SNew(SBox).WidthOverride(34.f).HeightOverride(28.f)
		[
			SNew(SBorder).BorderImage(RoundBrush(16.f))
				.BorderBackgroundColor_Lambda([this]() { return bHot ? FLinearColor::White : Rgb(0xFFEBAA, 0.55f); })
				.Padding(2.f)
				[
					SNew(SBorder).BorderImage(RoundBrush(14.f))
						.BorderBackgroundColor_Lambda([this]() { return bHot ? Rgb(0xFFFFFF, 0.3f) : Rgb(0x0F1D4D, 0.9f); })
				]
		]
	];
}

FReply SSkEdModCell::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FSkEdDragOp> Op = DragDropEvent.GetOperationAs<FSkEdDragOp>();
	bHot = Op.IsValid() && (Op->IsMod() || Op->DragType == FSkEdDragOp::EType::Floating);
	return bHot ? FReply::Handled() : FReply::Unhandled();
}

FReply SSkEdModCell::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	bHot = false;
	const TSharedPtr<FSkEdDragOp> Op = DragDropEvent.GetOperationAs<FSkEdDragOp>();
	if (!Op.IsValid() || !(Op->IsMod() || Op->DragType == FSkEdDragOp::EType::Floating))
	{
		SC_EXIT(SkEdExit, "SSkEdModCell::OnDrop", "Op_IsValid_Op_IsMod_Op_DragType_FSkEdDragOp_EType_Floati");
		return FReply::Unhandled();
	}
	OnDropModDelegate.ExecuteIfBound(*Op);
	return FReply::Handled();
}
