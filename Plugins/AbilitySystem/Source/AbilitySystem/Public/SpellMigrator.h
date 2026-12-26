#pragma once
#include "CoreMinimal.h"
#include "SpellArray.h"
#include "SpellGraph.h"
#include "NodeContent.h"

// ══════════════════════════════════════════════════════════════
//  舊技能 → 節點圖遷移器（docs/plan-skill-node-graph.md P2c）
//
//  輸入：舊的技能整構（積木樹 ＋ 插槽 ＋ 全域刻印）。
//  輸出：節點圖 ＋ 刻印內容 ＋ 遷移報告。純函式，**不修改輸入**；呼叫端自行決定要不要採用結果
//  （bComplete 為 false 時請保留舊技能，不要覆蓋）。
//
//  規則（計畫第八節「P2 遷移相關決定」）：
//   - MP 類型 → 入口能量圖騰；全域刻印 → 入口能量圖騰的 GlobalMods。
//   - 圖騰積木 → 「執行」節點裡的舊動作刻印（act_*）加修飾刻印；相鄰的動作合併成同一個執行節點。
//   - 如果／評估、重複（次數、條件、對附近每個）、分流（隨機、依序、單雙）→ 結構圖騰。
//   - 等待、設定變數、廣播、設錨點、回溯、終止、施加狀態 → 新動作刻印。
//   - 丟棄並列入報告：捨棄輸出、條件觸發、性質改造、使用條件、選擇型效果（見 Dropped）。
//   - 遇到尚未支援的積木、條件或刻印：列入報告，bComplete＝false。
//   - 舊刻印編號若屬於合併刻印（附加異常狀態／元素／法則），遷移時換成選單形式。
//   - 遷移前後的能力點總數應相同；不同時 PointsMatch() 為 false，報告列出差額。
// ══════════════════════════════════════════════════════════════

enum class EMigrationNoteKind : uint8
{
    Dropped,      // 依計畫丟棄（不影響 bComplete）
    Unsupported,  // 尚無法遷移（bComplete＝false）
    Warning,      // 需要人工確認
    Info,
};

struct FMigrationNote
{
    EMigrationNoteKind Kind = EMigrationNoteKind::Info;
    FString            Message;   // 繁體中文
};

struct FMigrationResult
{
    FSpellGraph          Graph;
    FSpellGraphContents  Contents;
    TArray<FMigrationNote> Notes;
    bool  bComplete  = true;    // false＝有東西沒搬過去；請保留舊技能
    int32 OldPoints  = 0;       // 舊技能的能力點總數（FAbilityPointCalculator）
    int32 NewPoints  = 0;       // 遷移後（FNodeContentLowering::TotalPoints）

    bool PointsMatch() const { return OldPoints == NewPoints; }
    int32 CountNotes(EMigrationNoteKind K) const
    {
        int32 N = 0;
        for (const FMigrationNote& X : Notes) if (X.Kind == K) ++N;
        return N;
    }
};

class ABILITYSYSTEM_API FSpellMigrator
{
public:
    // 遷移一個技能整構（不含 ContainerEffect 內層；內層請另外呼叫，報告會提醒）
    static FMigrationResult Migrate(const FSpellArray& Old);

    // 報告文字（一個技能）：標題行＋逐條說明
    static FString FormatReport(const FString& SpellName, const FMigrationResult& R);
};
