#include "ASandboxWaveSpawner.h"

ASandboxWaveSpawner::ASandboxWaveSpawner()
{
    PrimaryActorTick.bCanEverTick = false;

    // 競技場八個邊緣生成點
    SpawnPoints = {
        FVector( ArenaHalf,  0.f,        50.f),
        FVector(-ArenaHalf,  0.f,        50.f),
        FVector( 0.f,        ArenaHalf,  50.f),
        FVector( 0.f,       -ArenaHalf,  50.f),
        FVector( ArenaHalf,  ArenaHalf,  50.f),
        FVector(-ArenaHalf,  ArenaHalf,  50.f),
        FVector( ArenaHalf, -ArenaHalf,  50.f),
        FVector(-ArenaHalf, -ArenaHalf,  50.f),
    };
}

void ASandboxWaveSpawner::BeginPlay()
{
    Super::BeginPlay();
}

void ASandboxWaveSpawner::StartWaves()
{
    if (bStarted) return;
    bStarted = true;
    CurrentWave = 0;
    SpawnWave(1);
}

void ASandboxWaveSpawner::SpawnWave(int32 WaveIndex)
{
    CurrentWave = WaveIndex;
    const int32 Count = 3 + (WaveIndex - 1) * 2;
    const float HpMult = 1.f + (WaveIndex - 1) * 0.15f;
    AliveCount = 0;

    UE_LOG(LogTemp, Log, TEXT("[WaveSpawner] 第 %d 波 開始，生成 %d 隻 (HP×%.2f)"),
        WaveIndex, Count, HpMult);
    OnWaveStarted.Broadcast(WaveIndex);

    UWorld* W = GetWorld();
    if (!W) return;

    FActorSpawnParameters SP;
    SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

    for (int32 i = 0; i < Count; ++i)
    {
        const FVector& Pos = SpawnPoints[i % SpawnPoints.Num()];
        ASandboxEnemy* Enemy = W->SpawnActor<ASandboxEnemy>(
            ASandboxEnemy::StaticClass(), FTransform(FRotator::ZeroRotator, Pos), SP);
        if (!Enemy) continue;

        Enemy->MaxHp = 60.f * HpMult;
        Enemy->OnDied.AddDynamic(this, &ASandboxWaveSpawner::OnEnemyDied);
        ++AliveCount;
    }
}

void ASandboxWaveSpawner::OnEnemyDied(ASandboxEnemy* /*Enemy*/)
{
    --AliveCount;
    CheckWaveCleared();
}

void ASandboxWaveSpawner::CheckWaveCleared()
{
    if (AliveCount > 0) return;

    UE_LOG(LogTemp, Log, TEXT("[WaveSpawner] 第 %d 波 清除"), CurrentWave);
    OnWaveCleared.Broadcast(CurrentWave);

    if (CurrentWave >= TotalWaves)
    {
        OnAllWavesCleared.Broadcast();
        return;
    }

    GetWorldTimerManager().SetTimer(NextWaveTimer, [this]()
    {
        SpawnWave(CurrentWave + 1);
    }, BetweenWaveSec, false);
}
