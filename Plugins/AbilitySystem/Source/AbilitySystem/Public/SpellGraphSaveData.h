#pragma once
#include "CoreMinimal.h"
#include "SpellGraph.h"
#include "SpellGraphSaveData.generated.h"

// ══════════════════════════════════════════════════════════════════
//  節點圖的存檔格式（docs/plan-skill-node-graph.md P1a 第三批）
//
//  FSpellGraph 是純 C++ 值型別（不經 UHT）；存檔時轉成這組 USTRUCT，
//  就能沿用專案既有的 UPROPERTY／JSON 序列化管道。
//
//  ⚠️ 相容規則（同 docs/skill-save-format.md）：
//   - 列舉以「序號」存檔（uint8）。ESpellForm／EGraphNodeKind／EStructureKind／EIfTrigger／
//     ERepeatMode／EBranchMode 只能在尾端追加，不可插入、刪除或調整順序。
//   - 本結構與下面兩個結構的欄位名稱一旦寫進存檔就不可更名。
//   - 轉換成積木樹後的 FBlockNode 是暫時的、不存檔；存的是本結構。
//   - 「執行」節點的內容（過渡用的 FGraphPayload）目前不在本格式內；刻印（P2）完成後，
//     刻印實例將以新欄位追加（升 FormatVersion）。
// ══════════════════════════════════════════════════════════════════

// 一條連線：輸出埠 → 子節點 Id
USTRUCT()
struct ABILITYSYSTEM_API FGraphLinkSave
{
    GENERATED_BODY()
    UPROPERTY() FName Port;
    UPROPERTY() int32 Child = INDEX_NONE;
};

USTRUCT()
struct ABILITYSYSTEM_API FGraphNodeSave
{
    GENERATED_BODY()

    UPROPERTY() int32 Id = INDEX_NONE;
    UPROPERTY() uint8 KindOrdinal = 0;            // EGraphNodeKind
    UPROPERTY() TArray<FGraphLinkSave> Links;     // 依埠名排序（輸出穩定，便於比對差異）
    UPROPERTY() TArray<FName> ManaTypes;
    UPROPERTY() FName Name;
    UPROPERTY() int32 Stage = 0;                  // 定義圖騰：第幾段（0＝不是段）；舊存檔沒有這欄，讀回來是 0
    UPROPERTY() uint8 StructureOrdinal  = 0;      // EStructureKind
    UPROPERTY() uint8 IfTriggerOrdinal  = 0;      // EIfTrigger
    UPROPERTY() uint8 RepeatModeOrdinal = 0;      // ERepeatMode
    UPROPERTY() int32 RepeatCount = 1;
    UPROPERTY() uint8 BranchModeOrdinal = 0;      // EBranchMode
    UPROPERTY() int32 BranchArms = 2;
};

USTRUCT()
struct ABILITYSYSTEM_API FSpellGraphSaveData
{
    GENERATED_BODY()

    // 節點圖存檔格式版本（與 FBlockTreeSaveData::FormatVersion 各自獨立）。
    static constexpr int32 CurrentFormatVersion = 1;
    UPROPERTY() int32 FormatVersion = CurrentFormatVersion;

    UPROPERTY() uint8 FormOrdinal = 0;            // ESpellForm
    UPROPERTY() int32 EntryNodeId = INDEX_NONE;
    UPROPERTY() int32 NextNodeId = 1;
    UPROPERTY() int32 MaxEnergyTotems = FSpellGraph::DefaultMaxEnergyTotems;
    UPROPERTY() TArray<FGraphNodeSave> Nodes;

    static FSpellGraphSaveData FromGraph(const FSpellGraph& Graph);

    // 還原；資料不合法（版本較新、序號超出範圍、節點 Id 重複或不是正數）時回傳 false 並填 OutError。
    // 連線指向不存在的節點等「結構問題」不在此拒絕，交給 FSpellGraph::Validate 回報，
    // 以免一個壞連線讓整份技能無法開啟。
    static bool ToGraph(const FSpellGraphSaveData& Data, FSpellGraph& OutGraph, FString* OutError = nullptr);
};
