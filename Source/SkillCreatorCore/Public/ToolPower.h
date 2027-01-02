// 工具力修飾（2027-01-02；docs/plan-生物捕捉系統.md §二）：純 C++、可 g++ 測。
// 鎬力、斧力、鑽力、捕捉力、網力…都不只看工具：基礎值（手上物品提供）＋各種修飾（裝備、天氣、狀態、時段…）。
// 力用字串 Id（pick／axe／drill／capture／net），修飾是資料表；有這種工具（基礎 > 0）才套用修飾，徒手不會憑空變出鎬力。
#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace ToolPower
{
    struct FContext
    {
        std::vector<std::string> Tags;       // 裝備提供的標籤（例：hunter_gloves）
        std::string              Weather;    // 目前天氣 Id（clear、light_rain、windy、blizzard…）
        std::vector<std::string> Statuses;   // 目前的異常狀態 Id（Blind、Dizzy、Focus…）
        bool                     bNight = false;
    };

    struct FModifier
    {
        std::string Power;       // 對哪種力
        std::string Source;      // 來源說明（顯示用）
        float       Add = 0.f;   // 加減（先加減）
        float       Mul = 1.f;   // 再乘
        // 條件（空字串＝不限）
        std::string Weather, Status, Tag;
        bool        bNightOnly = false;
    };

    // 預設修飾【我補的，你 2027-01-02 同意照建議；之後可隨時加】。裝備類的 Tag 要有對應物品才會生效（物品還沒有）。
    inline const std::vector<FModifier>& DefaultModifiers()
    {
        static const std::vector<FModifier> M = {
            // 裝備（標籤由裝備提供）
            { "capture", "獵人手套", 0.05f, 1.f, "", "", "hunter_gloves", false },
            { "pick",    "礦工頭盔", 0.05f, 1.f, "", "", "miner_helmet", false },
            { "net",     "蛛絲手套", 0.08f, 1.f, "", "", "silk_gloves", false },
            // 天氣
            { "capture", "雨天：繩子濕滑", 0.f, 0.9f,  "light_rain", "", "", false },
            { "capture", "暴雨：繩子濕滑", 0.f, 0.9f,  "heavy_rain", "", "", false },
            { "capture", "雷雨：繩子濕滑", 0.f, 0.9f,  "thunderstorm", "", "", false },
            { "net",     "雨天：網沾水", 0.f, 0.85f, "light_rain", "", "", false },
            { "net",     "暴雨：網沾水", 0.f, 0.85f, "heavy_rain", "", "", false },
            { "net",     "雷雨：網沾水", 0.f, 0.85f, "thunderstorm", "", "", false },
            { "net",     "大風：網被吹歪", -0.05f, 1.f, "windy", "", "", false },
            { "pick",    "暴風雪：手凍僵", 0.f, 0.9f, "blizzard", "", "", false },
            { "axe",     "暴風雪：手凍僵", 0.f, 0.9f, "blizzard", "", "", false },
            { "drill",   "暴風雪：手凍僵", 0.f, 0.9f, "blizzard", "", "", false },
            // 狀態
            { "capture", "失明", -0.10f, 1.f, "", "Blind", "", false },
            { "capture", "暈眩", -0.10f, 1.f, "", "Dizzy", "", false },
            { "capture", "專注", 0.05f, 1.f, "", "Focus", "", false },
            { "net",     "失明", -0.10f, 1.f, "", "Blind", "", false },
        };
        return M;
    }

    inline bool Has(const std::vector<std::string>& V, const std::string& S) { return std::find(V.begin(), V.end(), S) != V.end(); }

    // 基礎值 ≤ 0（沒有這種工具）＝原樣回傳；否則先加後乘，結果不小於 0
    inline float Apply(const std::string& Power, float Base, const FContext& C, const std::vector<FModifier>& Mods = DefaultModifiers())
    {
        if (Base <= 0.f) return Base;
        float Add = 0.f, Mul = 1.f;
        for (const FModifier& M : Mods)
        {
            if (M.Power != Power) continue;
            if (!M.Weather.empty() && M.Weather != C.Weather) continue;
            if (!M.Status.empty() && !Has(C.Statuses, M.Status)) continue;
            if (!M.Tag.empty() && !Has(C.Tags, M.Tag)) continue;
            if (M.bNightOnly && !C.bNight) continue;
            Add += M.Add; Mul *= M.Mul;
        }
        return std::max(0.f, (Base + Add) * Mul);
    }
}
