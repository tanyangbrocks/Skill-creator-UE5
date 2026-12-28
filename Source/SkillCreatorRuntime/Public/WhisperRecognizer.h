#pragma once
#include "CoreMinimal.h"
#include "USpeechSubsystem.h"

// ══════════════════════════════════════════════════════════════════
//  離線 Whisper 語音辨識後端（docs/plan-whisper-backend.md、docs/交接-語音辨識電腦端.md）
//  收音（UE AudioCapture，轉 16 kHz 單聲道）→ 能量式靜音偵測 → 背景執行緒 whisper.cpp 推論 → 主執行緒 OnResult。
//  推論後端：NVIDIA→CUDA、其他顯卡→Vulkan、否則 CPU；函式庫放 ThirdParty/Whisper/bin/{cuda,vulkan,cpu}，
//  執行時動態載入，缺少或失敗自動退回 CPU（記 log 一次）。模型檔放 Models/whisper（路徑可用 DefaultGame.ini [Speech] 覆寫）。
// ══════════════════════════════════════════════════════════════════
class SKILLCREATORRUNTIME_API FWhisperRecognizer : public ISpeechRecognizer, public TSharedFromThis<FWhisperRecognizer>
{
public:
    FWhisperRecognizer();
    virtual ~FWhisperRecognizer() override;

    virtual bool IsAvailable(FString& OutWhyNot) const override;
    virtual TArray<FString> SupportedLanguageIds() const override { return TArray<FString>(); }   // 空＝不限（自動判斷）
    virtual void Listen(const FSpeechListenParams& Params, TFunction<void(const FSpeechResult&)> OnResult) override;
    virtual void StopListening() override;
    virtual float GetInputLevel() const override;

    // 測試用：直接辨識一段 16 kHz 單聲道 float（同步，會阻塞呼叫端；不經收音）。回傳結果
    FSpeechResult TranscribeSamples(const TArray<float>& Samples16k, const FString& LanguageId, const FString& HintText);

    // 這段 16 kHz 單聲道音訊有沒有人聲（能量門檻；給測試與靜音判斷用）
    static bool LooksLikeSpeech(const TArray<float>& Samples16k);

    // 目前使用的推論後端說明（"CPU"／"CUDA"／"Vulkan"，載入前為空）與退回原因（沒退回為空）
    FString GetBackendName() const;
    FString GetFallbackNote() const;

private:
    struct FImpl;
    TUniquePtr<FImpl> Impl;
};
