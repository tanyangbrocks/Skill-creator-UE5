#pragma once
#include "CoreMinimal.h"
#include "StructUtils/InstancedStruct.h"
#include "BlockType.h"
#include "FBlockNode.generated.h"

// 積木 AST 節點：執行期型別（對應 Godot BlockNode.cs）
//
// 【定位】這棵「積木樹」是編譯器（FSpellCompiler）的輸入，也就是技能的中間表示（AST）。
//   節點圖編輯器（docs/plan-skill-node-graph.md）完成後，玩家編輯的是「節點圖」（FSpellGraph），
//   不再直接編輯積木；節點圖在發動或載入時轉換成這棵積木樹（FSpellGraphLowering），再編譯執行。
//   轉換結果是暫時的，不存檔；存檔存的是節點圖。
//   名稱仍叫「積木」是因為存檔格式、85 個參數結構與測試都在用，且舊積木編輯器淘汰（P6）前仍會產生它；
//   改名（例如 SpellAst）留到 P6 之後再評估。
//// ⚠️ 這是 runtime 執行用的型別，不是 M-9 Slate 編輯器用的節點型別。
//    編輯器型別是 UMyEdGraphNode : UEdGraphNode，載入/儲存時轉換。
//
// ⚠️ TArray<TUniquePtr<FBlockNode>> 分支欄位禁止加 UPROPERTY，
//    TUniquePtr 不支援 UHT 反射。Params 欄位可以加 UPROPERTY。
USTRUCT()
struct FBlockNode
{
    GENERATED_BODY()

    // 積木型別
    UPROPERTY() EBlockType Type = EBlockType::If;

    // 積木參數（設計時參數）
    // key = 參數名稱（FName 比 FString 快：lock-free FNamePool，無堆積分配）
    // value = 型別安全的任意結構（由 EBlockType 隱式決定預期型別）
    UPROPERTY() TMap<FName, FInstancedStruct> Params;

    // 分支子節點（TUniquePtr 防止意外複製整棵樹）
    // 不加 UPROPERTY — TUniquePtr 不支援 UHT 反射
    TArray<TUniquePtr<FBlockNode>> ThenBranch;   // If / Evaluate 的 then
    TArray<TUniquePtr<FBlockNode>> ElseBranch;   // If 的 else
    TArray<TUniquePtr<FBlockNode>> LoopBody;     // RepeatN / RepeatWhile

    // 來源節點 Id（節點圖降階時填入；舊編輯器產生的積木為 INDEX_NONE）。
    // 編譯器把它複製到該積木產生的每條指令（FInstruction::SourceNodeId），
    // 使執行期錯誤能指回節點圖上的節點。不寫進存檔（積木樹本身不存檔）。
    int32 SourceNodeId = INDEX_NONE;

    // N 支分流（RandomChoice／SequentialGate）：Arms[i] 是第 i 支的積木列表。
    // RandomChoice：Arms 為空時沿用 ThenBranch／ElseBranch 兩支寫法（舊存檔與舊編輯器）；
    //               Arms 非空時以 Arms 為準（均勻隨機選一支）。
    // SequentialGate：只使用 Arms，依序輪流。
    TArray<TArray<TUniquePtr<FBlockNode>>> Arms;

    // 移動語義（TUniquePtr 不可複製）
    FBlockNode() = default;
    FBlockNode(FBlockNode&&) = default;
    FBlockNode& operator=(FBlockNode&&) = default;
    FBlockNode(const FBlockNode&) = delete;
    FBlockNode& operator=(const FBlockNode&) = delete;

    // ── 靜態輔助：積木列表操作（對應 Godot BlockScript.SplitAt / AppendBlocks）──

    // 將 List 從 Index 處拆成兩段；[Index, end) 移入 RightOut，List 保留 [0, Index)
    static void SplitAt(TArray<TUniquePtr<FBlockNode>>& List, int32 Index,
                        TArray<TUniquePtr<FBlockNode>>& RightOut)
    {
        RightOut.Reset();
        for (int32 i = Index; i < List.Num(); ++i)
            RightOut.Add(MoveTemp(List[i]));
        List.SetNum(Index, EAllowShrinking::No);
    }

    // 將 Source 的全部節點移入 Target 末尾（Source 清空）
    static void AppendBlocks(TArray<TUniquePtr<FBlockNode>>& Target,
                             TArray<TUniquePtr<FBlockNode>>& Source)
    {
        for (TUniquePtr<FBlockNode>& Node : Source)
            Target.Add(MoveTemp(Node));
        Source.Reset();
    }
};

// UE5 USTRUCT 含不可複製成員的標準做法：
// 告知 TCppStructOps<FBlockNode> 不要嘗試產生複製操作
// 否則 UHT 自動生成的 FBlockNode.gen.cpp 會呼叫已 delete 的 operator=
template<>
struct TStructOpsTypeTraits<FBlockNode> : public TStructOpsTypeTraitsBase2<FBlockNode>
{
    enum { WithCopy = false };
};
