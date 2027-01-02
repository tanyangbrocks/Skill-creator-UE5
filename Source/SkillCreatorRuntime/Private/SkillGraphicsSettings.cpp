#include "SkillGraphicsSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "DiagLog.h"

namespace
{
    const TCHAR* Sec = TEXT("SkillCreatorGraphics");
    void SetCV(const TCHAR* Name, float V)
    {
        if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(Name)) C->Set(V, ECVF_SetByGameSetting);
    }
}

const TArray<FSkillGraphics::FAdvOption>& FSkillGraphics::AdvancedOptions()
{
    // 欄位：Id、分組、名稱、說明、CVar、開值、關值、低預設檔的開值、低／中／高的預設開關。
    // 預設開關必須與 Apply() 依預設檔設的值一致（低與中關 AO／動態模糊／半透明照明體積；低另關深度預通道、景深、光束、SSR、降 Bloom 與色階抖動）。
    static const TArray<FAdvOption> T = {
        { TEXT("TSR"),       TEXT("畫面與抗鋸齒"), TEXT("TSR 抗鋸齒"), TEXT("時間性超解析抗鋸齒，邊緣最平滑。關閉改用 FXAA（較省，邊緣較糊）。"), TEXT(""), 1.f, 0.f, -1.f, false, true, true },
        { TEXT("Bloom"),     TEXT("畫面與抗鋸齒"), TEXT("泛光（Bloom）"), TEXT("亮處向外暈開的光。關閉可省一點後處理時間，夜景與火光會變乾。低畫質預設是降階的泛光。"), TEXT("r.BloomQuality"), 5.f, 0.f, 2.f, true, true, true },
        { TEXT("LensFlare"), TEXT("畫面與抗鋸齒"), TEXT("鏡頭光暈"), TEXT("強光進入鏡頭產生的光斑。"), TEXT("r.LensFlareQuality"), 2.f, 0.f, -1.f, true, true, true },
        { TEXT("Fringe"),    TEXT("畫面與抗鋸齒"), TEXT("色差（邊緣色散）"), TEXT("畫面邊緣的紅藍分離效果。"), TEXT("r.SceneColorFringeQuality"), 1.f, 0.f, -1.f, true, true, true },
        { TEXT("Dither"),    TEXT("畫面與抗鋸齒"), TEXT("色階抖動（消除色帶）"), TEXT("在漸層上加極細的雜訊避免色帶。關閉幾乎省不了時間，漸層天空可能出現條紋。低畫質預設關閉。"), TEXT("r.Tonemapper.GrainQuantization"), 1.f, 0.f, -1.f, false, true, true },
        { TEXT("MotionBlur"),TEXT("畫面與抗鋸齒"), TEXT("動態模糊"), TEXT("移動時的殘影模糊。關閉可省速度緩衝相關的 GPU 時間（實測約 1.4 ms），對戰鬥判讀也較清楚。低與中畫質預設關閉。"), TEXT("r.MotionBlurQuality"), 4.f, 0.f, -1.f, false, false, true },
        { TEXT("DoF"),       TEXT("畫面與抗鋸齒"), TEXT("景深"), TEXT("焦點外的模糊。低畫質預設關閉。"), TEXT("r.DepthOfFieldQuality"), 2.f, 0.f, -1.f, false, true, true },

        { TEXT("Shadows"),   TEXT("光影"), TEXT("陰影"), TEXT("動態陰影。低畫質預設關閉，是最吃效能的項目之一。"), TEXT(""), 1.f, 0.f, -1.f, false, true, true },
        { TEXT("AO"),        TEXT("光影"), TEXT("環境光遮蔽（AO）"), TEXT("牆角與縫隙變暗，增加立體感。實測約 5 ms GPU（內顯）。低與中畫質預設關閉。"), TEXT("r.AmbientOcclusionLevels"), -1.f, 0.f, -1.f, false, false, true },
        { TEXT("ContactShadow"), TEXT("光影"), TEXT("接觸陰影"), TEXT("物體貼地處的細小陰影。只有開啟陰影時才有作用。"), TEXT("r.ContactShadows"), 1.f, 0.f, -1.f, true, true, true },
        { TEXT("SSR"),       TEXT("光影"), TEXT("螢幕空間反射（SSR）"), TEXT("水面與光滑表面映出周圍景物。低畫質預設關閉。"), TEXT("r.SSR.Quality"), 3.f, 0.f, -1.f, false, true, true },
        { TEXT("LightShaft"),TEXT("光影"), TEXT("光束（Light Shafts）"), TEXT("太陽穿過雲層或樹縫的光柱。低畫質預設關閉。"), TEXT("r.LightShaftQuality"), 1.f, 0.f, -1.f, false, true, true },
        { TEXT("TransVol"),  TEXT("光影"), TEXT("半透明物件受光體積"), TEXT("讓煙、霧、水等半透明物件吃到場景光。關閉可省清除與注入體積的時間（實測合計約 4～5 ms）。低與中畫質預設關閉。"), TEXT("r.TranslucencyLightingVolume"), 1.f, 0.f, -1.f, false, false, true },

        { TEXT("Clouds"),    TEXT("天空與大氣"), TEXT("體積雲"), TEXT("立體的雲。關閉可明顯省效能（實測約三成 GPU 時間）。低畫質預設關閉。"), TEXT(""), 1.f, 0.f, -1.f, false, true, true },
        { TEXT("Fog"),       TEXT("天空與大氣"), TEXT("高度霧"), TEXT("遠處與低處的霧氣。"), TEXT("r.Fog"), 1.f, 0.f, -1.f, true, true, true },
        { TEXT("VolFog"),    TEXT("天空與大氣"), TEXT("體積霧（光線穿過霧氣）"), TEXT("霧中的光柱與體積光照。"), TEXT("r.VolumetricFog"), 1.f, 0.f, -1.f, true, true, true },

        { TEXT("EarlyZ"),    TEXT("繪製效率"), TEXT("深度預通道"), TEXT("先畫一輪深度再上色，減少被遮住部分的上色。地形分段很多時會讓繪製呼叫幾乎加倍；低畫質預設關閉（繪製呼叫約省一半，代價是多一些過度繪製）。"), TEXT("r.EarlyZPass"), 3.f, 0.f, -1.f, false, true, true },
    };
    return T;
}

static const FSkillGraphics::FAdvOption* FindAdv(FName Id)
{
    for (const FSkillGraphics::FAdvOption& O : FSkillGraphics::AdvancedOptions()) { if (Id == FName(O.Id)) return &O; }
    return nullptr;
}

static bool AdvDefaultOn(const FSkillGraphics::FAdvOption& O, int32 Preset)
{
    return Preset == FSkillGraphics::Low ? O.bDefLow : Preset == FSkillGraphics::Mid ? O.bDefMid : O.bDefHigh;
}

bool FSkillGraphics::AdvGet(const FState& S, FName Id)
{
    const FAdvOption* O = FindAdv(Id);
    if (!O) { SC_EXIT(RuntimeExit, "FSkillGraphics::AdvGet", "O"); return false; }
    if (const bool* V = S.Adv.Find(Id)) { SC_EXIT(RuntimeExit, "FSkillGraphics::AdvGet", "const_bool_V_S_Adv_Find_Id"); return *V; }
    if (Id == FName(TEXT("TSR"))) { SC_EXIT(RuntimeExit, "FSkillGraphics::AdvGet", "Id_FName_TEXT_TSR"); return S.bTSR; }
    if (Id == FName(TEXT("Shadows"))) { SC_EXIT(RuntimeExit, "FSkillGraphics::AdvGet", "Id_FName_TEXT_Shadows"); return S.bShadows; }
    if (Id == FName(TEXT("Clouds"))) { SC_EXIT(RuntimeExit, "FSkillGraphics::AdvGet", "Id_FName_TEXT_Clouds"); return S.bClouds; }
    return AdvDefaultOn(*O, S.Preset);
}

void FSkillGraphics::AdvSet(FState& S, FName Id, bool bOn)
{
    const FAdvOption* O = FindAdv(Id);
    if (!O) { SC_EXIT(RuntimeExit, "FSkillGraphics::AdvSet", "O"); return; }
    // 三個已有欄位的項目直接寫欄位（與主設定頁的三個核取方塊是同一份資料），不放進覆寫表
    if (Id == FName(TEXT("TSR"))) { SC_EXIT(RuntimeExit, "FSkillGraphics::AdvSet", "Id_FName_TEXT_TSR"); S.bTSR = bOn; return; }
    if (Id == FName(TEXT("Shadows"))) { SC_EXIT(RuntimeExit, "FSkillGraphics::AdvSet", "Id_FName_TEXT_Shadows"); S.bShadows = bOn; return; }
    if (Id == FName(TEXT("Clouds"))) { SC_EXIT(RuntimeExit, "FSkillGraphics::AdvSet", "Id_FName_TEXT_Clouds"); S.bClouds = bOn; return; }
    if (bOn == AdvDefaultOn(*O, S.Preset)) S.Adv.Remove(Id); else S.Adv.Add(Id, bOn);
}

int32 FSkillGraphics::AdvOverrideCount(const FState& S) { return S.Adv.Num(); }

FSkillGraphics::FState FSkillGraphics::PresetState(int32 Preset)
{
    FState S; S.Preset = Preset;
    switch (Preset)
    {
    case Low:  S.RenderScale = 0.6f; S.bTSR = false; S.bShadows = false; S.bClouds = false; S.FarUnits = 120.f; break;
    case Mid:  S.RenderScale = 0.8f; S.bTSR = true;  S.bShadows = true;  S.FarUnits = 160.f; break;
    default:   S.RenderScale = 1.0f; S.bTSR = true;  S.bShadows = true;  S.FarUnits = 192.f; break;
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
    if (!GConfig) { SC_EXIT(RuntimeExit, "FSkillGraphics::Load", "GConfig"); return S; }
    int32 P = High; float Sc = 1.f; bool T = true, Sh = true, Cl = true;
    if (GConfig->GetInt(Sec, TEXT("Preset"), P, GGameUserSettingsIni)) S.Preset = FMath::Clamp(P, 0, 3);
    if (GConfig->GetFloat(Sec, TEXT("RenderScale"), Sc, GGameUserSettingsIni)) S.RenderScale = FMath::Clamp(Sc, 0.5f, 1.f);
    if (GConfig->GetBool(Sec, TEXT("TSR"), T, GGameUserSettingsIni)) S.bTSR = T;
    if (GConfig->GetBool(Sec, TEXT("Shadows"), Sh, GGameUserSettingsIni)) S.bShadows = Sh;
    if (GConfig->GetBool(Sec, TEXT("Clouds"), Cl, GGameUserSettingsIni)) S.bClouds = Cl;
    // 遠景距離：舊存檔沒有這個欄位 → 依預設檔補（Low／Mid／High 各有自己的值），自訂則用高
    float Far = PresetState(S.Preset <= High ? S.Preset : High).FarUnits;
    GConfig->GetFloat(Sec, TEXT("FarUnits"), Far, GGameUserSettingsIni);
    S.FarUnits = FMath::Clamp(Far, 100.f, 192.f);
    for (const FAdvOption& O : AdvancedOptions())
    {
        if (!*O.CVar) { SC_EXIT(RuntimeExit, "FSkillGraphics::Load", "O_CVar"); continue; }
        bool B = false;
        if (GConfig->GetBool(Sec, *(FString(TEXT("Adv_")) + O.Id), B, GGameUserSettingsIni)) S.Adv.Add(FName(O.Id), B);
    }
    return S;
}

void FSkillGraphics::Save(const FState& S)
{
    if (!GConfig) { SC_EXIT(RuntimeExit, "FSkillGraphics::Save", "GConfig"); return; }
    GConfig->SetBool(Sec, TEXT("Initialized"), true, GGameUserSettingsIni);
    GConfig->SetInt(Sec, TEXT("Preset"), S.Preset, GGameUserSettingsIni);
    GConfig->SetFloat(Sec, TEXT("RenderScale"), S.RenderScale, GGameUserSettingsIni);
    GConfig->SetBool(Sec, TEXT("TSR"), S.bTSR, GGameUserSettingsIni);
    GConfig->SetBool(Sec, TEXT("Shadows"), S.bShadows, GGameUserSettingsIni);
    GConfig->SetBool(Sec, TEXT("Clouds"), S.bClouds, GGameUserSettingsIni);
    GConfig->SetFloat(Sec, TEXT("FarUnits"), S.FarUnits, GGameUserSettingsIni);
    for (const FAdvOption& O : AdvancedOptions())
    {
        if (!*O.CVar) { SC_EXIT(RuntimeExit, "FSkillGraphics::Save", "O_CVar"); continue; }
        const FString Key = FString(TEXT("Adv_")) + O.Id;
        if (const bool* V = S.Adv.Find(FName(O.Id))) GConfig->SetBool(Sec, *Key, *V, GGameUserSettingsIni);
        else GConfig->RemoveKey(Sec, *Key, GGameUserSettingsIni);
    }
    GConfig->Flush(false, GGameUserSettingsIni);
}

void FSkillGraphics::Apply(const FState& S)
{
    SetCV(TEXT("r.ScreenPercentage"), FMath::Clamp(S.RenderScale, 0.5f, 1.f) * 100.f);
    SetCV(TEXT("r.AntiAliasingMethod"), S.bTSR ? 4.f : 1.f);   // 4＝TSR、1＝FXAA
    SetCV(TEXT("r.ShadowQuality"), S.bShadows ? 3.f : 0.f);
    SetCV(TEXT("r.VolumetricCloud"), S.bClouds ? 1.f : 0.f);
    SetCV(TEXT("sc.FarViewUnits"), FMath::Clamp(S.FarUnits, 100.f, 192.f));   // 由 VoxelWorld 的遠景分級讀取
    // 弱顯示卡減負（2027-01-01，依打包版 ProfileGPU 實測：AO 約 5ms、ClearTranslucencyLightingVolume＋Inject 約 3～5ms、Velocity Flatten 約 1.4ms、
    // 景深／光束／SSR 各有固定成本；近圈地形約 117 萬三角形，深度預通道讓每個分段畫兩次）。只動「低」與「中」，「高」與自訂維持原樣。
    const bool bLowP = (S.Preset == Low), bMidP = (S.Preset == Mid);
    SetCV(TEXT("sc.NearViewUnits"), bLowP ? 64.f : bMidP ? 80.f : 0.f);   // 近圈地形半徑：低 64 格（約剩 44% 三角形）、中 80 格（約剩 69%）、高不限制（自訂沿用「高」）
    if (bLowP || bMidP)
    {
        SetCV(TEXT("r.MotionBlurQuality"), 0.f);
        SetCV(TEXT("r.TranslucencyLightingVolume"), 0.f);
        SetCV(TEXT("r.AmbientOcclusionLevels"), 0.f);
    }
    if (bLowP)
    {
        SetCV(TEXT("r.EarlyZPass"), 0.f);              // 不做深度預通道：近圈 1381 個分段少畫一輪（繪製呼叫約省一半，代價是多一些過度繪製）
        SetCV(TEXT("r.DepthOfFieldQuality"), 0.f);
        SetCV(TEXT("r.LightShaftQuality"), 0.f);
        SetCV(TEXT("r.SSR.Quality"), 0.f);
        SetCV(TEXT("r.BloomQuality"), 2.f);
        SetCV(TEXT("r.Tonemapper.GrainQuantization"), 0.f);
    }
    else
    {
        SetCV(TEXT("r.EarlyZPass"), 3.f);              // 引擎預設：自動
    }
    // 本次執行中曾被覆寫、現在不再覆寫的項目（例如按了預設檔或在進階面板改回預設）：還原成該預設檔的值。從沒被覆寫過的項目完全不碰，所以預設檔行為不變。
    static TSet<FName> GPrevAdv;
    for (const FName& Id : GPrevAdv)
    {
        const FAdvOption* O = FindAdv(Id);
        if (!O || !*O->CVar || S.Adv.Contains(Id)) { SC_EXIT(RuntimeExit, "FSkillGraphics::Apply", "O_O_CVar_S_Adv_Contains_Id"); continue; }
        const bool bDef = AdvDefaultOn(*O, S.Preset);
        const float OnV = (S.Preset == Low && O->LowOnVal >= 0.f) ? O->LowOnVal : O->OnVal;
        SetCV(O->CVar, bDef ? OnV : O->OffVal);
    }
    GPrevAdv.Empty();
    for (const TPair<FName, bool>& P : S.Adv) GPrevAdv.Add(P.Key);
    // 進階單項覆寫：預設檔照舊先設好，再把玩家在「進階」面板動過的項目蓋上去
    for (const TPair<FName, bool>& P : S.Adv)
    {
        const FAdvOption* O = FindAdv(P.Key);
        if (!O || !*O->CVar) { SC_EXIT(RuntimeExit, "FSkillGraphics::Apply", "O_O_CVar"); continue; }
        const float OnV = (S.Preset == Low && O->LowOnVal >= 0.f) ? O->LowOnVal : O->OnVal;
        SetCV(O->CVar, P.Value ? OnV : O->OffVal);
        SC_DIAG(GfxAdv, Info, TEXT("覆寫 %s（%s）＝%s → %s=%.0f"), O->Id, O->Label, P.Value ? TEXT("開") : TEXT("關"), O->CVar, P.Value ? OnV : O->OffVal);
    }
    {
        auto Cv = [](const TCHAR* N) -> FString
        {
            IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(N);
            return C ? C->GetString() : FString(TEXT("不存在"));
        };
        SC_DIAG(RenderCVars, Info, TEXT("實際值：MotionBlurQuality=%s TranslucencyLightingVolume=%s AmbientOcclusionLevels=%s EarlyZPass=%s DepthOfFieldQuality=%s LightShaftQuality=%s SSR.Quality=%s BloomQuality=%s ShadowQuality=%s CSM.MaxCascades=%s ScreenPercentage=%s AntiAliasingMethod=%s Substrate=%s"),
            *Cv(TEXT("r.MotionBlurQuality")), *Cv(TEXT("r.TranslucencyLightingVolume")), *Cv(TEXT("r.AmbientOcclusionLevels")), *Cv(TEXT("r.EarlyZPass")), *Cv(TEXT("r.DepthOfFieldQuality")),
            *Cv(TEXT("r.LightShaftQuality")), *Cv(TEXT("r.SSR.Quality")), *Cv(TEXT("r.BloomQuality")), *Cv(TEXT("r.ShadowQuality")), *Cv(TEXT("r.Shadow.CSM.MaxCascades")),
            *Cv(TEXT("r.ScreenPercentage")), *Cv(TEXT("r.AntiAliasingMethod")), *Cv(TEXT("r.Substrate")));
    }
    SC_DIAG(GfxSettings, Info, TEXT("套用：預設檔=%d 算繪解析度=%.0f%% TSR=%d 陰影=%d 體積雲=%d 遠景=%.0f格"), S.Preset, S.RenderScale * 100.f, (int32)S.bTSR, (int32)S.bShadows, (int32)S.bClouds, S.FarUnits);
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
    if (FParse::Param(FCommandLine::Get(), TEXT("Benchmark"))) { SC_EXIT(RuntimeExit, "FSkillGraphics::ApplyAtStartup", "FParse_Param_FCommandLine_Get_TEXT_Benchmark"); return; }
    FString Gpu;
    const bool bWeak = IsWeakGpu(&Gpu);
    if (!IsInitialized())
    {
        const FState S = PresetState(bWeak ? Low : High);
        Save(S);
        SC_DIAG(GfxSettings, Info, TEXT("第一次啟動：顯示卡=「%s」→ %s，已存檔"), *Gpu, bWeak ? TEXT("弱顯示卡，套用「低」畫質") : TEXT("套用「高」畫質"));
    }
    Apply(Load());
}
