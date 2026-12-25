#include "SkEdSlateHostWidget.h"
#include "SkEdPanelWidget.h"
#include "UI/SSkEdPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"

namespace
{
	// 整體縮放：以 1280×720 為設計基準。視窗比基準窄時整個面板等比縮小，避免版面被擠壓；
	// 等於或大於基準時維持 1（引擎預設 DPI 曲線已經把高度正規化成 1080）。
	class SSkEdScaleHost : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSkEdScaleHost) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			// 固定 16:9（1280×720）設計比例：依視窗大小等比縮放、置中，多出來的地方留黑邊；
			// 視窗不管多寬多扁，面板的版面比例都不會變形。
			ChildSlot
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 1.f)).Padding(0.f)
				[
					SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride_Lambda([this]() { return 1280.f * Scale; }).HeightOverride_Lambda([this]() { return 720.f * Scale; })
						[
							SNew(SDPIScaler).DPIScale_Lambda([this]() { return Scale; })
							[
								SNew(SBox).WidthOverride(1280.f).HeightOverride(720.f)
								[
									InArgs._Content.Widget
								]
							]
						]
					]
				]
			];
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			const FVector2D Size = AllottedGeometry.GetLocalSize();
			if (Size.X > 1.f && Size.Y > 1.f)
			{
				Scale = FMath::Clamp(FMath::Min(Size.X / 1280.f, Size.Y / 720.f), 0.2f, 4.f);
			}
		}

	private:
		float Scale = 1.f;
	};
}

TSharedRef<SWidget> USkEdSlateHostWidget::RebuildWidget()
{
	Panel = SNew(SSkEdPanel).OnClose(FSimpleDelegate::CreateLambda([]() { USkEdPanelWidget::Close(); }));
	return SNew(SSkEdScaleHost)[Panel.ToSharedRef()];
}

FReply USkEdSlateHostWidget::ForwardKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	return Panel.IsValid() ? Panel->OnKeyDown(InGeometry, InKeyEvent) : FReply::Unhandled();
}

void USkEdSlateHostWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Panel.Reset();
}
