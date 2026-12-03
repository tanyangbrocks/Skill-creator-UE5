#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "ASandboxEnemyAIController.generated.h"

UCLASS()
class SKILLCREATORRUNTIME_API ASandboxEnemyAIController : public AAIController
{
    GENERATED_BODY()

public:
    virtual void OnPossess(APawn* InPawn) override;
    virtual void Tick(float DeltaTime) override;

private:
    static constexpr float ChaseInterval  = 0.5f;
    static constexpr float AttackRange    = 120.f;  // cm
    static constexpr float AttackDamage   = 8.f;
    static constexpr float AttackCooldown = 1.5f;

    float ChaseTimer  = 0.f;
    float AttackTimer = 0.f;
};
