#include "UI/SkEdDragDrop.h"

#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<FSkEdDragOp> FSkEdDragOp::New(EType InType, const std::string& InKind, const std::string& InStructure, int32 InFloatId, const FString& InLabel)
{
	TSharedRef<FSkEdDragOp> Op = MakeShareable(new FSkEdDragOp());
	Op->DragType = InType;
	Op->Kind = InKind;
	Op->Structure = InStructure;
	Op->FloatId = InFloatId;
	Op->Label = InLabel;
	Op->Construct();
	return Op;
}

TSharedPtr<SWidget> FSkEdDragOp::GetDefaultDecorator() const
{
	return SNew(SBorder)
		.Padding(FMargin(8.f, 4.f))
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.2f, 0.25f, 0.5f, 0.9f))
		[
			SNew(STextBlock).Text(FText::FromString(Label)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
		];
}

void SSkEdPaletteItem::Construct(const FArguments& InArgs)
{
	OnClickDelegate = InArgs._OnClick;
	MakeDragOpDelegate = InArgs._MakeDragOp;
	bLocked = InArgs._bLocked;
	const FLinearColor Tint = InArgs._Tint;
	SetToolTipText(FText::FromString(InArgs._Tip));
	ChildSlot
	[
		SNew(SBorder)
			.Padding(FMargin(8.f, 4.f))
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(bLocked ? FLinearColor(0.12f, 0.12f, 0.16f, 1.f) : FLinearColor(Tint.R * 0.5f, Tint.G * 0.5f, Tint.B * 0.5f, 1.f))
			[
				SNew(STextBlock)
					.Text(FText::FromString(InArgs._Label))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
					.ColorAndOpacity(bLocked ? FSlateColor(FLinearColor(0.5f, 0.5f, 0.55f, 1.f)) : FSlateColor(FLinearColor::White))
			]
	];
}

FReply SSkEdPaletteItem::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bLocked || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	bPressed = true;
	return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
}

FReply SSkEdPaletteItem::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bLocked || !bPressed || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	bPressed = false;
	OnClickDelegate.ExecuteIfBound();
	return FReply::Handled();
}

FReply SSkEdPaletteItem::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bPressed = false;
	if (bLocked || !MakeDragOpDelegate.IsBound())
	{
		return FReply::Unhandled();
	}
	const TSharedPtr<FSkEdDragOp> Op = MakeDragOpDelegate.Execute();
	return Op.IsValid() ? FReply::Handled().BeginDragDrop(Op.ToSharedRef()) : FReply::Unhandled();
}
