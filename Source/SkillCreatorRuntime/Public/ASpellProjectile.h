#pragma once
#include "CoreMinimal.h"
#include "ABaseProjectile.h"
#include "GridPos.h"
#include "CharacterStats.h"
#include "ASpellProjectile.generated.h"

class ICombatant;
class ASkillCreatorCharacter;
class ABeastCharacter;

// 離散 tile 移動的技能投射物（繼承 ABaseProjectile 通用移動架構）。
// 命中敵人 → OnHitEnemy 回調（ICombatant*）；命中玩家 → B-3 物理傷害管線（含 S-4 彈反）。
// 敵人查詢改用 UCombatantRegistrySubsystem（取代原本的 AEnemyManager::GetEnemies()）。
UCLASS()
class SKILLCREATORRUNTIME_API ASpellProjectile : public ABaseProjectile
{
    GENERATED_BODY()
public:
    ASpellProjectile();

    // 初始化（由 USpellCaster / UBTTask_AttackPlayer 在 Spawn 後立即呼叫）
    void Init(FGridPos InOrigin, FVector InDir, AVoxelWorldActor* InVoxelWorld);

    UPROPERTY(EditAnywhere, Category="Projectile")
    float BaseDamage = 10.f;

    // 命中敵人回調（ICombatant*；由 USpellCaster 設定，玩家技能用）
    TFunction<void(ICombatant*, FGridPos)> OnHitEnemy;
    // 穿透（刻印〔穿透〕，2026-12-27）：還能再穿過幾個敵人；> 0 時命中後不消失、數字減一。已穿過的敵人在身體離開前不會重複命中。
    int32 PierceRemaining = 0;
    TSet<TWeakObjectPtr<AActor>> PiercedActors;
    // 施法者（USpellCaster 設定）：有設就以「對施法者敵對」判定命中，沒設維持舊的 IsHostile()（2026-12-27 施法器解耦 步驟 4）
    TWeakObjectPtr<AActor> CasterActor;

    // NPC／敵人發射、命中玩家時的回調（設了就取代下面預設的物理傷害；NPC 技能用，2026-12-26）
    TFunction<void(ICombatant*, FGridPos)> OnHitPlayer;

    // 敵人投射物：走 B-3 管線所需資訊
    TWeakObjectPtr<ASkillCreatorCharacter> PlayerTarget;
    FCharacterStats AttackerStats;
    bool bUseAttackerStats = false;
    TWeakObjectPtr<ABeastCharacter> OriginEnemy; // S-4 彈反凍結目標（投射物發射者）

    bool IsAlive() const { return IsValid(this); }

protected:
    // ABaseProjectile interface
    virtual void OnTileEntered(FGridPos NewTile) override;
};
