#include "SpellHost.h"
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
        if (!Host) return 0.f;
        if (Key == "hp")    return Host->HostGetHp();
        if (Key == "mp")    return Host->HostGetMp();
        if (Key == "hpPct") return Host->HostGetMaxHpBase() > 0.f ? Host->HostGetHp() / Host->HostGetMaxHpBase() : 0.f;
        if (Key == "mpPct") return Host->HostGetMaxMp() > 0.f ? Host->HostGetMp() / Host->HostGetMaxMp() : 0.f;
        return 0.f;
    };

    Ctx.BattleStatFn = [WeakWorld](FName Key) -> float
    {
        UWorld* W = WeakWorld.Get();
        if (auto* GI = W ? W->GetGameInstance() : nullptr)
        if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
        {
            if (Key == "castCount")   return (float)Sub->CastCount;
            if (Key == "damageDealt") return Sub->DamageDealt;
            if (Key == "killCount")   return (float)Sub->KillCount;
            if (Key == "battleId")    return (float)Sub->BattleId;
        }
        return 0.f;
    };

    Ctx.TookDamageThisTickFn = [WeakWorld]() -> bool
    {
        UWorld* W = WeakWorld.Get();
        if (auto* GI = W ? W->GetGameInstance() : nullptr)
        if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
            return Sub->bTookDamageThisFrame;
        return false;
    };
}

// C-5 修正：PruneAfter 清除時退還已扣除 MP（對應 Godot SpellRunner.cs:118）
void SpellHost::RefundMp(const FSpellHostEnv& Env, float MpAmount)
{
    if (ISpellCasterHost* Host = Env.GetHost())
        Host->HostRefundMana(MpAmount);
}
