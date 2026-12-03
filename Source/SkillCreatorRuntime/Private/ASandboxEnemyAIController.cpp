#include "ASandboxEnemyAIController.h"
#include "ASandboxEnemy.h"
#include "ASkillCreatorCharacter.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "EngineUtils.h"

void ASandboxEnemyAIController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);
    ChaseTimer  = 0.f;
    AttackTimer = AttackCooldown;  // 允許立即攻擊
}

void ASandboxEnemyAIController::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    ASandboxEnemy* Me = Cast<ASandboxEnemy>(GetPawn());
    if (!Me || !Me->IsAlive()) return;

    // 找玩家
    ASkillCreatorCharacter* Player = nullptr;
    for (TActorIterator<ASkillCreatorCharacter> It(GetWorld()); It; ++It)
    {
        Player = *It;
        break;
    }
    if (!Player || !Player->IsAlive()) return;

    const float Dist = FVector::Dist(Me->GetActorLocation(), Player->GetActorLocation());

    // 攻擊冷卻
    AttackTimer += DeltaTime;

    if (Dist <= AttackRange)
    {
        // 在攻擊範圍內：停止移動，計時攻擊
        StopMovement();
        if (AttackTimer >= AttackCooldown)
        {
            AttackTimer = 0.f;
            Player->TakePhysicalDamage(AttackDamage, nullptr, Me);
            UE_LOG(LogTemp, Log, TEXT("[SandboxEnemy AI] 近戰攻擊玩家 %.1f dmg"), AttackDamage);
        }
    }
    else
    {
        // 追玩家（每 ChaseInterval 秒重新 MoveToActor 一次，避免每幀請求）
        ChaseTimer += DeltaTime;
        if (ChaseTimer >= ChaseInterval)
        {
            ChaseTimer = 0.f;
            MoveToActor(Player, AttackRange * 0.9f);
        }
    }
}
