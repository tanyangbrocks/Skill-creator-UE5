#include "Misc/AutomationTest.h"
#include "WhisperRecognizer.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// 後端單元測試（docs/交接-語音辨識電腦端.md §五）：餵 16 kHz 測試音檔（Models/whisper/test/*.wav，由 Windows 內建 TTS 產生）。
// 沒有模型或音檔時跳過並在訊息說明（不算通過）。執行：Automation RunTests SkillCreator.Speech
namespace
{
    bool LoadWav16kMono(const FString& Path, TArray<float>& Out)
    {
        TArray<uint8> B;
        if (!FFileHelper::LoadFileToArray(B, *Path) || B.Num() < 44) return false;
        // 找 "data" 區塊
        int32 Pos = 12;
        while (Pos + 8 <= B.Num())
        {
            const uint32 Sz = *reinterpret_cast<const uint32*>(&B[Pos + 4]);
            if (FMemory::Memcmp(&B[Pos], "data", 4) == 0)
            {
                const int16* P = reinterpret_cast<const int16*>(&B[Pos + 8]);
                const int32 N = FMath::Min<int32>(Sz, B.Num() - Pos - 8) / 2;
                Out.SetNumUninitialized(N);
                for (int32 i = 0; i < N; ++i) Out[i] = P[i] / 32768.f;
                return true;
            }
            Pos += 8 + Sz;
        }
        return false;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWhisperTranscribeTest, "SkillCreator.Speech.Whisper.Transcribe",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FWhisperTranscribeTest::RunTest(const FString&)
{
    FWhisperRecognizer R;
    FString Why;
    if (!R.IsAvailable(Why) && !Why.Contains(TEXT("麥克風")))   // 沒有麥克風不影響離線測試
    {
        AddError(FString::Printf(TEXT("後端不可用：%s"), *Why));
        return false;
    }
    const FString Dir = FPaths::Combine(FPaths::ProjectDir(), TEXT("Models/whisper/test"));
    TArray<float> En, Zh;
    if (!LoadWav16kMono(FPaths::Combine(Dir, TEXT("en.wav")), En) || !LoadWav16kMono(FPaths::Combine(Dir, TEXT("zh.wav")), Zh))
    {
        AddError(TEXT("找不到測試音檔 Models/whisper/test/en.wav、zh.wav"));
        return false;
    }
    TestTrue(TEXT("測試音檔有聲音（確認測試本身有效）"), FWhisperRecognizer::LooksLikeSpeech(En) && FWhisperRecognizer::LooksLikeSpeech(Zh));

    const FSpeechResult E = R.TranscribeSamples(En, TEXT("en-US"), FString());
    AddInfo(FString::Printf(TEXT("英文：後端=%s 結果=\"%s\""), *R.GetBackendName(), *E.Text));
    TestTrue(TEXT("英文辨識成功"), E.bOk);
    TestTrue(TEXT("英文包含 door"), E.Text.Contains(TEXT("door"), ESearchCase::IgnoreCase));

    const FSpeechResult Z = R.TranscribeSamples(Zh, FString(), FString());   // 自動判斷語言
    AddInfo(FString::Printf(TEXT("中文（自動判斷）：結果=\"%s\" 偵測語言=%s"), *Z.Text, *Z.DetectedLanguageId));
    TestTrue(TEXT("中文辨識成功"), Z.bOk);
    TestTrue(TEXT("偵測為中文"), Z.DetectedLanguageId.StartsWith(TEXT("zh")));
    TestTrue(TEXT("中文包含「門」"), Z.Text.Contains(TEXT("門")) || Z.Text.Contains(TEXT("门")));

    TArray<float> Silence; Silence.AddZeroed(16000 * 2);
    TestFalse(TEXT("靜音不算有人聲"), FWhisperRecognizer::LooksLikeSpeech(Silence));
    return true;
}
