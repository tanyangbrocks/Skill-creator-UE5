#include "SpellHost.h"
#include "DiagLog.h"
#include "ICombatant.h"
#include "UCombatStateSubsystem.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

void SpellHost::BindStats(FExecutionContext& Ctx, const FSpellHostEnv& Env)
{
    const FSpellHostEnv EnvCopy = Env;
    TWeakObjectPtr<UWorld> WeakWorld = Env.World;

    Ctx.PlayerStatsQuery = [EnvCopy](FName Key) -> float
    {
        ISpellCasterHost* Host = EnvCopy.GetHost();
        if (!Host) { SC_EXIT(RuntimeExit, "SpellHost::BindStats", "Host"); return 0.f; }
        if (Key == "hp") { SC_EXIT(RuntimeExit, "SpellHost::BindStats", "Key_hp"); return Host->HostGetHp(); }
        if (Key == "mp") { SC_EXIT(RuntimeExit, "SpellHost::BindStats", "Key_mp"); return Host->HostGetMp(); }
        if (Key == "hpPct") { SC_EXIT(RuntimeExit, "SpellHost::BindStats", "Key_hpPct"); return Host->HostGetMaxHpBase() > 0.f ? Host->HostGetHp() / Host->HostGetMaxHpBase() : 0.f; }
        if (Key == "mpPct") { SC_EXIT(RuntimeExit, "SpellHost::BindStats", "Key_mpPct"); return Host->HostGetMaxMp() > 0.f ? Host->HostGetMp() / Host->HostGetMaxMp() : 0.f; }
        return 0.f;
    };

    Ctx.BattleStatFn = [WeakWorld](FName Key) -> float
    {
        UWorld* W = WeakWorld.Get();
        if (auto* GI = W ? W->GetGameInstance() : nullptr)
        if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
        {
            if (Key == "castCount") { SC_EXIT(RuntimeExit, "SpellHost::BindStats", "Key_castCount"); return (float)Sub->CastCount; }
            if (Key == "damageDealt") { SC_EXIT(RuntimeExit, "SpellHost::BindStats", "Key_damageDealt"); return Sub->DamageDealt; }
            if (Key == "killCount") { SC_EXIT(RuntimeExit, "SpellHost::BindStats", "Key_killCount"); return (float)Sub->KillCount; }
            if (Key == "battleId") { SC_EXIT(RuntimeExit, "SpellHost::BindStats", "Key_battleId"); return (float)Sub->BattleId; }
        }
        return 0.f;
    };

    Ctx.TookDamageThisTickFn = [WeakWorld]() -> bool
    {
        UWorld* W = WeakWorld.Get();
        if (auto* GI = W ? W->GetGameInstance() : nullptr)
        if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
            { SC_EXIT(RuntimeExit, "SpellHost::BindStats", "auto_Sub_GI_GetSubsystem_UCombatStateSubsystem"); return Sub->bTookDamageThisFrame; }
        return false;
    };
}

// C-5 修正：PruneAfter 清除時退還已扣除 MP（對應 Godot SpellRunner.cs:118）
void SpellHost::RefundMp(const FSpellHostEnv& Env, float MpAmount)
{
    if (ISpellCasterHost* Host = Env.GetHost())
        Host->HostRefundMana(MpAmount);
}
