#pragma once
#include "CoreMinimal.h"
#include "WorldScale.h"
#include "GameFramework/Actor.h"
#include "AEnemy.h"
#include "GridPos.h"
#include "AMobSpawnController.generated.h"

class AEnemyManager;
class AVoxelWorldActor;

// ── 生成表條目（對應 Godot MobTableEntry record）────────────────────────
USTRUCT(BlueprintType)
struct FMobTableEntry
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite) EEnemyType     Type     = EEnemyType::Melee;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) ESpawnCategory Category = ESpawnCategory::Common;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float          Weight   = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) FGridPos       AreaCenter;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32          AreaRadius = 0;
};

// ══════════════════════════════════════════════════════════════════════════
//  AMobSpawnController — 仿 Minecraft 動態野怪生成器
//
//  生成邏輯：玩家附近 MinSpawnDist~MaxSpawnDist tile 隨機找洞穴地板生成。
//  Despawn：Common/Area 敵人超過 DespawnHardDist 立即消除；
//            DespawnSoftDist~DespawnHardDist 區間每秒 SoftDespawnRate 機率消除。
//  SpawnRateMultiplier 可即時調整生成速率（技能 / 道具）。
// ══════════════════════════════════════════════════════════════════════════
UCLASS()
class SKILLCREATORRUNTIME_API AMobSpawnController : public AActor
{
    GENERATED_BODY()
public:
    AMobSpawnController();

    // ── 生成環常數（tile 單位）────────────────────────────────────────
    // 2026-12-25：以格定義（原本 32／128／256／192 tile，只有 2～16 公尺）。【我補的，待確認】出生 24～64 格、軟消失 96 格、硬消失 128 格（電腦端視野半徑約 96 格，出生不超過視野）
    static constexpr int32 MinSpawnDist    = 24 * WorldScale::GrainCurrent;
    static constexpr int32 MaxSpawnDist    = 64 * WorldScale::GrainCurrent;
    static constexpr int32 DespawnHardDist = 128 * WorldScale::GrainCurrent;
    static constexpr int32 DespawnSoftDist = 96 * WorldScale::GrainCurrent;
    static constexpr int32 MaxCommonActive = 8;
    static constexpr float BaseInterval    = 8.f;

    // ── 可編輯生成表 ──────────────────────────────────────────────────
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spawn")
    TArray<FMobTableEntry> MobTable;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Spawn")
    float SpawnRateMultiplier = 1.f;

    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;

    // MobTable 為空時由此填入預設條目；外部可在 Editor 覆寫 MobTable 取代之
    void PopulateDefaultTable();

private:
    static constexpr int32 SpawnTriesPerAttempt = 24;
    static constexpr float SoftDespawnRate      = 0.05f;

    float SpawnTimer = 0.f;

    UPROPERTY() TObjectPtr<AEnemyManager>    CachedEnemyMgr;
    UPROPERTY() TObjectPtr<AVoxelWorldActor> CachedVoxelWorld;

    void  HandleDespawns(const FGridPos& PlayerPos, float DeltaTime);
    const FMobTableEntry* PickEntry() const;
    bool  TryFindSpawnPos(const FGridPos& Player, const FMobTableEntry& Entry, FGridPos& OutPos) const;

    static float HorizDist(const FGridPos& A, const FGridPos& B);
};
