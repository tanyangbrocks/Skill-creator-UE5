#include "NPCSpellTemplates.h"
#include "DiagLog.h"
#include "TotemLibrary.h"
#include "ManaTypeRegistry.h"
#include "FBlockNode.h"
#include "Instruction.h"
#include "StructUtils/InstancedStruct.h"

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
        S.ActivationType = EAbilityActivationType::Declare;   // 2026-12-28 你決定：NPC 範本技能都是宣告型（進連鎖、有宣告窗口；MP 乘數 ×1.0，和原本的未指定相同）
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

        // 施法器解耦 步驟 4 新增（【我補的，待確認】）：證明 NPC 現在能放「區域」「召喚」「含積木的直接施放」。不放進任何技能池（不改現有 NPC 的抽取結果）
        Add(TEXT("test_fanburst"),    MakeSpell(TEXT("扇形衝擊"), EContainerType::Area,        TEXT("area_fan"), Mana, TEXT("elem_fire"), 1, 12.f, 3.0f));
        Add(TEXT("test_summon_spirit"),MakeSpell(TEXT("召喚精靈"), EContainerType::SummonMinion, TEXT("summon_minion"), Mana, NAME_None, 0, 15.f, 4.0f));
        {
            // 含積木的直接施放：取半徑 10 格內最近的實體（對施法者敵對者），對它造成 12 點傷害
            FSpellArray S = MakeSpell(TEXT("鎖定一擊"), EContainerType::DirectCast, Punch, Mana, TEXT("elem_thunder"), 0, 9.f, 2.5f);
            TUniquePtr<FBlockNode> Pick = MakeUnique<FBlockNode>();
            Pick->Type = EBlockType::EntityNearest;
            FEntityVarArgs PA; PA.EntityVar = TEXT("t"); PA.Radius = FNumRef::Lit(10.f); PA.Index = FNumRef::Lit(0.f);
            Pick->Params.Add("args", FInstancedStruct::Make<FEntityVarArgs>(PA));
            TUniquePtr<FBlockNode> Hit = MakeUnique<FBlockNode>();
            Hit->Type = EBlockType::StoreEntityPropOf;
            FEntityVarArgs HA; HA.EntityVar = TEXT("t"); HA.PropName = TEXT("hp"); HA.Value = FNumRef::Lit(12.f);
            Hit->Params.Add("args", FInstancedStruct::Make<FEntityVarArgs>(HA));
            TArray<TUniquePtr<FBlockNode>> Blocks;
            Blocks.Add(MoveTemp(Pick)); Blocks.Add(MoveTemp(Hit));
            S.SetBlocks(MoveTemp(Blocks));
            Add(TEXT("test_lockon_strike"), MoveTemp(S));
        }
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
    if (!Spell.IsValid()) { SC_EXIT(RuntimeExit, "FNPCSpellTemplates::Validate", "Spell_IsValid"); OutError = TEXT("名稱空白或沒有任何技能因子"); return false; }
    for (const FSpellSlot& S : Spell.Slots)
    {
        if (S.IsEmpty()) { SC_EXIT(RuntimeExit, "FNPCSpellTemplates::Validate", "S_IsEmpty"); continue; }
        if (!FTotemLibrary::FindTotem(S.TotemId)) { SC_EXIT(RuntimeExit, "FNPCSpellTemplates::Validate", "FTotemLibrary_FindTotem_S_TotemId"); OutError = FString::Printf(TEXT("技能因子 %s 不在 FTotemLibrary"), *S.TotemId.ToString()); return false; }
        for (const FEngraveData& E : S.LocalEngravings)
            if (!FTotemLibrary::FindEngraving(E.EngraveId)) { SC_EXIT(RuntimeExit, "FNPCSpellTemplates::Validate", "FTotemLibrary_FindEngraving_E_EngraveId"); OutError = FString::Printf(TEXT("刻印 %s 不在 FTotemLibrary"), *E.EngraveId.ToString()); return false; }
        if (S.TotemType != ETotemType::Passive)
        {
            if (S.ManaTypeKey.IsNone()) { SC_EXIT(RuntimeExit, "FNPCSpellTemplates::Validate", "S_ManaTypeKey_IsNone"); OutError = TEXT("有插槽沒綁 MP 類型"); return false; }
            if (!FManaTypeRegistry::Get().Find(S.ManaTypeKey)) { SC_EXIT(RuntimeExit, "FNPCSpellTemplates::Validate", "FManaTypeRegistry_Get_Find_S_ManaTypeKey"); OutError = FString::Printf(TEXT("MP 類型 %s 未註冊"), *S.ManaTypeKey.ToString()); return false; }
        }
    }
    for (const FEngraveData& E : Spell.GlobalEngravings)
        if (!FTotemLibrary::FindEngraving(E.EngraveId)) { SC_EXIT(RuntimeExit, "FNPCSpellTemplates::Validate", "FTotemLibrary_FindEngraving_E_EngraveId"); OutError = FString::Printf(TEXT("全域刻印 %s 不在 FTotemLibrary"), *E.EngraveId.ToString()); return false; }
    if (!Spell.IsValidManaTypeCount()) { SC_EXIT(RuntimeExit, "FNPCSpellTemplates::Validate", "Spell_IsValidManaTypeCount"); OutError = TEXT("MP 類型數量超過上限"); return false; }
    return true;
}

bool FNPCSpellTemplates::IsExecutableByNPC(const FSpellArray& Spell)
{
    // 施法器解耦 步驟 4：NPC 與玩家共用 USpellCaster，所有容器都能放；只擋「沒有任何技能因子」的空技能
    return Spell.IsValid();
}
