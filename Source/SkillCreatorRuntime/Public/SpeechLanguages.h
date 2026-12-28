#pragma once
#include "CoreMinimal.h"

// 語音／多語言用的語言表（2026-12-27）。資料驅動：語言編號用 BCP-47（zh-TW、ja-JP…），
// 辨識引擎（Whisper 類）用的是兩碼的語言代碼，這裡集中轉換；之後多語言介面也用同一張表。
struct FSpeechLanguageDef
{
    const TCHAR* Id;            // BCP-47，例如 zh-TW
    const TCHAR* DisplayName;   // 該語言自己的名稱（給玩家選單用）
    const TCHAR* WhisperCode;   // Whisper 的語言代碼（zh、ja、en…）；空字串＝讓模型自動判斷
};

namespace SpeechLanguages
{
    inline const TArray<FSpeechLanguageDef>& All()
    {
        static const TArray<FSpeechLanguageDef> T = {
            { TEXT("zh-TW"), TEXT("繁體中文"), TEXT("zh") },   { TEXT("zh-CN"), TEXT("简体中文"), TEXT("zh") },
            { TEXT("ja-JP"), TEXT("日本語"), TEXT("ja") },     { TEXT("ko-KR"), TEXT("한국어"), TEXT("ko") },
            { TEXT("en-US"), TEXT("English"), TEXT("en") },    { TEXT("fr-FR"), TEXT("Français"), TEXT("fr") },
            { TEXT("de-DE"), TEXT("Deutsch"), TEXT("de") },    { TEXT("es-ES"), TEXT("Español"), TEXT("es") },
            { TEXT("pt-BR"), TEXT("Português"), TEXT("pt") },  { TEXT("it-IT"), TEXT("Italiano"), TEXT("it") },
            { TEXT("ru-RU"), TEXT("Русский"), TEXT("ru") },    { TEXT("ar-SA"), TEXT("العربية"), TEXT("ar") },
            { TEXT("th-TH"), TEXT("ไทย"), TEXT("th") },         { TEXT("vi-VN"), TEXT("Tiếng Việt"), TEXT("vi") },
            { TEXT("id-ID"), TEXT("Bahasa Indonesia"), TEXT("id") }, { TEXT("tr-TR"), TEXT("Türkçe"), TEXT("tr") },
            { TEXT("pl-PL"), TEXT("Polski"), TEXT("pl") },     { TEXT("nl-NL"), TEXT("Nederlands"), TEXT("nl") },
            { TEXT("hi-IN"), TEXT("हिन्दी"), TEXT("hi") },
        };
        return T;
    }
    inline const FSpeechLanguageDef* Find(const FString& Id)
    {
        for (const FSpeechLanguageDef& L : All()) if (Id.Equals(L.Id, ESearchCase::IgnoreCase)) return &L;
        // 只給兩碼（zh、ja…）時找第一個同代碼的
        for (const FSpeechLanguageDef& L : All()) if (Id.Equals(L.WhisperCode, ESearchCase::IgnoreCase)) return &L;
        return nullptr;
    }
    // BCP-47 → Whisper 代碼；空字串或不認得＝自動判斷（回傳空字串）
    inline FString WhisperCodeFor(const FString& Id)
    {
        const FSpeechLanguageDef* L = Find(Id);
        return L ? FString(L->WhisperCode) : FString();
    }
}
