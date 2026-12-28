#include "ZoneRules.h"
#include "EngraveParams.h"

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
        else if (Id == TEXT("zone_trigger"))
        {
            const FName V = MenuOf(E, TEXT("when"));
            C.When = V == TEXT("enter") ? EZoneWhen::Enter : V == TEXT("exit") ? EZoneWhen::Exit : EZoneWhen::Tick;
            C.Interval = FMath::Clamp(NumberOf(E, TEXT("interval"), C.Interval), 0.25f, 60.f);
        }
        else if (Id == TEXT("zone_block"))
        {
            C.BlockKey = MenuOf(E, TEXT("block"));
            C.PriorityBonus = FMath::Clamp(E.Points, 0, 10);
        }
    }
    return C;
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
            if (Runs >= MaxTickRunsPerStep) continue;   // 超過上限的間隔直接丟掉
            ++Runs;
            TArray<int32> Ids = S.Members.Array();
            Ids.Sort();   // 輪流要有穩定的順序
            const int32 N = Ids.Num();
            if (N == 0) continue;
            const int32 Take = FMath::Min(N, MaxTargetsPerTrigger);
            for (int32 i = 0; i < Take; ++i) Out.Tick.Add(Ids[(S.RotateCursor + i) % N]);
            S.RotateCursor = (S.RotateCursor + Take) % N;
        }
    }

    if (C.Life == EZoneLife::Timed)
    {
        S.Remaining -= Dt;
        return S.Remaining > 0.f;
    }
    return true;
}
