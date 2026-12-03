#include "ASandboxEnemy.h"
#include "ASandboxEnemyAIController.h"
#include "UCombatantRegistrySubsystem.h"
#include "WorldScale.h"

int32 ASandboxEnemy::NextId = 100;

ASandboxEnemy::ASandboxEnemy()
{
    PrimaryActorTick.bCanEverTick = true;
    AIControllerClass = ASandboxEnemyAIController::StaticClass();
    AutoPossessAI     = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void ASandboxEnemy::BeginPlay()
{
    Super::BeginPlay();

    UniqueId = NextId++;
    Hp = MaxHp;
    Stats.MaxHpBase = MaxHp;
    Stats.Power     = 10.f;

    GridPosition = WorldScale::WorldToTile(GetActorLocation());

    if (UCombatantRegistrySubsystem* Reg = GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>())
        Reg->Register(this);

    UE_LOG(LogTemp, Log, TEXT("[SandboxEnemy] Spawned id=%d tile=(%d,%d,%d) hp=%.0f"),
        UniqueId, GridPosition.X, GridPosition.Y, GridPosition.Z, Hp);
}

void ASandboxEnemy::EndPlay(EEndPlayReason::Type Reason)
{
    if (UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr)
        Reg->Unregister(this);
    Super::EndPlay(Reason);
}

void ASandboxEnemy::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    // 每幀從世界座標更新 tile 位置，讓 projectile 命中偵測能追蹤到我們
    GridPosition = WorldScale::WorldToTile(GetActorLocation());
}

void ASandboxEnemy::ApplyFinalDamage(float FinalDmg)
{
    if (FinalDmg <= 0.f || !IsAlive()) return;
    Hp -= FinalDmg;
    UE_LOG(LogTemp, Log, TEXT("[SandboxEnemy] id=%d took %.1f dmg, hp=%.1f/%.1f"),
        UniqueId, FinalDmg, Hp, MaxHp);
    if (Hp <= 0.f)
        Die();
}

void ASandboxEnemy::TakePhysicalDamage(float PhysAtk,
    const FCharacterStats* /*Atk*/, AActor* /*Attacker*/)
{
    ApplyFinalDamage(PhysAtk);
}

void ASandboxEnemy::TakeEnergyDamage(float EnergyAtk, FName /*ManaTypeKey*/,
    const FCharacterStats* /*Atk*/)
{
    ApplyFinalDamage(EnergyAtk);
}

void ASandboxEnemy::TakeElementalDamage(float ElemAtk, ESkillElementType /*Elem*/,
    bool /*bEnergyDefenseApplies*/, const FCharacterStats* /*Atk*/)
{
    ApplyFinalDamage(ElemAtk);
}

void ASandboxEnemy::TakeDirectDamage(float Amount)
{
    ApplyFinalDamage(Amount);
}

void ASandboxEnemy::Die()
{
    UE_LOG(LogTemp, Log, TEXT("[SandboxEnemy] id=%d died"), UniqueId);
    OnDied.Broadcast(this);
    Destroy();
}
