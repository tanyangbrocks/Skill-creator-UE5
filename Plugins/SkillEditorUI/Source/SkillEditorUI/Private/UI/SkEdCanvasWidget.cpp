#include "SkEdCanvasWidget.h"
#include "UI/SSkEdCanvas.h"

TSharedRef<SWidget> USkEdCanvasWidget::RebuildWidget()
{
	Canvas = SNew(SSkEdCanvas);
	return Canvas.ToSharedRef();
}

void USkEdCanvasWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Canvas.Reset();
}
