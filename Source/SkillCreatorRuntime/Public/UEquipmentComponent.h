#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemId.h"
#include "EquipmentSlot.h"
#include "UEquipmentComponent.generated.h"

class UInventoryComponent;

// 裝備欄組件（對應 Godot PlayerEquipment.cs）。
// 2026-06-23：從固定欄位（WeaponId/ArmorId/AccessoryId）改成 TMap<FName,EItemId>，
// 欄位數量完全由 FEquipmentSlotRegistry 決定，新增欄位不需要改這個類別。
// 武器不再是裝備欄的一種（見 docs/plan-item-crafting-system.md §衝突2），
// GetTotalAtkMult() 改成查熱鍵欄目前選中物品，不查裝備欄。
UCLASS(ClassGroup=SkillCreator, meta=(BlueprintSpawnableComponent))
class SKILLCREATORRUNTIME_API UEquipmentComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UEquipmentComponent();

    UPROPERTY(VisibleAnywhere, Category="Equipment")
    TMap<FName, EItemId> EquippedBySlot;

    // 查詢單一欄位目前裝備的物品（未裝備回傳 EItemId::None）
    EItemId GetEquipped(FName SlotId) const;   // 2026-12-25：EItemId 改 uint16，不再暴露給 Blueprint

    // ── 計算屬性（套用裝備加成；DefFlat/MpBonus 加總全部裝備欄）─────
    UFUNCTION(BlueprintPure, Category="Equipment") float GetTotalDefFlat()  const;
    UFUNCTION(BlueprintPure, Category="Equipment") float GetTotalMpBonus()  const;
    // 身上裝備的質量總和（kg；FItemData::Mass）。加進玩家有效質量（你已定，2026-12-25）
    float GetTotalEquipmentMass() const;
    // 命中部位的物理防禦（直接加、不乘係數；玩家與 NPC 共用）：頭盔→頭、鎧甲→軀幹與臂、褲子→腿上半、鞋子→腿下半。
    // 整體（沒指定部位）＝各件防禦乘面積比例加總
    float GetPartPhysicalDefense(FName PartId, float YFracInPart) const;
    float GetAveragePhysicalDefense() const;

    // 從背包熱鍵欄槽位裝備，舊裝備退回背包（依 FItemData.EquipSlot 決定要裝到哪個欄位）
    UFUNCTION(BlueprintCallable, Category="Equipment")
    bool TryEquip(UInventoryComponent* Inv, int32 HotbarIndex);

    // 拖曳裝備到指定欄位（2026-12-27）：物品的裝備欄位必須等於 SlotId 才裝；原本有裝備就換下退回背包
    bool TryEquipToSlot(UInventoryComponent* Inv, int32 HotbarIndex, FName SlotId);

    // 拖曳裝備欄的裝備到背包格（2026-12-27）：背包格是空的就放進去；是同欄位的裝備就互換；其他退回背包第一個空格
    bool TryUnequipToBagSlot(UInventoryComponent* Inv, FName SlotId, int32 BagIndex);

    // 卸下裝備退回背包
    UFUNCTION(BlueprintCallable, Category="Equipment")
    bool TryUnequip(UInventoryComponent* Inv, FName SlotId);
};
