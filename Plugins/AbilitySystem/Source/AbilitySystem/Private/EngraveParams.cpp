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

        // ════ 步驟 2（2026-12-28）：其餘多刻印搭配的搬進來 ════
        auto MakeMenu = [](const TCHAR* Key, const TCHAR* Label, TArray<FEngraveParamOption> Opts, FName Default = NAME_None) -> FEngraveParamDef
        {
            FEngraveParamDef D; D.Key = Key; D.Label = Label; D.Kind = EK::Menu; D.Options = MoveTemp(Opts); D.DefaultOption = Default; return D;
        };
        auto MakePoints = [](const TCHAR* Label, float Min, float Max, float Default) -> FEngraveParamDef
        {
            FEngraveParamDef D; D.Key = TEXT("points"); D.Label = Label; D.Kind = EK::Number; D.bIsPoints = true; D.Min = Min; D.Max = Max; D.Default = Default; return D;
        };

        {   // 持續傷害（紅）：持續秒數、頻率、點數＝每跳固定傷害加點（原〔持續傷害〕＋〔持續傷害頻率〕）
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Dur; for (const FOptionValue& V : FTotemLibrary::RedDotDurations()) Dur.Add({ V.Option, FString::Printf(TEXT("%s 秒"), *V.Label), 0 });
            TArray<FEngraveParamOption> Rate; for (const FOptionValue& R : FTotemLibrary::RedDotRates()) Rate.Add({ R.Option, FString::Printf(TEXT("每 %s 秒"), *R.Label), 0 });
            S.Defs.Add(MakeMenu(TEXT("duration"), TEXT("持續"), Dur));
            S.Defs.Add(MakeMenu(TEXT("rate"), TEXT("頻率"), Rate, TEXT("r1")));
            S.Defs.Add(MakePoints(TEXT("每跳傷害加點"), 0.f, 999.f, 1.f));
            T.Add(TEXT("red_dot"), MoveTemp(S));
        }
        {   // 連續傷害（白）：觸發間隔、強度、點數＝持續秒數加點（原〔連續傷害〕＋〔連續傷害強度〕）
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Iv; for (const FDotInterval& I : FTotemLibrary::DotIntervals()) Iv.Add({ I.Option, FString::Printf(TEXT("每 %s 秒"), *I.Label), 0 });
            TArray<FEngraveParamOption> Pw; FName PwDefault = NAME_None; float Best = 1e9f;
            for (const FOptionValue& P : FTotemLibrary::ChainPowers())
            {
                Pw.Add({ P.Option, FString::Printf(TEXT("每秒 %s"), *P.Label), 0 });
                const float Diff = FMath::Abs(P.Value - FTotemLibrary::DefaultChainPower);
                if (Diff < Best) { Best = Diff; PwDefault = P.Option; }
            }
            S.Defs.Add(MakeMenu(TEXT("interval"), TEXT("間隔"), Iv, TEXT("i1")));
            S.Defs.Add(MakeMenu(TEXT("power"), TEXT("強度"), Pw, PwDefault));
            S.Defs.Add(MakePoints(TEXT("持續秒數加點"), 0.f, 60.f, 1.f));
            T.Add(TEXT("white_chain"), MoveTemp(S));
        }
        {   // 無視防禦（白）：物理或能量
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Opts; for (const FName& O : FTotemLibrary::IgnoreDefOptions()) Opts.Add({ O, FTotemLibrary::IgnoreOptionLabel(O), 0 });
            S.Defs.Add(MakeMenu(TEXT("target"), TEXT("對象"), Opts));
            S.Defs.Add(MakePoints(TEXT("加點"), 0.f, 999.f, 1.f));
            T.Add(TEXT("white_ignore_def"), MoveTemp(S));
        }
        {   // 無視抗性（白）：11 種元素與 14 種法則
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Opts; for (const FName& O : FTotemLibrary::IgnoreResOptions()) Opts.Add({ O, FTotemLibrary::IgnoreOptionLabel(O), 0 });
            S.Defs.Add(MakeMenu(TEXT("target"), TEXT("對象"), Opts));
            S.Defs.Add(MakePoints(TEXT("加點"), 0.f, 999.f, 1.f));
            T.Add(TEXT("white_ignore_res"), MoveTemp(S));
        }
        {   // 技能（奪取／複製）（紅）：奪取比複製多 2 點（原本 10 與 8）；點數＝成功機率 %
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("mode"), TEXT("方式"), { { FName(TEXT("steal")), TEXT("奪取"), 2 }, { FName(TEXT("copy")), TEXT("複製"), 0 } }));
            S.Defs.Add(MakePoints(TEXT("成功機率 %"), 1.f, 100.f, 10.f));
            T.Add(TEXT("red_skill"), MoveTemp(S));
        }
        {   // 負面代價（黃）：給自己附加的異常狀態；點數＝持續秒數
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Opts; for (const FOptionValue& St : FTotemLibrary::NegativeCostStatuses()) Opts.Add({ St.Option, St.Label, 0 });
            S.Defs.Add(MakeMenu(TEXT("status"), TEXT("異常狀態"), Opts));
            S.Defs.Add(MakePoints(TEXT("持續秒數"), 1.f, 600.f, 5.f));
            T.Add(TEXT("yellow_negative_cost"), MoveTemp(S));
        }
        {   // 多段發動（改造）：等下一次按鍵的時間限制；點數＝段數
            FEngraveParamSet S;
            TArray<FEngraveParamOption> Opts; for (const FOptionValue& W : FTotemLibrary::StageWindows()) Opts.Add({ W.Option, W.Label, 0 });
            S.Defs.Add(MakeMenu(TEXT("window"), TEXT("按鍵時限"), Opts, TEXT("w0")));
            S.Defs.Add(MakePoints(TEXT("段數"), 1.f, 10.f, 2.f));
            T.Add(TEXT("blue_multi"), MoveTemp(S));
        }
        {   // 開關切換（改造）：預設開啟／預設關閉；沒有點數欄
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("default"), TEXT("預設"), { { FName(TEXT("on")), TEXT("預設開啟"), 0 }, { FName(TEXT("off")), TEXT("預設關閉"), 0 } }, TEXT("off")));
            T.Add(TEXT("blue_toggle"), MoveTemp(S));
        }
        {   // 免疫異常狀態（綠）：免疫哪一類；點數＝持續秒數
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("scope"), TEXT("免疫"), { { FName(TEXT("control")), TEXT("控制類異常狀態"), 0 }, { FName(TEXT("debuff")), TEXT("減益類異常狀態"), 0 }, { FName(TEXT("all")), TEXT("所有異常狀態"), 4 } }, TEXT("control")));
            S.Defs.Add(MakePoints(TEXT("持續秒數"), 1.f, 600.f, 5.f));
            T.Add(TEXT("green_immunity"), MoveTemp(S));
        }
        {   // 技能無效化（紅，連鎖用）：範圍；沒有點數欄
            FEngraveParamSet S;
            S.Defs.Add(MakeMenu(TEXT("scope"), TEXT("範圍"), { { FName(TEXT("top")), TEXT("緊鄰的上一層"), 0 }, { FName(TEXT("all")), TEXT("對方所有層"), 4 } }, TEXT("top")));
            T.Add(TEXT("red_negate"), MoveTemp(S));
        }
        {   // 附加狀態：選單（狀態，沿用 Option 欄位）之外多一個持續秒數（0＝用各狀態的預設）。附加狀態本身是合併選單刻印，所以這裡只宣告多出來的參數
            FEngraveParamSet S;
            FEngraveParamDef D; D.Key = TEXT("duration"); D.Label = TEXT("持續秒數（0＝預設）"); D.Kind = EK::Number; D.Min = 0.f; D.Max = 600.f; D.Default = 0.f;
            S.Defs.Add(D);
            T.Add(TEXT("attach_status"), MoveTemp(S));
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

bool FEngraveParams::UsesPoints(FName EngraveId)
{
    const FEngraveParamSet* Set = Find(EngraveId);
    if (!Set) return true;   // 沒宣告參數的舊式刻印都用點數
    if (Set->Defs.ContainsByPredicate([](const FEngraveParamDef& D) { return D.bIsPoints; })) return true;
    return false;
}
