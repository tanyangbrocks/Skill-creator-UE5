#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GridPos.h"
#include "UCombatantRegistrySubsystem.generated.h"

class ICombatant;

// 全域戰鬥參與者登記表（UWorldSubsystem）。
// 所有 ICombatant 實例在 BeginPlay 時呼叫 Register，在 EndPlay 時呼叫 Unregister。
// 取代「只能查 ABeastCharacter」的 AEnemyManager::GetEnemies() 成為統一的敵我查詢入口。
// AEnemyManager 退為純「Beast 生成控制器」，不再作為戰鬥查詢來源。
UCLASS()
class SKILLCREATORRUNTIME_API UCombatantRegistrySubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    // ICombatant 實例在 BeginPlay / EndPlay 呼叫這兩個方法
    void Register(ICombatant* C);
    void Unregister(ICombatant* C);

    // ── 查詢 ─────────────────────────────────────────────────────
    // 回傳佔用該 tile 且 IsHostile()==true 的 ICombatant（無則 nullptr）
    ICombatant* FindHostileAt(FGridPos Pos) const;
    // 佔用該 tile、存活、且 Caster.IsHostileTo(它) 的 ICombatant（投射物判定命中用；施法器解耦 步驟 4）
    ICombatant* FindHostileToAt(FGridPos Pos, const ICombatant& Caster) const;

    // 回傳佔用該 tile 的任何存活 ICombatant（不分敵我，可排除一個，例如自己）；擊退撞實體用
    ICombatant* FindAnyAt(FGridPos Pos, const ICombatant* Exclude = nullptr) const;

    // 回傳場景中所有 IsHostile()==true 且 IsAlive()==true 的 ICombatant
    TArray<ICombatant*> GetAllHostile() const;
    // 場景中所有存活、且 Caster.IsHostileTo(它) 的 ICombatant（技能查「敵人」用；2026-12-27 施法器解耦 步驟 3）
    TArray<ICombatant*> GetAllHostileTo(const ICombatant& Caster) const;
    // 場景中所有存活的 ICombatant（不分敵我，含玩家與 NPC）；領域、雷暴等現象用
    TArray<ICombatant*> GetAllAlive() const;
    // 由 Actor 找對應的 ICombatant（無 RTTI 不可 dynamic_cast；元件從 GetOwner() 取得實體時用）
    ICombatant* FindByActor(const AActor* Actor) const;

private:
    // raw ptr：BeginPlay→EndPlay 期間保證有效；EndPlay 的 Unregister 確保不懸空
    TArray<ICombatant*> Combatants;

    // UPROPERTY GC 保護：持有對應 AActor 的強引用，防止 ICombatant 指向的 Actor 被 GC
    UPROPERTY()
    TSet<TObjectPtr<AActor>> CombatantActorRefs;
};
