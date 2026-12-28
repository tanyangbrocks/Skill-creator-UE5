#include "USpeechSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "WhisperRecognizer.h"
#include "Misc/CommandLine.h"

USpeechSubsystem* USpeechSubsystem::Get(const UObject* WorldContext)
{
    const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
    UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
    return GI ? GI->GetSubsystem<USpeechSubsystem>() : nullptr;
}

void USpeechSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (IsRunningDedicatedServer() || IsRunningCommandlet()) return;   // 沒有麥克風也不需要語音
    RegisterRecognizer(MakeShared<FWhisperRecognizer>());
}

bool USpeechSubsystem::IsVoiceAvailable(FString& OutWhyNot) const
{
    if (!Recognizer.IsValid())
    {
        OutWhyNot = TEXT("這台電腦還不能使用語音（語音辨識還沒接上）");
        return false;
    }
    return Recognizer->IsAvailable(OutWhyNot);
}

void USpeechSubsystem::Listen(const FSpeechListenParams& Params, TFunction<void(const FSpeechResult&)> OnResult)
{
    FString Why;
    if (!IsVoiceAvailable(Why))
    {
        FSpeechResult R; R.bOk = false; R.Error = Why;
        if (OnResult) OnResult(R);
        return;
    }
    FSpeechListenParams P = Params;
    if (P.LanguageId.IsEmpty()) P.LanguageId = GameLanguageId;   // 沒指定就用遊戲語言（空＝自動判斷）
    Recognizer->Listen(P, MoveTemp(OnResult));
}
