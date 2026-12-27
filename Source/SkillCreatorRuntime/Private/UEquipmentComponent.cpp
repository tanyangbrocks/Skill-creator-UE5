#include "UEquipmentComponent.h"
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
    if (!Inv || !Inv->Slots.IsValidIndex(HotbarIndex)) return false;
    const FItemStack& Stack = Inv->Slots[HotbarIndex];
    if (Stack.IsEmpty()) return false;

    const FItemData& Data = FItemRegistry::Get(Stack.ItemId);
    if (Data.EquipSlot.IsNone()) return false;

    EItemId OldId = GetEquipped(Data.EquipSlot);

    const EItemId NewId = Stack.ItemId;   // 先記下：Consume 後 Stack（槽位的參考）可能已清空
    Inv->Consume(HotbarIndex, 1);
    if (OldId != EItemId::None) Inv->TryAdd(OldId, 1);

    EquippedBySlot.Add(Data.EquipSlot, NewId);
    return true;
}

bool UEquipmentComponent::TryEquipToSlot(UInventoryComponent* Inv, int32 HotbarIndex, FName SlotId)
{
    if (!Inv || !Inv->Slots.IsValidIndex(HotbarIndex) || Inv->Slots[HotbarIndex].IsEmpty()) return false;
    if (FItemRegistry::Get(Inv->Slots[HotbarIndex].ItemId).EquipSlot != SlotId) return false;   // 不是這個欄位的裝備
    return TryEquip(Inv, HotbarIndex);
}

bool UEquipmentComponent::TryUnequipToBagSlot(UInventoryComponent* Inv, FName SlotId, int32 BagIndex)
{
    const EItemId Equipped = GetEquipped(SlotId);
    if (!Inv || Equipped == EItemId::None) return false;
    if (!Inv->Slots.IsValidIndex(BagIndex)) return TryUnequip(Inv, SlotId);

    FItemStack& Dst = Inv->Slots[BagIndex];
    if (Dst.IsEmpty())
    {
        Dst = FItemStack(Equipped, 1);
        EquippedBySlot.Add(SlotId, EItemId::None);
        return true;
    }
    // 目標格是同欄位的裝備：互換（背包的上身，身上的進那一格）
    if (FItemRegistry::Get(Dst.ItemId).EquipSlot == SlotId && Dst.Count == 1)
    {
        const EItemId Incoming = Dst.ItemId;
        Dst = FItemStack(Equipped, 1);
        EquippedBySlot.Add(SlotId, Incoming);
        return true;
    }
    return TryUnequip(Inv, SlotId);   // 放不進那一格：退回背包第一個空格
}

bool UEquipmentComponent::TryUnequip(UInventoryComponent* Inv, FName SlotId)
{
    EItemId Equipped = GetEquipped(SlotId);
    if (Equipped == EItemId::None) return false;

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
    if (PartId == BodyPartId::Head) return D(TEXT("Helmet"));
    if (PartId == BodyPartId::Torso || PartId == BodyPartId::ArmL || PartId == BodyPartId::ArmR) return D(TEXT("Armor"));
    if (PartId == BodyPartId::LegL || PartId == BodyPartId::LegR) return YFracInPart < 0.5f ? D(TEXT("Boots")) : D(TEXT("Pants"));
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
