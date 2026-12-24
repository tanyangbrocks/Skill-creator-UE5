// 技能節點編輯器的畫布（Slate）。畫節點與連線（含光暈、出場動畫、流動光點、端點轉動弧）、背景火星與格線、懸空刻印、垃圾桶；
// 操作：拖空白處平移、滾輪縮放、點選節點、拖曳節點（連同下游整串，放開時靠近可連接的埠就接上）、從接孔拖出連線、
// 點已連接的接孔斷線、拖節點到垃圾桶刪除、接受左側清單與懸空刻印的拖放。
// 位置、縮放、命中、磁吸、動畫曲線全部用規則層（Model/），這裡只負責畫和轉接滑鼠事件。
// ⚠️ 在沒有 UE5 的環境寫成，尚未編譯、尚未在畫面上看過。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Styling/SlateBrush.h"

#include "Model/SkEdLayout.h"
#include "Model/SkEdView.h"
#include <map>
#include <set>
#include <string>

class FSkEdDocument;

class SSkEdCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdCanvas) {}
		SLATE_ARGUMENT(TSharedPtr<FSkEdDocument>, Document)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	// 左側清單「點一下新增」：加在畫面中央偏上，連續新增每次偏移 24px（同網頁原型 spawnPos）
	bool AddNodeNearCenter(const std::string& Kind, const std::string& Structure);
	void ResetView();
	float GetZoom() const { return Camera.Zoom; }

	// SWidget
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;

private:
	enum class EDrag : uint8 { None, Pan, Node, Link, Trash, FloatPress };

	static FLinearColor ColorOf(uint32 Rgb, float Alpha = 1.f);
	SkEd::Vec2 CursorInView(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const;
	SkEd::Vec2 ToView(SkEd::Vec2 World) const;
	FSlateRect TrashRect() const;
	bool IsOverTrash(SkEd::Vec2 View) const;
	int32 HitFloating(SkEd::Vec2 World) const;
	void BeginNodeMove();
	void ApplyNodeDrop(SkEd::Vec2 CursorView);
	EActiveTimerReturnType AnimTick(double CurrentTime, float DeltaTime);
	void OnDocumentChanged();
	bool PlaceNode(const std::string& Kind, const std::string& Structure, SkEd::Vec2 TopLeftWorld);
	void InsertIntoNode(int NodeId, bool bAction, const std::string& CatalogId, SkEd::Floating* FromFloat);

	TSharedPtr<FSkEdDocument> Doc;
	SkEd::Camera Camera;
	mutable FVector2D LastSize = FVector2D(1280.0, 720.0);

	EDrag Drag = EDrag::None;
	SkEd::Vec2 DragStartCursor;
	SkEd::Camera DragStartCamera;
	SkEd::Vec2 DragStartWorld;
	SkEd::Vec2 LinkCursorWorld;
	int32 DragRoot = 0;
	int32 LinkFromNode = 0;
	std::string LinkFromPort;
	int32 PressedFloat = 0;
	double TrashPressTime = 0.0;
	std::set<int> DragChain;
	std::map<int, SkEd::Vec2> DragStartPositions;
	bool bDragMoved = false;
	bool bTrashHot = false;
	SkEd::MagnetResult Magnet;

	// FSlateRoundedBoxBrush 沒有預設建構子，SNew 需要整個類別可預設建構，所以給暫時值；Construct() 再換成真正的樣式
	FSlateRoundedBoxBrush NodeBrush{FLinearColor::Transparent};
	FSlateRoundedBoxBrush NodeSelectedBrush{FLinearColor::Transparent};
	FSlateRoundedBoxBrush PortBrush{FLinearColor::Transparent};
	FSlateRoundedBoxBrush MagnetBrush{FLinearColor::Transparent};
	FSlateRoundedBoxBrush GlowBrush{FLinearColor::Transparent};
	FSlateRoundedBoxBrush DotBrush{FLinearColor::Transparent};
	FSlateRoundedBoxBrush ChipBrush{FLinearColor::Transparent};
	FSlateRoundedBoxBrush TrashBrush{FLinearColor::Transparent};
};
