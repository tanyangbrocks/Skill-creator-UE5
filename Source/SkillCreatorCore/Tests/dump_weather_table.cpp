#ifndef UE_MODULE_NAME   // 獨立測試程式（有 main，用 g++ 跑），不進 UBT 編譯
// 把預設天氣資料表輸出成 JSON（給 scripts/build_weather_tab.py 產生設定集的「天氣系統」分頁；資料只有 WeatherModel.h 一份）
#include "WeatherModel.h"
#include <cstdio>
using namespace Weather;
static void Str(const std::string& S) { std::printf("\""); for (char C : S) { if (C == '"' || C == '\\') std::printf("\\%c", C); else std::printf("%c", C); } std::printf("\""); }
int main()
{
    const FTable T = DefaultTable();
    std::printf("{\"eventChance\":%.2f,\"slotTicks\":%lld,\"defs\":[", double(T.EventChance), (long long)SlotTicks);
    for (size_t i = 0; i < T.Defs.size(); ++i)
    {
        const FWeatherDef& D = T.Defs[i];
        std::printf("%s{\"id\":", i ? "," : ""); Str(D.Id); std::printf(",\"name\":"); Str(D.Name);
        std::printf(",\"event\":%s,\"temp\":[%.2f,%.2f],\"humid\":[%.2f,%.2f],\"altMin\":%.2f,\"altOrClimate\":%s,\"weight\":%.1f,\"durSec\":[%.0f,%.0f],\"biomes\":[",
            D.Group == EGroup::Event ? "true" : "false", double(D.TempMin), double(D.TempMax), double(D.HumidMin), double(D.HumidMax), double(D.AltitudeMin), D.bAltitudeOrClimate ? "true" : "false", double(D.Weight),
            double(D.DurationMin) / 20.0, double(D.DurationMax) / 20.0);
        for (size_t b = 0; b < D.BiomeIds.size(); ++b) { std::printf("%s", b ? "," : ""); Str(D.BiomeIds[b]); }
        std::printf("],\"override\":"); Str(D.AmbientOverride);
        std::printf(",\"cloud\":%.2f,\"wind\":%.1f,\"gust\":%.1f,\"humidDelta\":%.2f,\"tempDelta\":%.1f,\"uv\":%.2f,\"aqi\":%.0f,\"vis\":%.2f,\"speed\":%.2f,\"precip\":%d,\"sky\":%s,\"visual\":",
            double(D.CloudCover), double(D.WindBase), double(D.WindGust), double(D.HumidDelta), double(D.TempDeltaC), double(D.UvMul), double(D.AqiDelta), double(D.Visibility), double(D.MoveSpeedMul), D.PrecipKind, D.bNeedsSkyExposure ? "true" : "false");
        Str(D.Visual); std::printf(",\"effects\":[");
        for (size_t e = 0; e < D.Effects.size(); ++e) { const FEffect& F = D.Effects[e]; std::printf("%s{\"kind\":", e ? "," : ""); Str(F.Kind); std::printf(",\"id\":"); Str(F.Id); std::printf(",\"a\":%.2f,\"b\":%.2f,\"c\":%.2f}", double(F.A), double(F.B), double(F.C)); }
        std::printf("],\"tags\":[");
        for (size_t g = 0; g < D.Tags.size(); ++g) { std::printf("%s", g ? "," : ""); Str(D.Tags[g]); }
        std::printf("]}");
    }
    std::printf("]}\n");
    return 0;
}
#endif
