#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engraving.h"
#include "CondExpr.h"
#include "Instruction.h"
#include "NumExpr.h"

// 型別自動轉型與新運算刻印（使用者 2026-12-24 決定，照網頁原型）：
// 條件槽收數值（≠0 成立）、數值槽收條件（1／0）、座標槽收實體（取位置）；四則運算支援座標；
// 新增互斥或、距離、座標分量；座標可用 ==／!= 比較。
// ⚠️ 這份測試與被測的降階程式都是在沒有 UE5 的環境寫的，尚未編譯、尚未執行。

namespace
{
    FName Nm(const TCHAR* S) { return FName(S); }

    int32 Coord(FEngraveExpr& E, float X, float Y, float Z)
    {
        const int32 I = E.Add(Nm(TEXT("coord")));
        E.SetNumber(I, Nm(TEXT("x")), X); E.SetNumber(I, Nm(TEXT("y")), Y); E.SetNumber(I, Nm(TEXT("z")), Z);
        return I;
    }
    int32 Math(FEngraveExpr& E, int32 A, const TCHAR* Op, int32 B)
    {
        const int32 I = E.Add(Nm(TEXT("math")));
        if (A != INDEX_NONE) E.SetChild(I, Nm(TEXT("a")), A);
        E.SetText(I, Nm(TEXT("op")), Nm(Op));
        if (B != INDEX_NONE) E.SetChild(I, Nm(TEXT("b")), B);
        return I;
    }
    bool HasOps(const TArray<FInstruction>& Steps, std::initializer_list<EOpCode> Ops)
    {
        if (Steps.Num() != (int32)Ops.size()) return false;
        int32 I = 0;
        for (EOpCode Op : Ops) { if (Steps[I++].OpCode != Op) return false; }
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEngraveConversionTest_Types,
    "AbilitySystem.Engrave.Conversion.Types",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FEngraveConversionTest_Types::RunTest(const FString&)
{
    TestTrue(TEXT("條件槽收數值"), FEngraveTypes::Accepts(ESlotType::Condition, ESlotType::Number));
    TestTrue(TEXT("數值槽收條件"), FEngraveTypes::Accepts(ESlotType::Number, ESlotType::Condition));
    TestTrue(TEXT("座標槽收實體"), FEngraveTypes::Accepts(ESlotType::Vector, ESlotType::Entity));
    TestFalse(TEXT("座標槽不收數值"), FEngraveTypes::Accepts(ESlotType::Vector, ESlotType::Number));
    TestFalse(TEXT("實體槽只收實體"), FEngraveTypes::Accepts(ESlotType::Entity, ESlotType::Vector));
    TestTrue(TEXT("多型槽收數值、條件、座標、實體"),
        FEngraveTypes::Accepts(ESlotType::Poly, ESlotType::Number) && FEngraveTypes::Accepts(ESlotType::Poly, ESlotType::Condition)
        && FEngraveTypes::Accepts(ESlotType::Poly, ESlotType::Vector) && FEngraveTypes::Accepts(ESlotType::Poly, ESlotType::Entity));

    ESlotType T = ESlotType::Number;
    {   // 數值＋數值 → 數值
        FEngraveExpr E; E.Root = Math(E, INDEX_NONE, TEXT("+"), INDEX_NONE);
        TestTrue(TEXT("數值＋數值"), FEngraveTypes::Resolve(E, E.Root, T) && T == ESlotType::Number);
    }
    {   // 座標－座標 → 座標；座標×座標 不合理
        FEngraveExpr E; const int32 A = Coord(E, 1, 2, 3), B = Coord(E, 0, 0, 0);
        const int32 Sub = Math(E, A, TEXT("-"), B);
        TestTrue(TEXT("座標－座標 → 座標"), FEngraveTypes::Resolve(E, Sub, T) && T == ESlotType::Vector);
        const int32 Mul = Math(E, A, TEXT("*"), B);
        TestFalse(TEXT("座標×座標 不合理"), FEngraveTypes::Resolve(E, Mul, T));
    }
    {   // 座標×數值、座標÷數值、數值×座標 → 座標；數值÷座標、數值＋座標 不合理
        FEngraveExpr E; const int32 V = Coord(E, 1, 2, 3);
        const int32 VMul = Math(E, V, TEXT("*"), INDEX_NONE);
        const int32 VDiv = Math(E, V, TEXT("/"), INDEX_NONE);
        const int32 NMul = Math(E, INDEX_NONE, TEXT("*"), V);
        const int32 NDiv = Math(E, INDEX_NONE, TEXT("/"), V);
        const int32 NAdd = Math(E, INDEX_NONE, TEXT("+"), V);
        TestTrue(TEXT("座標×數值"), FEngraveTypes::Resolve(E, VMul, T) && T == ESlotType::Vector);
        TestTrue(TEXT("座標÷數值"), FEngraveTypes::Resolve(E, VDiv, T) && T == ESlotType::Vector);
        TestTrue(TEXT("數值×座標"), FEngraveTypes::Resolve(E, NMul, T) && T == ESlotType::Vector);
        TestFalse(TEXT("數值÷座標 不合理"), FEngraveTypes::Resolve(E, NDiv, T));
        TestFalse(TEXT("數值＋座標 不合理"), FEngraveTypes::Resolve(E, NAdd, T));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEngraveConversionTest_Validate,
    "AbilitySystem.Engrave.Conversion.Validate",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FEngraveConversionTest_Validate::RunTest(const FString&)
{
    {   // 數值當條件：附近敵人數量放在條件根
        FEngraveExpr E; E.Root = E.Add(Nm(TEXT("near_count")));
        TestEqual(TEXT("數值可以當條件"), FEngraveValidator::Validate(E, ESlotType::Condition).Num(), 0);
    }
    {   // 條件當數值：math 的運算元放「本幀受到傷害」
        FEngraveExpr E; const int32 Hurt = E.Add(Nm(TEXT("took_damage")));
        E.Root = Math(E, Hurt, TEXT("+"), INDEX_NONE);
        TestEqual(TEXT("條件可以當數值運算元"), FEngraveValidator::Validate(E, ESlotType::Number).Num(), 0);
    }
    {   // 實體當座標：瞬移目的地放最近敵人
        FEngraveExpr E; const int32 Near = E.Add(Nm(TEXT("nearest_enemy")));
        E.Root = E.Add(Nm(TEXT("teleport_to"))); E.SetChild(E.Root, Nm(TEXT("dest")), Near);
        TestEqual(TEXT("實體可以當座標目的地"), FEngraveValidator::ValidateAction(E).Num(), 0);
    }
    {   // 數值不能當座標
        FEngraveExpr E; const int32 Hp = E.Add(Nm(TEXT("player_stat")));
        E.Root = E.Add(Nm(TEXT("teleport_to"))); E.SetChild(E.Root, Nm(TEXT("dest")), Hp);
        TestTrue(TEXT("數值放進座標槽：拒絕"), FEngraveValidator::ValidateAction(E).Num() > 0);
    }
    {   // 座標×座標：不合理的組合被擋
        FEngraveExpr E; const int32 A = Coord(E, 1, 1, 1), B = Coord(E, 2, 2, 2);
        const int32 Bad = Math(E, A, TEXT("*"), B);
        E.Root = E.Add(Nm(TEXT("teleport_to"))); E.SetChild(E.Root, Nm(TEXT("dest")), Bad);
        TestTrue(TEXT("座標×座標：拒絕"), FEngraveValidator::ValidateAction(E).Num() > 0);
    }
    {   // 比較：兩邊型別要相同；座標只能 ==、!=
        FEngraveExpr E; const int32 V = Coord(E, 1, 2, 3);
        E.Root = E.Add(Nm(TEXT("cmp"))); E.SetChild(E.Root, Nm(TEXT("left")), V); E.SetNumber(E.Root, Nm(TEXT("right")), 5.f);
        TestTrue(TEXT("座標比數值：拒絕"), FEngraveValidator::Validate(E, ESlotType::Condition).Num() > 0);
        FEngraveExpr E2; const int32 A = Coord(E2, 1, 2, 3), B = Coord(E2, 1, 2, 3);
        E2.Root = E2.Add(Nm(TEXT("cmp"))); E2.SetChild(E2.Root, Nm(TEXT("left")), A); E2.SetChild(E2.Root, Nm(TEXT("right")), B);
        E2.SetText(E2.Root, Nm(TEXT("op")), Nm(TEXT("<")));
        TestTrue(TEXT("座標用 < 比較：拒絕"), FEngraveValidator::Validate(E2, ESlotType::Condition).Num() > 0);
        E2.SetText(E2.Root, Nm(TEXT("op")), Nm(TEXT("==")));
        TestEqual(TEXT("座標用 == 比較：通過"), FEngraveValidator::Validate(E2, ESlotType::Condition).Num(), 0);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEngraveConversionTest_Lowering,
    "AbilitySystem.Engrave.Conversion.Lowering",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FEngraveConversionTest_Lowering::RunTest(const FString&)
{
    TArray<FEngraveIssue> Issues;
    {   // 數值當條件：不等於 0 成立
        FEngraveExpr E; E.Root = E.Add(Nm(TEXT("near_count"))); E.SetNumber(E.Root, Nm(TEXT("radius")), 5.f);
        FCondExpr Out;
        TestTrue(TEXT("數值當條件：降階成功"), FEngraveLowering::LowerCondition(E, TEXT("t"), Out, Issues));
        if (Out.Nodes.Num() == 1)
        {
            const FCondExprNode& Leaf = Out.Nodes[0];
            TestTrue(TEXT("葉節點：數值 != 0"), Leaf.Kind == CondExprKind::Leaf && Leaf.Leaf.Op == Nm(TEXT("!=")) && Leaf.Leaf.Right.Val == 0.f);
            TestTrue(TEXT("葉節點先查附近敵人數量"), HasOps(Leaf.PreCode, { EOpCode::QueryNearCount }));
        }
        else AddError(TEXT("數值當條件：應該只有 1 個節點"));
    }
    {   // 互斥或：兩邊條件轉成 0／1 後比較「不相等」
        FEngraveExpr E; const int32 A = E.Add(Nm(TEXT("took_damage"))), B = E.Add(Nm(TEXT("took_damage")));
        E.Root = E.Add(Nm(TEXT("xor"))); E.SetChild(E.Root, Nm(TEXT("a")), A); E.SetChild(E.Root, Nm(TEXT("b")), B);
        FCondExpr Out;
        TestTrue(TEXT("互斥或：降階成功"), FEngraveLowering::LowerCondition(E, TEXT("t"), Out, Issues));
        if (Out.Nodes.Num() == 1)
        {
            TestTrue(TEXT("互斥或：比較 !="), Out.Nodes[0].Leaf.Op == Nm(TEXT("!=")));
            TestTrue(TEXT("互斥或：先讀兩次受傷"), HasOps(Out.Nodes[0].PreCode, { EOpCode::ReadTookDamage, EOpCode::ReadTookDamage }));
        }
        else AddError(TEXT("互斥或：應該只有 1 個節點"));
    }
    {   // 條件當數值：非（本幀受到傷害）→ 讀受傷、比較 == 0
        FEngraveExpr E; const int32 H = E.Add(Nm(TEXT("took_damage")));
        E.Root = E.Add(Nm(TEXT("not"))); E.SetChild(E.Root, Nm(TEXT("a")), H);
        TArray<FInstruction> Steps; FNumRef R;
        TestTrue(TEXT("條件當數值：降階成功"), FEngraveLowering::LowerNumber(E, TEXT("t"), Steps, R, Issues));
        TestTrue(TEXT("指令：讀受傷、StoreCompare"), HasOps(Steps, { EOpCode::ReadTookDamage, EOpCode::StoreCompare }));
        TestFalse(TEXT("結果是變數引用"), R.Var.IsNone());
    }
    {   // 距離：兩個座標 → VecMake×2、VecSub、VecLength
        FEngraveExpr E; const int32 A = Coord(E, 1, 2, 3), B = Coord(E, 0, 0, 0);
        E.Root = E.Add(Nm(TEXT("dist"))); E.SetChild(E.Root, Nm(TEXT("a")), A); E.SetChild(E.Root, Nm(TEXT("b")), B);
        TArray<FInstruction> Steps; FNumRef R;
        TestTrue(TEXT("距離：降階成功"), FEngraveLowering::LowerNumber(E, TEXT("t"), Steps, R, Issues));
        TestTrue(TEXT("指令：組座標×2、相減、取長度"), HasOps(Steps, { EOpCode::VecMake, EOpCode::VecMake, EOpCode::VecSub, EOpCode::VecLength }));
    }
    {   // 狀態事件（條件）：讀狀態事件 → 變數布林
        FEngraveExpr E; E.Root = E.Add(Nm(TEXT("status_event"))); E.SetText(E.Root, Nm(TEXT("status")), Nm(TEXT("burn"))); E.SetText(E.Root, Nm(TEXT("kind")), Nm(TEXT("removed")));
        FCondExpr Out;
        TestTrue(TEXT("狀態事件：降階成功"), FEngraveLowering::LowerCondition(E, TEXT("t"), Out, Issues));
        if (Out.Nodes.Num() == 1)
        {
            TestTrue(TEXT("狀態事件：先讀狀態事件"), HasOps(Out.Nodes[0].PreCode, { EOpCode::ReadStatusEvent }));
            const FStatusEventArgs* A = Out.Nodes[0].PreCode.Num() ? Out.Nodes[0].PreCode[0].Payload.GetPtr<FStatusEventArgs>() : nullptr;
            TestTrue(TEXT("狀態事件：解除、狀態 burn"), A && !A->bApplied && A->StatusId == Nm(TEXT("burn")));
        }
        else AddError(TEXT("狀態事件：應該只有 1 個節點"));
    }
    {   // 自己的屬性：EntitySelf、GetEntityPropOf
        FEngraveExpr E; const int32 S = E.Add(Nm(TEXT("self_entity")));
        E.Root = E.Add(Nm(TEXT("entity_prop"))); E.SetChild(E.Root, Nm(TEXT("entity")), S); E.SetText(E.Root, Nm(TEXT("prop")), Nm(TEXT("attack")));
        TArray<FInstruction> Steps; FNumRef R;
        TestTrue(TEXT("自己的攻擊：降階成功"), FEngraveLowering::LowerNumber(E, TEXT("t"), Steps, R, Issues));
        TestTrue(TEXT("指令：自己、讀屬性"), HasOps(Steps, { EOpCode::EntitySelf, EOpCode::GetEntityPropOf }));
    }
    {   // 附近投射物數量
        FEngraveExpr E; E.Root = E.Add(Nm(TEXT("near_projectile_count"))); E.SetNumber(E.Root, Nm(TEXT("radius")), 5.f);
        TArray<FInstruction> Steps; FNumRef R;
        TestTrue(TEXT("投射物數量：降階成功"), FEngraveLowering::LowerNumber(E, TEXT("t"), Steps, R, Issues));
        TestTrue(TEXT("指令：查投射物數量"), HasOps(Steps, { EOpCode::QueryProjectileCount }));
    }
    {   // 實體面向
        FEngraveExpr E; const int32 S = E.Add(Nm(TEXT("self_entity")));
        const int32 F = E.Add(Nm(TEXT("entity_facing"))); E.SetChild(F, Nm(TEXT("entity")), S);
        E.Root = E.Add(Nm(TEXT("comp"))); E.SetChild(E.Root, Nm(TEXT("v")), F); E.SetText(E.Root, Nm(TEXT("axis")), Nm(TEXT("x")));
        TArray<FInstruction> Steps; FNumRef R;
        TestTrue(TEXT("面向：降階成功"), FEngraveLowering::LowerNumber(E, TEXT("t"), Steps, R, Issues));
        TestTrue(TEXT("指令：自己、面向、取分量"), HasOps(Steps, { EOpCode::EntitySelf, EOpCode::VecFacingFromEntityVar, EOpCode::VecGetComp }));
    }
    {   // 座標分量：y
        FEngraveExpr E; const int32 V = Coord(E, 1, 2, 3);
        E.Root = E.Add(Nm(TEXT("comp"))); E.SetChild(E.Root, Nm(TEXT("v")), V); E.SetText(E.Root, Nm(TEXT("axis")), Nm(TEXT("y")));
        TArray<FInstruction> Steps; FNumRef R;
        TestTrue(TEXT("座標分量：降階成功"), FEngraveLowering::LowerNumber(E, TEXT("t"), Steps, R, Issues));
        TestTrue(TEXT("指令：組座標、取分量"), HasOps(Steps, { EOpCode::VecMake, EOpCode::VecGetComp }));
        if (Steps.Num() == 2)
        {
            const FVecUnopArgs* G = Steps[1].Payload.GetPtr<FVecUnopArgs>();
            TestTrue(TEXT("分量是 y"), G && G->Component == Nm(TEXT("y")));
        }
    }
    {   // 瞬移目的地＝座標×2：VecMake、VecScale、MoveSelfTo
        FEngraveExpr E; const int32 V = Coord(E, 1, 2, 3); const int32 Two = Math(E, V, TEXT("*"), INDEX_NONE);
        E.SetNumber(Two, Nm(TEXT("b")), 2.f);
        E.Root = E.Add(Nm(TEXT("teleport_to"))); E.SetChild(E.Root, Nm(TEXT("dest")), Two);
        TArray<FInstruction> Steps;
        TestTrue(TEXT("座標×數值：降階成功"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
        TestTrue(TEXT("指令：組座標、縮放、瞬移"), HasOps(Steps, { EOpCode::VecMake, EOpCode::VecScale, EOpCode::MoveSelfTo }));
        if (Steps.Num() == 3)
        {
            const FVecScaleArgs* S = Steps[1].Payload.GetPtr<FVecScaleArgs>();
            TestTrue(TEXT("縮放倍數是字面 2"), S && S->Scalar.Var.IsNone() && S->Scalar.Val == 2.f);
        }
    }
    {   // 座標÷數值：先算 1/n 再縮放
        FEngraveExpr E; const int32 V = Coord(E, 1, 2, 3); const int32 Half = Math(E, V, TEXT("/"), INDEX_NONE);
        E.SetNumber(Half, Nm(TEXT("b")), 2.f);
        E.Root = E.Add(Nm(TEXT("teleport_to"))); E.SetChild(E.Root, Nm(TEXT("dest")), Half);
        TArray<FInstruction> Steps;
        TestTrue(TEXT("座標÷數值：降階成功"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
        TestTrue(TEXT("指令：組座標、取倒數、縮放、瞬移"), HasOps(Steps, { EOpCode::VecMake, EOpCode::MathOp, EOpCode::VecScale, EOpCode::MoveSelfTo }));
    }
    {   // 實體當座標：最近敵人 → 取位置
        FEngraveExpr E; const int32 Near = E.Add(Nm(TEXT("nearest_enemy")));
        E.Root = E.Add(Nm(TEXT("teleport_to"))); E.SetChild(E.Root, Nm(TEXT("dest")), Near);
        TArray<FInstruction> Steps;
        TestTrue(TEXT("實體當座標：降階成功"), FEngraveLowering::LowerAction(E, TEXT("t"), Steps, Issues));
        TestTrue(TEXT("指令：取最近、取位置、瞬移"), HasOps(Steps, { EOpCode::EntityNearest, EOpCode::VecFromEntityVar, EOpCode::MoveSelfTo }));
    }
    {   // 座標比較 ==：相減、取長度、與 0 比較
        FEngraveExpr E; const int32 A = Coord(E, 1, 2, 3), B = Coord(E, 1, 2, 3);
        E.Root = E.Add(Nm(TEXT("cmp"))); E.SetChild(E.Root, Nm(TEXT("left")), A); E.SetChild(E.Root, Nm(TEXT("right")), B);
        E.SetText(E.Root, Nm(TEXT("op")), Nm(TEXT("==")));
        FCondExpr Out;
        TestTrue(TEXT("座標比較：降階成功"), FEngraveLowering::LowerCondition(E, TEXT("t"), Out, Issues));
        if (Out.Nodes.Num() == 1)
        {
            TestTrue(TEXT("長度與 0 比較"), Out.Nodes[0].Leaf.Op == Nm(TEXT("==")) && Out.Nodes[0].Leaf.Right.Val == 0.f);
            TestTrue(TEXT("指令：組座標×2、相減、取長度"), HasOps(Out.Nodes[0].PreCode, { EOpCode::VecMake, EOpCode::VecMake, EOpCode::VecSub, EOpCode::VecLength }));
        }
        else AddError(TEXT("座標比較：應該只有 1 個節點"));
    }
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
