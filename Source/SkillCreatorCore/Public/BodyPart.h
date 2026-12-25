#pragma once
#include "CoreMinimal.h"

// 身體部位與命中點換算（2026-12-26；設定：docs/設定-身體部位.md）
// 純函數、純標頭，沒有 UObject：之後傷害管線、投射物、近戰各自傳「命中點」進來就能得到部位。
//
// ── 單位與座標（重要）──
//  部位範圍用「身體方盒的比例」表示，不是 tile，也不是公尺：
//    X：-0.5～+0.5＝身體寬度的左～右（以角色面向的「右手邊」為正；左右是相對面向，不是世界座標）
//    Y：0～1＝腳底到頭頂（蹲下、滑鏟時身體高度變矮，部位跟著縮放，比例不變）
//  所以任何 Grain、任何身體尺寸都適用；真正的位置在 ProjectHit() 由「格」（連續座標）換成比例。
//  不要用 tile 判：頭只有 0.3 格高，Grain 6 時只有約 2 個 tile。
//
// ── 規則（docs/設定-身體部位.md §二～§四）──
//  命中點：落在哪個部位的範圍內就是哪個部位；落在交界取「較外層」（頭、臂、腿優先於軀幹）。
//  範圍攻擊（已定）：重疊到軀幹＝全身被打中，算軀幹；只重疊到頭算頭；只重疊到四肢算四肢；
//    沒碰軀幹但同時碰頭與四肢（我補的，待確認）取傷害倍率最高的部位（頭）。
//
// ⚠ 部位用 FName Id，不用列舉：每種生物各有自己的部位表（四足獸、鳥、史萊姆…），之後放資料。
//   人型預設表只是「預設」；範圍與倍率是我補的草案，待使用者確認。

namespace BodyPartId
{
    static const FName Head  = TEXT("Head");
    static const FName Torso = TEXT("Torso");
    static const FName ArmL  = TEXT("ArmL");
    static const FName ArmR  = TEXT("ArmR");
    static const FName LegL  = TEXT("LegL");
    static const FName LegR  = TEXT("LegR");
}

// 部位所屬類別（範圍攻擊與傷殘規則用）：頭、軀幹、四肢
enum class EBodyPartGroup : uint8 { Head, Torso, Limb };

struct FBodyPartDef
{
    FName          Id;
    EBodyPartGroup Group      = EBodyPartGroup::Torso;
    // 範圍（身體方盒比例）：X0～X1 ∈ [-0.5, 0.5]、Y0～Y1 ∈ [0, 1]（Y 由腳底往上）
    float          X0 = -0.5f, X1 = 0.5f, Y0 = 0.f, Y1 = 1.f;
    float          DamageMult = 1.f;   // 傷害倍率（物理與元素攻擊傷害；真實傷害不分部位）【我補的，待確認】
    int32          Priority   = 1;     // 交界時數字大的優先（軀幹 0＝最內層，其餘 1）
    // 傷殘（暫時重傷，docs/設定-身體部位.md §八）：單次傷害 ≥ 最大生命的這個比例就算重傷；InjuryStatusId＝重傷時套用的狀態 Id（None＝不會重傷）
    float          InjuryHitRatio = 0.25f;
    FName          InjuryStatusId = NAME_None;

    bool Contains(float X, float Y) const { return X >= X0 && X <= X1 && Y >= Y0 && Y <= Y1; }
    bool Overlaps(float AX0, float AX1, float AY0, float AY1) const { return AX0 <= X1 && AX1 >= X0 && AY0 <= Y1 && AY1 >= Y0; }
};

struct FBodyPartTable
{
    TArray<FBodyPartDef> Parts;

    const FBodyPartDef* Find(FName Id) const
    {
        for (const FBodyPartDef& P : Parts) if (P.Id == Id) return &P;
        return nullptr;
    }

    // 命中點（身體方盒比例）→ 部位；不在身體內回 nullptr。交界取 Priority 較大者（較外層）；同優先取倍率高者。
    const FBodyPartDef* FindByPoint(float X, float Y) const
    {
        const FBodyPartDef* Best = nullptr;
        for (const FBodyPartDef& P : Parts)
        {
            if (!P.Contains(X, Y)) continue;
            if (!Best || P.Priority > Best->Priority || (P.Priority == Best->Priority && P.DamageMult > Best->DamageMult)) Best = &P;
        }
        return Best;
    }

    // 一個矩形範圍（身體方盒比例）重疊到的所有部位
    TArray<const FBodyPartDef*> Overlapped(float AX0, float AX1, float AY0, float AY1) const
    {
        TArray<const FBodyPartDef*> Out;
        for (const FBodyPartDef& P : Parts) if (P.Overlaps(AX0, AX1, AY0, AY1)) Out.Add(&P);
        return Out;
    }

    // 範圍攻擊的部位判定（已定規則）：
    //  重疊到軀幹 → 軀幹；否則只重疊到頭 → 頭；只重疊到四肢 → 四肢（回傳重疊到的四肢裡倍率最高、同倍率取第一個）；
    //  沒碰軀幹但同時碰頭與四肢 → 倍率最高的部位（通常是頭）。什麼都沒重疊回 nullptr。
    const FBodyPartDef* ResolveArea(float AX0, float AX1, float AY0, float AY1) const
    {
        const TArray<const FBodyPartDef*> Hit = Overlapped(AX0, AX1, AY0, AY1);
        const FBodyPartDef* Best = nullptr;
        for (const FBodyPartDef* P : Hit)
        {
            if (P->Group == EBodyPartGroup::Torso) return P;
            if (!Best || P->DamageMult > Best->DamageMult) Best = P;
        }
        return Best;
    }
};

namespace BodyParts
{
    // 人型預設表（身高 2 格、寬 1 格；範圍與倍率是我補的草案）
    //   腿 0～0.45（0～0.9 格）、軀幹 0.45～0.85（0.9～1.7 格）、頭 0.85～1.0（1.7～2.0 格）
    //   臂：與軀幹同高、各佔身體寬度 1/4（0.25 格）；軀幹中央 1/2（0.5 格）；腿左右各半
    inline FBodyPartTable Humanoid()
    {
        FBodyPartTable T;
        auto Add = [&T](FName Id, EBodyPartGroup G, float X0, float X1, float Y0, float Y1, float Mult, int32 Pri)
        {
            FBodyPartDef D; D.Id = Id; D.Group = G; D.X0 = X0; D.X1 = X1; D.Y0 = Y0; D.Y1 = Y1; D.DamageMult = Mult; D.Priority = Pri;
            T.Parts.Add(D);
        };
        Add(BodyPartId::Head,  EBodyPartGroup::Head,  -0.5f,  0.5f,  0.85f, 1.00f, 1.5f,  1);
        Add(BodyPartId::Torso, EBodyPartGroup::Torso, -0.25f, 0.25f, 0.45f, 0.85f, 1.0f,  0);
        Add(BodyPartId::ArmL,  EBodyPartGroup::Limb,  -0.5f, -0.25f, 0.45f, 0.85f, 0.75f, 1);
        Add(BodyPartId::ArmR,  EBodyPartGroup::Limb,   0.25f, 0.5f,  0.45f, 0.85f, 0.75f, 1);
        Add(BodyPartId::LegL,  EBodyPartGroup::Limb,  -0.5f,  0.0f,  0.0f,  0.45f, 0.75f, 1);
        Add(BodyPartId::LegR,  EBodyPartGroup::Limb,   0.0f,  0.5f,  0.0f,  0.45f, 0.75f, 1);
        // 重傷（暫時）：頭 20%、其餘 25% 最大生命；狀態 Id 見 AbnormalStatusEffects.h（腦震盪、內傷、手傷、跛行）
        for (FBodyPartDef& D : T.Parts)
        {
            if (D.Id == BodyPartId::Head)       { D.InjuryHitRatio = 0.20f; D.InjuryStatusId = TEXT("Concussion"); }
            else if (D.Id == BodyPartId::Torso) { D.InjuryStatusId = TEXT("InternalInjury"); }
            else if (D.Id == BodyPartId::ArmL || D.Id == BodyPartId::ArmR) { D.InjuryStatusId = TEXT("HandInjury"); }
            else                                { D.InjuryStatusId = TEXT("Limp"); }
        }
        return T;
    }
    // 共用的人型表（唯讀；大多數角色用這份，不必每個實體各存一份）
    inline const FBodyPartTable& HumanoidShared() { static const FBodyPartTable T = Humanoid(); return T; }

    // 世界座標命中點 → 身體方盒比例。全部用「格」（連續座標，隨 Grain 不變）：
    //   FeetXZ／HitXZ：腳底中心與命中點的水平位置（格；遊戲水平面 X、Z）
    //   Facing：角色面向（水平方向，不必單位化；零向量視為朝 +X）
    //   HitHeight：命中點離腳底的高度（格，向上為正）
    //   BodyWidth／BodyHeight：身體方盒寬與高（格；蹲下時 BodyHeight 變小）
    // 左右：以面向的「右手邊」為正。遊戲水平面座標（X, Z）下，面向 (fx,fz) 的右手邊取 (−fz, fx)（俯視、Z 軸朝下的右手系，
    //   若實際角色左右相反，只要把這裡的符號對調，不影響其他規則——電腦端實測確認）。
    // 回傳 false＝命中點在身體方盒外（寬高方向任一超出）。
    // 不檢查範圍的換算（範圍攻擊用：爆心可能在身體外）
    inline bool ProjectHitRaw(const FVector2D& FeetXZ, const FVector2D& HitXZ, const FVector2D& Facing, float HitHeight,
                              float BodyWidth, float BodyHeight, float& OutX, float& OutY)
    {
        if (BodyWidth <= KINDA_SMALL_NUMBER || BodyHeight <= KINDA_SMALL_NUMBER) return false;
        FVector2D F = Facing.IsNearlyZero() ? FVector2D(1.0, 0.0) : Facing.GetSafeNormal();
        const FVector2D Right(-F.Y, F.X);
        const FVector2D D = HitXZ - FeetXZ;
        OutX = static_cast<float>(FVector2D::DotProduct(D, Right)) / BodyWidth;
        OutY = HitHeight / BodyHeight;
        return true;
    }
    inline bool ProjectHit(const FVector2D& FeetXZ, const FVector2D& HitXZ, const FVector2D& Facing, float HitHeight,
                           float BodyWidth, float BodyHeight, float& OutX, float& OutY)
    {
        if (!ProjectHitRaw(FeetXZ, HitXZ, Facing, HitHeight, BodyWidth, BodyHeight, OutX, OutY)) return false;
        return OutX >= -0.5f && OutX <= 0.5f && OutY >= 0.f && OutY <= 1.f;
    }
}
