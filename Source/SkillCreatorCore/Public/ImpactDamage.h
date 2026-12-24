#pragma once
#include "CoreMinimal.h"

// 撞擊傷害（設定：docs/設定-擊退.md §六；2026-12-24 你同意沿用動能、數值先用暫代值）
//
// 墜落、被擊退撞牆／撞實體、投擲物撞擊共用同一個量：撞擊動能 E = ½ × 質量 × v_n²
//   v_n＝垂直於碰撞面的速度分量，單位「格/秒」（距離統一用格）
//   質量＝FCharacterStats::Mass（人型預設 70）
// 傷害 = max(0, K × (E − E_安全))。真實傷害（不吃防禦與抗性）。
//
// 遊戲內的重力：角色移動元件的有效重力 = 980 cm/s² × (TileSizeCm ÷ 30)，換成「格/s²」＝ 980 ÷ 30 ≈ 32.67 格/s²（與 Grain 無關，
// 再乘 GlobalGravityScale）。玩家高 32 格、跳躍高 3 格。
//
// ⚠️ 下面兩個常數是【暫代值，待確認】，依「墜落 48 格（1.5 個玩家身高）以內不扣血、240 格（7.5 個玩家身高）約扣 100 點」反推
//   （質量 70、g ＝ 32.67 格/s²；落下 h 格時 E ＝ 質量 × g × h）：
//     E_安全 ＝ 70 × 32.67 × 48 ≈ 1.1e5
//     K      ＝ 100 ÷ (70 × 32.67 × 240 − E_安全) ≈ 2.3e-4
//   參考落點：80 格 ≈ 17 點、160 格 ≈ 59 點、240 格 ≈ 101 點（玩家 100 血）。
namespace ImpactDamage
{
    inline constexpr float DamageCoefficient = 2.3e-4f;   // K（暫代）
    inline constexpr float SafeEnergy        = 1.1e5f;    // E_安全（暫代）

    // 撞擊動能（速度單位：格/秒；取絕對值，方向無關）
    inline float KineticEnergy(float Mass, float NormalSpeedTilesPerSec)
    {
        const float M = FMath::Max(0.f, Mass);
        return 0.5f * M * NormalSpeedTilesPerSec * NormalSpeedTilesPerSec;
    }

    // 撞擊傷害（真實傷害）
    inline float Damage(float Mass, float NormalSpeedTilesPerSec)
    {
        return FMath::Max(0.f, DamageCoefficient * (KineticEnergy(Mass, NormalSpeedTilesPerSec) - SafeEnergy));
    }

    // 由「厘米/秒」換成「格/秒」（引擎速度是 cm/s；TileSizeCm＝每格公分數）
    inline float CmPerSecToTilesPerSec(float CmPerSec, float TileSizeCm)
    {
        return TileSizeCm > 0.f ? CmPerSec / TileSizeCm : 0.f;
    }

    // 自由落下 h 格的落地速度：v = √(2 × g × h)；g 單位 格/s²（含 GlobalGravityScale）
    inline float FallSpeedFromHeight(float HeightTiles, float GravityTilesPerSec2)
    {
        return FMath::Sqrt(FMath::Max(0.f, 2.f * GravityTilesPerSec2 * HeightTiles));
    }
}
