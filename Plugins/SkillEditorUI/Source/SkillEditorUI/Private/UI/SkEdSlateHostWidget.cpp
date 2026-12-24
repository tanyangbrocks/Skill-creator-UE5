#include "SkEdSlateHostWidget.h"
#include "SkEdPanelWidget.h"
#include "UI/SSkEdPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Layout/SDPIScaler.h"

namespace
{
	// 整體縮放：以 1920×1080 為設計基準。視窗比基準窄時整個面板等比縮小，避免版面被擠壓；
	// 等於或大於基準時維持 1（引擎預設 DPI 曲線已經把高度正規化成 1080）。
	class SSkEdScaleHost : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSkEdScaleHost) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			ChildSlot
			[
				SNew(SDPIScaler).DPIScale_Lambda([this]() { return Scale; })
				[
					InArgs._Content.Widget
				]
			];
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			const FVector2D Size = AllottedGeometry.GetLocalSize();
			if (Size.X > 1.f && Size.Y > 1.f)
			{
				Scale = FMath::Clamp(FMath::Min(Size.X / 1920.f, Size.Y / 1080.f), 0.4f, 1.f);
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
