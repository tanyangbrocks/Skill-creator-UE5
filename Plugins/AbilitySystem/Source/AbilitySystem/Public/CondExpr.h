#pragma once
#include "CoreMinimal.h"
#include "Instruction.h"
#include "CondExpr.generated.h"

// ══════════════════════════════════════════════════════════════════
//  條件運算式（且／或／非）— 節點化計畫第十三節 P1.5 項目 2
//
//  FConditionArgs 只有單層比較。這裡用「扁平節點陣列」表示一棵運算式樹：
//  UHT 不允許 USTRUCT 透過 TArray 自我遞迴，所以子節點存索引。
//  為保證無環，約定：子節點的索引必須小於自己（建構順序＝由葉到根）。
//
//  放在積木的 Params["condExpr"]（FInstancedStruct of FCondExpr）。
//  有 condExpr 時，編譯器優先使用它，忽略 Params["cond"]。
//  支援的積木：If、Evaluate、RepeatWhile。
//  編譯成短路跳轉鏈（A 且 B：A 為假就不評估 B），不新增指令、不改 FConditionArgs。
// ══════════════════════════════════════════════════════════════════

// 節點種類（以 uint8 存；UHT 不接受未標 UENUM 的列舉作為 UPROPERTY，且序號只能在尾端追加）
namespace CondExprKind
{
    static constexpr uint8 Leaf = 0;   // 一個 FConditionArgs 比較
    static constexpr uint8 And  = 1;   // A 且 B
    static constexpr uint8 Or   = 2;   // A 或 B
    static constexpr uint8 Not  = 3;   // 非 A
}

USTRUCT()
struct ABILITYSYSTEM_API FCondExprNode
{
    GENERATED_BODY()
    UPROPERTY() uint8            Kind = CondExprKind::Leaf;
    UPROPERTY() FConditionArgs   Leaf;                 // Kind == Leaf
    // Leaf 求值前先執行的運算步驟（MathOp）。每次評估這個葉節點時都會重算，所以放在迴圈條件裡也正確。
    // 例：葉節點是「(hp+10)*2 > x」→ 先算 Pre 把結果存進暫存變數，Leaf 的比較引用該暫存變數。
    UPROPERTY() TArray<FMathOpArgs> Pre;
    // Leaf 求值前先執行的任意指令（P2a：讀玩家屬性、取最近敵人、讀實體屬性、附近敵人數量，以及穿插其間的 MathOp）。
    // 依序執行，排在 Pre 之後；每次評估這個葉節點都會重跑，所以放在迴圈條件裡也正確。
    UPROPERTY() TArray<FInstruction> PreCode;
    UPROPERTY() int32            A = INDEX_NONE;       // And／Or：左；Not：被否定者
    UPROPERTY() int32            B = INDEX_NONE;       // And／Or：右
};

// AnyEntityCond：「存在任何一個符合的實體」（2026-01-01；docs/plan-技能符文.md 3.3）。
// SubCode 是 FSpellCompiler::CompileGuard 編出來的條件子程式（跑完把結果放在變數 _guard）；
// 執行時對每個候選實體：把實體 Id 存進 BindVar（子程式裡的「任意」符文讀它），跑子程式，有一個成立就結束、ResultVar 得 1，都不成立得 0。
// Filter：0 任意實體、1 友方、2 敵方（候選清單由遊戲端的 EntityCandidatesFn 依篩選提供）。
USTRUCT()
struct ABILITYSYSTEM_API FAnyEntityArgs
{
    GENERATED_BODY()
    UPROPERTY() uint8                Filter = 0;
    UPROPERTY() TArray<FInstruction> SubCode;
    UPROPERTY() FName                BindVar;
    UPROPERTY() FName                ResultVar;
};

USTRUCT()
struct ABILITYSYSTEM_API FCondExpr
{
    GENERATED_BODY()
    UPROPERTY() TArray<FCondExprNode> Nodes;
    UPROPERTY() int32                 Root = INDEX_NONE;

    bool IsEmpty() const { return Nodes.Num() == 0; }

    // 建構輔助：回傳新節點索引，並把 Root 設為它（最後建的就是根）
    int32 AddLeaf(const FConditionArgs& C)
    {
        FCondExprNode N; N.Kind = CondExprKind::Leaf; N.Leaf = C;
        return Push(N);
    }
    int32 AddAnd(int32 A, int32 B) { return PushBinary(CondExprKind::And, A, B); }
    int32 AddOr (int32 A, int32 B) { return PushBinary(CondExprKind::Or,  A, B); }
    int32 AddNot(int32 A)
    {
        FCondExprNode N; N.Kind = CondExprKind::Not; N.A = A;
        return Push(N);
    }

    // 合法：Root 有效、種類在範圍內、子節點索引有效且小於自己（因此無環）
    bool IsValid() const
    {
        if (!Nodes.IsValidIndex(Root)) return false;
        for (int32 i = 0; i < Nodes.Num(); ++i)
        {
            const FCondExprNode& N = Nodes[i];
            switch (N.Kind)
            {
            case CondExprKind::Leaf: break;
            case CondExprKind::Not:
                if (N.A < 0 || N.A >= i) return false;
                break;
            case CondExprKind::And:
            case CondExprKind::Or:
                if (N.A < 0 || N.A >= i || N.B < 0 || N.B >= i) return false;
                break;
            default: return false;
            }
        }
        return true;
    }

private:
    int32 Push(const FCondExprNode& N) { Nodes.Add(N); Root = Nodes.Num() - 1; return Root; }
    int32 PushBinary(uint8 Kind, int32 A, int32 B)
    {
        FCondExprNode N; N.Kind = Kind; N.A = A; N.B = B;
        return Push(N);
    }
};
