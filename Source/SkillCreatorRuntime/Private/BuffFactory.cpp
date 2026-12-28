#include "BuffFactory.h"
#include "AbnormalStatusEffects.h"
#include "USpecialStatusComponent.h"

namespace BuffFactory
{
    bool IsBuff(FName Leaf)
    {
        return Leaf == AbnormalStatusId::Deflect || Leaf == AbnormalStatusId::Stealth || Leaf == AbnormalStatusId::TimeHaste
            || Leaf == AbnormalStatusId::Flight || Leaf == AbnormalStatusId::Focus
            || Leaf == AbnormalStatusId::SuperArmor || Leaf == AbnormalStatusId::Invincible;
    }

    TUniquePtr<FAbnormalStatusEffect> Make(FName Leaf, float D)
    {
        if (Leaf == AbnormalStatusId::Deflect)    return D > 0.f ? MakeUnique<FDeflectStatus>(D)   : MakeUnique<FDeflectStatus>();
        if (Leaf == AbnormalStatusId::Stealth)    return D > 0.f ? MakeUnique<FStealthStatus>(D)   : MakeUnique<FStealthStatus>();
        if (Leaf == AbnormalStatusId::TimeHaste)  return D > 0.f ? MakeUnique<FTimeHasteStatus>(D) : MakeUnique<FTimeHasteStatus>();
        if (Leaf == AbnormalStatusId::Flight)     return D > 0.f ? MakeUnique<FFlightStatus>(D)    : MakeUnique<FFlightStatus>();
        if (Leaf == AbnormalStatusId::Focus)      return D > 0.f ? MakeUnique<FFocusStatus>(D)     : MakeUnique<FFocusStatus>();
        if (Leaf == AbnormalStatusId::SuperArmor) return D > 0.f ? MakeUnique<FSuperarmorStatus>(D) : MakeUnique<FSuperarmorStatus>();
        if (Leaf == AbnormalStatusId::Invincible) return D > 0.f ? MakeUnique<FInvincibleStatus>(D) : MakeUnique<FInvincibleStatus>();
        return nullptr;
    }

    bool ApplyTo(ICombatant& Target, const ICombatant* Caster, FName Leaf, float Duration)
    {
        if (!Target.IsAlive()) return false;
        if (Caster && Caster != &Target && Caster->IsHostileTo(Target)) return false;   // 增益不給敵對實體
        USpecialStatusComponent* SS = Target.GetSpecialStatusComp();
        TUniquePtr<FAbnormalStatusEffect> E = Make(Leaf, Duration);
        if (!SS || !E) return false;
        SS->ApplyStatus(MoveTemp(E), Target.AsElementalTarget());
        return true;
    }
}
