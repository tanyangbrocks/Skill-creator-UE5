#include "WhisperRecognizer.h"
#include "DiagLog.h"
#include "SpeechLanguages.h"
#include "AudioCaptureCore.h"
#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformMisc.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "RHI.h"

THIRD_PARTY_INCLUDES_START
#include "whisper.h"
THIRD_PARTY_INCLUDES_END

DEFINE_LOG_CATEGORY_STATIC(LogSpeechDiag, Log, All);
#define SPDIAG(Fmt, ...) UE_LOG(LogSpeechDiag, Log, TEXT("[SpeechDiag] " Fmt), ##__VA_ARGS__)

namespace
{
    constexpr int32 WhisperRate = 16000;
    constexpr float SilenceEndSeconds = 0.8f;     // 詠唱模式：說話後連續靜音多久就結束
    constexpr float MinSpeechRms = 0.012f;        // 判定「有人在講話」的最低能量（會再依底噪調高）
    constexpr float MinClipSeconds = 0.35f;       // 短於這個長度不辨識

    // whisper.cpp 的函式指標（DLL 動態載入，不連結 import lib）
    struct FWhisperApi
    {
        decltype(&whisper_context_default_params) ContextDefaultParams = nullptr;
        decltype(&whisper_init_from_file_with_params) InitFromFile = nullptr;
        decltype(&whisper_free) Free = nullptr;
        decltype(&whisper_full_default_params) FullDefaultParams = nullptr;
        decltype(&whisper_full) Full = nullptr;
        decltype(&whisper_full_n_segments) NSegments = nullptr;
        decltype(&whisper_full_get_segment_text) SegmentText = nullptr;
        decltype(&whisper_full_lang_id) LangId = nullptr;
        decltype(&whisper_lang_str) LangStr = nullptr;
        decltype(&whisper_print_system_info) SystemInfo = nullptr;
        bool IsValid() const { return ContextDefaultParams && InitFromFile && Free && FullDefaultParams && Full && NSegments && SegmentText && LangId && LangStr; }
    };

    FString ConfigString(const TCHAR* Key, const FString& Default)
    {
        FString V;
        return (GConfig && GConfig->GetString(TEXT("Speech"), Key, V, GGameIni) && !V.IsEmpty()) ? V : Default;
    }
    bool ConfigBool(const TCHAR* Key, bool Default)
    {
        bool V = Default;
        if (GConfig) GConfig->GetBool(TEXT("Speech"), Key, V, GGameIni);
        return V;
    }
    FString ResolveDir(const FString& Dir)
    {
        return FPaths::IsRelative(Dir) ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), Dir) : Dir;
    }
    FSpeechResult Fail(const FString& Why) { FSpeechResult R; R.bOk = false; R.Error = Why; return R; }
}

struct FWhisperRecognizer::FImpl
{
    enum class EBackend : uint8 { None, Cpu, Cuda, Vulkan };

    // ── 設定（建構時讀一次）
    FString DllRoot;       // ThirdParty/Whisper/bin
    FString ModelDir;      // Models/whisper
    FString ModelName;     // small／base
    bool bUseGpu = true;

    // ── 推論端狀態（只在推論執行緒碰；用 InferMutex 保護）
    FCriticalSection InferMutex;
    FWhisperApi Api;
    TArray<void*> DllHandles;
    whisper_context* Ctx = nullptr;
    EBackend Backend = EBackend::None;
    FString LoadedModelPath;
    FString FallbackNote;
    mutable FCriticalSection NoteMutex;
    bool bWarnedFallback = false;
    TAtomic<bool> bInferring{false};

    // ── 收音端狀態
    TUniquePtr<Audio::FAudioCapture> Capture;
    FCriticalSection BufMutex;
    TArray<float> Samples;           // 16 kHz 單聲道
    double ResampleAcc = 0.0;        // 重取樣相位
    float PrevSample = 0.f;
    TAtomic<float> Level{0.f};
    TAtomic<float> PeakRms{0.f};
    TAtomic<float> NoiseFloor{0.003f};
    TAtomic<int32> SpeechSamples{0};     // 已偵測到有聲的樣本數（16k）
    TAtomic<int32> SilenceSamples{0};    // 說話後連續靜音的樣本數
    TAtomic<bool> bSpeechStarted{false};
    TAtomic<bool> bListening{false};
    FSpeechListenParams Params;
    TFunction<void(const FSpeechResult&)> OnResult;
    FTSTicker::FDelegateHandle TickHandle;
    double ListenStartTime = 0.0;
    int32 CaptureRate = 0;
    int32 CaptureChannels = 0;

    FImpl()
    {
        DllRoot = ResolveDir(ConfigString(TEXT("DllDir"), TEXT("ThirdParty/Whisper/bin")));
        ModelDir = ResolveDir(ConfigString(TEXT("ModelDir"), TEXT("Models/whisper")));
        ModelName = ConfigString(TEXT("Model"), TEXT("small"));
        bUseGpu = ConfigBool(TEXT("UseGpu"), true);
    }

    FString ModelPathFor(const FString& Name) const { return FPaths::Combine(ModelDir, FString::Printf(TEXT("ggml-%s.bin"), *Name)); }

    // 實際使用的模型檔：偏好 ModelName；沒有就退到另一個。CPU 且核心少時偏好 base
    FString PickModelPath(bool bCpuOnly) const
    {
        TArray<FString> Order;
        FString Want = ModelName;
        if (bCpuOnly && FPlatformMisc::NumberOfCores() < 6 && Want == TEXT("small")) Want = TEXT("base");
        Order.Add(Want);
        Order.AddUnique(TEXT("small"));
        Order.AddUnique(TEXT("base"));
        for (const FString& N : Order)
        {
            const FString P = ModelPathFor(N);
            if (IFileManager::Get().FileExists(*P)) { SC_EXIT(RuntimeExit, "檔案", "IFileManager_Get_FileExists_P"); return P; }
        }
        return FString();
    }

    // 依顯卡廠商排出要嘗試的後端順序（最後一定是 CPU）
    TArray<EBackend> BackendOrder() const
    {
        TArray<EBackend> O;
        if (bUseGpu)
        {
            const uint32 Vendor = GRHIVendorId;
            if (Vendor == 0x10DE && IFileManager::Get().DirectoryExists(*FPaths::Combine(DllRoot, TEXT("cuda")))) O.Add(EBackend::Cuda);
            if (Vendor != 0 && IFileManager::Get().DirectoryExists(*FPaths::Combine(DllRoot, TEXT("vulkan")))) O.Add(EBackend::Vulkan);
        }
        O.Add(EBackend::Cpu);
        return O;
    }
    static const TCHAR* BackendDir(EBackend B) { return B == EBackend::Cuda ? TEXT("cuda") : B == EBackend::Vulkan ? TEXT("vulkan") : TEXT("cpu"); }

    void UnloadLibs()
    {
        if (Ctx && Api.Free) { Api.Free(Ctx); }
        Ctx = nullptr;
        for (int32 i = DllHandles.Num() - 1; i >= 0; --i) FPlatformProcess::FreeDllHandle(DllHandles[i]);
        DllHandles.Reset();
        Api = FWhisperApi();
        Backend = EBackend::None;
    }

    bool LoadLibs(EBackend B, FString& OutErr)
    {
        const FString Dir = FPaths::Combine(DllRoot, BackendDir(B));
        TArray<FString> Files;
        IFileManager::Get().FindFiles(Files, *FPaths::Combine(Dir, TEXT("*.dll")), true, false);
        if (!Files.Contains(TEXT("whisper.dll"))) { SC_EXIT(RuntimeExit, "檔案", "Files_Contains_TEXT_whisper_dll"); OutErr = FString::Printf(TEXT("找不到 %s\\whisper.dll"), *Dir); return false; }
        // 載入順序：ggml-base → 其他 ggml-* → ggml → whisper（依賴的先載入）
        TArray<FString> Order;
        if (Files.Contains(TEXT("ggml-base.dll"))) Order.Add(TEXT("ggml-base.dll"));
        for (const FString& F : Files) if (F.StartsWith(TEXT("ggml-")) && F != TEXT("ggml-base.dll")) Order.Add(F);
        if (Files.Contains(TEXT("ggml.dll"))) Order.Add(TEXT("ggml.dll"));
        Order.Add(TEXT("whisper.dll"));
        FPlatformProcess::PushDllDirectory(*Dir);
        void* WhisperHandle = nullptr;
        for (const FString& F : Order)
        {
            void* H = FPlatformProcess::GetDllHandle(*FPaths::Combine(Dir, F));
            if (!H) { SC_EXIT(RuntimeExit, "檔案", "H"); OutErr = FString::Printf(TEXT("載入 %s 失敗（缺少相依 DLL 或驅動不相容）"), *F); FPlatformProcess::PopDllDirectory(*Dir); UnloadLibs(); return false; }
            DllHandles.Add(H);
            if (F == TEXT("whisper.dll")) WhisperHandle = H;
        }
        FPlatformProcess::PopDllDirectory(*Dir);
        auto Get = [&](const TCHAR* N) { return FPlatformProcess::GetDllExport(WhisperHandle, N); };
#define BIND(Member, Name) Api.Member = reinterpret_cast<decltype(Api.Member)>(Get(TEXT(Name)))
        BIND(ContextDefaultParams, "whisper_context_default_params");
        BIND(InitFromFile, "whisper_init_from_file_with_params");
        BIND(Free, "whisper_free");
        BIND(FullDefaultParams, "whisper_full_default_params");
        BIND(Full, "whisper_full");
        BIND(NSegments, "whisper_full_n_segments");
        BIND(SegmentText, "whisper_full_get_segment_text");
        BIND(LangId, "whisper_full_lang_id");
        BIND(LangStr, "whisper_lang_str");
        BIND(SystemInfo, "whisper_print_system_info");
#undef BIND
        if (!Api.IsValid()) { SC_EXIT(RuntimeExit, "檔案", "Api_IsValid"); OutErr = TEXT("whisper.dll 缺少必要的匯出函式（版本不符）"); UnloadLibs(); return false; }
        return true;
    }

    // 確保模型已載入（會在推論執行緒呼叫）。成功回傳 true；失敗 OutErr 是給玩家看的原因
    bool EnsureLoaded(FString& OutErr)
    {
        if (Ctx) { SC_EXIT(RuntimeExit, "檔案", "Ctx"); return true; }
        const TArray<EBackend> Order = BackendOrder();
        FString LastReason;
        for (EBackend B : Order)
        {
            const double T0 = FPlatformTime::Seconds();
            FString Err;
            if (!LoadLibs(B, Err)) { SC_EXIT(RuntimeExit, "檔案", "LoadLibs_B_Err"); LastReason = Err; NoteFallback(B, Err); continue; }
            const FString ModelPath = PickModelPath(B == EBackend::Cpu);
            if (ModelPath.IsEmpty()) { SC_EXIT(RuntimeExit, "檔案", "ModelPath_IsEmpty"); OutErr = TEXT("語音模型還沒安裝（找不到 Models/whisper/ggml-small.bin）"); UnloadLibs(); return false; }
            whisper_context_params CP = Api.ContextDefaultParams();
            CP.use_gpu = (B != EBackend::Cpu);
            Ctx = Api.InitFromFile(TCHAR_TO_UTF8(*ModelPath), CP);
            if (!Ctx) { SC_EXIT(RuntimeExit, "檔案", "Ctx"); Err = FString::Printf(TEXT("%s 後端載入模型失敗"), BackendName(B)); LastReason = Err; NoteFallback(B, Err); UnloadLibs(); continue; }
            Backend = B;
            LoadedModelPath = ModelPath;
            const int64 Size = IFileManager::Get().FileSize(*ModelPath);
            SPDIAG("推論後端=%s 模型=%s (%.1f MB) 載入耗時=%.2fs 系統資訊=%s 顯卡廠商ID=0x%X GPU設定=%d",
                BackendName(B), *ModelPath, Size / 1048576.0, FPlatformTime::Seconds() - T0,
                Api.SystemInfo ? UTF8_TO_TCHAR(Api.SystemInfo()) : TEXT("?"), (uint32)GRHIVendorId, bUseGpu ? 1 : 0);
            return true;
        }
        OutErr = LastReason.IsEmpty() ? FString(TEXT("語音辨識函式庫載入失敗")) : LastReason;
        return false;
    }
    static const TCHAR* BackendName(EBackend B) { return B == EBackend::Cuda ? TEXT("CUDA") : B == EBackend::Vulkan ? TEXT("Vulkan") : B == EBackend::Cpu ? TEXT("CPU") : TEXT("無"); }

    void NoteFallback(EBackend Failed, const FString& Why)
    {
        if (Failed == EBackend::Cpu) { SC_EXIT(RuntimeExit, "檔案", "Failed_EBackend_Cpu"); return; }
        FScopeLock L(&NoteMutex);
        FallbackNote = FString::Printf(TEXT("%s 無法使用，改用下一個後端：%s"), BackendName(Failed), *Why);
        if (!bWarnedFallback) { bWarnedFallback = true; UE_LOG(LogSpeechDiag, Warning, TEXT("[SpeechDiag] %s"), *FallbackNote); }
    }

    // 同步推論（呼叫端要持有 InferMutex 之外的執行緒；這裡自己上鎖）
    FSpeechResult Transcribe(const TArray<float>& Pcm, const FString& LanguageId, const FString& Hint)
    {
        FScopeLock Lock(&InferMutex);
        FString Err;
        if (!EnsureLoaded(Err)) { SC_EXIT(RuntimeExit, "檔案", "EnsureLoaded_Err"); return Fail(Err); }
        const double T0 = FPlatformTime::Seconds();
        whisper_full_params WP = Api.FullDefaultParams(WHISPER_SAMPLING_GREEDY);
        const FString Code = SpeechLanguages::WhisperCodeFor(LanguageId);
        const FTCHARToUTF8 CodeUtf8(*Code), HintUtf8(*Hint);
        WP.language = Code.IsEmpty() ? "auto" : CodeUtf8.Get();
        WP.detect_language = false;   // language="auto" 時 whisper_full 自己會偵測
        WP.initial_prompt = Hint.IsEmpty() ? nullptr : HintUtf8.Get();
        WP.n_threads = FMath::Clamp(FPlatformMisc::NumberOfCores() / 2, 2, 8);
        WP.translate = false;
        WP.no_timestamps = true;
        WP.single_segment = false;
        WP.print_progress = WP.print_realtime = WP.print_special = WP.print_timestamps = false;
        WP.suppress_nst = true;
        const int Rc = Api.Full(Ctx, WP, Pcm.GetData(), Pcm.Num());
        if (Rc != 0)
        {
            // 執行中推論出錯：若是 GPU 後端，退回 CPU 並重試一次
            const EBackend Was = Backend;
            if (Was != EBackend::Cpu && bUseGpu)
            {
                NoteFallback(Was, FString::Printf(TEXT("推論出錯（代碼 %d）"), Rc));
                UnloadLibs();
                bUseGpu = false;   // 之後都用 CPU
                SC_EXIT(RuntimeExit, "檔案", "Was_EBackend_Cpu_bUseGpu");
                return TranscribeLockedRetry(Pcm, LanguageId, Hint);
            }
            SC_EXIT(RuntimeExit, "檔案", "Rc_0");
            return Fail(FString::Printf(TEXT("語音辨識失敗（代碼 %d）"), Rc));
        }
        FString Text;
        const int N = Api.NSegments(Ctx);
        for (int i = 0; i < N; ++i) Text += UTF8_TO_TCHAR(Api.SegmentText(Ctx, i));
        FSpeechResult R;
        R.Text = CleanText(Text);
        R.bOk = !R.Text.IsEmpty();
        const int LId = Api.LangId(Ctx);
        if (LId >= 0)
        {
            const FString Lang = UTF8_TO_TCHAR(Api.LangStr(LId));
            const FSpeechLanguageDef* D = SpeechLanguages::Find(Lang);
            R.DetectedLanguageId = D ? FString(D->Id) : Lang;
        }
        if (!R.bOk) R.Error = TEXT("沒聽清楚，請再說一次");
        SPDIAG("推論完成 後端=%s 音訊=%.2fs 推論耗時=%.0fms 語言=%s 結果=\"%s\"",
            BackendName(Backend), Pcm.Num() / (double)WhisperRate, (FPlatformTime::Seconds() - T0) * 1000.0, *R.DetectedLanguageId, *R.Text);
        return R;
    }
    FSpeechResult TranscribeLockedRetry(const TArray<float>& Pcm, const FString& LanguageId, const FString& Hint)
    {
        // InferMutex 是遞迴鎖（FCriticalSection 在 Windows 可重入），這裡直接再呼叫
        return Transcribe(Pcm, LanguageId, Hint);
    }

    // 去掉 Whisper 在無聲時常吐的標記（[BLANK_AUDIO]、(音樂) 之類）與前後空白
    static FString CleanText(FString T)
    {
        T = T.TrimStartAndEnd();
        // 整段只有一組括號標記 → 視為沒聽到
        if ((T.StartsWith(TEXT("[")) && T.EndsWith(TEXT("]"))) || (T.StartsWith(TEXT("(")) && T.EndsWith(TEXT(")")))
            || (T.StartsWith(TEXT("（")) && T.EndsWith(TEXT("）"))) || (T.StartsWith(TEXT("♪")) && T.EndsWith(TEXT("♪"))))
            return FString();
        return T;
    }
};

FWhisperRecognizer::FWhisperRecognizer() : Impl(MakeUnique<FImpl>())
{
    SPDIAG("語音後端建立：DLL根=%s 模型資料夾=%s 偏好模型=%s 使用GPU=%d", *Impl->DllRoot, *Impl->ModelDir, *Impl->ModelName, Impl->bUseGpu ? 1 : 0);
}

FWhisperRecognizer::~FWhisperRecognizer()
{
    if (Impl->TickHandle.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Impl->TickHandle);
    if (Impl->Capture) { Impl->Capture->AbortStream(); Impl->Capture.Reset(); }
    FScopeLock L(&Impl->InferMutex);   // 等背景推論結束
    Impl->UnloadLibs();
}

bool FWhisperRecognizer::LooksLikeSpeech(const TArray<float>& S)
{
    // 以 50 ms 為一窗，任一窗的 RMS 超過門檻就算有聲
    const int32 Win = WhisperRate / 20;
    for (int32 Start = 0; Start + Win <= S.Num(); Start += Win)
    {
        double Sum = 0.0;
        for (int32 i = 0; i < Win; ++i) Sum += (double)S[Start + i] * S[Start + i];
        if (FMath::Sqrt(Sum / Win) > MinSpeechRms) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::LooksLikeSpeech", "FMath_Sqrt_Sum_Win_MinSpeechRms"); return true; }
    }
    return false;
}

FString FWhisperRecognizer::GetBackendName() const { return FImpl::BackendName(Impl->Backend); }
FString FWhisperRecognizer::GetFallbackNote() const { FScopeLock L(&Impl->NoteMutex); return Impl->FallbackNote; }
float FWhisperRecognizer::GetInputLevel() const { return Impl->bListening ? FMath::Clamp(Impl->Level.Load() * 6.f, 0.f, 1.f) : 0.f; }

bool FWhisperRecognizer::IsAvailable(FString& OutWhyNot) const
{
    if (Impl->PickModelPath(false).IsEmpty())
    {
        OutWhyNot = TEXT("語音模型還沒安裝（找不到 Models/whisper/ggml-small.bin）");
        SC_EXIT(RuntimeExit, "FWhisperRecognizer::IsAvailable", "Impl_PickModelPath_false_IsEmpty");
        return false;
    }
    const TArray<FImpl::EBackend> Order = Impl->BackendOrder();
    bool bAnyLib = false;
    for (FImpl::EBackend B : Order)
        if (IFileManager::Get().FileExists(*FPaths::Combine(Impl->DllRoot, FImpl::BackendDir(B), TEXT("whisper.dll")))) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::IsAvailable", "IFileManager_Get_FileExists_FPaths_Combine_Impl_DllRoot_"); bAnyLib = true; break; }
    if (!bAnyLib) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::IsAvailable", "bAnyLib"); OutWhyNot = TEXT("語音辨識函式庫還沒安裝（找不到 ThirdParty/Whisper/bin）"); return false; }
    if (Impl->bListening) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::IsAvailable", "Impl_bListening"); return true; }
    Audio::FAudioCapture Probe;
    Audio::FCaptureDeviceInfo Info;
    if (!Probe.GetCaptureDeviceInfo(Info) || Info.InputChannels <= 0)
    {
        OutWhyNot = TEXT("找不到麥克風，請接上麥克風並允許遊戲使用（Windows 設定→隱私權→麥克風）");
        SC_EXIT(RuntimeExit, "FWhisperRecognizer::IsAvailable", "Probe_GetCaptureDeviceInfo_Info_Info_InputChannels_0");
        return false;
    }
    return true;
}

void FWhisperRecognizer::Listen(const FSpeechListenParams& InParams, TFunction<void(const FSpeechResult&)> OnResult)
{
    FImpl& I = *Impl;
    if (I.bListening) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::Listen", "I_bListening"); if (OnResult) OnResult(Fail(TEXT("正在錄音中"))); return; }
    if (I.bInferring) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::Listen", "I_bInferring"); if (OnResult) OnResult(Fail(TEXT("正在辨識上一段語音，請稍候"))); return; }

    I.Capture = MakeUnique<Audio::FAudioCapture>();
    Audio::FCaptureDeviceInfo Info;
    const bool bHasInfo = I.Capture->GetCaptureDeviceInfo(Info);
    Audio::FAudioCaptureDeviceParams DP;   // 預設麥克風、預設取樣率與聲道、float32
    FImpl* Raw = &I;
    const bool bOpened = I.Capture->OpenAudioCaptureStream(DP,
        [Raw](const void* InAudio, int32 NumFrames, int32 NumChannels, int32 SampleRate, double /*StreamTime*/, bool /*bOverflow*/)
        {
            if (!Raw->bListening || NumChannels <= 0 || SampleRate <= 0) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::Listen", "Raw_bListening_NumChannels_0_SampleRate_0"); return; }
            const float* In = static_cast<const float*>(InAudio);
            const double Step = (double)SampleRate / WhisperRate;   // 每個輸出樣本消耗的輸入樣本數
            FScopeLock L(&Raw->BufMutex);
            Raw->CaptureRate = SampleRate; Raw->CaptureChannels = NumChannels;
            // 先轉單聲道，再用線性內插重取樣到 16 kHz（降取樣前用相鄰平均簡單低通）
            double SumSq = 0.0; int32 Cnt = 0;
            for (int32 f = 0; f < NumFrames; ++f)
            {
                float M = 0.f;
                for (int32 c = 0; c < NumChannels; ++c) M += In[f * NumChannels + c];
                M /= NumChannels;
                const float Filtered = (SampleRate > WhisperRate) ? 0.5f * (M + Raw->PrevSample) : M;
                Raw->PrevSample = M;
                Raw->ResampleAcc += 1.0;
                while (Raw->ResampleAcc >= Step)
                {
                    Raw->ResampleAcc -= Step;
                    Raw->Samples.Add(Filtered);
                    SumSq += (double)Filtered * Filtered; ++Cnt;
                }
            }
            if (Cnt > 0)
            {
                const float Rms = (float)FMath::Sqrt(SumSq / Cnt);
                Raw->Level = Rms;
                if (Rms > Raw->PeakRms.Load()) Raw->PeakRms = Rms;
                const float Thr = FMath::Max(MinSpeechRms, Raw->NoiseFloor.Load() * 3.f);
                if (Rms > Thr) { Raw->bSpeechStarted = true; Raw->SpeechSamples += Cnt; Raw->SilenceSamples = 0; }
                else
                {
                    if (Raw->bSpeechStarted) Raw->SilenceSamples += Cnt;
                    else Raw->NoiseFloor = FMath::Lerp(Raw->NoiseFloor.Load(), Rms, 0.05f);   // 還沒開口：學習底噪
                }
            }
        }, 1024);
    if (!bOpened || !I.Capture->StartStream())
    {
        UE_LOG(LogSpeechDiag, Warning, TEXT("[SpeechDiag] 麥克風開啟失敗 bHasInfo=%d opened=%d"), bHasInfo, bOpened);
        I.Capture.Reset();
        if (OnResult) OnResult(Fail(TEXT("無法開啟麥克風，請確認麥克風已接上且允許遊戲使用")));
        SC_EXIT(RuntimeExit, "FWhisperRecognizer::Listen", "bOpened_I_Capture_StartStream");
        return;
    }
    {
        FScopeLock L(&I.BufMutex);
        I.Samples.Reset(); I.ResampleAcc = 0.0; I.PrevSample = 0.f;
    }
    I.Level = 0.f; I.PeakRms = 0.f; I.NoiseFloor = 0.003f; I.SpeechSamples = 0; I.SilenceSamples = 0; I.bSpeechStarted = false;
    I.Params = InParams;
    I.Params.MaxSeconds = I.Params.bManualStop ? FMath::Clamp(InParams.MaxSeconds, 1.f, 60.f) : FMath::Clamp(InParams.MaxSeconds, 1.f, 60.f);
    I.OnResult = MoveTemp(OnResult);
    I.ListenStartTime = FPlatformTime::Seconds();
    I.bListening = true;
    SPDIAG("開始錄音 裝置=%s 取樣率=%d 聲道=%d 手動結束=%d 上限=%.1fs 語言=%s 提示長度=%d",
        bHasInfo ? *Info.DeviceName : TEXT("?"), bHasInfo ? Info.PreferredSampleRate : 0, bHasInfo ? Info.InputChannels : 0,
        I.Params.bManualStop ? 1 : 0, I.Params.MaxSeconds, *I.Params.LanguageId, I.Params.HintText.Len());

    // 主執行緒定時檢查：靜音結束、時間上限（手動模式只看上限）；每 2 秒印一次 VAD 狀態
    TWeakPtr<FWhisperRecognizer> Weak = AsShared();
    I.TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak](float) -> bool
    {
        TSharedPtr<FWhisperRecognizer> Self = Weak.Pin();
        if (!Self.IsValid() || !Self->Impl->bListening) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::Listen", "Self_IsValid_Self_Impl_bListening"); return false; }
        FImpl& R = *Self->Impl;
        const double Elapsed = FPlatformTime::Seconds() - R.ListenStartTime;
        static double LastLog = 0.0;
        if (Elapsed - LastLog >= 2.0) { LastLog = Elapsed; SPDIAG("錄音中 %.1fs 音量=%.4f 底噪=%.4f 已開口=%d 靜音=%.2fs", Elapsed, R.Level.Load(), R.NoiseFloor.Load(), R.bSpeechStarted.Load() ? 1 : 0, R.SilenceSamples.Load() / (double)WhisperRate); }
        if (Elapsed >= R.Params.MaxSeconds) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::Listen", "Elapsed_R_Params_MaxSeconds"); SPDIAG("到達時間上限 %.1fs，結束錄音", R.Params.MaxSeconds); Self->StopListening(); return false; }
        if (!R.Params.bManualStop && R.bSpeechStarted && R.SilenceSamples.Load() >= SilenceEndSeconds * WhisperRate)
        { SPDIAG("偵測到說完（連續靜音 %.1fs），結束錄音", SilenceEndSeconds); Self->StopListening(); return false; }
        return true;
    }), 0.05f);
}

void FWhisperRecognizer::StopListening()
{
    FImpl& I = *Impl;
    if (!I.bListening) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::StopListening", "I_bListening"); return; }
    I.bListening = false;
    if (I.TickHandle.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(I.TickHandle); I.TickHandle.Reset(); }
    if (I.Capture) { I.Capture->AbortStream(); I.Capture.Reset(); }
    TArray<float> Pcm;
    { FScopeLock L(&I.BufMutex); Pcm = MoveTemp(I.Samples); I.Samples.Reset(); }
    const double Secs = Pcm.Num() / (double)WhisperRate;
    const FSpeechListenParams P = I.Params;
    TFunction<void(const FSpeechResult&)> Done = MoveTemp(I.OnResult);
    I.OnResult = nullptr;
    SPDIAG("結束錄音 長度=%.2fs 樣本數=%d 最大音量=%.4f 有開口=%d 麥克風取樣率=%d 聲道=%d", Secs, Pcm.Num(), I.PeakRms.Load(), I.bSpeechStarted.Load() ? 1 : 0, I.CaptureRate, I.CaptureChannels);
    if (Secs < MinClipSeconds || !I.bSpeechStarted)
    {
        if (Done) Done(Fail(Secs < MinClipSeconds ? TEXT("錄音太短，沒聽到聲音") : TEXT("沒聽到聲音，請靠近麥克風再說一次")));
        SC_EXIT(RuntimeExit, "FWhisperRecognizer::StopListening", "Secs_MinClipSeconds_I_bSpeechStarted");
        return;
    }
    // 前後各補 0.2 秒靜音，避免開頭結尾被截
    TArray<float> Padded; Padded.Reserve(Pcm.Num() + WhisperRate / 2);
    Padded.AddZeroed(WhisperRate / 5); Padded.Append(Pcm); Padded.AddZeroed(WhisperRate / 5);
    I.bInferring = true;
    TWeakPtr<FWhisperRecognizer> Weak = AsShared();
    Async(EAsyncExecution::ThreadPool, [Weak, Padded = MoveTemp(Padded), P, Done = MoveTemp(Done)]() mutable
    {
        TSharedPtr<FWhisperRecognizer> Self = Weak.Pin();
        if (!Self.IsValid()) { SC_EXIT(RuntimeExit, "FWhisperRecognizer::StopListening", "Self_IsValid"); return; }
        FSpeechResult R = Self->Impl->Transcribe(Padded, P.LanguageId, P.HintText);
        AsyncTask(ENamedThreads::GameThread, [Weak, R = MoveTemp(R), Done = MoveTemp(Done)]()
        {
            if (TSharedPtr<FWhisperRecognizer> S = Weak.Pin()) S->Impl->bInferring = false;
            if (Done) Done(R);
        });
    });
}

FSpeechResult FWhisperRecognizer::TranscribeSamples(const TArray<float>& Samples16k, const FString& LanguageId, const FString& HintText)
{
    return Impl->Transcribe(Samples16k, LanguageId, HintText);
}
