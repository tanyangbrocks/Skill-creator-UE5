#include "UCombatantRegistrySubsystem.h"
#include "ICombatant.h"

void UCombatantRegistrySubsystem::Register(ICombatant* C)
{
    if (!C) return;
    Combatants.AddUnique(C);
    if (AActor* A = C->AsActor())
        CombatantActorRefs.Add(A);
}

void UCombatantRegistrySubsystem::Unregister(ICombatant* C)
{
    if (!C) return;
    Combatants.Remove(C);
    if (AActor* A = C->AsActor())
        CombatantActorRefs.Remove(A);
}

ICombatant* UCombatantRegistrySubsystem::FindHostileAt(FGridPos Pos) const
{
    for (ICombatant* C : Combatants)
    {
        if (!C || !C->IsAlive() || !C->IsHostile()) continue;
        if (C->OccupiesTile(Pos)) return C;
    }
    return nullptr;
}

ICombatant* UCombatantRegistrySubsystem::FindHostileToAt(FGridPos Pos, const ICombatant& Caster) const
{
    for (ICombatant* C : Combatants)
    {
        if (!C || C == &Caster || !C->IsAlive() || !Caster.IsHostileTo(*C)) continue;
        if (C->OccupiesTile(Pos)) return C;
    }
    return nullptr;
}

ICombatant* UCombatantRegistrySubsystem::FindAnyAt(FGridPos Pos, const ICombatant* Exclude) const
{
    for (ICombatant* C : Combatants)
    {
        if (!C || C == Exclude || !C->IsAlive()) continue;
        if (C->OccupiesTile(Pos)) return C;
    }
    return nullptr;
}

ICombatant* UCombatantRegistrySubsystem::FindByActor(const AActor* Actor) const
{
    if (!Actor) return nullptr;
    for (ICombatant* C : Combatants)
        if (C && C->AsActor() == Actor) return C;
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
