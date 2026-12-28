#pragma once
#include "CoreMinimal.h"
#include "SkillModify.generated.h"

// ══════════════════════════════════════════════════════════════════
//  「改造」圖騰的結果（docs/plan-modify-totem.md；2026-12-27 使用者定案）
//  改造圖騰裡放改造刻印（多段發動、可儲存式、不可打斷、快速取消），降階時整理成這份設定，
//  跟著技能存檔；施法器讀它決定這個技能怎麼被按、怎麼被打斷、能存幾次。
//  純資料，沒有遊戲依賴。
// ══════════════════════════════════════════════════════════════════
USTRUCT()
struct ABILITYSYSTEM_API FSkillModifyConfig
{
    GENERATED_BODY()

    UPROPERTY() int32 Stages          = 1;     // 多段發動：段數（1＝不分段）
    UPROPERTY() float StageWindowSec  = 0.f;   // 多段發動：等下一次按鍵的時間限制（秒）；0＝不限時
    UPROPERTY() int32 MaxCharges      = 1;     // 可儲存式：可存放的次數上限（1＝一般技能）
    UPROPERTY() bool  bNoInterrupt    = false; // 不可打斷：宣告與執行期間，擊退與硬直打斷不了（等於霸體）
    UPROPERTY() bool  bQuickCancel    = false; // 快速取消：施放途中再按一次該技能鍵就取消後面的施放，不退 MP
    UPROPERTY() float DeclareWindowSec = 0.5f; // 宣告型的宣告窗口長度（秒）；預設 0.5（設計稿標準區間 0.3～0.7）；玩家用〔宣告窗口〕改造刻印縮短或拉長
    UPROPERTY() bool  bToggle          = false; // 開關切換（只有被動技能）：按一下鍵打開、再按一下關閉
    UPROPERTY() bool  bToggleDefaultOn = false; // 開關切換：預設開啟（裝備、載入後自動開始）；false＝預設關閉

    bool IsMultiStage() const { return Stages > 1; }
    bool IsDefault() const { return Stages <= 1 && MaxCharges <= 1 && !bNoInterrupt && !bQuickCancel && !bToggle && FMath::IsNearlyEqual(DeclareWindowSec, 0.5f); }
};

namespace SkillModify
{
    // 改造刻印（舊編號）；多段發動是選單刻印 blue_multi（選項＝等下一次按鍵的時間限制）
    inline bool IsModifyEngraveId(const FName& Id)
    {
        const FString S = Id.ToString();
        return S.StartsWith(TEXT("blue_multi")) || S == TEXT("blue_chargeable")
            || S == TEXT("blue_no_interrupt") || S == TEXT("blue_quick_cancel")
            || S.StartsWith(TEXT("blue_declare_window")) || S.StartsWith(TEXT("blue_toggle"));
    }
}

// ── 可儲存式：次數儲存器 ───────────────────────────────────────────
// 只知道「現在多了一次可用機會」與「最多存幾次」，不知道次數是怎麼來的（冷卻跑完、集齊能量…由呼叫端決定何時 GainOne）。
struct ABILITYSYSTEM_API FSkillChargeTracker
{
    int32 Max     = 1;
    int32 Current = 1;   // 新技能一開始是滿的

    void Configure(int32 InMax)   // 上限改變時：目前次數不超過新上限；上限變大時維持原次數
    {
        Max = FMath::Max(1, InMax);
        Current = FMath::Clamp(Current, 0, Max);
    }
    bool IsFull() const  { return Current >= Max; }
    bool HasCharge() const { return Current > 0; }
    // 多了一次可用機會：加一次，最多到上限。回傳是否真的加了（已滿＝false）
    bool GainOne()       { if (Current >= Max) return false; ++Current; return true; }
    // 用掉一次；沒有次數回傳 false
    bool TryConsume()    { if (Current <= 0) return false; --Current; return true; }
};

// ── 多段發動：按鍵進度 ─────────────────────────────────────────────
// 發動 → 第 1 段；再按一次 → 第 2 段…；超過最後一段就結束整串（回到待機）。
// WindowSec > 0 時，每一段之後若超過這段時間沒按下一次，整串結束。
// 冷卻「整串結束後才算」：整串結束（打完最後一段或逾時）時 ConsumeSessionEnded() 回傳 true 一次，呼叫端這時才開始冷卻。
struct ABILITYSYSTEM_API FSkillStageTracker
{
    int32 Stages    = 1;
    float WindowSec = 0.f;

    int32 Current   = 0;    // 0＝待機；1..Stages＝剛施放完的段
    float Remaining = 0.f;
    bool  bSessionEnded = false;

    void Configure(int32 InStages, float InWindowSec) { Stages = FMath::Max(1, InStages); WindowSec = FMath::Max(0.f, InWindowSec); }
    bool IsActive() const { return Current > 0; }
    // 玩家按了技能鍵：回傳這次要施放第幾段（1 起算）。不分段的技能永遠回傳 1，每次都是整串結束。
    int32 Press()
    {
        if (Stages <= 1) { bSessionEnded = true; return 1; }
        const int32 Stage = (Current == 0) ? 1 : Current + 1;
        if (Stage >= Stages) { Current = 0; Remaining = 0.f; bSessionEnded = true; }   // 最後一段：整串結束
        else { Current = Stage; Remaining = WindowSec; }
        return Stage;
    }
    // 每幀呼叫：進行中且有時間限制時倒數，逾時整串結束
    void Tick(float DeltaSec)
    {
        if (Current <= 0 || WindowSec <= 0.f) return;
        Remaining -= DeltaSec;
        if (Remaining <= 0.f) { Current = 0; Remaining = 0.f; bSessionEnded = true; }
    }
    // 整串結束的通知：讀一次就清掉（呼叫端這時開始算冷卻）
    bool ConsumeSessionEnded() { const bool b = bSessionEnded; bSessionEnded = false; return b; }
};
