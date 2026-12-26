#pragma once
#include "CoreMinimal.h"
#include "WorldScale.h"
#include "Knockback.h"
#include "ItemId.h"
#include "MaterialType.h"

// 現象（Phenomenon）的純數值（設定：docs/設定-現象.md、docs/plan-phenomenon.md；2026-12-25 起程式有最小實作）
// 單位：距離＝格＝遊戲單位（Grain，1 m；2026-12-25 使用者定案）、時間＝秒；程式用 WorldScale::Units() 換成 tile。
// 爆炸半徑與反應的「掃方塊」半徑尚未轉換（仍是 tile 數，見 docs/審查-距離單位.md §七，等使用者決定）。以下數值【我補的，待確認】。
namespace Phenomenon
{
    // ── 爆炸分級（小／大／超大）──
    enum class EExplosionTier : uint8 { Small = 0, Large = 1, Huge = 2 };

    inline float ExplosionRadiusTiles(EExplosionTier T)
    {
        return WorldScale::Units(T == EExplosionTier::Small ? 6.f : (T == EExplosionTier::Large ? 16.f : 40.f));   // 6／16／40 遊戲單位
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

    // 爆炸強度（對材質抗爆的「門檻」）：某格有效強度 ＝ 強度 × (1 − 0.5 × 距離÷半徑)，≥ BlastResistance 才被破壞
    inline float ExplosionStrength(EExplosionTier T)
    {
        return T == EExplosionTier::Small ? 3.f : (T == EExplosionTier::Large ? 5.f : 8.f);
    }
    // 以半徑（遊戲單位）分級：≤ 8 小、≤ 24 大、其餘超大（輸入是 tile 半徑；技能的爆炸半徑是 (2+…)×Grain tile，
    // 先前拿 tile 數直接比 8／24，Grain 16 時幾乎全部變超大——這是寫錯，2026-12-25 修正）
    inline EExplosionTier TierByRadius(float RadiusTiles)
    {
        return RadiusTiles <= WorldScale::Units(8.f) ? EExplosionTier::Small : (RadiusTiles <= WorldScale::Units(24.f) ? EExplosionTier::Large : EExplosionTier::Huge);
    }

    // 會逐格掃方塊的半徑上限（遊戲單位）：設計值若是 6／40 單位，球內有數百萬～數十億格，一次掃會卡死。
    // 實體距離（擊退、傷害、領域）用完整設計半徑；掃方塊的部分取 min(設計半徑, 上限)。【我補的，待確認；效能看電腦端實測再調】
    constexpr float ReactionScanCapUnits   = 1.5f;   // 反應效果（轉換方塊、暫時覆蓋、填氣體）
    constexpr float ExplosionTerrainCapUnits = 3.f;  // 爆炸破壞地形
    inline float CapTerrainRadiusTiles(float RadiusTiles) { return FMath::Min(RadiusTiles, WorldScale::Units(ExplosionTerrainCapUnits)); }

    // ── 落雷 ──
    constexpr float LightningDamage        = 15.f;   // 雷元素傷害（水中 ×2 由傷害管線處理）
    constexpr int32 LightningParalysis     = 1;      // 麻痺層數
    constexpr float LightningHitRadiusTiles = WorldScale::Units(3.f);   // 落點周圍這個半徑內的實體被擊中

    // ── 調和領域（光＋暗）──
    constexpr float HarmonyRadiusTiles = WorldScale::Units(48.f);
    constexpr float HarmonyDuration    = 8.f;
    constexpr float HarmonyInterval    = 1.f;
    constexpr float HarmonyHpRatio     = 0.01f;     // 最大生命 1%（傷害或治療，各 50%）

    // ── 雷暴（風＋雷）──
    constexpr float StormRadiusTiles = WorldScale::Units(10.f);
    constexpr float StormDuration    = 6.f;
    constexpr float StormInterval    = 1.5f;

    // ── 電毒（雷＋毒）：瘴氣帶電 ──
    constexpr float ChargedGasRadiusTiles = WorldScale::Units(6.f);
    constexpr float ChargedGasDuration    = 4.f;
    constexpr float ChargedGasInterval    = 0.5f;
    constexpr float ChargedGasDamage      = 3.f;

    // ── 凍土（土＋冰）──
    constexpr float FrozenGroundRadiusTiles = WorldScale::Units(6.f);
    constexpr float FrozenGroundDuration    = 8.f;
    constexpr float FrozenGroundInterval    = 1.f;
    constexpr int32 FrozenGroundMaxLayers   = 3;     // 此來源最多讓凍傷到 3 層

    // ── 毒瘴（風＋毒）──
    constexpr float MiasmaPoisonRadiusTiles = WorldScale::Units(8.f);
    constexpr float MiasmaPoisonDuration    = 6.f;
    constexpr float MiasmaPoisonInterval    = 1.f;
    constexpr int32 MiasmaPoisonMaxLayers   = 5;

    // ── 強磁（土＋金）──
    constexpr float MagnetRadiusTiles     = WorldScale::Units(6.f);
    constexpr float MagnetPullSpeedTiles  = WorldScale::Units(50.f);   // 格/秒
    constexpr float MagnetPullDuration    = 2.f;
    constexpr float MagnetEntityBaseTiles = WorldScale::Units(20.f);   // 目標被拉的距離＝20 × (70÷質量)，夾在 5～40
    constexpr float MagnetEntityDuration  = 0.4f;
    // 磁性判定：2026-12-25 改用名單（不新增 FItemData／FMaterialData 欄位，避免動存檔格式）
    inline bool IsMagneticItem(EItemId Id)
    {
        return Id == EItemId::OreIronRaw || Id == EItemId::FragmentIron || Id == EItemId::ToolIronPick;
    }
    inline bool IsMagneticMaterial(EMaterialType M) { return M == EMaterialType::Ore_Iron; }

    // ── 超載（雷＋金）：帶電的導電方塊 ──
    constexpr float ChargeConductivityThreshold = 0.9f;
    constexpr int32 ChargeMaxSteps   = WorldScale::UnitsI(40.f);   // 連鎖最遠 40 遊戲單位（沿導電方塊走的步數，BFS 深度）
    constexpr int32 ChargeHardCapCells = 50000;                     // 總方塊數保險上限（效能，我補的，待確認）
    constexpr float ChargeDuration   = 5.f;
    constexpr int32 ChargeLuminance  = 12;
    constexpr float ChargeTouchDamage = 20.f;       // 觸碰時額外的雷傷（水中 ×2 由管線處理）

    // ── 紮根（土＋木）──
    constexpr float RootDuration        = 2.f;
    constexpr float RootRepeatDuration  = 1.f;      // 解除後 3 秒內再被紮根只有 1 秒
    constexpr float RootRepeatWindow    = 3.f;
    constexpr float RootBreakHpRatio    = 0.2f;     // 單次傷害 ≥ 最大生命 20% 解除

    // ── 沙塵（土＋風）──
    constexpr float DustHitRatePenalty  = 0.3f;
    constexpr float DustDuration        = 3.f;

    // ── 幻象（光＋金）：鏡像 ──
    constexpr float MirrorDuration      = 5.f;
    constexpr int32 MirrorMinCount      = 2;
    constexpr int32 MirrorMaxCount      = 4;
    constexpr float MirrorMinOffsetTiles = WorldScale::Units(10.f);
    constexpr float MirrorMaxOffsetTiles = WorldScale::Units(24.f);

    // ── 現象資料表（2026-12-25 P1）──
    // 純資料；UPhenomenonSubsystem::Trigger(Id, …) 依這張表執行。
    enum class EPhenomenonKind : uint8 { Explosion, Lightning, Field };
    struct FPhenomenonDef
    {
        const TCHAR*     Id;
        const TCHAR*     Name;           // 顯示名稱
        EPhenomenonKind  Kind;
        float            RadiusTiles;
        float            CenterDamage;   // 爆炸用
        float            KnockbackP;     // 爆炸用
        float            Strength;       // 爆炸用（抗爆門檻）
        float            Duration;       // 領域用
        float            Interval;       // 領域用
    };
    inline const FPhenomenonDef* FindDef(const FName& Id)
    {
        static const FPhenomenonDef Table[] =
        {
            { TEXT("explosion_small"), TEXT("小爆炸"),   EPhenomenonKind::Explosion, WorldScale::Units(6.f),  30.f,  Knockback::ExplosionSmallP, 3.f, 0.f, 0.f },
            { TEXT("explosion_large"), TEXT("大爆炸"),   EPhenomenonKind::Explosion, WorldScale::Units(16.f), 80.f,  Knockback::ExplosionLargeP, 5.f, 0.f, 0.f },
            { TEXT("explosion_huge"),  TEXT("超大爆炸"), EPhenomenonKind::Explosion, WorldScale::Units(40.f), 200.f, Knockback::ExplosionHugeP,  8.f, 0.f, 0.f },
            { TEXT("lightning"),       TEXT("落雷"),     EPhenomenonKind::Lightning, LightningHitRadiusTiles, LightningDamage, 0.f, 0.f, 0.f, 0.f },
            { TEXT("field_harmony"),   TEXT("調和領域"), EPhenomenonKind::Field, HarmonyRadiusTiles, 0.f, 0.f, 0.f, HarmonyDuration, HarmonyInterval },
            { TEXT("field_storm"),     TEXT("雷暴"),     EPhenomenonKind::Field, StormRadiusTiles,   0.f, 0.f, 0.f, StormDuration,   StormInterval },
            { TEXT("field_chargedgas"),TEXT("電毒瘴氣"), EPhenomenonKind::Field, ChargedGasRadiusTiles, 0.f, 0.f, 0.f, ChargedGasDuration, ChargedGasInterval },
            { TEXT("field_frozenground"), TEXT("凍土"),  EPhenomenonKind::Field, FrozenGroundRadiusTiles, 0.f, 0.f, 0.f, FrozenGroundDuration, FrozenGroundInterval },
            { TEXT("field_miasmapoison"), TEXT("毒瘴"),  EPhenomenonKind::Field, MiasmaPoisonRadiusTiles, 0.f, 0.f, 0.f, MiasmaPoisonDuration, MiasmaPoisonInterval },
        };
        for (const FPhenomenonDef& D : Table)
            if (Id == FName(D.Id)) return &D;
        return nullptr;
    }

    // 調和領域單次對單一實體的結果：回傳正值＝傷害、負值＝治療（量為最大生命的比例 × 最大生命，至少 1 點）；bDamage 由呼叫端擲 50%
    inline float HarmonyAmount(float MaxHp, bool bDamage)
    {
        const float Amt = FMath::Max(1.f, MaxHp * HarmonyHpRatio);
        return bDamage ? Amt : -Amt;
    }
}
