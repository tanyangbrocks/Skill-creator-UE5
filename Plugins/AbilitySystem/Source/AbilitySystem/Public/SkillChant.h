#pragma once
#include "CoreMinimal.h"

// ══════════════════════════════════════════════════════════════════
//  「詠唱」刻印的純邏輯（docs/plan-chant-engraving.md；2026-12-27）
//  - 輸入詠唱：玩家在輸入框打出咒語；發聲詠唱：玩家用麥克風唸出咒語（辨識引擎階段 B 才接）。
//  - 換到的點數隨咒語長度增加，由「儲存文字的當下」即時算出（面板與降階都用這裡的公式）。
//  公式與寬鬆度是【我補的】，待確認：輸入＝每 2 個中日韓字或每 4 個其他字母 1 點；發聲＝每 2 個音節 1 點。
//  沒有遊戲依賴，可單獨測試。
// ══════════════════════════════════════════════════════════════════
namespace SkillChant
{
    constexpr int32 MaxChars = 200;   // 咒語最長字數（避免換到過多點數、輸入太長）

    enum class EMode : uint8 { Type, Voice };

    // 刻印編號 yellow_chant_type／yellow_chant_voice → 模式；不是詠唱刻印回傳 false
    ABILITYSYSTEM_API bool ModeFromEngraveId(const FName& Id, EMode& OutMode);
    inline bool IsChantEngraveId(const FName& Id) { EMode M; return ModeFromEngraveId(Id, M); }

    // 字的分類（文字內容用 UTF-16 逐字判斷；代理對的高位算一個中日韓字）
    ABILITYSYSTEM_API int32 CountCjkUnits(const FString& Text);     // 漢字、假名（小假名不另計）、韓文字塊
    ABILITYSYSTEM_API int32 CountOtherLetters(const FString& Text); // 其他文字的字母（拉丁、西里爾…）與數字

    // 輸入詠唱的點數：max(1, ceil(中日韓字/2 ＋ 其他字母/4))；空字串 0 點
    ABILITYSYSTEM_API int32 PointsForTyped(const FString& Text);
    // 音節數（中日韓一字一音節；日文小假名不另計、促音與長音各算一拍；拉丁字母以母音群估算，其他文字以字母數÷2 近似）
    ABILITYSYSTEM_API int32 CountSyllables(const FString& Text);
    // 發聲詠唱的點數：max(1, ceil(音節/2))；沒有音節 0 點
    ABILITYSYSTEM_API int32 PointsForVoice(const FString& Text);
    inline int32 PointsFor(EMode Mode, const FString& Text) { return Mode == EMode::Voice ? PointsForVoice(Text) : PointsForTyped(Text); }

    // 儲存時的檢查：沒有內容、太長、沒有任何能發音的字（只有符號或數字）都不行。發聲詠唱要求有可發音的字，輸入詠唱要求非空。
    // 回傳 true＝可以；false 時 OutReason 是給玩家看的繁體中文原因（發聲的是「這個唸不出來：…」）
    ABILITYSYSTEM_API bool Validate(EMode Mode, const FString& Text, FString& OutReason);

    // 比對（輸入詠唱）：忽略大小寫、全形半形、前後與重複的空白；其他一字不差
    ABILITYSYSTEM_API FString Normalize(const FString& Text);
    ABILITYSYSTEM_API bool Matches(const FString& Target, const FString& Typed);

    // 發聲詠唱的比對（辨識結果 vs 咒語）：兩邊先 Normalize，再去掉標點與空白，依字元算編輯距離相似度 0～1
    // （語音辨識常有同音字、標點、大小寫差異，所以要有容錯；門檻 SpokenMatchThreshold【我補的】要靠實測調）
    constexpr float SpokenMatchThreshold = 0.8f;
    ABILITYSYSTEM_API float SpokenSimilarity(const FString& Target, const FString& Heard);
    inline bool SpokenMatches(const FString& Target, const FString& Heard) { return SpokenSimilarity(Target, Heard) >= SpokenMatchThreshold; }
}
