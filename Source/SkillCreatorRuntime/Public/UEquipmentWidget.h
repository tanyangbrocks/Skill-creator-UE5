#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ItemId.h"
#include "UEquipmentWidget.generated.h"

class UBorder;
class UTextBlock;
class UVerticalBox;
class UEquipmentComponent;
class UEquipmentSlotWidget;

// 裝備欄面板（X 鍵開關）。2026-06-23：欄位數量改成動態依 FEquipmentSlotRegistry::GetAll()
// 建立，不再寫死 3 槽——新增裝備欄只需要在登錄表加一行，這個類別完全不用改。
UCLASS()
class SKILLCREATORRUNTIME_API UEquipmentWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    // 請求卸下裝備（HUD 負責實際卸下）；FName = FEquipmentSlotRegistry 的 Id
    TDelegate<void(FName)> OnUnequipRequested;

    void Refresh(const UEquipmentComponent* Equip);

    // 滑鼠目前在哪個裝備欄格子上（拖曳裝備用；沒有回 NAME_None）
    FName GetSlotUnderMouse() const;

    // 2026-12-27：從裝備欄拖回背包。SetInventoryTarget 設定後，拖曳裝備欄的裝備、放在背包某一格時觸發（HUD 負責實際移動）
    TDelegate<void(FName EquipSlotId, int32 BagIndex)> OnUnequipDropRequested;
    void SetInventoryTarget(class UInventoryWidget* Target);   // 實作在 .cpp（標頭裡 UInventoryWidget 只有前置宣告，不能對 TWeakObjectPtr 賦值）

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    TObjectPtr<UVerticalBox> SlotList;
    TArray<TObjectPtr<UEquipmentSlotWidget>> SlotWidgets;

    TWeakObjectPtr<class UInventoryWidget> InventoryTarget;
    TMap<FName, EItemId> CachedEquipped;
    TObjectPtr<UBorder> DragIcon = nullptr;
    FName     DragSlot;               // 正在按住的裝備欄格（NAME_None＝沒有）
    FVector2D DragStartPos = FVector2D::ZeroVector;
    bool      bDragActive = false;    // 移動超過 6 像素才算拖曳（否則維持原本「點一下卸下」）
    bool      bWasMouseDown = false;

    TObjectPtr<UBorder>    TooltipPanel = nullptr;
    TObjectPtr<UTextBlock> TooltipText  = nullptr;
};
