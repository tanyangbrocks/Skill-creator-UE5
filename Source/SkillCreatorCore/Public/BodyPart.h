#pragma once
#include "CoreMinimal.h"

// 身體部位與命中點換算（2026-12-26；設定：docs/設定-身體部位.md）
// 純函數、純標頭，沒有 UObject：傷害管線、投射物、近戰各自傳「命中點」進來就能得到部位。
//
// ── 做法 A（你 2026-12-26 決定）：每個「姿勢」各有一張部位表，部位方盒直接用「格」寫，不靠身高比例 ──
//  座標（單位：格＝遊戲單位，連續座標，隨 Grain 不變；不要用 tile，頭只有 0.3 格高）：
//    X：相對腳底中心的左右位置，以角色面向的「右手邊」為正（左右是相對面向，不是世界座標）
//    Y：離腳底的高度（向上為正）
//  姿勢（站、蹲…）各自一張表：蹲下時各部位的方盒就是蹲下那張表寫的，不是站立表縮放而來。
//  目前人型只有「站」與「蹲」兩張；滑鏟、翻滾、飛行、倒地先沿用站立（待補，見文件 §十）。
//
// ── 規則（docs/設定-身體部位.md §二～§四）──
//  命中點：落在哪個部位的方盒內就是哪個部位；落在交界取「較外層」（頭、臂、腿優先於軀幹）；
//    在身體外就夾進身體範圍（取最近的部位）。
//  範圍攻擊（已定）：重疊到軀幹＝全身被打中，算軀幹；只重疊到頭算頭；只重疊到四肢算四肢；
//    沒碰軀幹但同時碰頭與四肢（我補的，待確認）取傷害倍率最高的部位（頭）。
//
// ⚠ 部位用 FName Id，不用列舉：每種生物各有自己的部位表（四足獸、鳥、史萊姆…），之後放資料。
//   人型預設表只是「預設」；範圍與倍率是我補的草案，待使用者確認。
//   待辦（B）：真正的「每個部位一個碰撞盒、跟著骨架與動畫走」（像 Minecraft 的終界龍：頭、頸、身、翼各自是獨立的命中盒）
//   需要骨架與 Physics Asset，見文件 §十。

namespace BodyPartId
{
    static const FName Head  = TEXT("Head");
    static const FName Torso = TEXT("Torso");
    static const FName ArmL  = TEXT("ArmL");
    static const FName ArmR  = TEXT("ArmR");
    static const FName LegL  = TEXT("LegL");
    static const FName LegR  = TEXT("LegR");
}

// 姿勢 Id（FName，之後可擴充：滑鏟 Slide、翻滾 Roll、飛行 Fly、倒地 Down…）
namespace BodyPostureId
{
    static const FName Stand  = TEXT("Stand");
    static const FName Crouch = TEXT("Crouch");
}

// 部位所屬類別（範圍攻擊與傷殘規則用）：頭、軀幹、四肢
enum class EBodyPartGroup : uint8 { Head, Torso, Limb };

struct FBodyPartDef
{
    FName          Id;
    EBodyPartGroup Group      = EBodyPartGroup::Torso;
    // 方盒（格；相對腳底中心；X 右為正、Y 離腳底向上）
    float          X0 = -0.5f, X1 = 0.5f, Y0 = 0.f, Y1 = 2.f;
    float          DamageMult = 1.f;   // 傷害倍率（物理、能量、元素攻擊傷害；真實傷害不分部位）【我補的，待確認】
    int32          Priority   = 1;     // 交界時數字大的優先（軀幹 0＝最內層，其餘 1）
    // 傷殘（暫時重傷，docs/設定-身體部位.md §八）：單次傷害 ≥ 最大生命的這個比例就算重傷；InjuryStatusId＝重傷時套用的狀態 Id（None＝不會重傷）
    float          InjuryHitRatio = 0.25f;
    FName          InjuryStatusId = NAME_None;

    bool Contains(float X, float Y) const { return X >= X0 && X <= X1 && Y >= Y0 && Y <= Y1; }
    bool Overlaps(float AX0, float AX1, float AY0, float AY1) const { return AX0 <= X1 && AX1 >= X0 && AY0 <= Y1 && AY1 >= Y0; }
};

// 一個姿勢的部位表
struct FBodyPartTable
{
    TArray<FBodyPartDef> Parts;
    float WidthUnits  = 1.f;   // 這個姿勢的身體方盒寬（格）：X 在 ±Width/2 內
    float HeightUnits = 2.f;   // 這個姿勢的身體高度（格）：Y 在 0～Height 內

    const FBodyPartDef* Find(FName Id) const
    {
        for (const FBodyPartDef& P : Parts) if (P.Id == Id) return &P;
        return nullptr;
    }

    // 命中點（格）→ 部位；交界取 Priority 較大者（較外層），同優先取倍率高者。不在任何部位內回 nullptr。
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

    // 身體外的點先夾進身體範圍再找部位（投射物命中時的 tile 與身體方盒邊緣有出入時用）
    const FBodyPartDef* FindByPointClamped(float X, float Y) const
    {
        const float HW = WidthUnits * 0.5f;
        return FindByPoint(X < -HW ? -HW : (X > HW ? HW : X), Y < 0.f ? 0.f : (Y > HeightUnits ? HeightUnits : Y));
    }

    // 一個矩形範圍（格）重疊到的所有部位
    TArray<const FBodyPartDef*> Overlapped(float AX0, float AX1, float AY0, float AY1) const
    {
        TArray<const FBodyPartDef*> Out;
        for (const FBodyPartDef& P : Parts) if (P.Overlaps(AX0, AX1, AY0, AY1)) Out.Add(&P);
        return Out;
    }

    // 範圍攻擊的部位判定（已定規則）：
    //  重疊到軀幹 → 軀幹；否則只重疊到頭 → 頭；只重疊到四肢 → 四肢（重疊到的四肢裡倍率最高、同倍率取第一個）；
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

// 一種生物的所有姿勢表（第一張＝預設姿勢，找不到姿勢時用它）
struct FBodyPartSet
{
    struct FPosture { FName Id; FBodyPartTable Table; };
    TArray<FPosture> Postures;

    const FBodyPartTable& Get(FName PostureId) const
    {
        for (const FPosture& P : Postures) if (P.Id == PostureId) return P.Table;
        static const FBodyPartTable Empty;
        return Postures.Num() > 0 ? Postures[0].Table : Empty;
    }
};

namespace BodyParts
{
    // 人型預設（身高 2 格、寬 1 格；範圍與倍率是我補的草案）
    //   站：腿 0～0.9、軀幹與臂 0.9～1.7、頭 1.7～2.0；臂各 0.25 格寬、軀幹中央 0.5 格、腿左右各 0.5 格
    //   蹲（你 2026-12-26 說用我的草案）：身高 1.2；腿 0～0.45、軀幹與臂 0.45～0.9、頭 0.9～1.2；左右尺寸同站立
    inline FBodyPartTable MakeHumanoidTable(float LegTop, float TorsoTop, float HeadTop)
    {
        FBodyPartTable T;
        T.WidthUnits = 1.f; T.HeightUnits = HeadTop;
        auto Add = [&T](FName Id, EBodyPartGroup G, float X0, float X1, float Y0, float Y1, float Mult, int32 Pri)
        {
            FBodyPartDef D; D.Id = Id; D.Group = G; D.X0 = X0; D.X1 = X1; D.Y0 = Y0; D.Y1 = Y1; D.DamageMult = Mult; D.Priority = Pri;
            T.Parts.Add(D);
        };
        Add(BodyPartId::Head,  EBodyPartGroup::Head,  -0.5f,  0.5f,  TorsoTop, HeadTop,  1.5f,  1);
        Add(BodyPartId::Torso, EBodyPartGroup::Torso, -0.25f, 0.25f, LegTop,   TorsoTop, 1.0f,  0);
        Add(BodyPartId::ArmL,  EBodyPartGroup::Limb,  -0.5f, -0.25f, LegTop,   TorsoTop, 0.75f, 1);
        Add(BodyPartId::ArmR,  EBodyPartGroup::Limb,   0.25f, 0.5f,  LegTop,   TorsoTop, 0.75f, 1);
        Add(BodyPartId::LegL,  EBodyPartGroup::Limb,  -0.5f,  0.0f,  0.0f,     LegTop,   0.75f, 1);
        Add(BodyPartId::LegR,  EBodyPartGroup::Limb,   0.0f,  0.5f,  0.0f,     LegTop,   0.75f, 1);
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
    inline FBodyPartSet Humanoid()
    {
        FBodyPartSet S;
        S.Postures.Add(FBodyPartSet::FPosture{ BodyPostureId::Stand,  MakeHumanoidTable(0.9f,  1.7f, 2.0f) });
        S.Postures.Add(FBodyPartSet::FPosture{ BodyPostureId::Crouch, MakeHumanoidTable(0.45f, 0.9f, 1.2f) });
        return S;
    }
    // 依體型縮放一組姿勢表（X 乘 SX、Y 乘 SY）：敵人身體比人小（一般敵人 1 格見方、重型 2×2 格）時，拿人型表縮出自己的表。
    inline FBodyPartSet Scaled(const FBodyPartSet& Src, float SX, float SY)
    {
        FBodyPartSet Out = Src;
        for (FBodyPartSet::FPosture& P : Out.Postures)
        {
            P.Table.WidthUnits *= SX; P.Table.HeightUnits *= SY;
            for (FBodyPartDef& D : P.Table.Parts) { D.X0 *= SX; D.X1 *= SX; D.Y0 *= SY; D.Y1 *= SY; }
        }
        return Out;
    }
    // 共用的人型表（唯讀；大多數角色用這份，不必每個實體各存一份）
    inline const FBodyPartSet& HumanoidShared() { static const FBodyPartSet S = Humanoid(); return S; }

    // 世界座標命中點 → 身體局部座標（格，不檢查範圍）。全部用「格」：
    //   FeetXZ／HitXZ：腳底中心與命中點的水平位置（格；遊戲水平面 X、Z）
    //   Facing：角色面向（水平方向，不必單位化；零向量視為朝 +X）
    //   HitHeight：命中點離腳底的高度（格，向上為正）
    // 左右：以面向的「右手邊」為正。遊戲水平面座標（X, Z）下，面向 (fx,fz) 的右手邊取 (−fz, fx)
    //   （若實際角色左右相反，只要把這裡的符號對調，不影響其他規則——電腦端實測確認）。
    inline void ProjectHitUnits(const FVector2D& FeetXZ, const FVector2D& HitXZ, const FVector2D& Facing, float HitHeight,
                                float& OutX, float& OutY)
    {
        const FVector2D F = Facing.IsNearlyZero() ? FVector2D(1.0, 0.0) : Facing.GetSafeNormal();
        const FVector2D Right(-F.Y, F.X);
        const FVector2D D = HitXZ - FeetXZ;
        OutX = static_cast<float>(FVector2D::DotProduct(D, Right));
        OutY = HitHeight;
    }
}
