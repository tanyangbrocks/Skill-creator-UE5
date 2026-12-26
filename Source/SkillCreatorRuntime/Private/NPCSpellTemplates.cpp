#include "NPCSpellTemplates.h"
#include "TotemLibrary.h"
#include "ManaTypeRegistry.h"

namespace
{
    // 組一個單插槽技能：容器＋一個技能因子（自動帶它的 Action 刻印）＋元素刻印＋傷害增幅
    FSpellArray MakeSpell(const TCHAR* Name, EContainerType Container, FName TotemId, FName ManaKey,
                          FName ElementEngrave, int32 DmgPoints, float BaseMp, float CastDelay)
    {
        FSpellArray S;
        S.Name = Name;
        S.Container = Container;
        S.BaseMpCost = BaseMp;
        S.CastDelay = CastDelay;

        FSpellSlot Slot;
        Slot.TotemId = TotemId;
        Slot.ManaTypeKey = ManaKey;
        if (const FTotemData* T = FTotemLibrary::FindTotem(TotemId))
        {
            Slot.TotemType = T->Type;
            Slot.AbilityPointCost = T->BaseAbilityPointCost;
        }
        // 技能因子預設自動插入的 Action 刻印（面板也會自動放）
        if (const FName* Act = FTotemLibrary::DefaultActionEngraveId().Find(TotemId))
            if (const FEngraveData* E = FTotemLibrary::FindEngraving(*Act)) Slot.LocalEngravings.Add(*E);
        if (!ElementEngrave.IsNone())
            if (const FEngraveData* E = FTotemLibrary::FindEngraving(ElementEngrave)) { FEngraveData C = *E; C.Points = 1; Slot.LocalEngravings.Add(C); }
        if (DmgPoints > 0)
            if (const FEngraveData* E = FTotemLibrary::FindEngraving(TEXT("white_dmg"))) { FEngraveData C = *E; C.Points = DmgPoints; Slot.LocalEngravings.Add(C); }
        S.Slots.Add(Slot);
        return S;
    }

    TArray<FNPCSpellTemplate> Build()
    {
        TArray<FNPCSpellTemplate> Out;
        auto Add = [&Out](const TCHAR* Id, FSpellArray S) { Out.Add({FName(Id), MoveTemp(S)}); };
        const FName Mana(TEXT("mo_fa"));        // 魔法（【我補的】；NPC 只有一池法力，這個只決定能量傷害的防禦類型）
        const FName Proj(TEXT("projectile_energy"));
        const FName Punch(TEXT("technique_punch"));

        // 【我補的，待確認】詩人的技能組合範本：都是單因子＋元素刻印，能完整在面板組出來
        Add(TEXT("bard_firebolt"),    MakeSpell(TEXT("火弓詩"),   EContainerType::Projectile, Proj,  Mana, TEXT("elem_fire"),    1, 8.f,  2.0f));
        Add(TEXT("bard_icebolt"),     MakeSpell(TEXT("霜笛詩"),   EContainerType::Projectile, Proj,  Mana, TEXT("elem_ice"),     1, 8.f,  2.2f));
        Add(TEXT("bard_windbolt"),    MakeSpell(TEXT("風嘯詩"),   EContainerType::Projectile, Proj,  Mana, TEXT("elem_wind"),    0, 6.f,  1.6f));
        Add(TEXT("bard_poisonbolt"),  MakeSpell(TEXT("毒吟詩"),   EContainerType::Projectile, Proj,  Mana, TEXT("elem_poison"),  1, 8.f,  2.4f));
        Add(TEXT("bard_thunderpunch"),MakeSpell(TEXT("雷鳴拳"),   EContainerType::Contact,    Punch, Mana, TEXT("elem_thunder"), 1, 10.f, 2.5f));
        return Out;
    }

    TMap<FName, TArray<FName>> BuildPools()
    {
        TMap<FName, TArray<FName>> P;
        P.Add(TEXT("bard_spells"), { TEXT("bard_firebolt"), TEXT("bard_icebolt"), TEXT("bard_windbolt"), TEXT("bard_poisonbolt"), TEXT("bard_thunderpunch") });
        return P;
    }
}

const TArray<FNPCSpellTemplate>& FNPCSpellTemplates::All()
{
    static const TArray<FNPCSpellTemplate> T = Build();
    return T;
}

const FNPCSpellTemplate* FNPCSpellTemplates::Find(FName TemplateId)
{
    for (const FNPCSpellTemplate& T : All()) if (T.Id == TemplateId) return &T;
    return nullptr;
}

const TMap<FName, TArray<FName>>& FNPCSpellTemplates::Pools()
{
    static const TMap<FName, TArray<FName>> P = BuildPools();
    return P;
}

const TArray<FName>& FNPCSpellTemplates::Pool(FName PoolId)
{
    static const TArray<FName> Empty;
    const TArray<FName>* F = Pools().Find(PoolId);
    return F ? *F : Empty;
}

bool FNPCSpellTemplates::Validate(const FSpellArray& Spell, FString& OutError)
{
    if (!Spell.IsValid()) { OutError = TEXT("名稱空白或沒有任何技能因子"); return false; }
    for (const FSpellSlot& S : Spell.Slots)
    {
        if (S.IsEmpty()) continue;
        if (!FTotemLibrary::FindTotem(S.TotemId)) { OutError = FString::Printf(TEXT("技能因子 %s 不在 FTotemLibrary"), *S.TotemId.ToString()); return false; }
        for (const FEngraveData& E : S.LocalEngravings)
            if (!FTotemLibrary::FindEngraving(E.EngraveId)) { OutError = FString::Printf(TEXT("刻印 %s 不在 FTotemLibrary"), *E.EngraveId.ToString()); return false; }
        if (S.TotemType != ETotemType::Passive)
        {
            if (S.ManaTypeKey.IsNone()) { OutError = TEXT("有插槽沒綁 MP 類型"); return false; }
            if (!FManaTypeRegistry::Get().Find(S.ManaTypeKey)) { OutError = FString::Printf(TEXT("MP 類型 %s 未註冊"), *S.ManaTypeKey.ToString()); return false; }
        }
    }
    for (const FEngraveData& E : Spell.GlobalEngravings)
        if (!FTotemLibrary::FindEngraving(E.EngraveId)) { OutError = FString::Printf(TEXT("全域刻印 %s 不在 FTotemLibrary"), *E.EngraveId.ToString()); return false; }
    if (!Spell.IsValidManaTypeCount()) { OutError = TEXT("MP 類型數量超過上限"); return false; }
    return true;
}

bool FNPCSpellTemplates::IsExecutableByNPC(const FSpellArray& Spell)
{
    return Spell.Container == EContainerType::Projectile || Spell.Container == EContainerType::Contact;
}
