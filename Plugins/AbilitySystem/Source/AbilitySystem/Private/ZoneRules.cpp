#include "ZoneRules.h"
#include "DiagLog.h"
#include "EngraveParams.h"
#include "ManaPriority.h"

namespace
{
    // 讀一個多參數刻印的選單值／數字（沒有刻印或沒宣告就回傳預設）
    FName MenuOf(const FEngraveData& E, FName Key)
    {
        const FEngraveParamSet* S = FEngraveParams::Find(E.EngraveId);
        return S ? FEngraveParams::GetMenu(*S, E.Params, Key) : NAME_None;
    }
    float NumberOf(const FEngraveData& E, FName Key, float Fallback)
    {
        const FEngraveParamSet* S = FEngraveParams::Find(E.EngraveId);
        return S ? FEngraveParams::GetNumber(*S, E.Params, Key) : Fallback;
    }
}

FZoneConfig FZoneConfig::FromEngravings(const TArray<FEngraveData>& Engravings)
{
    FZoneConfig C;
    for (const FEngraveData& E : Engravings)
    {
        const FName Id = E.EngraveId;
        if (Id == TEXT("zone_range"))
        {
            C.RadiusUnits = FMath::Clamp(NumberOf(E, TEXT("radius"), C.RadiusUnits), 1.f, 60.f);
        }
        else if (Id == TEXT("zone_anchor"))
        {
            const FName V = MenuOf(E, TEXT("anchor"));
            C.Anchor = V == TEXT("caster") ? EZoneAnchor::Caster : V == TEXT("target") ? EZoneAnchor::Target : EZoneAnchor::Place;
        }
        else if (Id == TEXT("zone_lifetime"))
        {
            const FName V = MenuOf(E, TEXT("mode"));
            C.Life = V == TEXT("toggle") ? EZoneLife::Toggle : V == TEXT("mp") ? EZoneLife::Mp : EZoneLife::Timed;
            C.Seconds = FMath::Clamp(NumberOf(E, TEXT("seconds"), C.Seconds), 1.f, 600.f);
        }
        else if (Id == TEXT("zone_target"))
        {
            const FName V = MenuOf(E, TEXT("target"));
            C.Targets = V == TEXT("ally") ? EZoneTargets::Ally : V == TEXT("all") ? EZoneTargets::All : V == TEXT("self") ? EZoneTargets::Self : EZoneTargets::Enemy;
        }
        else if (Id == TEXT("zone_block"))
        {
            C.BlockKey = MenuOf(E, TEXT("block"));
            C.PriorityBonus = FMath::Clamp(E.Points, 0, 10);
        }
    }
    return C;
}

TArray<FName> FZoneRules::SkillKeysFromEngraveIds(const TArray<FName>& EngraveIds)
{
    TArray<FName> Keys;
    for (const FName& Id : EngraveIds)
    {
        const FString S = Id.ToString();
        if (S.StartsWith(TEXT("elem_"))) Keys.AddUnique(FName(*S.RightChop(5)));
        else if (S.StartsWith(TEXT("law_"))) Keys.AddUnique(FName(*S.RightChop(4)));
    }
    return Keys;
}

TArray<FName> FZoneRules::MpKeysFromSpell(const FSpellArray& Spell)
{
    TArray<FName> Keys;
    for (const FSpellSlot& S : Spell.Slots)
        if (!S.ManaTypeKey.IsNone()) Keys.AddUnique(FName(*(TEXT("mp:") + S.ManaTypeKey.ToString())));
    if (Spell.BaseMpCost > 0.f) Keys.AddUnique(FName(TEXT("mp_any")));
    return Keys;
}

bool FZoneRules::KeyCovers(FName RuleKey, const TArray<FName>& SkillKeys)
{
    if (RuleKey.IsNone()) { SC_EXIT(SpellExit, "FZoneRules::KeyCovers", "RuleKey_IsNone"); return false; }
    if (RuleKey == FName(TEXT("mp_all"))) { SC_EXIT(SpellExit, "FZoneRules::KeyCovers", "RuleKey_FName_TEXT_mp_all"); return SkillKeys.Contains(FName(TEXT("mp_any"))); }
    return RuleKey == FName(TEXT("all")) || SkillKeys.Contains(RuleKey);
}

bool FZoneRules::IsSuppressed(const TArray<FZoneBlockRule>& Rules, int32 Index)
{
    if (!Rules.IsValidIndex(Index)) { SC_EXIT(SpellExit, "FZoneRules::IsSuppressed", "Rules_IsValidIndex_Index"); return false; }
    const FZoneBlockRule& R = Rules[Index];
    for (int32 j = 0; j < Rules.Num(); ++j)
    {
        if (j == Index || Rules[j].OwnerKey == R.OwnerKey) { SC_EXIT(SpellExit, "FZoneRules::IsSuppressed", "j_Index_Rules_j_OwnerKey_R_OwnerKey"); continue; }
        if (Rules[j].Priority > R.Priority || (Rules[j].Priority == R.Priority && Rules[j].Serial > R.Serial)) { SC_EXIT(SpellExit, "FZoneRules::IsSuppressed", "Rules_j_Priority_R_Priority_Rules_j_Priority_R_Priority_"); return true; }
    }
    return false;
}

bool FZoneRules::IsMpKey(FName RuleKey)
{
    return RuleKey == FName(TEXT("mp_all")) || RuleKey.ToString().StartsWith(TEXT("mp:"));
}

int32 FZoneRules::FindBlocking(const TArray<FZoneBlockRule>& Rules, const TArray<FName>& SkillKeys, int32 SkillPriority, int32 SkillManaPrio)
{
    int32 Best = INDEX_NONE;
    for (int32 i = 0; i < Rules.Num(); ++i)
    {
        if (!KeyCovers(Rules[i].Key, SkillKeys) || IsSuppressed(Rules, i)) { SC_EXIT(SpellExit, "FZoneRules::FindBlocking", "KeyCovers_Rules_i_Key_SkillKeys_IsSuppressed_Rules_i"); continue; }
        if (IsMpKey(Rules[i].Key) ? !FManaPriority::AtLeast(Rules[i].ManaPrio, SkillManaPrio) : SkillPriority > Rules[i].Priority) { SC_EXIT(SpellExit, "FZoneRules::FindBlocking", "IsMpKey_Rules_i_Key_FManaPriority_AtLeast_Rules_i_ManaPr"); continue; }
        if (Best == INDEX_NONE || Rules[i].Priority > Rules[Best].Priority) Best = i;   // 回報優先級最高的那條（提示用）
    }
    return Best;
}

bool FZoneRules::Step(FZoneState& S, float Dt, const TArray<int32>& Inside, FZoneEvents& Out)
{
    const FZoneConfig& C = S.Config;

    // 成員差集：進入、離開
    TSet<int32> Now(Inside);
    for (int32 Id : Inside)
        if (!S.Members.Contains(Id) && C.When == EZoneWhen::Enter) Out.Enter.Add(Id);
    for (int32 Id : S.Members)
        if (!Now.Contains(Id) && C.When == EZoneWhen::Exit) Out.Exit.Add(Id);
    S.Members = MoveTemp(Now);

    // 每隔 N 秒：對目前在範圍內的每個對象各一次；一幀可以補跑好幾個間隔（上限 MaxTickRunsPerStep）
    if (C.When == EZoneWhen::Tick && C.Interval > 0.f)
    {
        S.TickAccum += Dt;
        int32 Runs = 0;
        while (S.TickAccum >= C.Interval)
        {
            S.TickAccum -= C.Interval;
            if (Runs >= MaxTickRunsPerStep) { SC_EXIT(SpellExit, "FZoneRules::Step", "Runs_MaxTickRunsPerStep"); continue; }
            ++Runs;
            TArray<int32> Ids = S.Members.Array();
            Ids.Sort();   // 輪流要有穩定的順序
            const int32 N = Ids.Num();
            if (N == 0) { SC_EXIT(SpellExit, "FZoneRules::Step", "N_0"); continue; }
            const int32 Take = FMath::Min(N, MaxTargetsPerTrigger);
            for (int32 i = 0; i < Take; ++i) Out.Tick.Add(Ids[(S.RotateCursor + i) % N]);
            S.RotateCursor = (S.RotateCursor + Take) % N;
        }
    }

    if (C.Life == EZoneLife::Timed)
    {
        S.Remaining -= Dt;
        SC_EXIT(SpellExit, "FZoneRules::Step", "C_Life_EZoneLife_Timed");
        return S.Remaining > 0.f;
    }
    return true;
}
