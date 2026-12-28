#pragma once
#include "CoreMinimal.h"
#include "ElementType.h"
#include "UObject/WeakObjectPtrTemplates.h"
class AActor;

// 攻擊者資訊（2026-12-24；傷害管線簽章新增的尾端選用參數）
// 由 FCombatResolver::MakeAttackerInfo 從攻擊者實體填入；沒有攻擊者實體的傷害（環境火、持續傷害 DoT 等）傳 nullptr，
// 此時克制只用「這次傷害帶的元素」、也沒有攻擊力懲罰。
//   AttackPenalty：攻擊者身上狀態的攻擊力懲罰（虛弱、恐懼…），0～1，傷害乘上 (1 - AttackPenalty)
//   Elements     ：攻擊者實體目前的元素集合（天生元素＋有效附著），併入元素克制的攻方元素
// 命中位置（2026-12-26；docs/設定-身體部位.md）：傷害管線用它判定命中身體的哪個部位。
// 座標用 tile 空間的浮點座標（X、Z 水平，Y 向下增大；整數 tile 的中心＝整數＋0.5）。部位判定只用比例，單位是 tile 或格都不影響。
//   Point：單點（投射物碰撞點、近戰命中點）；Area：球形範圍（爆炸、領域；半徑 RadiusTiles）。None＝沒有位置資訊，不分部位（整個身體）。
struct FDamageHitLocation
{
    enum class EKind : uint8 { None, Point, Area };
    EKind   Kind        = EKind::None;
    FVector Center      = FVector::ZeroVector;
    float   RadiusTiles = 0.f;

    static FDamageHitLocation AtPoint(const FVector& P) { FDamageHitLocation H; H.Kind = EKind::Point; H.Center = P; return H; }
    static FDamageHitLocation InArea(const FVector& C, float RadiusTiles) { FDamageHitLocation H; H.Kind = EKind::Area; H.Center = C; H.RadiusTiles = RadiusTiles; return H; }
    bool IsValid() const { return Kind != EKind::None; }
};

// 技能刻印帶來的傷害修正（2026-12-27；docs/設定-傷害刻印.md）：由 USpellCaster 讀刻印填入，傷害管線只認數值，不認刻印編號。
//   CritRateBonus  ：暴擊機率加成（0～1，直接加在攻擊者暴擊率上；仍會被目標抗暴抵銷）
//   IgnorePhysDef  ：無視物理防禦的比例（0～1）；只作用在物理傷害路徑，防禦（含裝備）乘上 (1 - 比例)，物理減傷不變
//   IgnoreEnergyDef：無視能量防禦的比例（0～1）；作用在能量傷害與元素傷害的「能量防禦」（含 MP 類型專屬防禦），減傷不變
//   IgnoreRes      ：無視抗性的比例（0～1），鍵＝元素或法則 Id（小寫，如 fire、time）；元素傷害的元素抗性乘上 (1 - 比例)
struct FSpellDamageMods
{
    float CritRateBonus   = 0.f;
    float IgnorePhysDef   = 0.f;
    float IgnoreEnergyDef = 0.f;
    TMap<FName, float> IgnoreRes;

    float GetIgnoreRes(FName Id) const { const float* V = IgnoreRes.Find(Id); return V ? FMath::Clamp(*V, 0.f, 1.f) : 0.f; }
    bool  IsEmpty() const { return CritRateBonus <= 0.f && IgnorePhysDef <= 0.f && IgnoreEnergyDef <= 0.f && IgnoreRes.Num() == 0; }
};

struct FAttackerInfo
{
    FSpellDamageMods Mods;           // 技能刻印的傷害修正；預設空＝不影響
    float AttackPenalty = 0.f;
    float HitRatePenalty = 0.f;      // 命中率懲罰（沙塵）；只影響物理傷害的命中判定
    TArray<ESkillElementType> Elements;
    FDamageHitLocation Hit;                // 命中位置（選用）；沒有＝不分部位
    TWeakObjectPtr<AActor> SourceActor;    // 攻擊者（反傷、吸血用；沒有＝不知道是誰）
};
