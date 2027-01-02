#ifndef UE_MODULE_NAME   // 獨立測試程式（有 main，用 g++ 跑），不進 UBT 編譯
// 把 BroadcastModel.h 的訊息表輸出成 JSON（給 scripts/build_broadcast_tab.py 寫進設定集）。
#include "BroadcastModel.h"
#include <cstdio>
using namespace Broadcast;
int main()
{
    std::printf("{\"channels\":[");
    const Channel Cs[3] = { Channel::System, Channel::Nearby, Channel::World };
    for (int i = 0; i < 3; ++i) { FRGB C = ChannelColor(Cs[i]); std::printf("%s{\"id\":%d,\"tag\":\"%s\",\"color\":\"#%02x%02x%02x\",\"seconds\":%.0f}", i ? "," : "", (int)Cs[i], ChannelTag(Cs[i]), int(C.R * 255.f + .5f), int(C.G * 255.f + .5f), int(C.B * 255.f + .5f), double(ChannelSeconds(Cs[i]))); }
    std::printf("],\"messages\":[");
    bool First = true;
    for (const FMessageDef& D : Table()) { std::printf("%s{\"id\":\"%s\",\"channel\":%d,\"template\":\"%s\",\"cooldown\":%.1f,\"banner\":%s}", First ? "" : ",", D.Id.c_str(), (int)D.Ch, D.Template.c_str(), double(D.Cooldown), D.bBanner ? "true" : "false"); First = false; }
    std::printf("]}\n");
    return 0;
}
#endif
