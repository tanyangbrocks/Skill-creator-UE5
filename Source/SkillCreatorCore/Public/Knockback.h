#pragma once
#include "CoreMinimal.h"

// 擊退（設定：docs/設定-擊退.md；2026-12-24）
// 每個擊退來源只給一個「擊退力 P（格）」＝對質量 70、沒有抗擊退的實體會被推開幾格。
//   單體：D = clamp( P × (70 ÷ 質量) × (1 − 抗擊退) , P÷4 , 2P )
//   群體：對範圍內每個目標，P_i = P × 衰減_i；衰減 = 1 − 距離÷半徑（距離 ≥ 半徑則 0）
//   歷時：T = clamp(0.15 + 0.02 × D, 0.15, 0.6) 秒，先快後慢（ease-out）；D < 1 格不觸發
//   上揚：爆炸類來源再加垂直位移 UpwardCoef × D（風、普通攻擊不上揚）
// 純邏輯、無 UObject；距離一律用「格」。
namespace Knockback
{
    constexpr float ReferenceMass     = 70.f;   // 人型預設質量（FCharacterStats::Mass）
    constexpr float MinDistanceTiles  = 1.f;    // 小於這個距離不觸發擊退
    constexpr float WindForceLevel    = 8.f;    // 風元素命中的擊退力 P（格）

    inline float Distance(float ForceLevel, float Mass, float Resistance)
    {
        if (ForceLevel <= 0.f) return 0.f;
        const float R = FMath::Clamp(Resistance, 0.f, 1.f);
        if (R >= 1.f) return 0.f;                      // 抗擊退 1 ＝ 免疫
        const float M = FMath::Max(Mass, 1.f);
        const float D = ForceLevel * (ReferenceMass / M) * (1.f - R);
        return FMath::Clamp(D, ForceLevel * 0.25f, ForceLevel * 2.f);
    }

    inline float Duration(float DistanceTiles)
    {
        return FMath::Clamp(0.15f + 0.02f * DistanceTiles, 0.15f, 0.6f);
    }

    // 群體擊退的距離衰減：1 − 距離÷半徑；半徑 ≤ 0 視為單體（不衰減）
    inline float Falloff(float DistanceTiles, float RadiusTiles)
    {
        if (RadiusTiles <= 0.f) return 1.f;
        if (DistanceTiles >= RadiusTiles) return 0.f;
        return 1.f - FMath::Max(0.f, DistanceTiles) / RadiusTiles;
    }

    // ease-out 進度：x（0～1，已過時間 ÷ 歷時）→ 已走距離比例；1 − (1 − x)²
    inline float Progress(float X)
    {
        const float C = FMath::Clamp(X, 0.f, 1.f);
        return 1.f - (1.f - C) * (1.f - C);
    }

    // 該時刻的瞬時速度（格/秒）：對 D × Progress(t÷T) 微分 ＝ D × 2 × (1 − x) ÷ T
    inline float SpeedTilesPerSec(float DistanceTiles, float DurationSec, float ElapsedSec)
    {
        if (DurationSec <= 0.f) return 0.f;
        const float X = FMath::Clamp(ElapsedSec / DurationSec, 0.f, 1.f);
        return DistanceTiles * 2.f * (1.f - X) / DurationSec;
    }
}

// 擊退規格（由來源填寫，交給 FCombatResolver::ApplyKnockback）
struct FKnockbackSpec
{
    FVector2D Dir = FVector2D(1.0, 0.0);   // 水平方向（格座標 X、Z）；不必是單位向量
    float     ForceLevel  = 0.f;           // 擊退力 P（格）
    float     UpwardCoef  = 0.f;           // 上揚係數（爆炸類 0.25，其餘 0）
};
