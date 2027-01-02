#include "UI/SkEdDragDrop.h"
#include "DiagLog.h"

#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SNullWidget.h"

#include "UI/SkEdDocument.h"
#include "UI/SkEdPaint.h"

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

void FSkEdDragOp::Begin(const TSharedPtr<FSkEdDocument>& InDoc, bool bForceMod)
{
	DocRef = InDoc;
	if (InDoc.IsValid() && (IsMod() || bForceMod))
	{
		InDoc->bDraggingMod = true;
		InDoc->Touch();
	}
}

void FSkEdDragOp::OnDrop(bool bDropWasHandled, const FPointerEvent& MouseEvent)
{
	FDragDropOperation::OnDrop(bDropWasHandled, MouseEvent);
	if (const TSharedPtr<FSkEdDocument> D = DocRef.Pin())
	{
		if (D->bDraggingMod)
		{
			D->bDraggingMod = false;
			D->Touch();
		}
	}
}

TSharedPtr<SWidget> FSkEdDragOp::GetDefaultDecorator() const
{
	// 圖騰：拖進畫布後由畫布建真節點跟手，不顯示文字籤
	if (DragType == EType::Totem)
	{
		SC_EXIT(SkEdExit, "FSkEdDragOp::GetDefaultDecorator", "DragType_EType_Totem");
		return SNullWidget::NullWidget;
	}
	// 原型 .floatchip：深藍底、白邊、圓角 8、白字
	return SNew(SBorder)
		.Padding(1.f)
		.BorderImage(SkEdUI::RoundBrush(8.f))
		.BorderBackgroundColor(FLinearColor::White)
		[
			SNew(SBorder)
				.Padding(FMargin(10.f, 5.f))
				.BorderImage(SkEdUI::RoundBrush(7.f))
				.BorderBackgroundColor(SkEdUI::Rgb(0x142C64, 0.92f))
				[
					SNew(STextBlock).Text(FText::FromString(Label)).Font(SkEdUI::Font(13)).ColorAndOpacity(FSlateColor(FLinearColor::White))
				]
		];
}
