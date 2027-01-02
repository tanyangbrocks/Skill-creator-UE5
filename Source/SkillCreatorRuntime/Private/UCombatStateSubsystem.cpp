#include "UCombatStateSubsystem.h"
#include "DiagLog.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"
#include "UCombatantRegistrySubsystem.h"
#include "ICombatant.h"
#include "IElementalTarget.h"

void UCombatStateSubsystem::OnSpellCast()
{
    EnterCombat();
    CastCount++;
    IdleTimer = 0.f;
}

void UCombatStateSubsystem::OnPlayerDealtDamage(float Amount)
{
    EnterCombat();
    DamageDealt += Amount;
    IdleTimer = 0.f;
    if (Amount > 0.f) RegisterComboHit(PlayerEntityId());   // 連擊（太近的重複登記會被追蹤器忽略）
}

void UCombatStateSubsystem::OnPlayerTookDamage(float Amount)
{
    EnterCombat();
    bTookDamageThisFrame = true;
    RegisterComboHurt(PlayerEntityId());
    DamageTakenThisFrame += FMath::Max(0.f, Amount);
    IdleTimer = 0.f;
}

void UCombatStateSubsystem::OnEnemyKilled()
{
    if (bInCombat) KillCount++;
}

void UCombatStateSubsystem::Advance(float DeltaTime)
{
    bTookDamageThisFrame = false;
    DamageTakenThisFrame = 0.f;
    if (Combos.Num() > 64)   // 清掉逾時的追蹤器，避免敵人死光後 map 越積越多
    {
        const double Now = ComboNow();
        for (auto It = Combos.CreateIterator(); It; ++It) if (It.Value().IsExpired(Now) || It.Value().Count == 0) It.RemoveCurrent();
    }
    if (!bInCombat) { SC_EXIT(RuntimeExit, "UCombatStateSubsystem::Advance", "bInCombat"); return; }
    IdleTimer += DeltaTime;
    if (IdleTimer >= OutOfCombatTimeout) ExitCombat();
}

void UCombatStateSubsystem::Reset()
{
    bInCombat            = false;
    BattleId             = 0;
    CastCount            = 0;
    DamageDealt          = 0.f;
    KillCount            = 0;
    Combos.Reset();
    bTookDamageThisFrame = false;
    DamageTakenThisFrame = 0.f;
    IdleTimer            = 0.f;
    // NextBattleId 不重置，保持跨局唯一性
}

void UCombatStateSubsystem::EnterCombat()
{
    if (bInCombat) { SC_EXIT(RuntimeExit, "UCombatStateSubsystem::EnterCombat", "bInCombat"); return; }
    bInCombat   = true;
    BattleId    = NextBattleId++;
    CastCount   = 0;
    DamageDealt = 0.f;
    KillCount   = 0;
    IdleTimer   = 0.f;
}

void UCombatStateSubsystem::ExitCombat()
{
    bInCombat = false;
    IdleTimer = 0.f;
}

// ── 連擊 ──────────────────────────────────────────────────────────────────
double UCombatStateSubsystem::ComboNow() const
{
    const UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
    return W ? W->GetTimeSeconds() : 0.0;
}

int32 UCombatStateSubsystem::PlayerEntityId() const
{
    UWorld* W = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
    APawn* P = W ? UGameplayStatics::GetPlayerPawn(W, 0) : nullptr;
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    ICombatant* C = (Reg && P) ? Reg->FindByActor(P) : nullptr;
    return (C && C->AsElementalTarget()) ? C->AsElementalTarget()->GetEntityId() : -1;
}

void UCombatStateSubsystem::RegisterComboHit(int32 AttackerEntityId)
{
    if (AttackerEntityId < 0) { SC_EXIT(RuntimeExit, "UCombatStateSubsystem::RegisterComboHit", "AttackerEntityId_0"); return; }
    Combo::FComboTracker& T = Combos.FindOrAdd(AttackerEntityId);
    T.WindowSeconds = ComboWindowSeconds;
    T.bBreakOnHurt  = bComboBreakOnHurt;
    const double Now = ComboNow();
    const int32 Before = T.Count;
    const bool bWasExpired = T.IsExpired(Now);
    const float Gap = T.RegisterHit(Now);
    if (Gap < 0.f) { SC_EXIT(RuntimeExit, "UCombatStateSubsystem::RegisterComboHit", "Gap_0_f"); return; }
    if (bWasExpired && Before > 1) OnComboBroken.Broadcast(AttackerEntityId, Before);
    OnComboHit.Broadcast(AttackerEntityId, T.Count, Gap);
}

void UCombatStateSubsystem::RegisterComboHurt(int32 VictimEntityId)
{
    if (!bComboBreakOnHurt) { SC_EXIT(RuntimeExit, "UCombatStateSubsystem::RegisterComboHurt", "bComboBreakOnHurt"); return; }
    if (Combo::FComboTracker* T = Combos.Find(VictimEntityId))
    {
        const int32 Final = T->CountAt(ComboNow());
        T->RegisterHurt();
        if (Final > 1) OnComboBroken.Broadcast(VictimEntityId, Final);
    }
}

int32 UCombatStateSubsystem::GetComboCount(int32 EntityId) const
{
    const Combo::FComboTracker* T = Combos.Find(EntityId);
    return T ? T->CountAt(ComboNow()) : 0;
}
