#include "USurvivalComponent.h"
#include "DiagLog.h"
#include "EmotionHooks.h"
#include "ICombatant.h"
#include "UCharacterStateComponent.h"
#include "USpecialStatusComponent.h"
#include "AbnormalStatusEffects.h"
#include "UInventoryComponent.h"
#include "UElementalAuraComponent.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialRegistry.h"
#include "ItemRegistry.h"
#include "WorldScale.h"
#include "BodyPart.h"

USurvivalComponent::USurvivalComponent()
{
    PrimaryComponentTick.bCanEverTick = false;   // 由擁有者的 Tick 呼叫 TickSurvival（順序固定）
}

void USurvivalComponent::Bind(ICombatant* InSelf, TFunction<void(float)> InDamageSink)
{
    Self = InSelf;
    DamageSink = MoveTemp(InDamageSink);
}

UCharacterStateComponent* USurvivalComponent::GetState()  const { return GetOwner() ? GetOwner()->FindComponentByClass<UCharacterStateComponent>() : nullptr; }
USpecialStatusComponent*  USurvivalComponent::GetStatus() const { return Self ? Self->GetSpecialStatusComp() : nullptr; }
UInventoryComponent*      USurvivalComponent::GetInv()    const { return GetOwner() ? GetOwner()->FindComponentByClass<UInventoryComponent>() : nullptr; }
FTileWorld3D* USurvivalComponent::GetTW() const
{
    AVoxelWorldActor* VW = GetWorld() ? AVoxelWorldActor::FindInWorld(GetWorld()) : nullptr;
    return VW ? VW->GetTileWorld() : nullptr;
}

// ── 身體泡水判定（原 ASkillCreatorCharacter::UpdateBodyWater，改成對任何 ICombatant）──
void USurvivalComponent::UpdateBodyWater()
{
    bHeadInWater = bTorsoInWater = bLegsInWater = false;
    if (!Self) { SC_EXIT(RuntimeExit, "USurvivalComponent::UpdateBodyWater", "Self"); return; }
    FTileWorld3D* TW = GetTW();
    if (!TW) { SC_EXIT(RuntimeExit, "USurvivalComponent::UpdateBodyWater", "TW"); return; }
    const FBodyBoxTile B = Self->GetBodyBoxTile();
    if (!B.bValid) { SC_EXIT(RuntimeExit, "USurvivalComponent::UpdateBodyWater", "B_bValid"); return; }
    const FBodyPartTable& Tab = Self->GetBodyPartTable();
    auto Wet = [&](FName PartId) -> bool
    {
        const FBodyPartDef* P = Tab.Find(PartId);
        if (!P) { SC_EXIT(RuntimeExit, "USurvivalComponent::UpdateBodyWater", "P"); return false; }
        const float G = static_cast<float>(WorldScale::GrainCurrent);
        const float YMid = 0.5f * (P->Y0 + P->Y1);
        const float XMid = 0.5f * (P->X0 + P->X1);
        const float ZMid = (P->Z0 > -50.f && P->Z1 < 50.f) ? 0.5f * (P->Z0 + P->Z1) : 0.f;
        const FVector2D Fw = B.FacingXZ.IsNearlyZero() ? FVector2D(1.0, 0.0) : B.FacingXZ.GetSafeNormal();
        const FVector2D Rt(-Fw.Y, Fw.X);
        const FVector2D XZ = FVector2D(B.FeetTile.X, B.FeetTile.Z) + Rt * (XMid * G) + Fw * (ZMid * G);
        const int32 TX = FMath::RoundToInt(XZ.X);
        const int32 TY = FMath::RoundToInt(B.FeetTile.Y - YMid * G);
        const int32 TZ = FMath::RoundToInt(XZ.Y);
        return FMaterialRegistry::IsWater(TW->GetTile(TX, TY, TZ));
    };
    bHeadInWater  = Wet(BodyPartId::Head);
    bTorsoInWater = Wet(BodyPartId::Torso);
    bLegsInWater  = Wet(BodyPartId::LegL);
}

// ── 每幀（原 ASkillCreatorCharacter::Tick 的生存區塊）──
void USurvivalComponent::TickSurvival(float DeltaTime, bool bInCombat)
{
    UCharacterStateComponent* State = GetState();
    if (!State || !Self) { SC_EXIT(RuntimeExit, "USurvivalComponent::TickSurvival", "State_Self"); return; }
    USpecialStatusComponent* Status = GetStatus();

    UpdateBodyWater();
    State->bIsOxygenDeprived = bHeadInWater;   // 頭在水裡才消耗氧氣
    float SurvivalDamage = State->TickState(DeltaTime, bInCombat);

    if (Status)
    {
        // 氧氣歸零 → 窒息狀態接管傷害（不能與 StateComp 的氧氣危急傷害同時生效）
        const bool bSuffocating = State->IsSuffocating();
        const bool bHasSuff     = Status->HasStatus(AbnormalStatusId::Suffocation);
        if (bSuffocating && !bHasSuff)       Status->ApplyStatus(MakeUnique<FSuffocationStatus>());
        else if (!bSuffocating && bHasSuff)  Status->RemoveStatus(AbnormalStatusId::Suffocation);
        else if (bSuffocating && bHasSuff)
            SurvivalDamage = FMath::Max(0.f, SurvivalDamage - UCharacterStateComponent::OxygenCriticalDamage * DeltaTime);
    }

    TickEat(DeltaTime);

    // 飽足不足（docs/設定-食物與藥水.md §八）：<30 每 3 秒加 1 層虛弱；＝0 套「飢餓」
    if (Status)
    {
        if (State->IsHungerWeak())
        {
            HungerWeakTimer -= DeltaTime;
            if (HungerWeakTimer <= 0.f)
            {
                Status->ApplyStatus(MakeUnique<FWeaknessStatus>());
                HungerWeakTimer = UCharacterStateComponent::HungerWeakInterval;
            }
        }
        else HungerWeakTimer = 0.f;

        const bool bStarving = State->IsStarving();
        const bool bHasStarv = Status->HasStatus(AbnormalStatusId::Starvation);
        if (bStarving && !bHasStarv)       Status->ApplyStatus(MakeUnique<FStarvationStatus>());
        else if (!bStarving && bHasStarv)  Status->RemoveStatus(AbnormalStatusId::Starvation);
    }

    if (SurvivalDamage > 0.f && DamageSink) DamageSink(SurvivalDamage);
}

// ── 進食（固定 1 秒；2026-12-25）──
bool USurvivalComponent::BeginEat(int32 Slot, bool bInRequireActiveHotbar)
{
    UInventoryComponent* Inv = GetInv();
    UCharacterStateComponent* State = GetState();
    if (bEating || !Inv || !State || !Inv->Slots.IsValidIndex(Slot) || Inv->Slots[Slot].IsEmpty()) { SC_EXIT(RuntimeExit, "USurvivalComponent::BeginEat", "bEating_Inv_State_Inv_Slots_IsValidIndex_Slot_Inv_Slots_"); return false; }
    if (!FItemRegistry::Get(Inv->Slots[Slot].ItemId).bIsFood) { SC_EXIT(RuntimeExit, "USurvivalComponent::BeginEat", "FItemRegistry_Get_Inv_Slots_Slot_ItemId_bIsFood"); return false; }
    if (State->Hunger >= UCharacterStateComponent::MaxHunger) { SC_EXIT(RuntimeExit, "USurvivalComponent::BeginEat", "State_Hunger_UCharacterStateComponent_MaxHunger"); return false; }
    bEating = true; EatTimer = EatSeconds; EatSlot = Slot; bRequireActiveHotbar = bInRequireActiveHotbar;
    return true;
}

void USurvivalComponent::CancelEat(const TCHAR* Why)
{
    bEating = false; EatTimer = 0.f; EatSlot = -1;
    if (OnEatInterrupted && Why) OnEatInterrupted(Why);
}

void USurvivalComponent::TickEat(float DeltaTime)
{
    if (!bEating) { SC_EXIT(RuntimeExit, "USurvivalComponent::TickEat", "bEating"); return; }
    UInventoryComponent* Inv = GetInv();
    // 中斷條件【我補的，待確認】：死亡、（玩家）換了手持物、食物沒了、被行動封鎖（暈眩、結凍等）
    const bool bSlotOk = Inv && Inv->Slots.IsValidIndex(EatSlot) && !Inv->Slots[EatSlot].IsEmpty()
        && FItemRegistry::Get(Inv->Slots[EatSlot].ItemId).bIsFood
        && (!bRequireActiveHotbar || Inv->ActiveHotbarIndex == EatSlot);
    if (!Self || !Self->IsAlive() || !bSlotOk) { SC_EXIT(RuntimeExit, "USurvivalComponent::TickEat", "Self_Self_IsAlive_bSlotOk"); CancelEat(TEXT("吃到一半被打斷")); return; }
    if (USpecialStatusComponent* St = GetStatus())
        if (St->bIsImmobilized) { SC_EXIT(RuntimeExit, "USurvivalComponent::TickEat", "St_bIsImmobilized"); CancelEat(TEXT("吃到一半被打斷")); return; }
    EatTimer -= DeltaTime;
    if (EatTimer <= 0.f) FinishEat();
}

void USurvivalComponent::FinishEat()
{
    const int32 Idx = EatSlot;
    bEating = false; EatTimer = 0.f; EatSlot = -1;
    UInventoryComponent* Inv = GetInv();
    UCharacterStateComponent* State = GetState();
    if (!Inv || !State || !Self || !Inv->Slots.IsValidIndex(Idx) || Inv->Slots[Idx].IsEmpty()) { SC_EXIT(RuntimeExit, "USurvivalComponent::FinishEat", "Inv_State_Self_Inv_Slots_IsValidIndex_Idx_Inv_Slots_Idx_"); return; }
    const FItemData FoodData = FItemRegistry::Get(Inv->Slots[Idx].ItemId);
    if (!FoodData.bIsFood) { SC_EXIT(RuntimeExit, "USurvivalComponent::FinishEat", "FoodData_bIsFood"); return; }
    Inv->Consume(Idx, 1);
    // 順序：先恢復飽足並解除飢餓，附帶回血才結算（飢餓期間回血無效；我補的，待確認）
    State->RestoreHunger(FoodData.FoodSatiety);
    if (FoodData.FoodThirst > 0.f) State->RestoreThirst(FoodData.FoodThirst);
    if (State->Hunger > 0.f)
        if (USpecialStatusComponent* St = GetStatus()) St->RemoveStatus(AbnormalStatusId::Starvation);
    if (FoodData.FoodHeal > 0.f) Self->RestoreHp(FoodData.FoodHeal);
    if (FoodData.FoodSatiety >= 25.f) EmotionHooks::Send(Self ? Self->AsActor() : nullptr, TEXT("ate_liked"));   // 情緒：吃了頓像樣的（飽足 ≥25；好吃／難吃的偏好資料還沒有，先用份量代替）
    if (FoodData.FoodMp > 0.f && OnFoodMp) OnFoodMp(FoodData.FoodMp);
    if (FoodData.Element != ESkillElementType::None)
        if (UElementalAuraComponent* Aura = Self->GetAuraComp())
            Aura->ApplyImmediate(FoodData.Element, UElementalAuraComponent::DefaultAuraDuration, Self->AsElementalTarget());
}

int32 USurvivalComponent::FindFoodSlot(bool bWantDrink) const
{
    const UInventoryComponent* Inv = GetInv();
    if (!Inv) { SC_EXIT(RuntimeExit, "USurvivalComponent::FindFoodSlot", "Inv"); return -1; }
    for (int32 i = 0; i < Inv->Slots.Num(); ++i)
    {
        if (Inv->Slots[i].IsEmpty()) { SC_EXIT(RuntimeExit, "USurvivalComponent::FindFoodSlot", "Inv_Slots_i_IsEmpty"); continue; }
        const FItemData& D = FItemRegistry::Get(Inv->Slots[i].ItemId);
        if (!D.bIsFood) { SC_EXIT(RuntimeExit, "USurvivalComponent::FindFoodSlot", "D_bIsFood"); continue; }
        if (bWantDrink ? D.FoodThirst > 0.f : D.FoodSatiety > 0.f) { SC_EXIT(RuntimeExit, "USurvivalComponent::FindFoodSlot", "bWantDrink_D_FoodThirst_0_f_D_FoodSatiety_0_f"); return i; }
    }
    return -1;
}

// ── 喝水 ──
void USurvivalComponent::DrinkTick(float DeltaTime)
{
    if (UCharacterStateComponent* State = GetState()) State->RestoreThirst(DrinkPerSec * DeltaTime);
}

bool USurvivalComponent::FindWaterWithin(int32 ReachTiles, int32 Stride, FIntVector& OutWater) const
{
    FTileWorld3D* TW = GetTW();
    if (!TW || !Self) { SC_EXIT(RuntimeExit, "USurvivalComponent::FindWaterWithin", "TW_Self"); return false; }
    const FGridPos P = Self->GetPosition();
    int32 BestD = TNumericLimits<int32>::Max();
    // 垂直：往上 1 格到往下 3 格（UE5 的 Y 往下增加；池塘水面通常比腳邊地面低 1～3 格）；水平 ReachTiles 內
    Stride = FMath::Max(1, Stride);
    for (int32 dy = -1; dy <= 3; ++dy)
        for (int32 dx = -ReachTiles; dx <= ReachTiles; dx += Stride)
            for (int32 dz = -ReachTiles; dz <= ReachTiles; dz += Stride)
            {
                if (!FMaterialRegistry::IsWater(TW->GetTile(P.X + dx, P.Y + dy, P.Z + dz))) { SC_EXIT(RuntimeExit, "USurvivalComponent::FindWaterWithin", "FMaterialRegistry_IsWater_TW_GetTile_P_X_dx_P_Y_dy_P_Z_d"); continue; }
                const int32 D = dx * dx + dz * dz;
                if (D < BestD) { BestD = D; OutWater = FIntVector(P.X + dx, P.Y + dy, P.Z + dz); }
            }
    return BestD != TNumericLimits<int32>::Max();
}

bool USurvivalComponent::NeedsFood(float Below) const
{
    const UCharacterStateComponent* S = GetState();
    return S && S->Hunger <= Below;
}
bool USurvivalComponent::NeedsWater(float Below) const
{
    const UCharacterStateComponent* S = GetState();
    return S && S->Thirst <= Below;
}
