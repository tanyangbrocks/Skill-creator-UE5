// 採掘模型（2027-01-02；docs/plan-採掘系統.md）：純 C++、不含 UE 標頭，可用 g++ 單獨編譯與測試。
// 採掘時間 ＝ 基準時間 × 硬度 ÷ (工具挖掘效率 × 匹配係數) ，形狀越大越慢（體積^指數），形狀內取「最難挖的那一格」。
// 「能不能挖」由採集力（鎬力／斧力／鑽力）決定，不在這裡；呼叫端把每格「採集力夠不夠」傳進來（bHarvestable）。
// 單位：體積用「立方格」（1 格³＝GrainCurrent³ 個 tile），與 Grain 無關。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace Mining
{
    // 工具種類（對應 EToolCategory；徒手＝Hand）。順序只增不改。
    enum class Tool : uint8_t { Hand = 0, Shovel, Axe, Pickaxe, Hoe, Drill, Saw, Hammer, Shears, Count };
    // 材質類別（對應 EMaterialCategory）
    enum class Cat : uint8_t { None = 0, Soil, Wood, Stone, Ore, Count };

    // 武器類別位元（刀劍類割蛛網等；對應 EWeaponCategory 的 Sword／Blade／Dagger）
    constexpr uint32_t WeaponSword = 1u, WeaponBlade = 2u, WeaponDagger = 4u;

    // ── 常數【我補的，2027-01-02 你同意】──
    constexpr float BaseTime        = 1.0f;    // 硬度 1、效率 1、匹配 1 的 1 格³ 要 1 秒
    constexpr float MinTime         = 0.12f;   // 再軟也不是瞬間
    constexpr float VolumeExponent  = 0.5f;    // 形狀體積（格³）的指數：2 格立方（8 格³）約慢 2.8 倍
    constexpr float MatchLow        = 0.35f;   // 色塊變全橘的匹配係數
    constexpr float PerfectRemoveMax = 2.0f;   // 完美移除放置物的時間上限（秒；你定 2 秒）

    struct FToolInfo
    {
        Tool     Kind = Tool::Hand;
        float    Efficiency = 1.f;    // 挖掘效率 E（徒手 1.0）
        uint32_t WeaponMask = 0;      // 手上物品的武器類別位元
    };

    // 類別匹配表：工具 × 材質類別 → 匹配係數 M（1.0＝最適合）
    inline float MatchBase(Tool T, Cat C)
    {
        //                           None  Soil  Wood  Stone Ore
        static const float Tbl[(int)Tool::Count][(int)Cat::Count] =
        {
            /* Hand   */ { 0.5f, 0.5f, 0.4f, 0.0f, 0.0f },   // 徒手挖不動岩礦（採集力擋住；0＝不可）
            /* Shovel */ { 0.6f, 1.0f, 0.3f, 0.15f, 0.1f },
            /* Axe    */ { 0.6f, 0.4f, 1.0f, 0.2f, 0.15f },
            /* Pick   */ { 0.5f, 0.35f, 0.3f, 1.0f, 1.0f },
            /* Hoe    */ { 0.5f, 0.8f, 0.2f, 0.1f, 0.1f },
            /* Drill  */ { 0.6f, 0.8f, 0.5f, 1.2f, 1.2f },
            /* Saw    */ { 0.5f, 0.2f, 1.2f, 0.1f, 0.1f },
            /* Hammer */ { 0.5f, 0.3f, 0.3f, 0.9f, 0.6f },
            /* Shears */ { 0.5f, 0.2f, 0.2f, 0.05f, 0.05f },
        };
        return Tbl[(int)T][(int)C];
    }

    // 材質專用覆寫（資料）：Kind＝ToolAny 代表任何工具（含徒手）；Kind＝ToolNone 則只看 WeaponMask（任一位元符合）
    constexpr int ToolAny = 255, ToolNone = 254;
    struct FOverride
    {
        std::string Mat;          // 材質名稱（EMaterialType 的值名稱，例：Leaves）
        int         Kind = ToolNone;
        uint32_t    WeaponMask = 0;
        float       Value = 1.f;
        bool        bMultiply = false;   // true＝乘上類別表的 M；false＝直接指定 M
    };

    inline const std::vector<FOverride>& DefaultOverrides()
    {
        static const std::vector<FOverride> V = []
        {
            std::vector<FOverride> O;
            auto Set = [&](const char* Mat, Tool T, float M) { O.push_back({ Mat, (int)T, 0u, M, false }); };
            auto Mul = [&](const char* Mat, Tool T, float M) { O.push_back({ Mat, (int)T, 0u, M, true }); };
            auto Wpn = [&](const char* Mat, uint32_t Mask, float M) { O.push_back({ Mat, ToolNone, Mask, M, false }); };
            for (const char* L : { "Leaves", "Leaves_Cherry", "FallenLeaf" }) { Set(L, Tool::Shears, 2.0f); Set(L, Tool::Saw, 0.5f); }
            Set("Cobweb", Tool::Shears, 3.0f); Wpn("Cobweb", WeaponSword | WeaponBlade | WeaponDagger, 1.5f);
            Mul("Wood_Rotten", Tool::Axe, 1.5f); Mul("Wood_Rotten", Tool::Saw, 1.5f); Mul("Wood_Rotten", Tool::Hand, 1.5f);
            Set("Glass", Tool::Hammer, 1.5f); Set("Crystal_Lamp", Tool::Hammer, 1.5f);
            for (const char* I : { "Ice", "Permafrost" }) { Set(I, Tool::Pickaxe, 1.2f); Set(I, Tool::Hammer, 1.3f); }
            Set("Snow", Tool::Shovel, 1.3f);
            for (const char* S : { "Sand", "Gravel" }) Set(S, Tool::Shovel, 1.2f);
            for (const char* M : { "Moss", "Glow_Fungus" }) { Set(M, Tool::Hoe, 1.0f); Set(M, Tool::Shears, 1.5f); }
            O.push_back({ "Torch", ToolAny, 0u, 1.0f, false });
            return O;
        }();
        return V;
    }

    // 目前工具對這種材質的匹配係數 M（覆寫優先；多條覆寫取第一條符合的）
    inline float MatchFor(const FToolInfo& Tl, Cat C, const std::string& Mat, const std::vector<FOverride>& Ov)
    {
        const float Base = MatchBase(Tl.Kind, C);
        for (const FOverride& O : Ov)
        {
            if (O.Mat != Mat) continue;
            bool Hit = false;
            if (O.Kind == ToolAny) Hit = true;
            else if (O.Kind != ToolNone) Hit = (O.Kind == (int)Tl.Kind);
            if (!Hit && O.WeaponMask != 0u && (O.WeaponMask & Tl.WeaponMask) != 0u) Hit = true;
            if (Hit) return O.bMultiply ? Base * O.Value : O.Value;
        }
        return Base;
    }

    struct FCell
    {
        std::string Mat;         // 材質名稱
        Cat         C = Cat::None;
        float       Hardness = 1.f;      // 有效硬度（已含臨時覆蓋）
        bool        bHarvestable = true; // 採集力夠不夠
    };

    struct FResult
    {
        bool  bBlocked = false;     // 範圍內有任何一格採集力不夠 → 整個變紅、不能採
        int   Cells = 0;            // 參與計算的格數
        float VolumeGrains = 0.f;   // 形狀立方格數
        float TimeSec = 0.f;        // 總採掘時間（已含速度倍率）
        float WorstMatch = 1.f;     // 最難挖那格的匹配係數（色塊顏色用）
        float WorstHardness = 0.f;
    };

    // 單格基準時間（1 格³）：硬度 ÷ (效率 × 匹配)；匹配≤0＝挖不動（回傳很大）
    inline float CellTime(float Hardness, float Eff, float Match)
    {
        if (Match <= 0.f || Eff <= 0.f) return 1e9f;
        return BaseTime * std::max(0.f, Hardness) / (Eff * Match);
    }

    // 形狀總時間：取最難挖的一格 × 體積^指數，再除以速度倍率（疲勞、console 的 Mining.SpeedScale 等）
    // TilesPerGrain3＝GrainCurrent³（把 tile 數換成立方格）；SpeedMul＝整體速度倍率（1＝正常）
    inline FResult Evaluate(const std::vector<FCell>& Cells, const FToolInfo& Tl, float TilesPerGrain3, float SpeedMul,
                            const std::vector<FOverride>& Ov = DefaultOverrides())
    {
        FResult R;
        R.Cells = (int)Cells.size();
        R.VolumeGrains = TilesPerGrain3 > 0.f ? float(Cells.size()) / TilesPerGrain3 : 0.f;
        float WorstT = 0.f;
        for (const FCell& C : Cells)
        {
            if (!C.bHarvestable) { R.bBlocked = true; continue; }
            const float M = MatchFor(Tl, C.C, C.Mat, Ov);
            const float T = CellTime(C.Hardness, Tl.Efficiency, M);
            if (T >= WorstT) { WorstT = T; R.WorstMatch = M; R.WorstHardness = C.Hardness; }
        }
        if (R.bBlocked || Cells.empty()) { R.TimeSec = 0.f; return R; }
        const float Vol = std::max(R.VolumeGrains, 0.f);
        const float Speed = std::max(SpeedMul, 0.01f);
        R.TimeSec = std::max(MinTime, WorstT * std::pow(Vol, VolumeExponent)) / Speed;
        return R;
    }

    // 完美移除放置物：時間上限 2 秒
    inline float CapPerfectRemove(float TimeSec) { return std::min(TimeSec, PerfectRemoveMax); }

    // 色塊的「橘色程度」0～1：匹配≥1 全維持原色（0），匹配≤MatchLow 全橘（1），中間線性
    inline float OrangeAmount(float Match)
    {
        if (Match >= 1.f) return 0.f;
        return std::min(1.f, std::max(0.f, (1.f - Match) / (1.f - MatchLow)));
    }

    // 形狀內到中心的歸一化距離 d∈[0,1]（色塊擴散用；形狀與採掘形狀一致）
    enum class ShapeKind : uint8_t { Single, Cube, Sphere, Cylinder, Flat };
    // (dx,dy,dz)＝格相對形狀中心的偏移；(hx,hy,hz)＝形狀三軸半長（同單位）。Y 為垂直軸。
    inline float ShapeDistance(ShapeKind K, float dx, float dy, float dz, float hx, float hy, float hz)
    {
        const float nx = hx > 0.f ? std::fabs(dx) / hx : 0.f, ny = hy > 0.f ? std::fabs(dy) / hy : 0.f, nz = hz > 0.f ? std::fabs(dz) / hz : 0.f;
        float d = 0.f;
        switch (K)
        {
        case ShapeKind::Sphere:   d = std::sqrt(nx * nx + ny * ny + nz * nz) / 1.7320508f; break;
        case ShapeKind::Cylinder: d = std::max(std::sqrt(nx * nx + nz * nz) / 1.4142136f, ny); break;
        case ShapeKind::Flat:     d = std::max(nx, nz); break;
        default:                  d = std::max(nx, std::max(ny, nz)); break;   // Single／Cube：Chebyshev
        }
        return std::min(1.f, std::max(0.f, d));
    }

    // 進度 p 時，這個距離的格子有多「亮」（0～1）：d≤p 全亮，p<d≤p+Soft 線性淡出
    inline float FillAlpha(float D, float P, float Soft = 0.08f)
    {
        if (D <= P) return 1.f;
        if (D >= P + Soft) return 0.f;
        return 1.f - (D - P) / Soft;
    }
}
