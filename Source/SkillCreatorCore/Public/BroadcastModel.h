// 事件播報模型（2027-01-02；docs/plan-事件播報系統.md）：純 C++、不含 UE 標頭，可用 g++ 單獨編譯與測試。
// 三種訊息（頻道）：系統提示（黃）、附近發生的事（白灰）、世界重大事件（金橘）。訊息內容全是資料（訊息表，字串 Id），
// 文字樣板填入參數後顯示；同一個 Id 在冷卻時間內不重複（避免每幀洗版）。世界重大事件的文字屬世界觀，之後會調整。
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace Broadcast
{
    enum class Channel : uint8_t { Nearby = 0, System = 1, World = 2 };   // 0＝附近發生的事（沿用活動紀錄，Channel 預設值）

    struct FRGB { float R = 1.f, G = 1.f, B = 1.f; };

    // 頻道預設顏色【我補的，你 2027-01-02 同意】
    inline FRGB ChannelColor(Channel C)
    {
        switch (C)
        {
        case Channel::System: return { 1.00f, 0.85f, 0.40f };   // 黃 #FFD966
        case Channel::World:  return { 1.00f, 0.70f, 0.18f };   // 金橘 #FFB22E
        default:              return { 0.90f, 0.90f, 0.92f };   // 白灰 #E6E6EB
        }
    }
    inline const char* ChannelTag(Channel C)
    {
        switch (C) { case Channel::System: return "系統"; case Channel::World: return "世界"; default: return "附近"; }
    }
    // 平常模式每行保留幾秒
    inline float ChannelSeconds(Channel C) { return C == Channel::System ? 6.f : (C == Channel::World ? 12.f : 8.f); }

    struct FMessageDef
    {
        std::string Id;
        Channel     Ch = Channel::System;
        std::string Template;        // 含 {參數}
        float       Seconds = 0.f;   // 0＝用頻道預設
        float       Cooldown = 1.f;  // 同 Id 這麼多秒內不重複
        bool        bBanner = false; // 世界事件：頂端橫幅
    };

    inline const std::vector<FMessageDef>& Table()
    {
        static const std::vector<FMessageDef> T = []
        {
            std::vector<FMessageDef> V;
            auto Sys = [&](const char* Id, const char* Tpl, float Cd = 1.f) { V.push_back({ Id, Channel::System, Tpl, 0.f, Cd, false }); };
            // 系統提示
            Sys("equip_wrong_slot",    "這件物品不能裝在那個欄位");
            Sys("eat_interrupted",     "{why}");
            Sys("eat_full",            "吃不下");
            Sys("sleep_daytime",       "現在睡不著（夜晚 19:30～04:30 才能睡）");
            Sys("sleep_enemy_near",    "附近有敵人，睡不著");
            Sys("wake_reason",         "{why}");
            Sys("respawn_set",         "已設定重生點（死亡後會在這張床旁重生）");
            Sys("respawn_bed_missing", "你的床不見了，改在世界出生點重生");
            Sys("autolock_on",         "自動鎖定：開");
            Sys("autolock_off",        "自動鎖定：關");
            Sys("shop_closed",         "已收攤（營業時間 {hours}）");
            Sys("mine_blocked",        "採集力不足：範圍內的「{mat}」挖不動", 3.f);
            Sys("mine_slow",           "工具不太適合這種材質：挖得比較慢（匹配 {pct}%）", 3.f);
            // 捕捉（2027-01-02；docs/plan-生物捕捉系統.md）
            Sys("capture_no_power",     "捕捉力不足：{name} 的捕捉限制高於你的捕捉力");
            Sys("capture_wrong_device", "{name}：{why}");
            Sys("capture_space_full",   "眷屬空間已滿（{count}／{cap}）");
            Sys("capture_success",      "你捕捉了 {name}");
            Sys("capture_fail",         "{name} 掙脫了（第 {shake} 次收緊時）");
            Sys("net_too_weak",         "網太鬆，抓不住 {name}（網力不足）");
            Sys("capture_not_capturable","{name} 無法被捕捉");
            // 附近發生的事（NPC 切磋；你 2027-01-02 同意歸附近）
            V.push_back({ "spar_start", Channel::Nearby, "{who}：{line}（切磋開始，HP 降到 20% 就結束）", 0.f, 1.f, false });
            V.push_back({ "spar_end",   Channel::Nearby, "{text}", 0.f, 1.f, false });
            // 世界重大事件：目前只有這一個（文字屬世界觀，之後會調整）
            V.push_back({ "soul_descent", Channel::World, "最璀璨的靈魂降臨在這個世界", 12.f, 0.f, true });
            return V;
        }();
        return T;
    }

    inline const FMessageDef* Find(const std::string& Id)
    {
        for (const FMessageDef& D : Table()) if (D.Id == Id) return &D;
        return nullptr;
    }

    using Args = std::vector<std::pair<std::string, std::string>>;

    // 把樣板裡的 {名稱} 換成參數；沒給的參數保留原樣（方便看出漏傳）
    inline std::string Format(const std::string& Template, const Args& A)
    {
        std::string Out = Template;
        for (const auto& P : A)
        {
            const std::string Key = "{" + P.first + "}";
            size_t Pos = 0;
            while ((Pos = Out.find(Key, Pos)) != std::string::npos) { Out.replace(Pos, Key.size(), P.second); Pos += P.second.size(); }
        }
        return Out;
    }

    // 冷卻：同一個 Id 在 Cooldown 秒內只放行一次。時間倒退（讀檔、換關）時重新放行。
    class FCooldown
    {
    public:
        bool Allow(const std::string& Id, double Now, float Cooldown)
        {
            auto It = Last.find(Id);
            if (It != Last.end() && Now >= It->second && Now - It->second < static_cast<double>(Cooldown)) return false;
            Last[Id] = Now;
            return true;
        }
        void Reset() { Last.clear(); }
    private:
        std::map<std::string, double> Last;
    };
}
