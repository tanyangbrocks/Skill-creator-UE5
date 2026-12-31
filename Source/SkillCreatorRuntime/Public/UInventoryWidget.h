#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ItemStack.h"
#include "UInventoryWidget.generated.h"

class UBorder;
class UTextBlock;
class UCanvasPanel;
class UInventoryComponent;
class UTexture2D;

// 物品欄面板（Z 鍵開關）：10 熱鍵欄 + 20 背包格，支援拖曳交換
UCLASS()
class SKILLCREATORRUNTIME_API UInventoryWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static constexpr int32 TotalSlots  = 30;
    static constexpr int32 HotbarSlots = 10;
    static constexpr int32 Cols        = 5;

    // 外部訂閱：交換請求（HUD 負責實際 swap）
    TDelegate<void(int32, int32)> OnSlotSwapRequested;
    TDelegate<void(int32)>        OnSlotEquipRequested;

    // 2026-06-23：跨欄拖曳（UChestWidget 用，docs/plan-item-crafting-system.md §六 UI 設計）。
    // SetPairedWidget() 設定後，drop 在自己範圍外、但落在 PairedWidget 範圍內時觸發。
    TDelegate<void(int32 SrcSlot, int32 DstSlot)> OnCrossSwapRequested;
    void SetPairedWidget(UInventoryWidget* Other) { PairedWidget = Other; }

    // 2026-12-27：把背包的裝備拖到裝備欄格子上（SetEquipTarget 設定後，drop 在背包範圍外、落在裝備欄某格時觸發）
    TDelegate<void(int32 SrcSlot, FName EquipSlotId)> OnEquipDropRequested;
    void SetEquipTarget(class UEquipmentWidget* Target);   // 實作在 .cpp（標頭裡 UEquipmentWidget 只有前置宣告，不能對 TWeakObjectPtr 賦值）

    void Refresh(const UInventoryComponent* Inv);

    // HUD 版面（docs/plan-hud-ui-layout.md U4）：面板放到指定矩形（設計像素），格子改成橫列重排
    // （Cols×Rows、正方形格子 Cell，置中；標題列在上方；原本的「熱鍵欄／背包」兩個小標籤隱藏）
    void ApplyLayoutRect(FVector2D Pos, FVector2D Size, int32 InCols, int32 InRows, float Cell, float HeaderH);

    // 顯示懸停提示（由 ASkillCreatorHUD 控制）
    void ShowFloatTooltip(const FString& Text, FVector2D ScreenPos);
    void HideFloatTooltip();

    // 公開給 PairedWidget 跨欄查詢用（原本只給自己內部用）
    int32 GetSlotUnderMouse() const;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Delta) override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Ev) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& Ev) override;

private:
    // 版面用（NativeOnInitialized 建立時記下）
    TObjectPtr<class UCanvasPanelSlot> PanelSlotRef = nullptr;
    TObjectPtr<UTextBlock> TitleLabelRef = nullptr, HotLabelRef = nullptr, BagLabelRef = nullptr;
    // 30 格
    TArray<TObjectPtr<UBorder>>    SlotBorders;
    TArray<TObjectPtr<UBorder>>    IconBorders;
    TArray<TObjectPtr<UTextBlock>> CountLabels;

    // 拖曳狀態
    int32 DragSrcSlot = -1;
    TObjectPtr<UBorder>    DragFloatIcon = nullptr;

    // 懸停 tooltip（本地快速顯示）
    TObjectPtr<UBorder>    TooltipPanel = nullptr;
    TObjectPtr<UTextBlock> TooltipText  = nullptr;

    // 快取上次渲染的資料
    TArray<FItemStack> CachedSlots;
    int32 CachedActiveIdx = 0;

    TWeakObjectPtr<UInventoryWidget> PairedWidget;
    TWeakObjectPtr<class UEquipmentWidget> EquipTarget;

    // 圖示貼圖快取：首次載入後保存結果（含 nullptr=查過沒找到），避免每幀 LoadObject
    UPROPERTY()
    TMap<EItemId, TObjectPtr<UTexture2D>> IconCache;

    FLinearColor GetItemColor(EItemId Id) const;
    UTexture2D*  GetOrLoadIcon(EItemId Id);
    void RefreshSlot(int32 Idx);
};
