#include "UCombatantRegistrySubsystem.h"
#include "DiagLog.h"
#include "ICombatant.h"

void UCombatantRegistrySubsystem::Register(ICombatant* C)
{
    if (!C) { SC_EXIT(RuntimeExit, "UCombatantRegistrySubsystem::Register", "C"); return; }
    Combatants.AddUnique(C);
    if (AActor* A = C->AsActor())
        CombatantActorRefs.Add(A);
}

void UCombatantRegistrySubsystem::Unregister(ICombatant* C)
{
    if (!C) { SC_EXIT(RuntimeExit, "UCombatantRegistrySubsystem::Unregister", "C"); return; }
    Combatants.Remove(C);
    if (AActor* A = C->AsActor())
        CombatantActorRefs.Remove(A);
}

ICombatant* UCombatantRegistrySubsystem::FindHostileAt(FGridPos Pos) const
{
    for (ICombatant* C : Combatants)
    {
        if (!C || !C->IsAlive() || !C->IsHostile()) { SC_EXIT(RuntimeExit, "UCombatantRegistrySubsystem::FindHostileAt", "C_C_IsAlive_C_IsHostile"); continue; }
        if (C->OccupiesTile(Pos)) { SC_EXIT(RuntimeExit, "UCombatantRegistrySubsystem::FindHostileAt", "C_OccupiesTile_Pos"); return C; }
    }
    return nullptr;
}

ICombatant* UCombatantRegistrySubsystem::FindHostileToAt(FGridPos Pos, const ICombatant& Caster) const
{
    for (ICombatant* C : Combatants)
    {
        if (!C || C == &Caster || !C->IsAlive() || !Caster.IsHostileTo(*C)) { SC_EXIT(RuntimeExit, "UCombatantRegistrySubsystem::FindHostileToAt", "C_C_Caster_C_IsAlive_Caster_IsHostileTo_C"); continue; }
        if (C->OccupiesTile(Pos)) { SC_EXIT(RuntimeExit, "UCombatantRegistrySubsystem::FindHostileToAt", "C_OccupiesTile_Pos"); return C; }
    }
    return nullptr;
}

ICombatant* UCombatantRegistrySubsystem::FindAnyAt(FGridPos Pos, const ICombatant* Exclude) const
{
    for (ICombatant* C : Combatants)
    {
        if (!C || C == Exclude || !C->IsAlive()) { SC_EXIT(RuntimeExit, "UCombatantRegistrySubsystem::FindAnyAt", "C_C_Exclude_C_IsAlive"); continue; }
        if (C->OccupiesTile(Pos)) { SC_EXIT(RuntimeExit, "UCombatantRegistrySubsystem::FindAnyAt", "C_OccupiesTile_Pos"); return C; }
    }
    return nullptr;
}

ICombatant* UCombatantRegistrySubsystem::FindByActor(const AActor* Actor) const
{
    if (!Actor) { SC_EXIT(RuntimeExit, "UCombatantRegistrySubsystem::FindByActor", "Actor"); return nullptr; }
    for (ICombatant* C : Combatants)
        if (C && C->AsActor() == Actor) { SC_EXIT(RuntimeExit, "UCombatantRegistrySubsystem::FindByActor", "C_C_AsActor_Actor"); return C; }
    return nullptr;
}

TArray<ICombatant*> UCombatantRegistrySubsystem::GetAllAlive() const
{
    TArray<ICombatant*> Out;
    for (ICombatant* C : Combatants)
        if (C && C->IsAlive()) Out.Add(C);
    return Out;
}

TArray<ICombatant*> UCombatantRegistrySubsystem::GetAllHostile() const
{
    TArray<ICombatant*> Out;
    for (ICombatant* C : Combatants)
    {
        if (C && C->IsAlive() && C->IsHostile())
            Out.Add(C);
    }
    return Out;
}

TArray<ICombatant*> UCombatantRegistrySubsystem::GetAllHostileTo(const ICombatant& Caster) const
{
    TArray<ICombatant*> Out;
    for (ICombatant* C : Combatants)
        if (C && C != &Caster && C->IsAlive() && Caster.IsHostileTo(*C))
            Out.Add(C);
    return Out;
}
