#include "UEquipmentComponent.h"
#include "DiagLog.h"
#include "UInventoryComponent.h"
#include "ItemRegistry.h"
#include "GearData.h"
#include "BodyPart.h"

UEquipmentComponent::UEquipmentComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

EItemId UEquipmentComponent::GetEquipped(FName SlotId) const
{
    const EItemId* Found = EquippedBySlot.Find(SlotId);
    return Found ? *Found : EItemId::None;
}

float UEquipmentComponent::GetTotalDefFlat() const
{
    float Total = 0.f;
    for (const auto& Pair : EquippedBySlot)
        if (Pair.Value != EItemId::None)
            Total += FItemRegistry::Get(Pair.Value).DefFlat;
    return Total;
}

float UEquipmentComponent::GetTotalEquipmentMass() const
{
    float Total = 0.f;
    for (const auto& Pair : EquippedBySlot)
        if (Pair.Value != EItemId::None)
            Total += FItemRegistry::Get(Pair.Value).Mass;
    return Total;
}

float UEquipmentComponent::GetTotalMpBonus() const
{
    float Total = 0.f;
    for (const auto& Pair : EquippedBySlot)
        if (Pair.Value != EItemId::None)
            Total += FItemRegistry::Get(Pair.Value).MpBonus;
    return Total;
}

bool UEquipmentComponent::TryEquip(UInventoryComponent* Inv, int32 HotbarIndex)
{
    if (!Inv || !Inv->Slots.IsValidIndex(HotbarIndex)) { SC_EXIT(RuntimeExit, "UEquipmentComponent::TryEquip", "Inv_Inv_Slots_IsValidIndex_HotbarIndex"); return false; }
    const FItemStack& Stack = Inv->Slots[HotbarIndex];
    if (Stack.IsEmpty()) { SC_EXIT(RuntimeExit, "UEquipmentComponent::TryEquip", "Stack_IsEmpty"); return false; }

    const FItemData& Data = FItemRegistry::Get(Stack.ItemId);
    if (Data.EquipSlot.IsNone()) { SC_EXIT(RuntimeExit, "UEquipmentComponent::TryEquip", "Data_EquipSlot_IsNone"); return false; }

    EItemId OldId = GetEquipped(Data.EquipSlot);

    const EItemId NewId = Stack.ItemId;   // 先記下：Consume 後 Stack（槽位的參考）可能已清空
    Inv->Consume(HotbarIndex, 1);
    if (OldId != EItemId::None) Inv->TryAdd(OldId, 1);

    EquippedBySlot.Add(Data.EquipSlot, NewId);
    return true;
}

bool UEquipmentComponent::TryEquipToSlot(UInventoryComponent* Inv, int32 HotbarIndex, FName SlotId)
{
    if (!Inv || !Inv->Slots.IsValidIndex(HotbarIndex) || Inv->Slots[HotbarIndex].IsEmpty()) { SC_EXIT(RuntimeExit, "UEquipmentComponent::TryEquipToSlot", "Inv_Inv_Slots_IsValidIndex_HotbarIndex_Inv_Slots_HotbarI"); return false; }
    if (FItemRegistry::Get(Inv->Slots[HotbarIndex].ItemId).EquipSlot != SlotId) { SC_EXIT(RuntimeExit, "UEquipmentComponent::TryEquipToSlot", "FItemRegistry_Get_Inv_Slots_HotbarIndex_ItemId_EquipSlot"); return false; }
    return TryEquip(Inv, HotbarIndex);
}

bool UEquipmentComponent::TryUnequipToBagSlot(UInventoryComponent* Inv, FName SlotId, int32 BagIndex)
{
    const EItemId Equipped = GetEquipped(SlotId);
    if (!Inv || Equipped == EItemId::None) { SC_EXIT(RuntimeExit, "UEquipmentComponent::TryUnequipToBagSlot", "Inv_Equipped_EItemId_None"); return false; }
    if (!Inv->Slots.IsValidIndex(BagIndex)) { SC_EXIT(RuntimeExit, "UEquipmentComponent::TryUnequipToBagSlot", "Inv_Slots_IsValidIndex_BagIndex"); return TryUnequip(Inv, SlotId); }

    FItemStack& Dst = Inv->Slots[BagIndex];
    if (Dst.IsEmpty())
    {
        Dst = FItemStack(Equipped, 1);
        EquippedBySlot.Add(SlotId, EItemId::None);
        SC_EXIT(RuntimeExit, "UEquipmentComponent::TryUnequipToBagSlot", "Dst_IsEmpty");
        return true;
    }
    // 目標格是同欄位的裝備：互換（背包的上身，身上的進那一格）
    if (FItemRegistry::Get(Dst.ItemId).EquipSlot == SlotId && Dst.Count == 1)
    {
        const EItemId Incoming = Dst.ItemId;
        Dst = FItemStack(Equipped, 1);
        EquippedBySlot.Add(SlotId, Incoming);
        SC_EXIT(RuntimeExit, "UEquipmentComponent::TryUnequipToBagSlot", "FItemRegistry_Get_Dst_ItemId_EquipSlot_SlotId_Dst_Count_");
        return true;
    }
    return TryUnequip(Inv, SlotId);   // 放不進那一格：退回背包第一個空格
}

bool UEquipmentComponent::TryUnequip(UInventoryComponent* Inv, FName SlotId)
{
    EItemId Equipped = GetEquipped(SlotId);
    if (Equipped == EItemId::None) { SC_EXIT(RuntimeExit, "UEquipmentComponent::TryUnequip", "Equipped_EItemId_None"); return false; }

    if (Inv) Inv->TryAdd(Equipped, 1);
    EquippedBySlot.Add(SlotId, EItemId::None);
    return true;
}

float UEquipmentComponent::GetPartPhysicalDefense(FName PartId, float YFracInPart) const
{
    auto D = [this](const TCHAR* Slot) -> float
    {
        const EItemId Id = GetEquipped(FName(Slot));
        return Id == EItemId::None ? 0.f : FItemRegistry::Get(Id).DefFlat;
    };
    if (PartId == BodyPartId::Head) { SC_EXIT(RuntimeExit, "UEquipmentComponent::GetPartPhysicalDefense", "PartId_BodyPartId_Head"); return D(TEXT("Helmet")); }
    if (PartId == BodyPartId::Torso || PartId == BodyPartId::ArmL || PartId == BodyPartId::ArmR) { SC_EXIT(RuntimeExit, "UEquipmentComponent::GetPartPhysicalDefense", "PartId_BodyPartId_Torso_PartId_BodyPartId_ArmL_PartId_Bo"); return D(TEXT("Armor")); }
    if (PartId == BodyPartId::LegL || PartId == BodyPartId::LegR) { SC_EXIT(RuntimeExit, "UEquipmentComponent::GetPartPhysicalDefense", "PartId_BodyPartId_LegL_PartId_BodyPartId_LegR"); return YFracInPart < 0.5f ? D(TEXT("Boots")) : D(TEXT("Pants")); }
    return GetAveragePhysicalDefense();
}

float UEquipmentComponent::GetAveragePhysicalDefense() const
{
    auto D = [this](const TCHAR* Slot) -> float
    {
        const EItemId Id = GetEquipped(FName(Slot));
        return Id == EItemId::None ? 0.f : FItemRegistry::Get(Id).DefFlat;
    };
    return D(TEXT("Helmet")) * GearData::HitShareHelmet + D(TEXT("Armor")) * GearData::HitShareChest
         + D(TEXT("Pants")) * GearData::HitSharePants + D(TEXT("Boots")) * GearData::HitShareBoots;
}
