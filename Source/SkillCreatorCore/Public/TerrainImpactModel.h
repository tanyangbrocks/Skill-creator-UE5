#pragma once
// 地形受擊規則層（docs/plan-地形受擊與形式.md §二、§三）：純 C++、只用標準函式庫，可用 g++ 測試。
// 單位：速度＝格/秒、質量＝公斤、距離＝格（遊戲單位）；方向向量的軸向由呼叫端決定「向下」是哪個方向（傳入向下向量）。
// 數值是【我補的，待實測調整】。
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace TerrainHit
{
    // ── 形式判定（§2-1）：由上而下（與「向下」夾角 ≤ 門檻）＝碾壓；其他＝衝擊；零向量＝衝擊 ──
    inline constexpr float CrushAngleDeg = 45.f;

    // 方向 (Dx,Dy,Dz) 與「向下」向量 (Ux,Uy,Uz) 的夾角是否 ≤ CrushAngleDeg。零向量回 false。
    inline bool IsFromAbove(float Dx, float Dy, float Dz, float Ux, float Uy, float Uz, float AngleDeg = CrushAngleDeg)
    {
        const float L = std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
        const float U = std::sqrt(Ux * Ux + Uy * Uy + Uz * Uz);
        if (L < 1e-6f || U < 1e-6f) return false;
        const float CosA = (Dx * Ux + Dy * Uy + Dz * Uz) / (L * U);
        const float Lim = std::cos(AngleDeg * 3.14159265f / 180.f);
        return CosA >= Lim - 1e-5f;   // 邊界（剛好 45°）算碾壓
    }

    // 通則：來源有明確指定形式（爆炸、劍技斬擊）就用指定的；否則依方向。
    inline std::string FormForImpact(const std::string& Specified, bool bFromAbove)
    {
        if (!Specified.empty()) return Specified;
        return bFromAbove ? "crush" : "impact";
    }

    // ── 動能 → 地形衝擊（§3-2）──
    inline constexpr float EnergyPerStrength = 12000.f;   // S ＝ E ÷ 12,000
    inline constexpr float MaxStrength       = 8.f;
    inline constexpr float MinStrength       = 0.2f;      // 小於這個不送事件
    inline constexpr float EnergyPerForce    = 5000.f;    // P ＝ E ÷ 5,000
    inline constexpr float MaxForce          = 40.f;
    inline constexpr float RadiusBaseUnits   = 0.4f;      // 半徑 ＝ 0.4 格 ＋ 0.05 格 × √質量
    inline constexpr float RadiusPerSqrtKg   = 0.05f;

    struct FHit
    {
        bool  bSend    = false;   // false＝不送事件（強度太小）
        float Energy   = 0.f;
        float Strength = 0.f;     // 對應 BlastResistance 門檻
        float Force    = 0.f;     // 碎塊飛行力道
        float RadiusUnits = 0.f;  // 格
    };

    inline float KineticEnergy(float MassKg, float SpeedUnitsPerSec)
    {
        const float M = std::max(0.f, MassKg);
        return 0.5f * M * SpeedUnitsPerSec * SpeedUnitsPerSec;
    }

    inline FHit KineticToImpact(float MassKg, float SpeedUnitsPerSec)
    {
        FHit H;
        H.Energy      = KineticEnergy(MassKg, SpeedUnitsPerSec);
        H.Strength    = std::min(MaxStrength, H.Energy / EnergyPerStrength);
        H.Force       = std::min(MaxForce, H.Energy / EnergyPerForce);
        H.RadiusUnits = RadiusBaseUnits + RadiusPerSqrtKg * std::sqrt(std::max(0.f, MassKg));
        H.bSend       = H.Strength >= MinStrength;
        return H;
    }

    // 半徑換成 tile（至少 1）。TilesPerUnit＝GrainCurrent。
    inline int RadiusTiles(float RadiusUnits, int TilesPerUnit)
    {
        return std::max(1, static_cast<int>(std::lround(RadiusUnits * static_cast<float>(TilesPerUnit))));
    }

    // ── 連鎖與節流（§3-3）：碎塊砸地會再產生碎塊，加安全上限避免失控 ──
    inline constexpr int   MaxChainDepth    = 4;      // 碎塊世代深度上限
    inline constexpr int   MaxEventsPerSec  = 30;     // 全世界每秒最多處理幾個受擊事件
    inline constexpr float SourceCooldown   = 0.3f;   // 同一來源兩次事件最短間隔（秒）
    inline constexpr float MergeRadiusUnits = 1.f;    // 同一幀、相距 1 格內的事件合併

    struct FGate
    {
        float WindowStart = 0.f;
        int   CountInWindow = 0;
    };

    // 世代與預算檢查：回傳 nullptr 代表可送，否則回傳原因代碼（給 SC_DECISION 用）
    inline const char* CheckBudget(FGate& G, float NowSec, int Generation)
    {
        if (Generation > MaxChainDepth) return "ChainDepthLimit";
        if (NowSec - G.WindowStart >= 1.f) { G.WindowStart = NowSec; G.CountInWindow = 0; }
        if (G.CountInWindow >= MaxEventsPerSec) return "EventBudget";
        ++G.CountInWindow;
        return nullptr;
    }

    inline const char* CheckCooldown(float LastSendSec, float NowSec)
    {
        return (NowSec - LastSendSec < SourceCooldown) ? "SourceCooldown" : nullptr;
    }

    inline bool  ShouldMerge(float DistUnits, bool bSameFrame) { return bSameFrame && DistUnits <= MergeRadiusUnits; }
    inline float MergedEnergy(float EnergyA, float EnergyB) { return EnergyA + EnergyB; }
}
