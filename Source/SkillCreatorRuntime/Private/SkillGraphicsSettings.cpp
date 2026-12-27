#include "SkillGraphicsSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
    const TCHAR* Sec = TEXT("SkillCreatorGraphics");
    void SetCV(const TCHAR* Name, float V)
    {
        if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(Name)) C->Set(V, ECVF_SetByGameSetting);
    }
}

FSkillGraphics::FState FSkillGraphics::PresetState(int32 Preset)
{
    FState S; S.Preset = Preset;
    switch (Preset)
    {
    case Low:  S.RenderScale = 0.6f; S.bTSR = false; S.bShadows = false; S.bClouds = false; break;
    case Mid:  S.RenderScale = 0.8f; S.bTSR = true;  S.bShadows = true;  break;
    default:   S.RenderScale = 1.0f; S.bTSR = true;  S.bShadows = true;  break;
    }
    return S;
}

bool FSkillGraphics::IsInitialized()
{
    bool b = false;
    return GConfig && GConfig->GetBool(Sec, TEXT("Initialized"), b, GGameUserSettingsIni) && b;
}

FSkillGraphics::FState FSkillGraphics::Load()
{
    FState S = PresetState(High);
    if (!GConfig) return S;
    int32 P = High; float Sc = 1.f; bool T = true, Sh = true, Cl = true;
    if (GConfig->GetInt(Sec, TEXT("Preset"), P, GGameUserSettingsIni)) S.Preset = FMath::Clamp(P, 0, 3);
    if (GConfig->GetFloat(Sec, TEXT("RenderScale"), Sc, GGameUserSettingsIni)) S.RenderScale = FMath::Clamp(Sc, 0.5f, 1.f);
    if (GConfig->GetBool(Sec, TEXT("TSR"), T, GGameUserSettingsIni)) S.bTSR = T;
    if (GConfig->GetBool(Sec, TEXT("Shadows"), Sh, GGameUserSettingsIni)) S.bShadows = Sh;
    if (GConfig->GetBool(Sec, TEXT("Clouds"), Cl, GGameUserSettingsIni)) S.bClouds = Cl;
    return S;
}

void FSkillGraphics::Save(const FState& S)
{
    if (!GConfig) return;
    GConfig->SetBool(Sec, TEXT("Initialized"), true, GGameUserSettingsIni);
    GConfig->SetInt(Sec, TEXT("Preset"), S.Preset, GGameUserSettingsIni);
    GConfig->SetFloat(Sec, TEXT("RenderScale"), S.RenderScale, GGameUserSettingsIni);
    GConfig->SetBool(Sec, TEXT("TSR"), S.bTSR, GGameUserSettingsIni);
    GConfig->SetBool(Sec, TEXT("Shadows"), S.bShadows, GGameUserSettingsIni);
    GConfig->SetBool(Sec, TEXT("Clouds"), S.bClouds, GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
}

void FSkillGraphics::Apply(const FState& S)
{
    SetCV(TEXT("r.ScreenPercentage"), FMath::Clamp(S.RenderScale, 0.5f, 1.f) * 100.f);
    SetCV(TEXT("r.AntiAliasingMethod"), S.bTSR ? 4.f : 1.f);   // 4＝TSR、1＝FXAA
    SetCV(TEXT("r.ShadowQuality"), S.bShadows ? 3.f : 0.f);
    SetCV(TEXT("r.VolumetricCloud"), S.bClouds ? 1.f : 0.f);
    UE_LOG(LogTemp, Log, TEXT("[GfxSettings] 套用：預設檔=%d 算繪解析度=%.0f%% TSR=%d 陰影=%d 體積雲=%d"), S.Preset, S.RenderScale * 100.f, (int32)S.bTSR, (int32)S.bShadows, (int32)S.bClouds);
}

bool FSkillGraphics::IsWeakGpu(FString* OutName)
{
    const FString Name = FPlatformMisc::GetPrimaryGPUBrand();
    if (OutName) *OutName = Name;
    const bool bIntelIntegrated = Name.Contains(TEXT("Intel")) && !Name.Contains(TEXT("Arc(TM) A")) && !Name.Contains(TEXT("Arc(TM) B"));
    const bool bAmdIntegrated   = Name.EndsWith(TEXT("Radeon(TM) Graphics")) || Name.Contains(TEXT("Radeon(TM) Vega")) || Name.Contains(TEXT("780M")) || Name.Contains(TEXT("760M")) || Name.Contains(TEXT("680M"));
    return bIntelIntegrated || bAmdIntegrated;
}

void FSkillGraphics::ApplyAtStartup()
{
    if (FParse::Param(FCommandLine::Get(), TEXT("Benchmark"))) return;
    FString Gpu;
    const bool bWeak = IsWeakGpu(&Gpu);
    if (!IsInitialized())
    {
        const FState S = PresetState(bWeak ? Low : High);
        Save(S);
        UE_LOG(LogTemp, Log, TEXT("[GfxSettings] 第一次啟動：顯示卡=「%s」→ %s，已存檔"), *Gpu, bWeak ? TEXT("弱顯示卡，套用「低」畫質") : TEXT("套用「高」畫質"));
    }
    Apply(Load());
}
