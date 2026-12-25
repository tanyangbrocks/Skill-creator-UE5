#pragma once
#include "CoreMinimal.h"
#include "Knockback.h"

// 現象（Phenomenon）的純數值（設定：docs/設定-現象.md、docs/plan-phenomenon.md；2026-12-25 起程式有最小實作）
// 單位：距離＝格、時間＝秒。以下數值【我補的，待確認】。
namespace Phenomenon
{
    // ── 爆炸分級（小／大／超大）──
    enum class EExplosionTier : uint8 { Small = 0, Large = 1, Huge = 2 };

    inline float ExplosionRadiusTiles(EExplosionTier T)
    {
        return T == EExplosionTier::Small ? 6.f : (T == EExplosionTier::Large ? 16.f : 40.f);
    }
    // 中心傷害（對質量不論；之後依抗爆減傷）；實際傷害＝中心傷害 × 距離衰減
    inline float ExplosionCenterDamage(EExplosionTier T)
    {
        return T == EExplosionTier::Small ? 30.f : (T == EExplosionTier::Large ? 80.f : 200.f);
    }
    inline float ExplosionKnockbackP(EExplosionTier T)
    {
        return T == EExplosionTier::Small ? Knockback::ExplosionSmallP
             : (T == EExplosionTier::Large ? Knockback::ExplosionLargeP : Knockback::ExplosionHugeP);
    }

    // ── 落雷 ──
    constexpr float LightningDamage        = 15.f;   // 雷元素傷害（水中 ×2 由傷害管線處理）
    constexpr int32 LightningParalysis     = 1;      // 麻痺層數
    constexpr float LightningHitRadiusTiles = 3.f;   // 落點周圍這個半徑內的實體被擊中

    // ── 調和領域（光＋暗）──
    constexpr float HarmonyRadiusTiles = 48.f;
    constexpr float HarmonyDuration    = 8.f;
    constexpr float HarmonyInterval    = 1.f;
    constexpr float HarmonyHpRatio     = 0.01f;     // 最大生命 1%（傷害或治療，各 50%）

    // ── 雷暴（風＋雷）──
    constexpr float StormRadiusTiles = 10.f;
    constexpr float StormDuration    = 6.f;
    constexpr float StormInterval    = 1.5f;

    // ── 電毒（雷＋毒）：瘴氣帶電 ──
    constexpr float ChargedGasRadiusTiles = 6.f;
    constexpr float ChargedGasDuration    = 4.f;
    constexpr float ChargedGasInterval    = 0.5f;
    constexpr float ChargedGasDamage      = 3.f;

    // 調和領域單次對單一實體的結果：回傳正值＝傷害、負值＝治療（量為最大生命的比例 × 最大生命，至少 1 點）；bDamage 由呼叫端擲 50%
    inline float HarmonyAmount(float MaxHp, bool bDamage)
    {
        const float Amt = FMath::Max(1.f, MaxHp * HarmonyHpRatio);
        return bDamage ? Amt : -Amt;
    }
}
