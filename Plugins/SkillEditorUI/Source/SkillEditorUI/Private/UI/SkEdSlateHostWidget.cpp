#include "SkEdSlateHostWidget.h"
#include "SkEdPanelWidget.h"
#include "UI/SSkEdPanel.h"

TSharedRef<SWidget> USkEdSlateHostWidget::RebuildWidget()
{
	Panel = SNew(SSkEdPanel).OnClose(FSimpleDelegate::CreateLambda([]() { USkEdPanelWidget::Close(); }));
	return Panel.ToSharedRef();
}

void USkEdSlateHostWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Panel.Reset();
}
