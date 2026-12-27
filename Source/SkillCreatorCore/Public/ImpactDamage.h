#pragma once
#include "CoreMinimal.h"
#include "WorldScale.h"

// 撞擊傷害（設定：docs/設定-擊退.md §六；2026-12-24 你同意沿用動能、數值先用暫代值）
//
// 墜落、被擊退撞牆／撞實體、投擲物撞擊共用同一個量：撞擊動能 E = ½ × 質量 × v_n²
//   v_n＝垂直於碰撞面的速度分量，單位「格/秒」（距離統一用格）
//   質量＝FCharacterStats::Mass（人型預設 70）
// 傷害 = max(0, K × (E − E_安全))。再只吃「物理防禦、物理減傷」（FCombatResolver::DealImpactDamage；不閃避、不暴擊、不吃元素抗性）。
//
// 遊戲內的重力（2026-12-25 起）：角色有效重力 30 遊戲單位/s²（舊值 2.04）、跳高 1.25 單位；單位「格」＝遊戲單位。
// 下面「格」的說明是舊文字（舊重力與 tile 數），數值關係見 FallDamage 的換算。
//
// ⚠️ 下面兩個常數是【暫代值，待確認】，依「墜落 48 格（1.5 個玩家身高）以內不扣血、240 格（7.5 個玩家身高）約扣 100 點」反推
//   （質量 70、g ＝ 32.67 格/s²；落下 h 格時 E ＝ 質量 × g × h）：
//     E_安全 ＝ 70 × 32.67 × 48 ≈ 1.1e5
//     K      ＝ 100 ÷ (70 × 32.67 × 240 − E_安全) ≈ 2.3e-4
//   【2026-12-25 你要讓投擲更有感，改成 K＝3e-4、E_安全＝7e4：墜落約 31 格起扣血，48 格 12、80 格 34、160 格 89、240 格 144 點；10 公斤 512 格/秒撞 70 公斤的人約 22 點】
//   （以下是舊值的反推說明）參考落點：80 格 ≈ 17 點、160 格 ≈ 59 點、240 格 ≈ 101 點（玩家 100 血）。
namespace ImpactDamage
{
    // 動能的速度一律換成「遊戲單位/秒」再算（與 Grain 無關）。以下兩個常數是原本以 tile/秒（Grain 16）校準值 ×256／÷256：
    //   K ＝ 3.0e-4 × 256、E_安全 ＝ 7.0e4 ÷ 256；Grain 16 的結果與先前完全相同。
    inline constexpr float DamageCoefficient = 3.0e-4f * 256.f;   // K（暫代；2026-12-25 調高）
    inline constexpr float SafeEnergy        = 7.0e4f / 256.f;    // E_安全（暫代；2026-12-25 調低）
    // 墜落專用（2026-12-25 重力改成 30 單位/s²，是舊重力的 14.7 倍）：同樣的落下高度，動能變 14.7 倍，
    // 所以墜落的 K 除以比例、E_安全 乘以比例，「落下高度 → 傷害」的關係維持原樣（起扣約 1.9 單位、3 單位 12 點…）；
    // 撞擊（被擊退、投擲）仍用上面的 K、E_安全。
    inline constexpr float GravityRatio     = WorldScale::GravityCmPerSec2 / WorldScale::LegacyGravityCmPerSec2;
    inline constexpr float FallCoefficient  = DamageCoefficient / GravityRatio;
    // 墜落的安全區改成「高度」而不是固定能量（2026-12-27 你定：安全高度 2.5 格，與質量無關）：
    //   安全能量 ＝ 質量 × 重力 × 安全高度，所以質量不影響「幾格以內不扣血」，只影響超過之後的傷害。
    //   原因：舊的固定能量讓安全高度只有約 1.9 格（質量 70），比二段跳最高點（約 2.26 格）還低，二段跳落地會扣血；
    //   裝備變重時安全高度還會更低。2.5 格 ＞ 二段跳最高點 2.26 格，留一點給從 1 格高的階梯跳下。
    inline constexpr float FallSafeHeightUnits = 2.5f;
    inline constexpr float GravityUnitsPerSec2 = WorldScale::GravityCmPerSec2 / 100.f;   // 30 格/s²
    inline float FallSafeEnergyFor(float Mass) { return FMath::Max(0.f, Mass) * GravityUnitsPerSec2 * FallSafeHeightUnits; }
    inline float ToUnitSpeed(float TilesPerSec) { return TilesPerSec / static_cast<float>(WorldScale::GrainCurrent); }

    // 撞擊動能（速度單位：格/秒；取絕對值，方向無關）
    inline float KineticEnergy(float Mass, float NormalSpeedTilesPerSec)
    {
        const float M = FMath::Max(0.f, Mass);
        const float V = ToUnitSpeed(NormalSpeedTilesPerSec);
        return 0.5f * M * V * V;
    }

    // 墜落傷害（真實傷害）：速度 tile/秒
    inline float FallDamage(float Mass, float NormalSpeedTilesPerSec)
    {
        const float V = NormalSpeedTilesPerSec / static_cast<float>(WorldScale::GrainCurrent);
        return FMath::Max(0.f, FallCoefficient * (0.5f * FMath::Max(0.f, Mass) * V * V - FallSafeEnergyFor(Mass)));
    }

    // 撞擊傷害（真實傷害）
    inline float Damage(float Mass, float NormalSpeedTilesPerSec)
    {
        return FMath::Max(0.f, DamageCoefficient * (KineticEnergy(Mass, NormalSpeedTilesPerSec) - SafeEnergy));
    }

    // 兩個物體相撞（2026-12-24，你的規則）：
    //   總撞擊動能 E_總 ＝ ½ × μ × v_相對²，μ＝折合質量 mA×mB÷(mA+mB)
    //   再分配給兩方：A 分到 mB÷(mA+mB)、B 分到 mA÷(mA+mB)（輕的吃得多；A 質量是 B 的 3 倍 → A 受 1/4、B 受 3/4）
    //   （這正好等於完全非彈性碰撞損失的動能在兩方質心系下的分配）
    //   每一方各自把分到的動能代入 傷害 ＝ max(0, K × (E − E_安全))。
    //   一方質量 ≤ 0 視為無限重的牆：μ＝另一方質量、牆不受傷、另一方吃全部 → 與單體 Damage() 相同。
    struct FCollisionDamage { float DamageA = 0.f; float DamageB = 0.f; };

    inline float DamageFromEnergy(float Energy)
    {
        return FMath::Max(0.f, DamageCoefficient * (Energy - SafeEnergy));
    }

    inline FCollisionDamage Collision(float MassA, float MassB, float RelativeSpeedTilesPerSec)
    {
        FCollisionDamage R;
        const bool bWallA = MassA <= 0.f, bWallB = MassB <= 0.f;
        if (bWallA && bWallB) return R;
        const float Vu = ToUnitSpeed(RelativeSpeedTilesPerSec);
        const float V2 = Vu * Vu;
        if (bWallB) { R.DamageA = DamageFromEnergy(0.5f * MassA * V2); return R; }
        if (bWallA) { R.DamageB = DamageFromEnergy(0.5f * MassB * V2); return R; }
        const float Total = 0.5f * (MassA * MassB / (MassA + MassB)) * V2;
        R.DamageA = DamageFromEnergy(Total * (MassB / (MassA + MassB)));
        R.DamageB = DamageFromEnergy(Total * (MassA / (MassA + MassB)));
        return R;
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
