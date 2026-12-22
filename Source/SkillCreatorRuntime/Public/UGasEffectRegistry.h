#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameplayEffect.h"
#include "AbilitySystemComponent.h"
#include "UGasEffectRegistry.generated.h"

// GAS-4/6: GameInstance subsystem mapping StatusTagLeaf ("Burn", "Frozen" …)
// to the corresponding UGameplayEffect Blueprint class loaded from /Game/Abilities/GE_<Leaf>.
// GAS-6 adds C++ application conditions (replaces GAS ApplicationRequirement Blueprints).
UCLASS()
class SKILLCREATORRUNTIME_API UGasEffectRegistry : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;

    // Returns the GE class for the given leaf name, or nullptr if not found.
    TSubclassOf<UGameplayEffect> Find(FName StatusTagLeaf) const;

    // GAS-6: returns true if all C++ application conditions pass for TargetASC.
    // Call this before Find() to skip effects whose prerequisites are not met.
    bool CanApply(FName StatusTagLeaf, UAbilitySystemComponent& TargetASC) const;

    static UGasEffectRegistry* Get(const UObject* WorldCtx);

    // 所有可施加的狀態名（Burn、Frozen…，共 24 個），供積木編輯器的下拉選單使用。
    // 與實際是否載入成功無關：列出的是「設計上存在」的狀態。
    static const TArray<FName>& GetAllStatusLeaves();

private:
    UPROPERTY()
    TMap<FName, TSubclassOf<UGameplayEffect>> Registry;
};
