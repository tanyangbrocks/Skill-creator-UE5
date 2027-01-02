#include "SpellBaseline.h"
#include "ASkillCreatorCharacter.h"
#include "USpellCaster.h"
#include "NPCSpellTemplates.h"
#include "AbilityPointCalculator.h"
#include "UCombatantRegistrySubsystem.h"
#include "ICombatant.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "ManaSlot.h"
#include "DiagLog.h"

namespace
{
    struct FCase
    {
        FString Name;
        TFunction<FSpellArray()> Make;          // 要施放的技能
        TFunction<void(ASkillCreatorCharacter*)> Setup;   // 施放前的準備（例如把法力歸零）
        FName WatchMana = TEXT("mo_fa");
    };

    float MpOf(ASkillCreatorCharacter* P, FName Key)
    {
        const FManaSlot* S = P->GetManaSlot(Key);
        return S ? S->Current : -1.f;
    }

    // 玩家附近最近的敵對實體（量血量用）；沒有回傳 nullptr
    ICombatant* NearestHostile(ASkillCreatorCharacter* P)
    {
        UCombatantRegistrySubsystem* Reg = P->GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>();
        if (!Reg) { SC_DECISION_CHANGE(SpellExit, "SpellBaseline", false, "Reg", TEXT("")); return nullptr; }
        ICombatant* Best = nullptr; float BestD = TNumericLimits<float>::Max();
        for (ICombatant* C : Reg->GetAllHostile())
        {
            const float D = static_cast<float>(P->GetPosition().EuclideanDistance(C->GetPosition()));
            if (D < BestD) { BestD = D; Best = C; }
        }
        return Best;
    }
}

void SpellBaseline::Run(ASkillCreatorCharacter* Player)
{
    if (!Player || !Player->SpellCasterComp || !Player->GetWorld()) { SC_DECISION_CHANGE(SpellExit, "SpellBaseline::Run", false, "Player_Player_SpellCasterComp_Player_GetWorld", TEXT("")); return; }
    UWorld* W = Player->GetWorld();

    // 確保有測試用的法力槽（不影響其它槽）
    const TCHAR* const TestKeys[] = { TEXT("mo_fa"), TEXT("wu_dao") };
    for (const TCHAR* Key : TestKeys)
        if (!Player->GetManaSlot(Key)) Player->ActiveManaSlots.Add(FManaSlot(Key, 100.f, 0.f));   // 回復率 0：量到的扣量才準

    auto Template = [](const TCHAR* Id) { const FNPCSpellTemplate* T = FNPCSpellTemplates::Find(Id); return T ? T->Spell : FSpellArray(); };

    TSharedRef<TArray<FCase>> Cases = MakeShared<TArray<FCase>>();
    Cases->Add({ TEXT("projectile_fire"),  [=]{ return Template(TEXT("bard_firebolt")); },     nullptr });
    Cases->Add({ TEXT("contact_thunder"),  [=]{ return Template(TEXT("bard_thunderpunch")); }, nullptr });
    Cases->Add({ TEXT("projectile_wind"),  [=]{ return Template(TEXT("bard_windbolt")); },     nullptr });
    Cases->Add({ TEXT("refuse_no_mana"),   [=]{ return Template(TEXT("bard_firebolt")); },
        [](ASkillCreatorCharacter* P){ if (FManaSlot* S = P->GetManaSlot(TEXT("mo_fa"))) S->Current = 0.f; } });
    Cases->Add({ TEXT("refuse_level_cap"), [=]{ FSpellArray S = Template(TEXT("bard_firebolt")); if (S.Slots.Num()) S.Slots[0].AbilityPointCost = 9999; return S; },
        [](ASkillCreatorCharacter* P){ if (FManaSlot* S = P->GetManaSlot(TEXT("mo_fa"))) S->Current = 100.f; } });
    Cases->Add({ TEXT("two_mana_types"),   [=]{ FSpellArray S = Template(TEXT("bard_firebolt")); FSpellSlot B = S.Slots[0]; B.ManaTypeKey = TEXT("wu_dao"); S.Slots.Add(B); S.BaseMpCost = 10.f; return S; },
        [](ASkillCreatorCharacter* P){ if (FManaSlot* S = P->GetManaSlot(TEXT("mo_fa"))) S->Current = 100.f; if (FManaSlot* S2 = P->GetManaSlot(TEXT("wu_dao"))) S2->Current = 100.f; } });
    Cases->Add({ TEXT("direct_cast_no_blocks"), [=]{ FSpellArray S = Template(TEXT("bard_firebolt")); S.Container = EContainerType::DirectCast; return S; },
        [](ASkillCreatorCharacter* P){ if (FManaSlot* S = P->GetManaSlot(TEXT("mo_fa"))) S->Current = 100.f; } });

    TSharedRef<int32> Index = MakeShared<int32>(0);
    TWeakObjectPtr<ASkillCreatorCharacter> WeakP(Player);
    TSharedRef<FTimerHandle> Handle = MakeShared<FTimerHandle>();

    SC_DIAG(SpellBaseline, Info, TEXT("begin cases=%d level=%d pos=%s"), Cases->Num(), Player->Level, *Player->GetPosition().ToString());

    // 每 3 秒一個案例（跨過 TryCast 的冷卻與投射物飛行時間）；案例結束 1.5 秒後再量一次血量變化
    W->GetTimerManager().SetTimer(*Handle, FTimerDelegate::CreateLambda([Cases, Index, WeakP, W, Handle]()
    {
        ASkillCreatorCharacter* P = WeakP.Get();
        if (!P || *Index >= Cases->Num())
        {
            SC_DIAG(SpellBaseline, Info, TEXT("end"));
            W->GetTimerManager().ClearTimer(*Handle);
            SC_EXIT(SpellExit, "SpellBaseline::Run", "P_Index_Cases_Num");
            return;
        }
        FCase& C = (*Cases)[(*Index)++];
        if (C.Setup) C.Setup(P);
        const FSpellArray Spell = C.Make();
        ICombatant* Tgt = NearestHostile(P);
        const float MpBefore = MpOf(P, C.WatchMana), Mp2Before = MpOf(P, TEXT("wu_dao"));
        const float HpBefore = Tgt ? Tgt->GetHp() : -1.f;
        const bool bCast = P->SpellCasterComp->TryCast(Spell, TArray<FInstruction>());
        SC_DIAG(SpellBaseline, Info, TEXT("case=%s cast=%d cost=%.2f ap=%d mp(%s)Δ=%.2f mp(wu_dao)Δ=%.2f targetHpBefore=%.1f"),
            *C.Name, bCast ? 1 : 0, FAbilityPointCalculator::CalculateMpCost(Spell), FAbilityPointCalculator::CalculateTotalCost(Spell),
            *C.WatchMana.ToString(), MpOf(P, C.WatchMana) - MpBefore, MpOf(P, TEXT("wu_dao")) - Mp2Before, HpBefore);

        TWeakObjectPtr<ASkillCreatorCharacter> WP = P;
        FString Name = C.Name;
        FTimerHandle After;
        W->GetTimerManager().SetTimer(After, FTimerDelegate::CreateLambda([WP, Name, HpBefore]()
        {
            ASkillCreatorCharacter* PP = WP.Get();
            ICombatant* T = PP ? NearestHostile(PP) : nullptr;
            SC_DIAG(SpellBaseline, Info, TEXT("case=%s after targetHp=%.1f hpDelta=%.1f"), *Name, T ? T->GetHp() : -1.f, (T && HpBefore >= 0.f) ? T->GetHp() - HpBefore : 0.f);
        }), 1.5f, false);
    }), 3.f, true, 0.1f);
}
