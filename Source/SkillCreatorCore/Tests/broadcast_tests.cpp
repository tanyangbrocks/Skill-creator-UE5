#ifndef UE_MODULE_NAME   // 獨立測試程式（有 main，用 g++ 跑），不進 UBT 編譯
#include "BroadcastModel.h"
#include <cstdio>
#include <set>
static int Fails = 0, Passes = 0;
#define CHECK(c) do { if (c) ++Passes; else { ++Fails; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
using namespace Broadcast;
int main()
{
    // 訊息表：Id 不重複、有樣板、頻道正確
    std::set<std::string> Ids; int Sys = 0, Near = 0, World = 0;
    for (const FMessageDef& D : Table())
    {
        CHECK(!D.Id.empty() && !D.Template.empty()); CHECK(Ids.insert(D.Id).second);
        if (D.Ch == Channel::System) ++Sys; else if (D.Ch == Channel::Nearby) ++Near; else ++World;
    }
    CHECK(Sys == 20 && Near == 2 && World == 1);
    // 世界事件：最璀璨的靈魂降臨
    const FMessageDef* S = Find("soul_descent");
    CHECK(S && S->Ch == Channel::World && S->bBanner && S->Template == "最璀璨的靈魂降臨在這個世界" && S->Cooldown == 0.f);
    CHECK(Find("nope") == nullptr);
    // 三種顏色不同
    auto Same = [](FRGB A, FRGB B) { return A.R == B.R && A.G == B.G && A.B == B.B; };
    CHECK(!Same(ChannelColor(Channel::System), ChannelColor(Channel::Nearby)) && !Same(ChannelColor(Channel::System), ChannelColor(Channel::World)) && !Same(ChannelColor(Channel::Nearby), ChannelColor(Channel::World)));
    CHECK(std::string(ChannelTag(Channel::System)) == "系統" && std::string(ChannelTag(Channel::World)) == "世界" && std::string(ChannelTag(Channel::Nearby)) == "附近");
    CHECK(ChannelSeconds(Channel::World) > ChannelSeconds(Channel::Nearby) && ChannelSeconds(Channel::Nearby) > ChannelSeconds(Channel::System));
    // 樣板填入
    CHECK(Format("已收攤（營業時間 {hours}）", { { "hours", "08:00～18:00" } }) == "已收攤（營業時間 08:00～18:00）");
    CHECK(Format("{who}：{line}", { { "who", "艾拉" }, { "line", "來切磋！" } }) == "艾拉：來切磋！");
    CHECK(Format("{a}{a}", { { "a", "x" } }) == "xx");
    CHECK(Format("採集力不足：「{mat}」{pct}%", { { "mat", "Ore_Iron" } }) == "採集力不足：「Ore_Iron」{pct}%");   // 沒給的參數保留原樣
    CHECK(Format("無參數", {}) == "無參數");
    // 每個有 {參數} 的樣板，給齊參數後不留下 { }
    {
        const Args All = { { "why", "a" }, { "hours", "b" }, { "mat", "c" }, { "pct", "5" }, { "name", "n" }, { "why", "w" }, { "count", "1" }, { "cap", "2" }, { "shake", "3" }, { "who", "d" }, { "line", "e" }, { "text", "f" } };
        for (const FMessageDef& D : Table()) { const std::string R = Format(D.Template, All); CHECK(R.find('{') == std::string::npos && R.find('}') == std::string::npos); }
    }
    // 冷卻
    FCooldown C;
    CHECK(C.Allow("mine_slow", 10.0, 3.f)); CHECK(!C.Allow("mine_slow", 11.0, 3.f)); CHECK(!C.Allow("mine_slow", 12.9, 3.f)); CHECK(C.Allow("mine_slow", 13.1, 3.f));
    CHECK(C.Allow("eat_full", 11.0, 1.f));                          // 不同 Id 互不影響
    CHECK(C.Allow("soul_descent", 20.0, 0.f) && C.Allow("soul_descent", 20.0, 0.f));   // 冷卻 0＝永遠放行
    CHECK(C.Allow("mine_slow", 1.0, 3.f));                          // 時間倒退（讀檔）重新放行
    C.Reset(); CHECK(C.Allow("eat_full", 0.0, 1.f));
    std::printf("broadcast tests: %d passed, %d failed\n", Passes, Fails);
    return Fails ? 1 : 0;
}
#endif
