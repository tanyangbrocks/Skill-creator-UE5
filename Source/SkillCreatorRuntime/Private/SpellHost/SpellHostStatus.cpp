#include "SpellHost.h"
#include "ICombatant.h"
#include "ActionBus.h"
#include "AbilitySystemComponent.h"
#include "UGasEffectRegistry.h"

void SpellHost::BindStatus(FExecutionContext& Ctx, const FSpellHostEnv& Env, UObject* WorldContext)
{
    const FSpellHostEnv EnvCopy = Env;

    // 篩選器登錄：交給角色的 ActionBus
    Ctx.SetActivationModeFn = [](int32) {};
    Ctx.RegisterFilterFn = [EnvCopy](FName FilterType, FName Mode, bool bOneShot,
                                      float Threshold, float CapValue)
    {
        if (ISpellCasterHost* Host = EnvCopy.GetHost())
            Host->HostActionBus().RegisterFilter(FilterType, Mode, bOneShot, Threshold, CapValue);
    };

    // 套用狀態：遊戲端以 GAS 實作（UGasEffectRegistry 已於拆分時移入 SkillCreatorRuntime）。
    // 將來狀態模組獨立時（docs/plan-element-status-split.md），這裡換成 IStatusHost 即可。
    TWeakObjectPtr<UGasEffectRegistry> WeakReg(UGasEffectRegistry::Get(WorldContext));
    Ctx.ApplyStatusFn = [EnvCopy, WeakReg](FName TagLeaf, float Level, int32 EntityId)
    {
        UGasEffectRegistry* Reg = WeakReg.Get();
        if (!Reg) return;

        UAbilitySystemComponent* TargetASC = nullptr;
        if (EntityId < 0)
        {
            // Self: apply to caster
            ISpellCasterHost* Host = EnvCopy.GetHost();
            if (Host) TargetASC = Host->HostAbilitySystem();
        }
        // EntityId >= 0 (ForEach entity) — TODO: GAS-5.5 when ICombatant gets GetEntityId()
        if (!TargetASC) return;

        // GAS-6: check C++ application conditions before looking up the class
        if (!Reg->CanApply(TagLeaf, *TargetASC)) return;

        TSubclassOf<UGameplayEffect> GEClass = Reg->Find(TagLeaf);
        if (!GEClass) return;

        FGameplayEffectContextHandle EffCtx = TargetASC->MakeEffectContext();
        TargetASC->ApplyGameplayEffectToSelf(GEClass.GetDefaultObject(), Level, EffCtx);
    };
}
