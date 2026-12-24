#include "UI/SkEdTip.h"

#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SToolTip.h"

#include "UI/SkEdPaint.h"

namespace SkEdUI
{
	namespace
	{
		TSharedRef<IToolTip> BuildTip(const TAttribute<FText>& Content)
		{
			return SNew(SToolTip)
				.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
				.TextMargin(FMargin(0.f))
				[
					SNew(SBorder).BorderImage(RoundBrush(8.f)).BorderBackgroundColor(Rgb(0xC9A24A)).Padding(1.f)
					[
						SNew(SBorder).BorderImage(RoundBrush(7.f)).BorderBackgroundColor(Rgb(0x0A1232, 0.96f)).Padding(FMargin(10.f, 4.f))
						[
							SNew(SBox).MaxDesiredWidth(260.f)
							[
								SNew(STextBlock).Text(Content).Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xFFEEC4))).AutoWrapText(true)
							]
						]
					]
				];
		}
	}

	TSharedRef<IToolTip> MakeTipDynamic(TFunction<FString()> GetText)
	{
		return BuildTip(TAttribute<FText>::CreateLambda([GetText]() { return FText::FromString(GetText()); }));
	}

	TSharedRef<IToolTip> MakeTip(const FString& Text)
	{
		// 金邊：外層金色圓角框＋內層深藍圓角框（SBorder 的筆刷色用 BorderBackgroundColor 傳入，筆刷本身是白色圓角）
		return SNew(SToolTip)
			.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
			.TextMargin(FMargin(0.f))
			[
				SNew(SBorder)
					.BorderImage(RoundBrush(8.f))
					.BorderBackgroundColor(Rgb(0xC9A24A))
					.Padding(1.f)
					[
						SNew(SBorder)
							.BorderImage(RoundBrush(7.f))
							.BorderBackgroundColor(Rgb(0x0A1232, 0.96f))
							.Padding(FMargin(10.f, 4.f))
							[
								SNew(SBox).MaxDesiredWidth(260.f)
									[
										SNew(STextBlock)
											.Text(FText::FromString(Text))
											.Font(Font(12))
											.ColorAndOpacity(FSlateColor(Rgb(0xFFEEC4)))
											.AutoWrapText(true)
									]
							]
					]
			];
	}
}
