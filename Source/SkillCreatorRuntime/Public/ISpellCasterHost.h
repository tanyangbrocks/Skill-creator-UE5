#pragma once
#include "CoreMinimal.h"
#include "ElementType.h"

// 施法器解耦 步驟 1（docs/plan-spellcaster-decouple.md、docs/給電腦端-施法器解耦交接.md）：
// 技能施放層（USpellCaster、SpellHost/*）需要「施法者」提供的能力。以前直接綁 ASkillCreatorCharacter，
// 現在抽成純 C++ 介面（不用 UINTERFACE），玩家實作它；NPC 之後也實作（步驟 4）。
// 每個函式的原始用途與位置見註解（USpellCaster.cpp／SpellHost/*.cpp 的行號為 2026-12-26 版本）。
class AActor;
class ICombatant;
struct FActionBus;
class UInventoryComponent;
class UAbilitySystemComponent;

class ISpellCasterHost
{
public:
    virtual ~ISpellCasterHost() = default;

    // 身分：取代到處傳 ASkillCreatorCharacter*。HostCombatant() 供傷害管線、元素附著（AuraComp）、特殊狀態使用。
    virtual AActor*      HostActor() = 0;
    virtual ICombatant&  HostCombatant() = 0;

    // 朝向與瞄準
    virtual FVector      HostForward() const = 0;       // 水平朝向（接觸命中、扇形等；玩家＝GetActorForwardVector）
    virtual FVector      HostAimDir() const = 0;        // 投射物方向（玩家＝攝影機前向，USpellCaster.cpp:165-168；NPC＝朝目標）
    virtual float        HostAimPitchRad() const = 0;   // 接觸命中的視角仰角，弧度（USpellCaster.cpp:335；玩家＝控制器 Pitch）
    virtual FRotator     HostRotation() const = 0;      // GetActorRotation（瞬移保持朝向，:941、SpellHostSpatial.cpp:71）

    // 等級與資源
    virtual int32        HostLevel() const = 0;         // 能力點上限用（:115）
    virtual bool         HostCannotUseMana() const = 0; // 能量封印（SpecialStatusComp->bCannotUseMP，:118）
    // 原子扣魔法：先全部驗證再統一扣。CostByType 為空時扣 TotalIfUnbound（玩家＝回退到第 0 個魔法槽）。
    // 不足回傳 false 且完全不扣（:122-145 原樣搬進玩家實作）。
    virtual bool         HostTryConsumeMana(const TMap<FName, float>& CostByType, float TotalIfUnbound) = 0;
    virtual void         HostRefundMana(float Amount) = 0;        // 取消技能時退還（SpellHostStats.cpp:50-61）
    virtual float        HostGetHp() const = 0;
    virtual float        HostGetMp() const = 0;
    virtual float        HostGetMaxMp() const = 0;
    // 某能量類別（MP 類型 Id）目前剩多少；Key 為 None 或施法者沒有分類型＝總 MP（技能符文「能量剩餘」讀它；2027-01-01）
    virtual float        HostGetManaOf(FName Key) const { return HostGetMp(); }
    virtual float        HostGetMaxHpBase() const = 0;           // PlayerStatsQuery 的 hpPct 分母（SpellHostStats.cpp:19，用基礎最大生命）
    virtual void         HostTakeSelfDamage(float Amount) = 0;    // 技能的 HP 代價（:479）
    // 體力（單次／持續回復用）。沒有體力的施法者（NPC）維持預設：最大值 0、回復不做事（2026-12-28）
    virtual float        HostGetStamina() const { return 0.f; }
    virtual float        HostGetMaxStamina() const { return 0.f; }
    virtual void         HostRestoreStamina(float Amount) {}
    // 施法成功（法力已扣、進入施放）的那一刻；玩家用來播施法動作（cast_release），NPC 與其他施法者預設不做事
    virtual void         HostOnSpellCast() {}
    virtual void         HostOnChant(bool /*bBegin*/, bool /*bSucceeded*/) {}   // 詠唱開始／結束（有詠唱的技能才會呼叫）；預設不做事

    // 位移
    virtual void         HostTeleportTo(const FVector& WorldLoc, const FRotator& Rot) = 0;   // :939、SpellHostSpatial.cpp:71
    virtual void         HostSetLocation(const FVector& WorldLoc) = 0;                       // :925（傳送式設位置：不掃掠、重設物理）

    // 其它
    virtual FActionBus&  HostActionBus() = 0;                                  // DeathGuard／DamageShield 濾鏡（:464-466、SpellHostStatus.cpp:17）
    virtual ESkillElementType HostWeaponElement() const = 0;                   // 手持武器元素，無則 None（:221、:366）
    virtual const UInventoryComponent* HostInventory() const = 0;              // :588
    virtual UAbilitySystemComponent* HostAbilitySystem() const = 0;            // GAS 狀態套用（SpellHostStatus.cpp:32-34）；沒有 GAS 的施法者回 nullptr
};
