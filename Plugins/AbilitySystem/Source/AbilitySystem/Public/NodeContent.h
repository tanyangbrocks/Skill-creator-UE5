#pragma once
#include "CoreMinimal.h"
#include "Engraving.h"
#include "SpellGraph.h"
#include "SpellGraphLowering.h"

// ══════════════════════════════════════════════════════════════════
//  圖騰節點的刻印內容（docs/plan-skill-node-graph.md P2b）
//
//  取代過渡的 FGraphPayload：圖騰節點上放的是刻印，不是舊積木。
//   - 條件（如果／重複的條件／使用條件）：條件刻印樹
//   - 重複次數、附近查詢半徑：數值刻印樹（本批只接受「字面數字或變數」，需要先求值的樹不支援）
//   - 執行：一串動作；每個動作是「動作刻印」加若干「修飾刻印」
//
//  動作有兩種來源：
//   1. 新動作刻印（FEngraveRegistry 內 Role＝Action）：設定變數、設定實體屬性、移動到實體、施加狀態、廣播、
//      設錨點、回溯、等待、終止技能。對應引擎既有指令，降階成積木後照舊編譯。
//   2. 舊動作刻印（act_*，29 個，由 FTotemLibrary 提供）：降階成「圖騰積木＋刻印積木」，與舊編輯器相同的設計時標記，
//      遊戲端照舊用編號處理。圖騰的基礎能力點跟著動作刻印走（計畫第八節）。
//
//  修飾刻印沿用舊資料庫（FTotemLibrary）的編號與縮放，降階成刻印積木（設計時標記）。
//  合併後的〔附加異常狀態〕〔附加元素〕〔附加法則〕以選單選擇，降階時換回舊編號，所以執行端與能力點不變。
//  已決定移除的舊刻印（條件觸發、性質改造、使用條件、選擇型效果）不可使用。
//
//  純資料與規則，沒有 UObject。
// ══════════════════════════════════════════════════════════════════

// 一個修飾刻印：Id 為舊刻印編號，或合併刻印 attach_status／attach_element／attach_law（Option 為選單值）
struct FModifierEntry
{
    FName Id;
    FName Option;
    float Points = 0.f;
};

struct FActionEntry
{
    FEngraveExpr Expr;            // 新動作刻印（Root 有效時使用）
    FName        LegacyActionId;  // 舊動作刻印編號（act_*）；非空時優先
    FName        ManaTypeKey;     // 舊動作刻印：此圖騰插槽注入的 MP 類型（遷移自舊存檔時帶入；None＝未指定）
    TArray<FModifierEntry> Mods;
};

struct FNodeContent
{
    FEngraveExpr Cond;            // Root 無效＝沒放條件
    FEngraveExpr Count;           // 重複（次數）：Root 無效＝用節點上的 RepeatCount
    FEngraveExpr Radius;          // 對附近每個：Root 無效＝預設半徑
    FName        QueryVar;        // 對附近每個：結果變數名
    float        MpCost = 0.f;    // 被動形態的執行圖騰：每次執行扣的 MP（呼叫端已含 ×1.5）
    TArray<FActionEntry> Actions; // 執行
    TArray<FModifierEntry> GlobalMods; // 只對入口能量圖騰有意義：舊的「全域刻印」（降階時放在積木樹最前面，套用整個技能）
};

using FSpellGraphContents = TMap<int32, FNodeContent>;

struct FContentLowerResult
{
    FSpellGraphPayloads Payloads;
    TArray<FGraphIssue> Issues;   // 內容有問題（BadParameter，錯誤）；有問題的部分不輸出
    bool Ok() const { return !FSpellGraph::HasErrors(Issues); }
};

class ABILITYSYSTEM_API FNodeContentLowering
{
public:
    static constexpr float DefaultQueryRadius = 10.f;

    // 全圖的刻印內容 → 過渡的 FGraphPayload（再交給 FSpellGraphLowering）
    static FContentLowerResult ToPayloads(const FSpellGraph& Graph, const FSpellGraphContents& Contents);

    // 便利函式：內容 → 載荷 → 積木樹。Issues 合併兩階段的問題。
    static FLowerResult LowerEntry(const FSpellGraph& Graph, const FSpellGraphContents& Contents);
    static FLowerResult LowerDefine(const FSpellGraph& Graph, const FSpellGraphContents& Contents, int32 DefineId);

    // 修飾刻印 → 舊刻印編號（合併刻印換回舊編號）。找不到或不允許時回傳 false 並說明原因。
    static bool ResolveModifier(const FModifierEntry& M, FName& OutLegacyId, FString& OutError);
    // 合併刻印的選單
    static const TArray<FName>& StatusOptions();    // Stun, Burn, Bleed, Petrify, Fear, Paralysis, Frozen, InstantDeath
    static const TArray<FName>& ElementOptions();   // metal, wood, water, fire, earth, ice, wind, light, dark, thunder, poison
    static const TArray<FName>& LawOptions();       // time, space, genesis, causality, cycle, life_death, soul, yin_yang, extreme, infinite, create, dimension, world, chaos

    // 能力點：舊動作刻印＝圖騰基礎點＋動作刻印本身；修飾刻印＝舊刻印的 TotalAbilityPointCost（含限制型為負）。
    // 新動作刻印本批為 0（成本待你決定）。遷移（P2c）用它核對前後總點數一致。
    static int32 ActionPoints(const FActionEntry& A);
    static int32 TotalPoints(const FSpellGraphContents& Contents);
};
