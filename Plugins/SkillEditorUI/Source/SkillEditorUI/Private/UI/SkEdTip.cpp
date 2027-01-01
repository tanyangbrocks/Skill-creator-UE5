#include "UI/SkEdTip.h"

#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SToolTip.h"

#include "UI/SkEdPaint.h"
#include "UI/SkEdUiBase.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"

namespace SkEdUI
{
	TSharedRef<SWidget> StylePopupFrame(const TSharedRef<SWidget>& Content, float Radius, const FMargin& Pad)
	{
		const FSlateBrush* Ruyi = StylePart(TEXT("A_rep_ruyi_corner_v1"));
		const float RW = 44.f;
		const float RH = Ruyi ? RW / FMath::Max(0.1f, BrushAspect(Ruyi)) : 0.f;
		TSharedRef<SOverlay> O = SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBorder).BorderImage(RoundBrush(Radius)).BorderBackgroundColor(Rgb(0xE08A52, 0.9f)).Padding(1.5f)
				[
					SNew(SBorder).BorderImage(RoundBrush(Radius - 1.f)).BorderBackgroundColor(Rgb(0x1B1446, 0.97f)).Padding(Pad)
					[Content]
				]
			];
		if (Ruyi)
		{
			O->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, -RH * 0.5f, -6.f, 0.f)
				[
					SNew(SBox).WidthOverride(RW).HeightOverride(RH).Visibility(EVisibility::HitTestInvisible)[SNew(SImage).Image(Ruyi)]
				];
		}
		return O;
	}

	namespace
	{
		TSharedRef<IToolTip> BuildTip(const TAttribute<FText>& Content)
		{
			return SNew(SToolTip)
				.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
				.TextMargin(FMargin(0.f))
				[
					StylePopupFrame(SNew(SBox).MaxDesiredWidth(360.f)
						[
							SNew(STextBlock).Text(Content).Font(Font(15)).ColorAndOpacity(FSlateColor(Rgb(0xFFEEDC))).WrapTextAt(340.f)
						], 12.f)
				];
		}
	}

	TSharedRef<IToolTip> MakeTipDynamic(TFunction<FString()> GetText)
	{
		return BuildTip(TAttribute<FText>::CreateLambda([GetText]() { return FText::FromString(GetText()); }));
	}

	TSharedRef<IToolTip> MakeTip(const FString& Text)
	{
		return MakeTipDynamic([Text]() { return Text; });
	}
}
