// 一個節點的控件（原型的 .node）：雙層金邊、角飾、頂冠、光暈、徽記，以及「節點裡直接編輯」的內容
// （觸發／模式選單、條件槽、次數、定義名稱、執行節點的刻印列、修飾格子、能量圖騰的 MP 與全域修飾）。
// 位置與縮放不在這裡：由 SSkEdCanvas 放進可平移縮放的容器；節點大小由 Slate 排版決定，畫布每幀把量到的大小寫回規則層。
// ⚠️ 在沒有 UE5 的環境寫成，尚未編譯、尚未在畫面上看過。
#pragma once


#include "CoreMinimal.h"
#include "UI/SkEdMaterial.h"
#include "Widgets/SCompoundWidget.h"

class FSkEdDocument;
class SBox;

class SSkEdNode : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSkEdNode) {}
		SLATE_ARGUMENT(TSharedPtr<FSkEdDocument>, Document)
		SLATE_ARGUMENT(int32, NodeId)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	int32 GetNodeId() const { return NodeId; }
	// 畫布每幀呼叫：節點資料變了（簽章不同）就重建內容
	void Sync();
	// MP 換色時徽記轉兩圈（原型 embspin，1.1 秒）
	void StartSpin();
	void UpdateEffects(double Now);   // 畫布每幀呼叫：徽記旋轉

	// 拖刻印經過時：找出游標（螢幕座標）最近的縫隙。回傳 false＝這個節點不收刻印。
	// OutFlatIndex：攤平清單裡的位置；OutLine*：要畫白線的位置（螢幕座標）
	bool GapAt(const FVector2D& ScreenPos, bool bAction, int32& OutFlatIndex, FVector2D& OutLineStart, float& OutLineWidth) const;
	// 這個節點收不收這種刻印（動作只收執行節點；修飾收執行節點與能量圖騰）
	bool AcceptsEngraving(bool bAction) const;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	struct FRowInfo
	{
		TWeakPtr<SWidget> Widget;
		int32 FlatIndex = 0;
	};

	void Rebuild();
	FString Signature() const;
	TSharedRef<SWidget> BuildBody();
	TSharedRef<SWidget> BuildBodyCore();
	TSharedRef<SWidget> BuildManaMenu();
	TSharedPtr<class SMenuAnchor> ManaAnchor;   // 開在節點右緣外 14px、上緣 −6px（原型 mmenu 位置）
	TSharedRef<SWidget> MakeBox(const TSharedRef<SWidget>& Inner) const;                 // 節點裡的「edit」小盒（深色底、細邊）
	TSharedRef<SWidget> MakeModChip(int32 ActionIndex, int32 ModIndex, bool bInert);   // ActionIndex＜0：能量圖騰全域修飾／執行節點最前面
	TSharedRef<SWidget> MakeActionBlock(int32 ActionIndex, int32& InOutFlat);
	TSharedRef<SWidget> MakeExecuteBox();
	TSharedRef<SWidget> MakeEnergyBody();
	TSharedRef<SWidget> MakeModifyBody();   // 改造圖騰：放改造刻印（2026-12-27）
	void DropModOnCell(const class FSkEdDragOp& Op, int32 ActionIndex, int32 Gx, int32 Gy);
	FLinearColor GlowBase() const;
	uint32 GlowRgb() const;

	TSharedPtr<FSkEdDocument> Doc;
	int32 NodeId = 0;
	FString LastSignature;
	TSharedPtr<SBox> BodyHolder;
	TArray<FRowInfo> Rows;
	int32 FlatTotal = 0;
	TSharedPtr<SWidget> ExBox;     // 刻印盒（拖刻印時找縫隙用）
	TSharedPtr<SWidget> EmblemWidget;
	double SpinStart = -100.0;
	FString LastManaSig;           // 上次的 MP 內容；變動就轉（原型 prevMana：含復原／重做／匯入）
	bool bManaSigInit = false;
	bool bHeartApplied = false;
	mutable SkEdUI::FSkEdMatBrush GlowMat;   // M_UI_RoundGlow
	mutable SkEdUI::FSkEdMatBrush HaloMat;   // M_UI_Halo
	mutable SkEdUI::FSkEdMatBrush GlowMat2, GlowMat3;   // MP 鏈光暈的第二、三層（每層要各自的 MID）
	mutable SkEdUI::FSkEdMatBrush GoldMat;              // M_UI_GoldFrame
	mutable SkEdUI::FSkEdMatBrush ShadowMat;            // 節點黑色落影
};
