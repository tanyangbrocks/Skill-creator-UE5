#include "UCombatStateSubsystem.h"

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
    if (Amount > 0.f) { ++ComboCount; ComboTimer = 0.f; }   // 連擊：每次有效命中 +1
}

void UCombatStateSubsystem::OnPlayerTookDamage(float Amount)
{
    EnterCombat();
    bTookDamageThisFrame = true;
    if (bComboBreakOnHurt) ComboCount = 0;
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
    if (ComboCount > 0)
    {
        ComboTimer += DeltaTime;
        if (ComboTimer >= ComboWindowSeconds) { ComboCount = 0; ComboTimer = 0.f; }
    }
    if (!bInCombat) return;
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
    ComboCount           = 0;
    ComboTimer           = 0.f;
    bTookDamageThisFrame = false;
    DamageTakenThisFrame = 0.f;
    IdleTimer            = 0.f;
    // NextBattleId 不重置，保持跨局唯一性
}

void UCombatStateSubsystem::EnterCombat()
{
    if (bInCombat) return;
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
