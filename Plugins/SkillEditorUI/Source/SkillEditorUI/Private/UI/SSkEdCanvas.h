// 技能節點編輯器的畫布（Slate）。
// 結構：節點是真正的 Slate 控件（SSkEdNode，裡面有輸入框、選單、刻印列），放在 SConstraintCanvas 裡，外面包一個帶「渲染變換」的 SBox 負責平移與縮放；
// 背景、火星、連線畫在節點下面（本控件的 OnPaint 先畫，再畫子控件），接孔、磁吸虛影、拉線、懸空刻印、垃圾桶、特效畫在節點上面。
// 滑鼠：子控件（按鈕、輸入框）先處理；沒人處理的事件冒泡到這裡，這裡再判斷是接孔、節點、空白或垃圾桶。
// 位置、命中、磁吸、動畫曲線用規則層（Model/）。
// ⚠️ 在沒有 UE5 的環境寫成，尚未編譯、尚未在畫面上看過。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

#include "Model/SkEdLayout.h"
#include "Model/SkEdView.h"
#include <map>
#include <set>
#include <string>

namespace SkEdUI { struct FPainter; }
class FSkEdDocument;
class FSkEdDragOp;
class SBox;
class SConstraintCanvas;
class SSkEdNode;

class SSkEdCanvas : public SCompoundWidget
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
	// 垃圾桶離畫布右緣的距離（面板疊在畫布上時要避開右側面板）
	void SetRightInset(float Inset) { RightInset = Inset; }
	// 重置視角鈕與縮放比例要避開左面板：由面板提供目前左面板寬度
	void SetLeftInsetFn(TFunction<float()> Fn) { LeftInsetFn = MoveTemp(Fn); }
	// 左側面板把已放好的刻印拖回去＝刪除（面板的放下區呼叫）
	bool DeleteDraggedEngraving(const FSkEdDragOp& Op);

	// SWidget
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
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

	struct FParticle
	{
		FVector2D Pos = FVector2D::ZeroVector;     // 世界座標（bView＝畫布座標）
		FVector2D Vel = FVector2D::ZeroVector;
		float Life = 0.f, Max = 1.f, Gravity = 0.f, Size = 2.f, Len = 6.f, Rot = 0.f, Spin = 0.f;
		uint32 Rgb = 0xFFFFFF;
		bool bView = false;
		bool bPebble = false;
	};

	SkEd::Vec2 CursorInView(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const;
	FSlateRect TrashRect() const;
	bool IsOverTrash(SkEd::Vec2 View) const;
	int32 HitFloating(SkEd::Vec2 World) const;
	void BeginNodeMove();
	void ApplyNodeDrop(SkEd::Vec2 CursorView, bool bFromPalette = false);
	void CancelTotemDrag();
	bool PlaceNode(const std::string& Kind, const std::string& Structure, SkEd::Vec2 TopLeftWorld);
	EActiveTimerReturnType AnimTick(double CurrentTime, float DeltaTime);

	// 節點控件的管理
	void SyncNodeWidgets();
	void MeasureNodes();
	void ApplySpawnPoses(double Now);
	void ConsumeFx();
	void SpawnSparks(int32 NodeId, bool bPower);
	void SpawnPebbles();
	SSkEdNode* NodeWidgetAt(const FVector2D& ScreenPos) const;

	// 拖放
	bool EngravingOpTarget(const FSkEdDragOp& Op, const FVector2D& ScreenPos, SSkEdNode*& OutNode, int32& OutFlat, FVector2D& OutLineStart, float& OutLineWidth) const;
	void DropEngraving(const FSkEdDragOp& Op, const FDragDropEvent& Event, SkEd::Vec2 View, SkEd::Vec2 World);

	// 繪製
	void PaintBackdrop(SkEdUI::FPainter& P, float W, float H, float TimeSec) const;
	void PaintLinks(SkEdUI::FPainter& P, float TimeSec) const;
	void PaintPorts(SkEdUI::FPainter& P) const;
	mutable int32 HoverPortNode = 0;          // 滑鼠停在哪個接孔上（0＝沒有）
	mutable std::string HoverPortName;
	void PaintOverlay(SkEdUI::FPainter& P, const FGeometry& Geo) const;
	SkEd::Vec2 V(SkEd::Vec2 World) const;

	TSharedPtr<FSkEdDocument> Doc;
	mutable SkEd::Camera Camera;
	mutable bool bPendingFit = true;   // 開啟或重置視角後，等取得畫布尺寸再把節點置中到可見區（避開左右面板）
	void FitViewIfPending() const;
	mutable FVector2D LastSize = FVector2D(1280.0, 720.0);
	TSharedPtr<SBox> Transformer;
	TSharedPtr<SConstraintCanvas> NodeLayer;
	TMap<int32, TSharedPtr<SSkEdNode>> NodeWidgets;
	TMap<int32, TSharedPtr<class SSkEdFloat>> FloatWidgets;
	uint32 SyncedRevision = 0xFFFFFFFFu;
	float QuakeX = 0.f, QuakeY = 0.f;
	TSet<int32> SpawnApplied;
	TArray<FParticle> Particles;
	double LastTickTime = 0.0;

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
	float RightInset = 12.f;
	TFunction<float()> LeftInsetFn;
	void MeasureNodesOnChange();
	SkEd::MagnetResult Magnet;
	bool bTotemDragging = false;   // 從左面板拖圖騰：拖進畫布時臨時建真節點（原型 beginDrag 的 addNode）
	bool bTotemFailed = false;     // 建立失敗（已提示過），離開前不再重試

	// 拖刻印時的縫隙線（螢幕座標）
	bool bGapVisible = false;
	FVector2D GapStartAbs = FVector2D::ZeroVector;
	float GapWidthAbs = 0.f;
};
