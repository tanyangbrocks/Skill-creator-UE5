#include "EngraveParams.h"
#include "TotemLibrary.h"

namespace
{
    using EK = EEngraveParamKind;

    TMap<FName, FEngraveParamSet> BuildTable()
    {
        TMap<FName, FEngraveParamSet> T;

        // ── 回復 green_heal（2026-12-28 你定案：單次與持續合成一個；數字先照現有行為補，待確認）──
        {
            FEngraveParamSet S;
            {   // 模式：單次（預設）／持續；持續比單次多 3 點（沿用原本持續回復 3＋持續時間 1＋頻率 1 比單次 2 多出的合計）
                FEngraveParamDef D; D.Key = TEXT("mode"); D.Label = TEXT("模式"); D.Kind = EK::Menu; D.DefaultOption = TEXT("once");
                D.Options = { { FName(TEXT("once")), TEXT("單次回復"), 0 }, { FName(TEXT("hot")), TEXT("持續回復"), 3 } };
                S.Defs.Add(D);
            }
            {   // 種類：九項
                FEngraveParamDef D; D.Key = TEXT("kind"); D.Label = TEXT("回復種類"); D.Kind = EK::Menu;
                for (const FOptionValue& K : FTotemLibrary::HealKinds()) D.Options.Add({ K.Option, K.Label, 0 });
                S.Defs.Add(D);
            }
            {   // 數量：綁到點數；百分比的前六項執行端夾在 0～100
                FEngraveParamDef D; D.Key = TEXT("amount"); D.Label = TEXT("數量"); D.Kind = EK::Number; D.bIsPoints = true;
                D.Min = 1.f; D.Max = 9999.f; D.Default = 10.f;
                S.Defs.Add(D);
            }
            {   // 持續時間（只有持續模式）：1～60 秒，預設 5
                FEngraveParamDef D; D.Key = TEXT("duration"); D.Label = TEXT("持續秒數"); D.Kind = EK::Number;
                D.Min = 1.f; D.Max = 60.f; D.Default = 5.f; D.ShowWhenKey = TEXT("mode"); D.ShowWhenValue = TEXT("hot");
                S.Defs.Add(D);
            }
            {   // 頻率（只有持續模式）：沿用六檔，預設每 1 秒
                FEngraveParamDef D; D.Key = TEXT("rate"); D.Label = TEXT("頻率（秒）"); D.Kind = EK::Menu; D.DefaultOption = TEXT("r1");
                for (const FOptionValue& R : FTotemLibrary::RedDotRates()) D.Options.Add({ R.Option, FString::Printf(TEXT("每 %s 秒"), *R.Label), 0 });
                D.ShowWhenKey = TEXT("mode"); D.ShowWhenValue = TEXT("hot");
                S.Defs.Add(D);
            }
            T.Add(TEXT("green_heal"), MoveTemp(S));
        }
        return T;
    }

    const TMap<FName, FEngraveParamSet>& Table()
    {
        static const TMap<FName, FEngraveParamSet> T = BuildTable();
        return T;
    }
}

const FEngraveParamSet* FEngraveParams::Find(FName EngraveId)
{
    return Table().Find(EngraveId);
}

FName FEngraveParams::GetMenu(const FEngraveParamSet& Set, const TMap<FName, FString>& P, FName Key)
{
    const FEngraveParamDef* D = Set.FindDef(Key);
    if (!D || D->Options.IsEmpty()) return NAME_None;
    if (const FString* V = P.Find(Key))
    {
        const FName Id(**V);
        for (const FEngraveParamOption& O : D->Options) if (O.Id == Id) return Id;
    }
    return D->DefaultOption.IsNone() ? D->Options[0].Id : D->DefaultOption;
}

float FEngraveParams::GetNumber(const FEngraveParamSet& Set, const TMap<FName, FString>& P, FName Key)
{
    const FEngraveParamDef* D = Set.FindDef(Key);
    if (!D) return 0.f;
    if (const FString* V = P.Find(Key)) return FMath::Clamp(FCString::Atof(**V), D->Min, D->Max);
    return D->Default;
}

bool FEngraveParams::IsActive(const FEngraveParamSet& Set, const FEngraveParamDef& D, const TMap<FName, FString>& P)
{
    if (D.ShowWhenKey.IsNone()) return true;
    return GetMenu(Set, P, D.ShowWhenKey) == D.ShowWhenValue;
}

int32 FEngraveParams::ExtraCost(FName EngraveId, const TMap<FName, FString>& P)
{
    const FEngraveParamSet* Set = Find(EngraveId);
    if (!Set) return 0;
    int32 Total = 0;
    for (const FEngraveParamDef& D : Set->Defs)
    {
        if (D.Kind != EK::Menu || !IsActive(*Set, D, P)) continue;
        const FName Sel = GetMenu(*Set, P, D.Key);
        for (const FEngraveParamOption& O : D.Options) if (O.Id == Sel) Total += O.ExtraCost;
    }
    return Total;
}

bool FEngraveParams::Validate(FName EngraveId, const TMap<FName, FString>& P, float Points, FString& OutError)
{
    const FEngraveParamSet* Set = Find(EngraveId);
    if (!Set) return true;
    for (const FEngraveParamDef& D : Set->Defs)
    {
        if (!IsActive(*Set, D, P)) continue;
        if (D.Kind == EK::Menu)
        {
            if (const FString* V = P.Find(D.Key))
            {
                const FName Id(**V);
                if (!D.Options.ContainsByPredicate([&Id](const FEngraveParamOption& O) { return O.Id == Id; }))
                { OutError = FString::Printf(TEXT("「%s」的選單值不在選單內"), *D.Label); return false; }
            }
        }
        else if (D.Kind == EK::Number)
        {
            float V = D.Default;
            if (D.bIsPoints) V = Points;
            else if (const FString* S = P.Find(D.Key)) V = FCString::Atof(**S);
            if (V < D.Min || V > D.Max)
            { OutError = FString::Printf(TEXT("「%s」要在 %g 到 %g 之間"), *D.Label, D.Min, D.Max); return false; }
        }
    }
    return true;
}
