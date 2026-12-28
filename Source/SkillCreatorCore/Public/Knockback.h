#pragma once
#include "CoreMinimal.h"
#include "WorldScale.h"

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
    constexpr float MinDistanceTiles  = WorldScale::Units(1.f);    // 小於 1 遊戲單位不觸發擊退
    constexpr float WindForceLevel    = WorldScale::Units(8.f);    // 風元素命中的擊退力 P＝8 遊戲單位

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
        return FMath::Clamp(0.15f + 0.02f * (DistanceTiles / WorldScale::GrainCurrent), 0.15f, 0.6f);   // 公式的距離單位是遊戲單位
    }

    // ── 預設擊退力（2026-12-25；【我補的，數值待確認】；P 單位＝格，對質量 70、抗擊退 0 的實體）──
    constexpr float ExplosionSmallP   = WorldScale::Units(6.f);    // 小爆炸
    constexpr float ExplosionLargeP   = WorldScale::Units(16.f);   // 大爆炸
    constexpr float ExplosionHugeP    = WorldScale::Units(40.f);   // 超大爆炸
    constexpr float ExplosionUpward   = 0.25f;  // 爆炸上揚係數
    constexpr float TechniqueP        = WorldScale::Units(4.f);    // 戰技（劍、拳、盾、斬、範圍、鎖鏈）
    constexpr float TechniqueShieldP  = WorldScale::Units(6.f);    // 盾牌戰技（推擠感較強）
    constexpr float LightAttackP      = 0.f;    // 普通攻擊：不擊退
    constexpr float HeavyAttackP      = WorldScale::Units(5.f);    // 重攻擊
    constexpr float ChargedMinP       = WorldScale::Units(3.f);    // 蓄力攻擊（蓄力比例 0）
    constexpr float ChargedMaxP       = WorldScale::Units(12.f);   // 蓄力攻擊（蓄力滿）
    inline float ChargedAttackP(float ChargeRatio)
    {
        return FMath::Lerp(ChargedMinP, ChargedMaxP, FMath::Clamp(ChargeRatio, 0.f, 1.f));
    }
    // 以爆炸半徑（輸入是 tile）分級：≤ 8 遊戲單位小、≤ 24 單位大、其餘超大
    inline float ExplosionPByRadius(float RadiusTiles)
    {
        return RadiusTiles <= WorldScale::Units(8.f) ? ExplosionSmallP : (RadiusTiles <= WorldScale::Units(24.f) ? ExplosionLargeP : ExplosionHugeP);
    }

    // 反推：想讓實體以初速 V0（格/秒）飛出 → 需要的位移距離 D（格）。
    // 由 speed(0) = 2D÷T、T = 0.15 + 0.02D → D = 0.15·V0 ÷ (2 − 0.02·V0)；V0 ≥ 75 時歷時已封頂 0.6 秒，D = 0.3·V0。
    // 公式的單位是遊戲單位與遊戲單位/秒；輸入輸出仍是 tile，內部換算
    inline float DistanceForInitialSpeed(float V0Tiles)
    {
        if (V0Tiles <= 0.f) return 0.f;
        const float G  = static_cast<float>(WorldScale::GrainCurrent);
        const float V0 = V0Tiles / G;
        const float D  = (V0 >= 75.f) ? 0.3f * V0 : 0.15f * V0 / (2.f - 0.02f * V0);
        return D * G;
    }

    // 動量傳遞（2026-12-25）：完全非彈性碰撞後的共同速度（沿碰撞法線，格/秒，有號）
    inline float CommonVelocity(float MassA, float VA, float MassB, float VB)
    {
        const float Mt = MassA + MassB;
        return Mt > 0.f ? (MassA * VA + MassB * VB) / Mt : 0.f;
    }
    constexpr float MinTransferSpeed = WorldScale::Units(8.f);     // 傳到的速度小於這個（格/秒）不觸發位移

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
    bool      bInterruptsCasting = false;  // 會不會打斷對方施放中的技能（2026-12-28：只有蓄力攻擊會；重攻擊與一般擊退不會）
};
