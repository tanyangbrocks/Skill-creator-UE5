// 技能節點編輯器的畫布（Slate）。畫節點（標題、本體文字、埠）與連線；拖空白處平移、滾輪以游標為中心縮放、
// 點選節點、拖曳節點（連同下游整串；放開時靠近可連接的埠就接上，同網頁原型的磁吸）。
// 位置、縮放、命中、磁吸全部用規則層（Model/SkEdView.h、SkEdLayout.h），這裡只負責畫和轉接滑鼠事件。
// ⚠️ 在沒有 UE5 的環境寫成，尚未編譯、尚未在畫面上看過。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Styling/SlateBrush.h"

#include "Model/SkEdLayout.h"
#include "Model/SkEdView.h"
#include <map>
#include <set>

class FSkEdDocument;

class SSkEdCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdCanvas) {}
		SLATE_ARGUMENT(TSharedPtr<FSkEdDocument>, Document)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	// 在畫面中央新增一個節點並選取它；回傳是否成功（例如能量圖騰已達上限會失敗，原因寫進文件的提示）
	bool AddNodeAtCenter(const std::string& Kind, const std::string& Structure);
	void ResetView();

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
	void OnDocumentChanged();
	void BeginNodeMove();
	void ApplyDrop();

	TSharedPtr<FSkEdDocument> Doc;
	SkEd::Camera Camera;
	mutable FVector2D LastSize = FVector2D(1280.0, 720.0);   // 上一次繪製時的畫布大小（算「畫面中央」用）

	EDrag Drag = EDrag::None;
	SkEd::Vec2 DragStartCursor;
	SkEd::Camera DragStartCamera;
	SkEd::Vec2 DragStartWorld;
	int32 DragRoot = 0;
	std::set<int> DragChain;
	std::map<int, SkEd::Vec2> DragStartPositions;
	bool bDragMoved = false;
	bool bDetached = false;
	SkEd::MagnetResult Magnet;      // 目前拖曳位置的磁吸預覽

	// FSlateRoundedBoxBrush 沒有預設建構子，SNew 需要整個類別可預設建構，所以給暫時值；Construct() 再換成真正的樣式
	FSlateRoundedBoxBrush NodeBrush{FLinearColor::Transparent};
	FSlateRoundedBoxBrush NodeSelectedBrush{FLinearColor::Transparent};
	FSlateRoundedBoxBrush PortBrush{FLinearColor::Transparent};
	FSlateRoundedBoxBrush MagnetBrush{FLinearColor::Transparent};
};
