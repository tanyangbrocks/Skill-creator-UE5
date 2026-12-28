#pragma once
#include "CoreMinimal.h"
#include "SpellGraphSaveData.h"
#include "NodeContent.h"
#include "ContentSaveData.generated.h"

// ══════════════════════════════════════════════════════════════
//  圖騰節點「刻印內容」的存檔格式（docs/plan-skill-node-graph.md P2d）
//
//  FNodeContent（條件／次數／半徑／動作／全域刻印）是純 C++ 值型別；存檔時轉成這組 USTRUCT，
//  就能沿用專案既有的 UPROPERTY／JSON 序列化管道。節點圖本身仍存在 FSpellGraphSaveData；
//  兩者合在 FSpellGraphDocSaveData（一份技能的完整節點圖文件）。
//
//  ⚠️ 相容規則（同 docs/skill-save-format.md）：
//   - 結構名與欄位名一旦寫進存檔就不可更名；新增欄位可以（舊存檔缺欄位時維持預設值）。
//   - 刻印以「編號」（FName）存檔，不存序號；刻印清單可增減，載入時由驗證器與降階器回報找不到的刻印。
//   - 列舉型欄位目前沒有（動作、修飾都以編號與選單值存）。
//   - 載入只檢查「格式」問題（版本、節點 Id 重複或不合法、插槽重複）；刻印樹的型別與內容問題
//     交給 FEngraveValidator／降階器回報，以免一個壞刻印讓整份技能無法開啟（同節點圖的做法）。
// ══════════════════════════════════════════════════════════════

USTRUCT()
struct ABILITYSYSTEM_API FEngraveFillSave
{
    GENERATED_BODY()
    UPROPERTY() FName Slot;
    UPROPERTY() bool  bHasNumber = false;
    UPROPERTY() float Number     = 0.f;
    UPROPERTY() FName Text;
    UPROPERTY() int32 Child      = INDEX_NONE;   // FEngraveExprSave::Nodes 的索引
};

USTRUCT()
struct ABILITYSYSTEM_API FEngraveInstSave
{
    GENERATED_BODY()
    UPROPERTY() FName DefId;
    UPROPERTY() TArray<FEngraveFillSave> Fills;   // 依插槽名排序
};

USTRUCT()
struct ABILITYSYSTEM_API FEngraveExprSave
{
    GENERATED_BODY()
    UPROPERTY() TArray<FEngraveInstSave> Nodes;
    UPROPERTY() int32 Root = INDEX_NONE;
};

USTRUCT()
struct ABILITYSYSTEM_API FModifierSave
{
    GENERATED_BODY()
    UPROPERTY() FName Id;
    UPROPERTY() FName Option;
    UPROPERTY() float Points = 0.f;
    UPROPERTY() FString Text;   // 詠唱刻印的咒語文字；舊存檔沒有這欄，讀回來是空
    UPROPERTY() TMap<FName, FString> Params;   // 多參數刻印的參數值（2026-12-28）；舊存檔沒有這欄
};

USTRUCT()
struct ABILITYSYSTEM_API FActionSave
{
    GENERATED_BODY()
    UPROPERTY() FEngraveExprSave Expr;
    UPROPERTY() FName LegacyActionId;
    UPROPERTY() FName MergedId;
    UPROPERTY() FName Option;
    UPROPERTY() FName ManaTypeKey;
    UPROPERTY() FName DefineName;   // 容器動作（領域）選的定義圖騰名稱；舊存檔沒有這欄
    UPROPERTY() TArray<FModifierSave> Mods;
};

USTRUCT()
struct ABILITYSYSTEM_API FNodeContentSave
{
    GENERATED_BODY()
    UPROPERTY() int32 NodeId = INDEX_NONE;
    UPROPERTY() FEngraveExprSave Cond;
    UPROPERTY() FEngraveExprSave Count;
    UPROPERTY() FEngraveExprSave Radius;
    UPROPERTY() FName QueryVar;
    UPROPERTY() float MpCost = 0.f;
    UPROPERTY() TArray<FActionSave> Actions;
    UPROPERTY() TArray<FModifierSave> GlobalMods;
    UPROPERTY() TArray<FModifierSave> ModifyMods;   // 改造圖騰裡的改造刻印（2026-12-27；舊存檔沒有這欄，讀回來是空）
};

USTRUCT()
struct ABILITYSYSTEM_API FNodeContentSaveData
{
    GENERATED_BODY()

    // 內容存檔格式版本（與節點圖、積木樹各自獨立）
    static constexpr int32 CurrentFormatVersion = 1;
    UPROPERTY() int32 FormatVersion = CurrentFormatVersion;
    UPROPERTY() TArray<FNodeContentSave> Contents;   // 依節點 Id 排序

    static FNodeContentSaveData FromContents(const FSpellGraphContents& Contents);
    // 格式不合法（版本較新、節點 Id 不是正數或重複、同一刻印實例的插槽重複）時回傳 false 並填 OutError
    static bool ToContents(const FNodeContentSaveData& Data, FSpellGraphContents& OutContents, FString* OutError = nullptr);
};

// 一份技能的完整節點圖文件：節點圖＋刻印內容
USTRUCT()
struct ABILITYSYSTEM_API FSpellGraphDocSaveData
{
    GENERATED_BODY()

    static constexpr int32 CurrentFormatVersion = 1;
    UPROPERTY() int32 FormatVersion = CurrentFormatVersion;
    UPROPERTY() FSpellGraphSaveData Graph;
    UPROPERTY() FNodeContentSaveData Contents;

    static FSpellGraphDocSaveData FromParts(const FSpellGraph& Graph, const FSpellGraphContents& Contents);
    // 還原。內容指向不存在的節點時略過該筆並寫進 OutWarnings（不算失敗）。
    static bool ToParts(const FSpellGraphDocSaveData& Doc, FSpellGraph& OutGraph, FSpellGraphContents& OutContents,
                        FString* OutError = nullptr, TArray<FString>* OutWarnings = nullptr);
};
