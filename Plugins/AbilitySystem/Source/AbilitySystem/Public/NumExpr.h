#pragma once
#include "CoreMinimal.h"
#include "Instruction.h"
#include "NumExpr.generated.h"

// ══════════════════════════════════════════════════════════════════
//  數值運算式（四則運算）— 節點化計畫第十三節 P1.5 項目 3
//
//  引擎只有「單步運算」指令 MathOp（結果 = A 運算 B）。巢狀運算式（如 (hp + 10) * 2）
//  由 FNumExpr::Flatten 展開成一串 MathOp 步驟與暫存變數，結果以 FNumRef 回傳。
//  同 FCondExpr：節點用索引、子節點索引必須小於自己（保證無環）。
// ══════════════════════════════════════════════════════════════════

namespace MathOpKind
{
    static constexpr uint8 Add = 0;
    static constexpr uint8 Sub = 1;
    static constexpr uint8 Mul = 2;
    static constexpr uint8 Div = 3;   // 除以 0 結果為 0（不產生 NaN／無限大）
}

namespace NumExprKind
{
    static constexpr uint8 Const  = 0;   // 字面數值
    static constexpr uint8 Var    = 1;   // 變數
    static constexpr uint8 Binary = 2;   // A 運算 B
}

USTRUCT()
struct ABILITYSYSTEM_API FNumExprNode
{
    GENERATED_BODY()
    UPROPERTY() uint8  Kind  = NumExprKind::Const;
    UPROPERTY() float  Value = 0.f;               // Const
    UPROPERTY() FName  Var;                       // Var
    UPROPERTY() uint8  Op    = MathOpKind::Add;   // Binary
    UPROPERTY() int32  A     = INDEX_NONE;        // Binary 左
    UPROPERTY() int32  B     = INDEX_NONE;        // Binary 右
};

USTRUCT()
struct ABILITYSYSTEM_API FNumExpr
{
    GENERATED_BODY()
    UPROPERTY() TArray<FNumExprNode> Nodes;
    UPROPERTY() int32                Root = INDEX_NONE;

    bool IsEmpty() const { return Nodes.Num() == 0; }

    int32 AddConst(float V)  { FNumExprNode N; N.Kind = NumExprKind::Const; N.Value = V; return Push(N); }
    int32 AddVar(FName Name) { FNumExprNode N; N.Kind = NumExprKind::Var;   N.Var = Name; return Push(N); }
    int32 AddBinary(uint8 Op, int32 A, int32 B)
    {
        FNumExprNode N; N.Kind = NumExprKind::Binary; N.Op = Op; N.A = A; N.B = B;
        return Push(N);
    }

    bool IsValid() const
    {
        if (!Nodes.IsValidIndex(Root)) return false;
        for (int32 i = 0; i < Nodes.Num(); ++i)
        {
            const FNumExprNode& N = Nodes[i];
            switch (N.Kind)
            {
            case NumExprKind::Const:
            case NumExprKind::Var:
                break;
            case NumExprKind::Binary:
                if (N.Op > MathOpKind::Div) return false;
                if (N.A < 0 || N.A >= i || N.B < 0 || N.B >= i) return false;
                break;
            default: return false;
            }
        }
        return true;
    }

    // 展開成 MathOp 步驟（依執行順序加入 OutSteps），結果的引用放 OutResult。
    // 單純的常數或變數不產生步驟。暫存變數名為 TempPrefix + 節點索引（呼叫端需讓不同運算式的前綴不同）。
    // 不合法回傳 false（OutSteps 不變）。
    bool Flatten(TArray<FMathOpArgs>& OutSteps, FNumRef& OutResult, const FString& TempPrefix) const
    {
        if (!IsValid()) return false;
        TArray<FNumRef> Refs;
        Refs.SetNum(Nodes.Num());
        for (int32 i = 0; i < Nodes.Num(); ++i)
        {
            const FNumExprNode& N = Nodes[i];
            if (N.Kind == NumExprKind::Const) { Refs[i] = FNumRef::Lit(N.Value); continue; }
            if (N.Kind == NumExprKind::Var)   { Refs[i] = FNumRef::Ref(N.Var);   continue; }
            FMathOpArgs S;
            S.Op        = N.Op;
            S.A         = Refs[N.A];
            S.B         = Refs[N.B];
            S.ResultVar = FName(*(TempPrefix + FString::FromInt(i)));
            OutSteps.Add(S);
            Refs[i] = FNumRef::Ref(S.ResultVar);
        }
        OutResult = Refs[Root];
        return true;
    }

private:
    int32 Push(const FNumExprNode& N) { Nodes.Add(N); Root = Nodes.Num() - 1; return Root; }
};
