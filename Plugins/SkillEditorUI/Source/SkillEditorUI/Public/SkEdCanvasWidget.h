// 把 Slate 畫布（SSkEdCanvas）包成 UMG 控件，才能放進 WidgetTree。
// ⚠️ 尚未編譯。改 .h（UCLASS）要關 Editor 完整 Rebuild。
#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "SkEdCanvasWidget.generated.h"

class SSkEdCanvas;

UCLASS()
class SKILLEDITORUI_API USkEdCanvasWidget : public UWidget
{
	GENERATED_BODY()

public:
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	TSharedPtr<SSkEdCanvas> Canvas;
};
