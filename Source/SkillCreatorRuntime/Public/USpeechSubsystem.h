#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "USpeechSubsystem.generated.h"

// ══════════════════════════════════════════════════════════════════
//  語音辨識層（2026-12-27；docs/plan-chant-engraving.md §七）
//  麥克風與語言是必備功能：發聲詠唱、NPC 對話的語音打字、日後的多語言都走這一層。
//  這裡只定義「辨識引擎要提供什麼」與「遊戲怎麼用」，引擎本身（收音、辨識模型）由後端實作並註冊：
//   例如離線的 Whisper 類模型（可自動判斷語言）、Windows 內建辨識、或雲端服務。沒有註冊後端時所有語音功能自動關閉。
// ══════════════════════════════════════════════════════════════════

// 一次聆聽的要求
struct FSpeechListenParams
{
    FString LanguageId;        // 要辨識的語言（BCP-47，例如 zh-TW、ja-JP、en-US）；空字串＝讓引擎自動判斷
    float   MaxSeconds = 8.f;  // 最久聽幾秒（沒人講話也會結束）
    // true＝手動結束（NPC 語音打字）：不用靜音偵測自動結束，一直錄音到玩家呼叫 StopListening（再按一次麥克風鍵），
    // 之後才把整段錄音轉成文字；MaxSeconds 當上限（到了也自動結束）。false＝說完停頓一下就自動結束（發聲詠唱）。
    bool    bManualStop = false;
    FString HintText;          // 預期的內容（發聲詠唱的咒語）：引擎可以拿來提高辨識準確度（例如 Whisper 的 initial prompt）
};

// 辨識結果
struct FSpeechResult
{
    bool    bOk = false;            // false＝沒聽到、麥克風不能用、被取消…（Error 說明）
    FString Text;                   // 辨識出的文字
    FString DetectedLanguageId;     // 引擎判斷的語言（有的話）
    float   Confidence = 0.f;       // 0～1，沒有就 0
    FString Error;
};

// 辨識引擎後端的介面（純 C++，不用 UINTERFACE）
class SKILLCREATORRUNTIME_API ISpeechRecognizer
{
public:
    virtual ~ISpeechRecognizer() = default;
    // 這個引擎現在能不能用（麥克風、模型、系統語言包都就緒）
    virtual bool IsAvailable(FString& OutWhyNot) const = 0;
    // 支援的語言（BCP-47）；空＝不限（自動判斷）
    virtual TArray<FString> SupportedLanguageIds() const = 0;
    // 開始聽一段話。結果在主執行緒用 OnResult 回報一次；同時只會有一個聆聽
    virtual void Listen(const FSpeechListenParams& Params, TFunction<void(const FSpeechResult&)> OnResult) = 0;
    // 結束目前的錄音：bManualStop 模式下，這才開始把整段錄音轉成文字，轉完用 OnResult 回報；
    // 其他模式＝提早結束（OnResult 收到已聽到的部分，沒聽到則 bOk=false）。沒有在聽時不做事
    virtual void StopListening() = 0;
    // 目前的麥克風音量 0～1（給介面畫音量條；不支援回傳 0）
    virtual float GetInputLevel() const { return 0.f; }
};

UCLASS()
class SKILLCREATORRUNTIME_API USpeechSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    static USpeechSubsystem* Get(const UObject* WorldContext);

    // 啟動時註冊離線 Whisper 後端（沒有麥克風／模型時 IsAvailable 會回報原因，語音功能自動關閉）
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;

    // 後端在啟動時註冊（之後也可替換）；傳 nullptr 取消
    void RegisterRecognizer(TSharedPtr<ISpeechRecognizer> InRecognizer) { Recognizer = MoveTemp(InRecognizer); }
    bool HasRecognizer() const { return Recognizer.IsValid(); }
    // 語音功能可不可用（有後端且後端說可用）；不可用時 OutWhyNot 是給玩家看的原因
    bool IsVoiceAvailable(FString& OutWhyNot) const;
    TArray<FString> SupportedLanguageIds() const { return Recognizer.IsValid() ? Recognizer->SupportedLanguageIds() : TArray<FString>(); }

    void Listen(const FSpeechListenParams& Params, TFunction<void(const FSpeechResult&)> OnResult);
    void StopListening() { if (Recognizer.IsValid()) Recognizer->StopListening(); }
    float GetInputLevel() const { return Recognizer.IsValid() ? Recognizer->GetInputLevel() : 0.f; }

    // 遊戲語言（BCP-47；多語言功能的基礎，存在 GameUserSettings 之前先放這裡）。語音辨識預設用它；空字串＝自動判斷
    FString GameLanguageId;

private:
    TSharedPtr<ISpeechRecognizer> Recognizer;
};
