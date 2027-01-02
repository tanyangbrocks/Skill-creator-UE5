#include "BuffFactory.h"
#include "DiagLog.h"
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
        if (Leaf == AbnormalStatusId::Deflect) { SC_EXIT(RuntimeExit, "檔案", "Leaf_AbnormalStatusId_Deflect"); return D > 0.f ? MakeUnique<FDeflectStatus>(D)   : MakeUnique<FDeflectStatus>(); }
        if (Leaf == AbnormalStatusId::Stealth) { SC_EXIT(RuntimeExit, "檔案", "Leaf_AbnormalStatusId_Stealth"); return D > 0.f ? MakeUnique<FStealthStatus>(D)   : MakeUnique<FStealthStatus>(); }
        if (Leaf == AbnormalStatusId::TimeHaste) { SC_EXIT(RuntimeExit, "檔案", "Leaf_AbnormalStatusId_TimeHaste"); return D > 0.f ? MakeUnique<FTimeHasteStatus>(D) : MakeUnique<FTimeHasteStatus>(); }
        if (Leaf == AbnormalStatusId::Flight) { SC_EXIT(RuntimeExit, "檔案", "Leaf_AbnormalStatusId_Flight"); return D > 0.f ? MakeUnique<FFlightStatus>(D)    : MakeUnique<FFlightStatus>(); }
        if (Leaf == AbnormalStatusId::Focus) { SC_EXIT(RuntimeExit, "檔案", "Leaf_AbnormalStatusId_Focus"); return D > 0.f ? MakeUnique<FFocusStatus>(D)     : MakeUnique<FFocusStatus>(); }
        if (Leaf == AbnormalStatusId::SuperArmor) { SC_EXIT(RuntimeExit, "檔案", "Leaf_AbnormalStatusId_SuperArmor"); return D > 0.f ? MakeUnique<FSuperarmorStatus>(D) : MakeUnique<FSuperarmorStatus>(); }
        if (Leaf == AbnormalStatusId::Invincible) { SC_EXIT(RuntimeExit, "檔案", "Leaf_AbnormalStatusId_Invincible"); return D > 0.f ? MakeUnique<FInvincibleStatus>(D) : MakeUnique<FInvincibleStatus>(); }
        return nullptr;
    }

    bool ApplyTo(ICombatant& Target, const ICombatant* Caster, FName Leaf, float Duration)
    {
        if (!Target.IsAlive()) { SC_EXIT(RuntimeExit, "檔案", "Target_IsAlive"); return false; }
        if (Caster && Caster != &Target && Caster->IsHostileTo(Target)) { SC_EXIT(RuntimeExit, "檔案", "Caster_Caster_Target_Caster_IsHostileTo_Target"); return false; }
        USpecialStatusComponent* SS = Target.GetSpecialStatusComp();
        TUniquePtr<FAbnormalStatusEffect> E = Make(Leaf, Duration);
        if (!SS || !E) { SC_EXIT(RuntimeExit, "檔案", "SS_E"); return false; }
        SS->ApplyStatus(MoveTemp(E), Target.AsElementalTarget());
        return true;
    }
}
