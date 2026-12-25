#include "ContactEffects.h"
#include "ICombatant.h"
#include "UElementalAuraComponent.h"
#include "USpecialStatusComponent.h"

void ContactEffects::Apply(ICombatant& Target, const FMaterialData& D, EMaterialType BodyTile, float DeltaTime)
{
    if (UElementalAuraComponent* Aura = Target.GetAuraComp())
    {
        ESkillElementType Elem = ESkillElementType::None;
        switch (D.ContactEffect)
        {
            case EContactEffect::Burning:     Elem = ESkillElementType::Fire;    break;
            case EContactEffect::Wet:         Elem = ESkillElementType::Water;   break;
            case EContactEffect::Poison:      Elem = ESkillElementType::Poison;  break;
            case EContactEffect::Electric:    Elem = ESkillElementType::Thunder; break;
            case EContactEffect::Frozen:      Elem = ESkillElementType::Ice;     break;
            case EContactEffect::Radioactive: Elem = ESkillElementType::Poison;  break;
            default: break;
        }
        if (Elem != ESkillElementType::None)
            Aura->Apply(Elem, 3.f, Target.AsElementalTarget());     // Apply 自帶 1 秒冷卻
    }
    if (USpecialStatusComponent* SS = Target.GetSpecialStatusComp())
    {
        SS->TickSteamExposure(BodyTile == EMaterialType::Steam, DeltaTime);
        SS->TickFogContact(D.ContactEffect == EContactEffect::FogVision, DeltaTime);
    }
}
