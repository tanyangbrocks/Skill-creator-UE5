#pragma once
#include "CoreMinimal.h"

// ══════════════════════════════════════════════════════════════════
//  刻印多參數（docs/plan-multi-param-engraving.md 步驟 1；2026-12-28）
//
//  一個刻印可以宣告好幾個參數（選單、數字、文字、定義圖騰選單），一個刻印一列，不再為選單選項展開成好幾列。
//  存檔與傳遞用 TMap<FName, FString> Params（值一律存成字串）；沒有出現在 Params 裡的參數用宣告的預設值。
//  其中一個數字參數可以標成「點數」（bIsPoints）：它不存在 Params，而是沿用原本的 Points 欄位（能力點縮放與成本照舊）。
//  能力點：基礎成本照舊；選單選項可以帶額外成本（ExtraCost，限制型的刻印則是額外返還）。
//  步驟 1 只有〔回復〕green_heal 用這套；其餘刻印維持原本的 Option／Points／Text，步驟 2 才搬。
//  純資料與規則，沒有 UObject、沒有遊戲依賴。
// ══════════════════════════════════════════════════════════════════

enum class EEngraveParamKind : uint8
{
    Menu,     // 選單：從 Options 選一項
    Number,   // 數字：Min～Max
    Text,     // 文字（步驟 1 還沒有刻印用）
    Define,   // 同一技能內的定義圖騰名稱（面板列出）
};

struct FEngraveParamOption
{
    FName   Id;
    FString Label;
    int32   ExtraCost = 0;   // 選了這一項要多付的能力點（限制型刻印：多返還）
};

struct FEngraveParamDef
{
    FName             Key;
    FString           Label;
    EEngraveParamKind Kind = EEngraveParamKind::Menu;
    TArray<FEngraveParamOption> Options;   // Menu
    FName             DefaultOption;       // Menu：沒填時用哪一項；None＝第一項
    float             Min = 0.f, Max = 0.f, Default = 0.f;   // Number
    bool              bIsPoints = false;   // Number：綁到 Points 欄位（不存在 Params）
    FName             ShowWhenKey;         // 只有另一個參數等於某值時才顯示與生效（None＝一律）
    FName             ShowWhenValue;
};

struct FEngraveParamSet
{
    TArray<FEngraveParamDef> Defs;
    const FEngraveParamDef* FindDef(FName Key) const
    {
        for (const FEngraveParamDef& D : Defs) if (D.Key == Key) return &D;
        return nullptr;
    }
};

class ABILITYSYSTEM_API FEngraveParams
{
public:
    // 這個刻印有沒有宣告參數（沒有＝舊式刻印，走 Option／Points／Text）
    static const FEngraveParamSet* Find(FName EngraveId);

    // 讀值：沒填就回傳宣告的預設值。Number 回傳 float，Menu 回傳選項 Id。
    static FName GetMenu(const FEngraveParamSet& Set, const TMap<FName, FString>& P, FName Key);
    static float GetNumber(const FEngraveParamSet& Set, const TMap<FName, FString>& P, FName Key);
    // 這個參數現在有沒有生效（ShowWhen 條件）
    static bool  IsActive(const FEngraveParamSet& Set, const FEngraveParamDef& D, const TMap<FName, FString>& P);

    // 這個刻印有沒有「點數」可以加：沒宣告參數＝有；宣告了參數但沒有標點數的（例如開關切換）＝沒有，Points 不計成本
    static bool  UsesPoints(FName EngraveId);

    // 選單選項帶來的額外能力點（只算有生效的參數）；沒有參數的刻印回傳 0
    static int32 ExtraCost(FName EngraveId, const TMap<FName, FString>& P);

    // 檢查參數值（選單值在選項內、數字在範圍內、點數在範圍內）。沒有問題回傳 true；有問題寫原因
    static bool  Validate(FName EngraveId, const TMap<FName, FString>& P, float Points, FString& OutError);
};
