#include "SpellHost.h"
#include "ICombatant.h"
#include "ASkillCreatorCharacter.h"
#include "UCombatStateSubsystem.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"

void SpellHost::BindStats(FExecutionContext& Ctx, const FSpellHostEnv& Env)
{
    TWeakObjectPtr<ASkillCreatorCharacter> WeakChar = Env.Char;
    TWeakObjectPtr<UWorld> WeakWorld = Env.World;

    Ctx.PlayerStatsQuery = [WeakChar](FName Key) -> float
    {
        ASkillCreatorCharacter* Char = WeakChar.Get();
        if (!Char) return 0.f;
        if (Key == "hp")    return Char->CurrentHp;
        if (Key == "mp")    return Char->CurrentMp;
        if (Key == "hpPct") return Char->Stats.MaxHpBase > 0.f ? Char->CurrentHp / Char->Stats.MaxHpBase : 0.f;
        if (Key == "mpPct") return Char->Stats.MaxMpBase > 0.f ? Char->CurrentMp / Char->Stats.MaxMpBase : 0.f;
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
    ASkillCreatorCharacter* RefChar = Env.Char.Get();
    if (!RefChar) return;
    if (RefChar->ActiveManaSlots.Num() > 0)
    {
        FManaSlot& Slot = RefChar->ActiveManaSlots[0];
        Slot.Current = FMath::Min(Slot.Max, Slot.Current + MpAmount);
        RefChar->CurrentMp = Slot.Current;
    }
    else
        RefChar->CurrentMp = FMath::Min(100.f, RefChar->CurrentMp + MpAmount);
}
