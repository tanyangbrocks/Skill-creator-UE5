// 技能節點編輯器的畫布（Slate）。第一刀：畫節點方塊與連線、平移（拖空白處）、縮放（滾輪，以游標為中心）、
// 選取與拖曳節點。所有位置、縮放、命中判斷都用規則層（Model/SkEdView.h），這裡只負責畫和轉接滑鼠事件。
// ⚠️ 在沒有 UE5 的環境寫成，尚未編譯、尚未在畫面上看過。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Styling/SlateBrush.h"

#include "Model/SkEdGraph.h"
#include "Model/SkEdView.h"

class SSkEdCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdCanvas) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	// 換一張圖（整張複製；選取與視角重置）
	void SetGraph(const SkEd::Graph& InGraph);
	const SkEd::Graph& GetGraph() const { return Graph; }
	int32 GetSelectedNode() const { return SelectedNode; }

	// SWidget
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	enum class EDrag : uint8 { None, Pan, Node };

	static FLinearColor ColorOf(uint32 Rgb, float Alpha = 1.f);
	SkEd::Vec2 CursorInView(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const;

	SkEd::Graph Graph;
	SkEd::Camera Camera;
	int32 SelectedNode = 0;

	EDrag Drag = EDrag::None;
	SkEd::Vec2 DragStartCursor;      // 按下時的游標（畫布內座標）
	SkEd::Camera DragStartCamera;    // 平移開始時的視角
	SkEd::Vec2 DragNodeOffset;       // 拖曳節點：游標在世界座標中離節點左上角多遠
	bool bDragMoved = false;

	FSlateRoundedBoxBrush NodeBrush;
	FSlateRoundedBoxBrush NodeSelectedBrush;
};
