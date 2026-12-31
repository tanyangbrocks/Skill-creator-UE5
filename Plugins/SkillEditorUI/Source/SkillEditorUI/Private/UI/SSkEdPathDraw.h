// 自訂路徑的簡易繪製方塊（戰技修飾「自訂路徑」的預先設置）：按住滑鼠左鍵在方塊裡畫一筆，放開後存成路徑文字（PathStroke 格式）。
// 方塊上方＝面向前方，左右＝側向；起點用綠點、終點用箭頭尖端標示。右鍵清除。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

DECLARE_DELEGATE_OneParam(FSkEdPathChanged, const FString&);

class SSkEdPathDraw : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdPathDraw) : _Path(), _Size(96.f) {}
		SLATE_ARGUMENT(FString, Path)
		SLATE_ARGUMENT(float, Size)
		SLATE_EVENT(FSkEdPathChanged, OnChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Size, Size); }
	virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& E) override;
	virtual FReply OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E) override;

private:
	FVector2D ToNorm(const FGeometry& G, const FPointerEvent& E) const;   // 螢幕 → (前 0～1，側 −1～1)
	float Size = 96.f;
	TArray<FVector2D> Pts;       // 目前顯示的（已存或正在畫）
	bool bDrawing = false;
	FSkEdPathChanged OnChanged;
};
