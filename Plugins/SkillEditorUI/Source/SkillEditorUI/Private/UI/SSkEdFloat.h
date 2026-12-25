// 懸空刻印的控件（原型 .float）：虛線圓角容器，裡面和節點內的刻印列一樣能操作——
// 動作：圖示、選項選單、文字參數、✕；修飾：圖示、選項選單、加點、✕。
// 位置與縮放由 SSkEdCanvas 管（放在節點之上的同一個容器裡）；出場動畫 floatin（0.3 秒，縮放 .7→1、透明 0→1）由畫布每幀呼叫 UpdateAnim。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class FSkEdDocument;

class SSkEdFloat : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdFloat) {}
		SLATE_ARGUMENT(TSharedPtr<FSkEdDocument>, Document)
		SLATE_ARGUMENT(int32, FloatId)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	int32 GetFloatId() const { return FloatId; }
	// 內容變了（Revision 不同）就重建
	void Sync();
	void UpdateAnim(double Now);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Build();
	TSharedPtr<FSkEdDocument> Doc;
	int32 FloatId = 0;
	double Born = 0.0;
};
