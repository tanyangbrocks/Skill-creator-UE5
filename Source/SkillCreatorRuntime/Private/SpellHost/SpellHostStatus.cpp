#include "SpellHost.h"
#include "DiagLog.h"
#include "ICombatant.h"
#include "ActionBus.h"
#include "AbilitySystemComponent.h"
#include "UGasEffectRegistry.h"
#include "BuffFactory.h"
#include "UCombatantRegistrySubsystem.h"
#include "Engine/World.h"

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
        // 增益（偏折護盾、隱匿、加速時流、飛翔、專注、霸體、無敵）不走 GAS：直接叫出狀態。目標：自己，或迴圈裡的「目前對象」；敵對的不給（2026-12-28）
        if (BuffFactory::IsBuff(TagLeaf))
        {
            ISpellCasterHost* BHost = EnvCopy.GetHost();
            if (!BHost) { SC_EXIT(RuntimeExit, "SpellHost::BindStatus", "BHost"); return; }
            ICombatant& Me = BHost->HostCombatant();
            ICombatant* Who = &Me;
            if (EntityId >= 0)
            {
                Who = nullptr;
                UWorld* BW = EnvCopy.World.Get();
                if (UCombatantRegistrySubsystem* BReg = BW ? BW->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr)
                    for (ICombatant* C : BReg->GetAllAlive())
                        if (C && C->AsElementalTarget() && C->AsElementalTarget()->GetEntityId() == EntityId) { SC_EXIT(RuntimeExit, "SpellHost::BindStatus", "C_C_AsElementalTarget_C_AsElementalTarget_GetEntityId_En"); Who = C; break; }
            }
            if (Who) BuffFactory::ApplyTo(*Who, &Me, TagLeaf, BuffFactory::DurationFromLevel(Level));
            SC_EXIT(RuntimeExit, "SpellHost::BindStatus", "BuffFactory_IsBuff_TagLeaf");
            return;
        }
        UGasEffectRegistry* Reg = WeakReg.Get();
        if (!Reg) { SC_EXIT(RuntimeExit, "SpellHost::BindStatus", "Reg"); return; }

        UAbilitySystemComponent* TargetASC = nullptr;
        if (EntityId < 0)
        {
            // Self: apply to caster
            ISpellCasterHost* Host = EnvCopy.GetHost();
            if (Host) TargetASC = Host->HostAbilitySystem();
        }
        // EntityId >= 0 (ForEach entity) — TODO: GAS-5.5 when ICombatant gets GetEntityId()
        if (!TargetASC) { SC_EXIT(RuntimeExit, "SpellHost::BindStatus", "TargetASC"); return; }

        // GAS-6: check C++ application conditions before looking up the class
        if (!Reg->CanApply(TagLeaf, *TargetASC)) { SC_EXIT(RuntimeExit, "SpellHost::BindStatus", "Reg_CanApply_TagLeaf_TargetASC"); return; }

        TSubclassOf<UGameplayEffect> GEClass = Reg->Find(TagLeaf);
        if (!GEClass) { SC_EXIT(RuntimeExit, "SpellHost::BindStatus", "GEClass"); return; }

        FGameplayEffectContextHandle EffCtx = TargetASC->MakeEffectContext();
        TargetASC->ApplyGameplayEffectToSelf(GEClass.GetDefaultObject(), Level, EffCtx);
    };
}
