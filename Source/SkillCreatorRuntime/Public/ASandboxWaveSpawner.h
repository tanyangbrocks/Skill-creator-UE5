#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ASandboxEnemy.h"
#include "ASandboxWaveSpawner.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWaveStarted, int32, WaveNumber);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWaveCleared, int32, WaveNumber);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAllWavesCleared);

UCLASS()
class SKILLCREATORRUNTIME_API ASandboxWaveSpawner : public AActor
{
    GENERATED_BODY()

public:
    ASandboxWaveSpawner();
    virtual void BeginPlay() override;

    UFUNCTION(BlueprintCallable)
    void StartWaves();

    UPROPERTY(BlueprintAssignable)
    FOnWaveStarted  OnWaveStarted;

    UPROPERTY(BlueprintAssignable)
    FOnWaveCleared  OnWaveCleared;

    UPROPERTY(BlueprintAssignable)
    FOnAllWavesCleared OnAllWavesCleared;

    int32 GetCurrentWave() const { return CurrentWave; }
    int32 GetAliveCount()  const { return AliveCount; }

private:
    static constexpr int32 TotalWaves     = 10;
    static constexpr float BetweenWaveSec = 3.f;
    static constexpr float ArenaHalf      = 900.f;

    int32 CurrentWave = 0;
    int32 AliveCount  = 0;
    bool  bStarted    = false;

    FTimerHandle NextWaveTimer;

    void SpawnWave(int32 WaveIndex);
    void OnEnemyDied(ASandboxEnemy* Enemy);
    void CheckWaveCleared();

    // spawn points: 8 positions around the arena edge
    TArray<FVector> SpawnPoints;
};
