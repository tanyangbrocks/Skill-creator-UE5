#pragma once
#include "CoreMinimal.h"
#include "FBlockNode.h"
#include "Instruction.h"
#include "CondExpr.h"
#include "SpellGraph.h"

// ══════════════════════════════════════════════════════════════════
//  節點圖 → FBlockNode 積木樹（降階）
//  docs/plan-skill-node-graph.md P1a 第二批。
//
//  降階後交給既有的 FSpellCompiler 編譯，所以編譯器與執行引擎完全不用改。
//
//  ⚠️ 過渡設計：刻印系統（P2）尚未存在，所以「執行」節點的內容、條件、次數、
//  查詢範圍先由 FGraphPayload 直接帶舊積木的型別與參數，放在圖「之外」
//  （以節點 Id 對應），不改動 FSpellGraph。刻印做好後，由刻印取代這一層，
//  降階的結構邏輯（如果／重複／分流／串接）不需重寫。
// ══════════════════════════════════════════════════════════════════

// 一個舊積木（型別＋參數），對應 FBlockNode 的 Type 與 Params
struct FGraphBlock
{
    EBlockType Type = EBlockType::Die;
    TMap<FName, FInstancedStruct> Params;   // 慣例同 SpellCompiler：條件用 "cond"，其他用 "args"
};

// 結構圖騰的過渡內容
struct FGraphPayload
{
    TArray<FGraphBlock> Blocks;   // Execute：依序輸出的積木
    FConditionArgs      Cond;     // If／Repeat(While, Until)：單一比較條件
    FCondExpr           CondExpr; // 且／或／非組合的條件；非空時優先於 Cond
    float               MpCost = 0.f;   // 被動形態：這個執行圖騰每次執行要扣的 MP（呼叫端已含 ×1.5；0＝不扣）
    FNumRef             Count;    // Repeat(Count)：bHasCount 或 Var 非空時用本欄，否則用節點的 RepeatCount
    bool                bHasCount = false;   // Count 是刻印樹求出的值（字面數字也算）
    FQueryArgs          Query;    // Repeat(ForEachNearby)：半徑與結果變數
};

using FSpellGraphPayloads = TMap<int32, FGraphPayload>;   // 節點 Id → 內容

struct FLowerResult
{
    TArray<TUniquePtr<FBlockNode>> Blocks;
    TArray<FGraphIssue>            Issues;   // 不支援的組合（Unsupported，錯誤）；該節點不輸出，後續仍照常處理
    bool Ok() const { return !FSpellGraph::HasErrors(Issues); }
};

class ABILITYSYSTEM_API FSpellGraphLowering
{
public:
    // 從入口能量圖騰降階。只處理入口；其餘能量圖騰的語意尚未定案（不輸出）。
    static FLowerResult LowerEntry(const FSpellGraph& Graph, const FSpellGraphPayloads& Payloads);

    // 從某個定義圖騰的 Body 降階（供呼叫刻印使用）
    static FLowerResult LowerDefine(const FSpellGraph& Graph, const FSpellGraphPayloads& Payloads, int32 DefineId);

    // 使用條件（門檻）：取出能量／定義圖騰門檻埠上的條件。沒有使用條件回傳 false。
    // 能量圖騰的門檻必須在「扣 MP 之前」由施放端先評估（見 FSpellCompiler::CompileGuard、FExecutionLoop::EvaluateGuard）；
    // 定義圖騰的門檻已由 LowerDefine 以「如果」包住 Body（不符就略過）。
    static bool LowerGuard(const FSpellGraph& Graph, const FSpellGraphPayloads& Payloads, int32 OwnerId, FCondExpr& OutExpr);

    // 由編譯後的指令找回節點圖上的節點：回傳該指令的來源節點 Id（PC 越界或無來源時為 INDEX_NONE）
    static int32 NodeIdAtPc(const TArray<FInstruction>& Code, int32 Pc)
    {
        return Code.IsValidIndex(Pc) ? Code[Pc].SourceNodeId : (int32)INDEX_NONE;
    }

    // 比較條件取反（供「重複直到」降階）：回傳 false 表示無法取反（非 Compare 條件）
    static bool InvertCondition(const FConditionArgs& In, FConditionArgs& Out);

private:
    static void LowerChain(const FSpellGraph& Graph, const FSpellGraphPayloads& Payloads,
                           int32 FirstId, TArray<TUniquePtr<FBlockNode>>& Out,
                           TArray<FGraphIssue>& Issues, TSet<int32>& Visited);
    static void LowerPort(const FSpellGraph& Graph, const FSpellGraphPayloads& Payloads,
                          const FGraphNode& Node, FName Port, TArray<TUniquePtr<FBlockNode>>& Out,
                          TArray<FGraphIssue>& Issues, TSet<int32>& Visited);
};
