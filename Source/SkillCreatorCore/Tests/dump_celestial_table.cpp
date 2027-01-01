#ifndef UE_MODULE_NAME   // 獨立測試程式（有 main，用 g++ 跑），不進 UBT 編譯
// 把 CelestialModel.h 的預設資料表輸出成 JSON（給 scripts/build_celestial_tab.py 寫進設定集；資料只有一份）。
#include "CelestialModel.h"
#include <cstdio>
using namespace Celestial;
static void Col(const FColor& C) { std::printf("\"#%02x%02x%02x\"", int(C.R * 255.f + .5f), int(C.G * 255.f + .5f), int(C.B * 255.f + .5f)); }
int main()
{
    const FTable T = DefaultTable();
    std::printf("{\"suns\":[");
    for (size_t i = 0; i < T.Suns.size(); ++i) { const FSunDef& S = T.Suns[i];
        std::printf("%s{\"id\":\"%s\",\"name\":\"%s\",\"element\":\"%s\",\"shape\":\"%s\",\"symbol\":\"%s\",\"color\":", i ? "," : "", S.Id.c_str(), S.Name.c_str(), S.Element.c_str(), S.Shape.c_str(), S.Symbol.c_str());
        Col(S.Color); std::printf(",\"period\":%d,\"duty\":%d,\"phase\":%d,\"rise\":%.1f,\"span\":%.2f,\"peak\":%.2f}", S.Period, S.Duty, S.Phase, double(S.RiseOffsetH), double(S.SpanFrac), double(S.PeakElev)); }
    std::printf("],\"gods\":[");
    for (size_t i = 0; i < T.Gods.size(); ++i) { const FGodDef& G = T.Gods[i];
        std::printf("%s{\"id\":\"%s\",\"name\":\"%s\",\"domain\":\"%s\",\"demon\":%s,\"blessing\":\"%s\",\"color\":", i ? "," : "", G.Id.c_str(), G.Name.c_str(), G.Domain.c_str(), G.bDemon ? "true" : "false", G.Blessing.c_str());
        Col(G.Color); std::printf(",\"stars\":[");
        for (size_t k = 0; k < G.Stars.size(); ++k) std::printf("%s[%.2f,%.2f]", k ? "," : "", double(G.Stars[k].first), double(G.Stars[k].second));
        std::printf("],\"lines\":[");
        for (size_t k = 0; k < G.Lines.size(); ++k) std::printf("%s[%d,%d]", k ? "," : "", G.Lines[k].first, G.Lines[k].second);
        std::printf("]}"); }
    const FMoonRule& M = T.Moon;
    std::printf("],\"moon\":{\"base\":%.1f,\"wobble\":%.2f,\"wobblePeriod\":%.1f,\"dark\":%.2f,\"full\":%.2f,\"fullGod\":\"%s\",\"name\":\"%s\",\"lore\":\"%s\",\"conjPeriod\":%d,\"conjDay\":%d},\"effects\":[", double(M.BasePeriodDays), double(M.Wobble), double(M.WobblePeriodDays), double(M.DarkIllum), double(M.FullIllum), M.FullMoonGodId.c_str(), M.Name.c_str(), M.Lore.c_str(), M.ConjunctionPeriodDays, M.ConjunctionDay);
    for (size_t i = 0; i < T.Effects.size(); ++i) { const FEffectDef& E = T.Effects[i]; std::printf("%s{\"id\":\"%s\",\"name\":\"%s\",\"stat\":\"%s\",\"value\":%.2f,\"desc\":\"%s\"}", i ? "," : "", E.Id.c_str(), E.Name.c_str(), E.Stat.c_str(), double(E.Value), E.Desc.c_str()); }
    std::printf("]}\n");
    return 0;
}
#endif
