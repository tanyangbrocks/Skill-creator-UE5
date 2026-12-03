#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ICombatant.h"
#include "IElementalTarget.h"
#include "GridPos.h"
#include "CharacterStats.h"
#include "WorldScale.h"
#include "ASandboxEnemy.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSandboxEnemyDied, ASandboxEnemy*, Enemy);

UCLASS()
class SKILLCREATORRUNTIME_API ASandboxEnemy
    : public ACharacter
    , public ICombatant
    , public IElementalTarget
{
    GENERATED_BODY()

public:
    ASandboxEnemy();

    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaTime) override;

    // ── ICombatant ─────────────────────────────────────────────────
    virtual FGridPos             GetPosition()      const override { return GridPosition; }
    virtual float                GetHp()            const override { return Hp; }
    virtual float                GetMaxHp()         const override { return MaxHp; }
    virtual bool                 IsAlive()          const override { return Hp > 0.f; }
    virtual FCharacterStats&     GetStats()               override { return Stats; }
    virtual const FCharacterStats& GetStats()       const override { return Stats; }
    virtual ECreatureKind        GetCreatureKind()  const override { return ECreatureKind::Beast; }
    virtual UElementalAuraComponent* GetAuraComp()  const override { return nullptr; }
    virtual AActor*              AsActor()                override { return this; }
    virtual IElementalTarget*    AsElementalTarget()      override { return this; }
    virtual bool                 IsHostile()        const override { return true; }
    virtual void                 ApplyFinalDamage(float FinalDmg) override;
    virtual void                 TakePhysicalDamage(float PhysAtk,
                                     const FCharacterStats* Atk     = nullptr,
                                     AActor*               Attacker = nullptr) override;
    virtual void                 TakeEnergyDamage(float EnergyAtk, FName ManaTypeKey,
                                     const FCharacterStats* Atk = nullptr) override;
    virtual void                 TakeElementalDamage(float ElemAtk, ESkillElementType Elem,
                                     bool bEnergyDefenseApplies = false,
                                     const FCharacterStats* Atk = nullptr) override;

    // ── IElementalTarget ───────────────────────────────────────────
    virtual int32  GetEntityId()      const override { return UniqueId; }
    virtual void   TakeDirectDamage(float Amount)    override;

    UPROPERTY(BlueprintAssignable)
    FOnSandboxEnemyDied OnDied;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
    FGridPos GridPosition;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat")
    float MaxHp = 60.f;

private:
    float Hp = 60.f;
    FCharacterStats Stats;
    int32 UniqueId = 0;
    static int32 NextId;

    void Die();
};
