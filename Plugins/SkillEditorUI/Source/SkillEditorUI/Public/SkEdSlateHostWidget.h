// 把整個 Slate 面板（SSkEdPanel）包成 UMG 控件，才能放進 WidgetTree。
// ⚠️ 尚未編譯。改 .h（UCLASS）要關 Editor 完整 Rebuild。
#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Input/Reply.h"
#include "SkEdSlateHostWidget.generated.h"

class SSkEdPanel;

UCLASS()
class SKILLEDITORUI_API USkEdSlateHostWidget : public UWidget
{
	GENERATED_BODY()

public:
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;
	// 把按鍵事件交給 Slate 面板（UMG 的焦點在外層 UserWidget 上，按鍵不會自動往內送）
	FReply ForwardKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	TSharedPtr<SSkEdPanel> Panel;
};
