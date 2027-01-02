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
    // 命中地形回調（2027-01-02）：撞上實心格消失時呼叫一次（反彈不算）。由 USpellCaster 設定，把「命中點＋元素」「命中點＋爆破請求」交給世界與地形破壞系統；投射物本身不負責燃燒或破壞
    TFunction<void(FGridPos)> OnHitTerrain;
    // 穿透（刻印〔穿透〕，2026-12-27）：還能再穿過幾個敵人；> 0 時命中後不消失、數字減一。已穿過的敵人在身體離開前不會重複命中。
    int32 PierceRemaining = 0;
    TSet<TWeakObjectPtr<AActor>> PiercedActors;
    // 反彈（刻印〔反彈〕，投射物修飾，2026-12-28）：還能再反彈幾次。碰到固定材質（含放置物，它們也是實心 tile）、會撞上的非敵對實體時反彈；
    // 命中敵人照常造成傷害並消失（或穿透）。次數用完後撞上實心 tile 才消失。
    int32 BouncesRemaining = 0;
    // 追蹤（刻印〔追蹤〕，投射物修飾，2026-12-28）：> 0 時自動追蹤附近最近的敵對實體；數字越大轉向越快（【我補的】轉向速率＝強度×2／秒）
    float HomingStrength = 0.f;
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

    // ── 追蹤三級、路徑改變、專屬動作（2026-12-31；docs/設定-戰技與投射物修飾.md）──
    FName HomingLevel;                    // small／long／absolute；空＝沒有（或舊式追蹤 HomingStrength）
    TWeakObjectPtr<AActor> LockedTarget;  // 長期／絕對追蹤鎖定的目標（施放時準星指的）
    FName PathName;                       // 路徑改變（pingpong…）；空＝直線
    uint32 PathSeed = 0;
    float SpeedMul = 1.f;                 // 投射物加速累加後的倍率（上限 ×4）
    void ApplySpeedPercent(float Percent);
    void RotateDir(TCHAR Axis, float Degrees);   // 路徑變換：以 tile 座標軸（x、z 水平，y 垂直）旋轉前進方向
    void PhaseJump(float Units);                 // 相位躍遷：向前躍遷 X 格（可穿牆；落在實心裡就往前推到第一個空位）
    void ResetPathAnchor() { bPathInit = false; }

    // ── 投射物分裂（2026-12-31；docs/設定-定義圖騰與呼叫.md §六）──
    int32 Generation = 0;          // 世代：原投射物＝0，每分裂一次＋1
    float DamageScale = 1.f;       // 傷害倍率：分裂後每個＝原傷害÷N（連乘）
    // 依傷害倍率做出命中處理函式（由 USpellCaster 設定；分裂產物用它重新做命中處理）
    TFunction<TFunction<void(ICombatant*, FGridPos)>(float Scale)> HitFactory;
    // 結束回呼：命中敵人（Hit 非空）或撞上實心 tile／落地時，在消失之前呼叫一次（定義圖騰的〔等待命中〕靠它繼續）
    TFunction<void(ICombatant* Hit, FGridPos Pos)> OnEnded;
    // 分裂：飛裂成 N 個（沿原方向的圓錐內均勻散開），原投射物消失；回傳新投射物（回呼與定義圖騰由呼叫端接上）
    TArray<ASpellProjectile*> SplitInto(int32 N);

protected:
    // ABaseProjectile interface
    virtual void OnTileEntered(FGridPos NewTile) override;
    virtual void OnHitSolidTile(FGridPos TilePos) override;
    virtual void OnBeforeStep() override;

private:
    bool IsSolidTile(const FGridPos& P) const;
    bool BounceOffSolid(const FGridPos& HitTile);
    void BounceOffEntity();
    // 偏折護盾（2026-12-28）：目標有偏折護盾，且投射物在它正前方 120° 內，就把投射物彈回去（不造成傷害）。bFlipOwner＝偏折後換成目標的，可打到原發射者
    bool TryDeflect(class ICombatant* Target, bool bFlipOwner);
    TWeakObjectPtr<AActor> HomingTarget;
    float RetargetTimer = 0.f;
    bool StepLegacyHoming();    // 舊式追蹤（強度數字）；有在轉向就回傳 true
    bool StepLevelHoming();     // 三級追蹤；有目標在轉向就回傳 true
    void TickPath();            // 路徑改變：沒有在追蹤時才套用
    bool IsGhost() const;       // 絕對追蹤：穿透一切直到命中鎖定的目標
    bool bPathInit = false;
    FVector PathAnchor = FVector::ZeroVector, PathDir = FVector::ZeroVector;
    int32 PathStartTiles = 0;
    float BaseMoveInterval = 0.f;
    float GhostAge = 0.f;
};
