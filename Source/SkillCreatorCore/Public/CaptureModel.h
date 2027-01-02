// 捕捉模型（2027-01-02；docs/plan-生物捕捉系統.md）：純 C++、不含 UE 標頭，可用 g++ 單獨編譯與測試。
// 規則：捕捉力 > 捕捉限制 才進機率判定；機率＝HP 曲線 × (1＋邊際) × (1＋加成%) × 狀態倍率；三次搖晃；小生物用網（不吃 HP 曲線）。
// 階級、曲線、狀態倍率、道具力全是資料（字串 Id）；世界觀相關名稱（階級名稱、縛靈繩…）之後會調整。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Capture
{
    // ── 常數【你 2027-01-02 同意】──
    constexpr float MinChance = 0.02f, MaxChance = 0.98f;          // 永遠不是 0% 或 100%
    constexpr float CalamityMinChance = 0.005f;                    // 天災：下限 0.5%
    constexpr int   Shakes = 3;                                    // 三次搖晃
    constexpr float ShakeSeconds = 0.8f;
    constexpr float NetBase = 0.55f, NetSlope = 1.5f;              // 小生物：0.55 ＋ 1.5 × (網力 − 掙脫力)
    constexpr float NetBreakChance = 0.30f;                        // 網用過有 30% 破
    constexpr float FailHostileSeconds = 30.f;                     // 獸失敗後敵對 30 秒
    constexpr float NpcFailAffection = -20.f;                      // NPC 失敗好感 −20
    constexpr float WitnessRadiusUnits = 20.f;                     // 目擊範圍預設 20 格（通緝端之後決定）

    // ── HP－機率曲線（控制點線性內插）──
    struct FCurve
    {
        std::string Id;
        std::vector<std::pair<float, float>> Pts;   // (HP 比例, 基礎機率)，HP 比例由大到小或任意，內部排序
    };
    inline const std::vector<FCurve>& Curves()
    {
        static const std::vector<FCurve> C = {
            { "standard", { { 1.00f, 0.05f }, { 0.75f, 0.12f }, { 0.50f, 0.30f }, { 0.25f, 0.60f }, { 0.10f, 0.85f }, { 0.00f, 0.95f } } },
            { "calamity", { { 1.00f, 0.005f }, { 0.75f, 0.01f }, { 0.50f, 0.03f }, { 0.25f, 0.08f }, { 0.10f, 0.20f }, { 0.00f, 0.35f } } },   // 天災專屬
        };
        return C;
    }
    inline const FCurve* FindCurve(const std::string& Id)
    {
        for (const FCurve& C : Curves()) if (C.Id == Id) return &C;
        return nullptr;
    }
    inline float CurveAt(const FCurve& C, float HpFrac)
    {
        if (C.Pts.empty()) return 0.f;
        std::vector<std::pair<float, float>> P = C.Pts;
        std::sort(P.begin(), P.end());
        const float H = std::min(1.f, std::max(0.f, HpFrac));
        if (H <= P.front().first) return P.front().second;
        if (H >= P.back().first) return P.back().second;
        for (size_t i = 1; i < P.size(); ++i)
            if (H <= P[i].first)
            {
                const float T = (H - P[i - 1].first) / std::max(1e-6f, P[i].first - P[i - 1].first);
                return P[i - 1].second + (P[i].second - P[i - 1].second) * T;
            }
        return P.back().second;
    }

    // ── 狀態倍率（多個狀態取最大一個、不連乘）──
    struct FStatusMul { std::string Status; float Mul; };
    inline const std::vector<FStatusMul>& StatusTable()
    {
        static const std::vector<FStatusMul> T = {
            { "Sleep", 1.5f }, { "Paralysis", 1.4f }, { "Petrify", 1.4f }, { "Freeze", 1.4f },
            { "Fear", 1.25f }, { "Stun", 1.25f },
        };
        return T;
    }
    constexpr float OtherDebuffMul = 1.1f;   // 其他減益
    inline float StatusMul(const std::vector<std::string>& Statuses, int OtherDebuffCount = 0)
    {
        float M = OtherDebuffCount > 0 ? OtherDebuffMul : 1.f;
        for (const std::string& S : Statuses)
            for (const FStatusMul& E : StatusTable()) if (E.Status == S) M = std::max(M, E.Mul);
        return M;
    }

    // ── 階級（獸實力等級；世界觀相關名稱，放資料）──
    struct FTier { std::string Id, Name; float Limit; std::string CurveId; };
    inline const std::vector<FTier>& Tiers()
    {
        static const std::vector<FTier> T = {
            { "tier_1", "初級", 0.15f, "standard" }, { "tier_2", "中級", 0.30f, "standard" }, { "tier_3", "高級", 0.45f, "standard" },
            { "tier_4", "領主", 0.60f, "standard" }, { "tier_5", "君王", 0.75f, "standard" }, { "tier_6", "災害", 0.85f, "standard" },
            { "tier_7", "災厄", 0.95f, "standard" }, { "tier_8", "天災", 1.05f, "calamity" },
        };
        return T;
    }
    inline const FTier* FindTier(const std::string& Id) { for (const FTier& T : Tiers()) if (T.Id == Id) return &T; return nullptr; }
    // NPC 預設捕捉限制：0.25 ＋ 0.005 × 等級，上限 0.9
    inline float NpcLimit(int Level) { return std::min(0.9f, 0.25f + 0.005f * static_cast<float>(std::max(0, Level))); }

    // ── 判定 ──
    struct FInput
    {
        float Power = 0.f;          // 玩家此刻的捕捉力（工具基礎＋裝備、天氣等修飾後）
        float Limit = 0.f;          // 捕捉限制
        float HpFrac = 1.f;
        float BonusPct = 0.f;       // 捕捉判定加成（±%，例 20＝+20%；物種＋種類＋個體相加）
        float StatusMul = 1.f;
        const FCurve* Curve = nullptr;   // 空＝標準曲線
        bool  bCalamity = false;    // 天災用 0.5% 下限
    };
    struct FOutput
    {
        bool  bCanAttempt = false;  // 捕捉力 > 捕捉限制
        float Margin = 0.f;
        float Chance = 0.f;         // 最終成功機率
        float ShakeChance = 0.f;    // 每次搖晃通過機率（Chance 的三次方根）
    };
    inline FOutput Evaluate(const FInput& In)
    {
        FOutput O;
        O.Margin = In.Power - In.Limit;
        if (O.Margin <= 0.f) return O;   // 門檻：必須「大於」
        O.bCanAttempt = true;
        const FCurve* C = In.Curve ? In.Curve : FindCurve("standard");
        const float Base = CurveAt(*C, In.HpFrac);
        const float Bonus = std::max(0.f, 1.f + In.BonusPct / 100.f);
        const float Lo = In.bCalamity ? CalamityMinChance : MinChance;
        O.Chance = std::min(MaxChance, std::max(Lo, Base * (1.f + O.Margin) * Bonus * std::max(0.f, In.StatusMul)));
        O.ShakeChance = std::pow(O.Chance, 1.f / static_cast<float>(Shakes));
        return O;
    }

    // 小生物：網力 > 掙脫力 才判定；機率不吃 HP 曲線
    inline FOutput EvaluateNet(float NetPower, float EscapePower, float BonusPct)
    {
        FOutput O;
        O.Margin = NetPower - EscapePower;
        if (O.Margin <= 0.f) return O;
        O.bCanAttempt = true;
        const float Bonus = std::max(0.f, 1.f + BonusPct / 100.f);
        O.Chance = std::min(MaxChance, std::max(MinChance, (NetBase + NetSlope * O.Margin) * Bonus));
        O.ShakeChance = O.Chance;   // 小生物不搖晃，一次判定
        return O;
    }

    // 三次搖晃：Rolls 是三個 0～1 的隨機數（呼叫端給，測試可固定）；回傳第幾次脫出（0＝全部通過＝成功；1～3＝該次失敗）
    inline int RunShakes(float ShakeChance, const float Rolls[Shakes])
    {
        for (int i = 0; i < Shakes; ++i) if (Rolls[i] >= ShakeChance) return i + 1;
        return 0;
    }

    // 目標種類與道具是否相符（捆繩捕獸與 NPC、網只捕小生物）
    enum class Target : uint8_t { Beast, Npc, Critter, Summon, Construct, Player };
    enum class Device : uint8_t { Rope, Net };
    inline bool DeviceAccepts(Device D, Target T)
    {
        if (T == Target::Player || T == Target::Summon) return false;   // 玩家不可；召喚物是技能產物，不可捕
        return D == Device::Net ? T == Target::Critter : T != Target::Critter;   // 類生命體（Construct）預設可用捆繩
    }

    // ── 捕捉道具表（資料；之後可加縛靈繩等）──
    struct FDevice
    {
        std::string Id;         // 例：rope_hemp
        std::string Name;
        Device Kind = Device::Rope;
        float Power = 0.f;      // 捕捉力（捆繩）或網力（網）
        float ThrowSpeedUnits = 10.f;   // 格/秒
        float RangeUnits = 12.f;        // 最大射程（格）
        float RecoverOnMiss = 0.5f;     // 落空後可撿回的機率
        float BreakOnUse = 1.f;         // 判定後破損／消耗的機率（捆繩 1.0、網 0.3）
    };
    inline const std::vector<FDevice>& Devices()
    {
        static const std::vector<FDevice> D = {
            { "rope_hemp",    "粗麻捆繩", Device::Rope, 0.30f, 10.f, 12.f, 0.5f, 1.0f },
            { "rope_leather", "皮革捆繩", Device::Rope, 0.45f, 10.f, 12.f, 0.5f, 1.0f },
            { "rope_silver",  "銀絲捆繩", Device::Rope, 0.65f, 10.f, 12.f, 0.5f, 1.0f },
            { "net_grass",    "草網",     Device::Net,  0.25f, 10.f, 12.f, 1.0f, NetBreakChance },
            { "net_silk",     "蛛絲網",   Device::Net,  0.45f, 10.f, 12.f, 1.0f, NetBreakChance },
            { "net_rope",     "繩網",     Device::Net,  0.65f, 10.f, 12.f, 1.0f, 0.15f },   // 耐用：破網率低
        };
        return D;
    }
    inline const FDevice* FindDevice(const std::string& Id) { for (const FDevice& D : Devices()) if (D.Id == Id) return &D; return nullptr; }

    // ── 小生物（20 種；資料）──
    struct FCritter
    {
        std::string Id, Name;
        std::string Move;        // fly／crawl／hop／ground／tree／water／burrow
        float Escape = 0.2f;     // 掙脫力
        int   Hp = 2;
        float SizeUnits = 0.2f;  // 體長（格）
        std::string Time;        // day／night／any／rain
        float Weight = 1.f;      // 生成權重
        float BonusPct = 0.f;
        std::string Use;
    };
    inline const std::vector<FCritter>& Critters()
    {
        static const std::vector<FCritter> C = {
            { "critter_butterfly",  "蝴蝶",   "fly",    0.10f, 1, 0.15f, "day",   3.f, 0.f, "蝶翅（染料、裝飾）" },
            { "critter_bee",        "蜜蜂",   "fly",    0.15f, 1, 0.10f, "day",   2.f, 0.f, "蜂蜜、蜂蠟（被攻擊會微弱反擊）" },
            { "critter_firefly",    "螢火蟲", "fly",    0.12f, 1, 0.08f, "night", 2.f, 0.f, "裝瓶＝小光源" },
            { "critter_dragonfly",  "蜻蜓",   "fly",    0.20f, 1, 0.20f, "day",   1.f, 0.f, "標本、釣餌" },
            { "critter_ladybug",    "瓢蟲",   "crawl",  0.10f, 1, 0.06f, "day",   2.f, 0.f, "農田防蟲（之後）" },
            { "critter_earthworm",  "蚯蚓",   "burrow", 0.08f, 1, 0.15f, "rain",  2.f, 0.f, "釣餌、肥料" },
            { "critter_snail",      "蝸牛",   "crawl",  0.05f, 2, 0.10f, "rain",  1.f, 0.f, "料理食材" },
            { "critter_cricket",    "蟋蟀",   "hop",    0.20f, 1, 0.10f, "night", 2.f, 0.f, "夜間鳴聲、寵物" },
            { "critter_rabbit",     "兔子",   "ground", 0.30f, 4, 0.40f, "any",   2.f, 0.f, "兔皮、兔肉" },
            { "critter_snow_rabbit","雪兔",   "ground", 0.30f, 4, 0.40f, "any",   1.f, 0.f, "白兔皮" },
            { "critter_squirrel",   "松鼠",   "tree",   0.30f, 3, 0.30f, "day",   1.f, 0.f, "堅果、尾毛" },
            { "critter_frog",       "青蛙",   "hop",    0.25f, 2, 0.15f, "rain",  2.f, 0.f, "蛙腿" },
            { "critter_tadpole",    "蝌蚪",   "water",  0.10f, 1, 0.08f, "day",   1.f, 0.f, "釣餌" },
            { "critter_lizard",     "蜥蜴",   "ground", 0.25f, 2, 0.25f, "day",   1.f, 0.f, "蜥蜴尾巴" },
            { "critter_sand_lizard","沙蜥",   "ground", 0.28f, 2, 0.25f, "day",   1.f, 0.f, "沙漠素材" },
            { "critter_crab",       "小蟹",   "crawl",  0.22f, 2, 0.15f, "any",   1.f, 0.f, "料理" },
            { "critter_small_fish", "小魚",   "water",  0.18f, 1, 0.15f, "any",   2.f, 0.f, "釣餌、料理" },
            { "critter_hedgehog",   "刺猬",   "ground", 0.35f, 4, 0.30f, "night", 1.f, 0.f, "刺（箭材料）" },
            { "critter_sparrow",    "麻雀",   "fly",    0.25f, 1, 0.12f, "day",   2.f, 0.f, "羽毛" },
            { "critter_bat",        "蝙蝠",   "fly",    0.30f, 2, 0.20f, "night", 1.f, 0.f, "蝠翼" },
        };
        return C;
    }
    inline const FCritter* FindCritter(const std::string& Id) { for (const FCritter& C : Critters()) if (C.Id == Id) return &C; return nullptr; }
}
