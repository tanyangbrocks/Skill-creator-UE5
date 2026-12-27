#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "USurvivalComponent.generated.h"

class ICombatant;
class UCharacterStateComponent;
class USpecialStatusComponent;
class UInventoryComponent;
class AVoxelWorldActor;
class FTileWorld3D;

// 共用生存系統（2026-12-26）：玩家與 NPC 用同一份規則。
// 數值本身（飽足／口渴／氧氣／體力…）仍放在 UCharacterStateComponent；這個組件負責「規則」：
//   · 身體各部位泡水判定（頭→氧氣、軀幹→游泳、腿→涉水）
//   · 每幀推進狀態、飽足不足加虛弱、飽足 0 套飢餓、氧氣 0 套窒息
//   · 進食（固定 1 秒；結束才消耗與生效；被打斷取消）
//   · 喝水（站在水邊每秒恢復口渴）
// 原本這些規則散在 ASkillCreatorCharacter::Tick 與食用函式裡，現在玩家改呼叫這裡，NPC 也掛同一個組件。
// 擁有者要在 BeginPlay 前（建構子或 BeginPlay）呼叫 Bind() 傳入自己的 ICombatant（純 C++ 介面，不能 Cast）。
UCLASS(ClassGroup=SkillCreator, meta=(BlueprintSpawnableComponent))
class SKILLCREATORRUNTIME_API USurvivalComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    USurvivalComponent();

    // 綁定擁有者（取得身體方盒、血量、元素光環）。傷害槽：生存傷害（口渴危急等）怎麼扣由擁有者決定（繞過防禦）
    void Bind(ICombatant* InSelf, TFunction<void(float)> InDamageSink);

    // 擁有者特有的附帶效果（玩家：法力；NPC：不設）
    TFunction<void(float)>         OnFoodMp;
    // 進食被打斷時通知（玩家用來顯示提示）
    TFunction<void(const TCHAR*)>  OnEatInterrupted;

    // ── 每幀 ──
    // bInCombat：體力／精力消耗用。回傳 void；生存傷害已經由 DamageSink 扣掉
    void TickSurvival(float DeltaTime, bool bInCombat);

    // ── 身體泡水（TickSurvival 內部每幀呼叫；也公開給擁有者讀）──
    bool bHeadInWater = false, bTorsoInWater = false, bLegsInWater = false;
    void UpdateBodyWater();

    // ── 進食 ──
    static constexpr float EatSeconds = 1.f;
    bool  bEating  = false;
    float EatTimer = 0.f;
    int32 EatSlot  = -1;
    // bRequireActiveHotbar：玩家要求「手持的就是正在吃的那格」，換手持物就中斷；NPC 不需要
    bool BeginEat(int32 Slot, bool bInRequireActiveHotbar);
    void CancelEat(const TCHAR* Why);
    // 物品欄裡第一個適合現在需求的食物槽：bWantDrink＝true 找 FoodThirst>0 的；否則找 FoodSatiety>0 的。找不到 -1
    int32 FindFoodSlot(bool bWantDrink) const;

    // ── 喝水 ──
    static constexpr float DrinkPerSec = 20.f;   // 站在水邊每秒恢復的口渴【我補的，待確認】
    void DrinkTick(float DeltaTime);
    // 身邊（身體方盒周圍 ReachTiles 內、腳下往上 3 格）有沒有水；有就回傳最近水格
    // Stride＞1＝取樣間隔（找遠處用，省效能；水體通常夠大不會被漏掉）
    bool FindWaterWithin(int32 ReachTiles, int32 Stride, FIntVector& OutWater) const;

    // 需求狀態（NPC AI 用）
    bool NeedsFood(float Below) const;
    bool NeedsWater(float Below) const;

private:
    ICombatant* Self = nullptr;
    TFunction<void(float)> DamageSink;
    bool  bRequireActiveHotbar = false;
    float HungerWeakTimer = 0.f;

    UCharacterStateComponent* GetState() const;
    USpecialStatusComponent*  GetStatus() const;
    UInventoryComponent*      GetInv() const;
    FTileWorld3D*             GetTW() const;
    void FinishEat();
    void TickEat(float DeltaTime);
};
