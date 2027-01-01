#ifndef UE_MODULE_NAME   // 獨立測試程式（有 main，用 g++ 跑），不進 UBT 編譯
// 天氣模型規則層測試（純 C++，用 g++ 跑：sh Source/SkillCreatorCore/Tests/run_weather_tests.sh）
#include "WeatherModel.h"
#include <cstdio>
#include <map>
using namespace Weather;
static int Fail = 0, Pass = 0;
#define CHECK(c, m) do { if (c) ++Pass; else { ++Fail; std::printf("  [失敗] %s\n", m); } } while (0)

static FClimate Clim(float T, float H, const char* Biome) { FClimate C; C.Temp = T; C.Humid = H; C.BiomeId = Biome; return C; }

int main()
{
    const FTable T = DefaultTable();
    const FClimate Desert = Clim(0.8f, -0.5f, "Desert"), Tundra = Clim(-0.7f, 0.f, "SnowField"), Plain = Clim(0.2f, 0.2f, "Plain"),
                   Jungle = Clim(0.8f, 0.8f, "Jungle"), Badlands = Clim(0.7f, 0.45f, "Badlands"), Cold = Clim(-0.5f, 0.f, "Steppe");
    // 1 決定性
    { const FSample A = Query(T, 42, 3, -7, 123456, Plain), B = Query(T, 42, 3, -7, 123456, Plain);
      CHECK(A.DominantIdx == B.DominantIdx && A.TemperatureC == B.TemperatureC && A.WindDirDeg == B.WindDirDeg, "同樣輸入得到同樣結果"); }
    // 2 不同種子／格不會全部相同
    { int Diff = 0; for (int64_t Slot = 0; Slot < 200; ++Slot) { if (Query(T, 1, 0, 0, Slot * SlotTicks + 6000, Plain).DominantIdx != Query(T, 2, 0, 0, Slot * SlotTicks + 6000, Plain).DominantIdx) ++Diff; }
      CHECK(Diff > 20, "不同種子的天氣序列不同"); }
    // 3 統計各氣候出現過的天氣
    auto Seen = [&](const FClimate& C) { std::map<std::string, int> M; for (int64_t Slot = 0; Slot < 3000; ++Slot) for (int64_t Off = 0; Off < SlotTicks; Off += 1500) { const FSample S = Query(T, 7, 1, 1, Slot * SlotTicks + Off, C); if (S.DominantIdx >= 0) M[T.Defs[size_t(S.DominantIdx)].Id]++; } return M; };
    const auto MD = Seen(Desert), MT = Seen(Tundra), MP = Seen(Plain), MJ = Seen(Jungle), MB = Seen(Badlands), MC = Seen(Cold);
    CHECK(MD.count("sandstorm") && MD.at("sandstorm") > 0, "沙漠會有沙塵暴");
    CHECK(MB.count("sandstorm") && MB.at("sandstorm") > 0, "惡地會有沙塵暴");
    CHECK(!MP.count("sandstorm") && !MJ.count("sandstorm") && !MT.count("sandstorm") && !MC.count("sandstorm"), "草原、叢林、雪原、草原冷區不會有沙塵暴");
    CHECK(MT.count("blizzard") && MT.at("blizzard") > 0, "平坦雪原會有暴風雪");
    CHECK(!MP.count("blizzard") && !MD.count("blizzard") && !MJ.count("blizzard") && !MC.count("blizzard"), "暴風雪只在極寒的雪原（草原冷區 Steppe 不會）");
    CHECK(!MD.count("snow") && !MD.count("light_rain") && !MD.count("heavy_rain") && !MD.count("thunderstorm"), "沙漠不下雨不下雪不打雷暴（只有乾燥雷暴）");
    CHECK(MD.count("dry_thunderstorm") && MD.at("dry_thunderstorm") > 0, "沙漠有乾燥雷暴");
    CHECK(!MT.count("light_rain") && !MT.count("heavy_rain") && !MT.count("thunderstorm") && !MT.count("scorching_sun"), "雪原不下雨、沒有雷暴與大太陽");
    CHECK(MJ.count("heavy_rain") && MJ.at("heavy_rain") > 0, "叢林有暴雨");
    CHECK(MP.count("light_rain") && MP.count("clear") && MP.count("overcast") && MP.count("windy"), "草原有小雨、晴、陰、大風");
    CHECK(MD.count("scorching_sun") && !MT.count("scorching_sun"), "大太陽只在高溫地區");
    // 4 連續性：相鄰 tick 的氣象量不能跳
    { float MaxJumpT = 0.f, MaxJumpW = 0.f, MaxJumpC = 0.f; FSample Prev = Query(T, 9, 0, 0, 0, Jungle);
      for (int64_t Tk = 1; Tk < SlotTicks * 120; Tk += 20) { const FSample S = Query(T, 9, 0, 0, Tk, Jungle); MaxJumpT = std::fmax(MaxJumpT, std::fabs(S.TemperatureC - Prev.TemperatureC)); MaxJumpW = std::fmax(MaxJumpW, std::fabs(S.WindSpeed - Prev.WindSpeed)); MaxJumpC = std::fmax(MaxJumpC, std::fabs(S.CloudCover - Prev.CloudCover)); Prev = S; }
      CHECK(MaxJumpT < 1.5f, "氣溫每秒變化小於 1.5°C（無突跳）"); CHECK(MaxJumpC < 0.5f, "雲量每秒變化小於 0.5"); CHECK(MaxJumpW < 6.f, "風速每秒變化小於 6"); }
    // 5 數值範圍
    { bool Ok = true; for (int64_t Tk = 0; Tk < SlotTicks * 300; Tk += 997) for (const FClimate* C : { &Desert, &Tundra, &Plain, &Jungle }) { const FSample S = Query(T, 5, 2, 2, Tk, *C);
        if (S.Humidity < 0.f || S.Humidity > 1.f || S.UvIndex < 0.f || S.UvIndex > 15.f || S.Aqi < 0.f || S.Aqi > 500.f || S.WindSpeed < 0.f || S.WindDirDeg < 0.f || S.WindDirDeg >= 360.f || S.RainChancePct < 0.f || S.RainChancePct > 100.f || S.Visibility <= 0.f || S.Visibility > 1.f || S.EventIntensity < 0.f || S.EventIntensity > 1.f) Ok = false; }
      CHECK(Ok, "濕度 0～1、UV 0～15、空氣品質 0～500、風向 0～360、降雨機率 0～100、能見度 (0,1]、強度 0～1"); }
    // 6 紫外線：夜晚為 0、正午晴天高於陰天
    { const FSample Night = Query(T, 1, 0, 0, 1000, Plain); CHECK(Night.UvIndex == 0.f && !Night.bIsDay, "夜晚紫外線 0");
      int64_t Noon = 14400; float MaxClear = 0.f, MaxOver = 100.f;
      for (int64_t Slot = 0; Slot < 2000; ++Slot) { const int64_t Tk = Slot * TicksPerDay + Noon; const FSample S = Query(T, 3, 0, 0, Tk, Plain); if (S.DominantIdx >= 0 && T.Defs[size_t(S.DominantIdx)].Id == "clear") MaxClear = std::fmax(MaxClear, S.UvIndex); if (S.DominantIdx >= 0 && T.Defs[size_t(S.DominantIdx)].Id == "overcast") MaxOver = std::fmin(MaxOver, S.UvIndex); }
      CHECK(MaxClear > 8.f, "晴天正午 UV 高（>8）"); CHECK(MaxOver < MaxClear, "陰天正午 UV 低於晴天"); }
    // 7 沙塵暴：空氣品質很差、能見度低；大風天空氣品質較好
    { float WorstAqi = 0.f, MinVis = 1.f; for (int64_t Tk = 0; Tk < SlotTicks * 3000; Tk += 1499) { const FSample S = Query(T, 7, 1, 1, Tk, Desert); if (S.DominantIdx >= 0 && T.Defs[size_t(S.DominantIdx)].Id == "sandstorm" && S.EventIntensity > 0.95f) { WorstAqi = std::fmax(WorstAqi, S.Aqi); MinVis = std::fmin(MinVis, S.Visibility); } }
      CHECK(WorstAqi > 200.f, "沙塵暴最盛時空氣品質 > 200（不健康以上）"); CHECK(MinVis < 0.6f, "沙塵暴最盛時能見度 < 0.6"); }
    // 8 降雨機率：沙漠永遠 0；雨中接近 100；雨前有提高
    { bool DesertZero = true; for (int64_t Tk = 0; Tk < SlotTicks * 500; Tk += 2003) if (Query(T, 7, 1, 1, Tk, Desert).RainChancePct != 0.f) DesertZero = false; CHECK(DesertZero, "沙漠降雨機率恆為 0");
      bool RainHigh = true, SawRain = false; for (int64_t Tk = 0; Tk < SlotTicks * 2000; Tk += 1009) { const FSample S = Query(T, 7, 1, 1, Tk, Jungle); if (S.PrecipKind == 1 && S.PrecipIntensity > 0.9f) { SawRain = true; if (S.RainChancePct < 90.f) RainHigh = false; } }
      CHECK(SawRain && RainHigh, "下雨最盛時降雨機率 ≥ 90%"); }
    // 9 風向平滑：相鄰 1 秒變化 < 30 度
    { float MaxD = 0.f; float Prev = WindDirection(1, 0, 0, 0); for (int64_t Tk = 20; Tk < 200000; Tk += 20) { float Cur = WindDirection(1, 0, 0, Tk); float D = std::fabs(Cur - Prev); if (D > 180.f) D = 360.f - D; MaxD = std::fmax(MaxD, D); Prev = Cur; } CHECK(MaxD < 30.f, "風向每秒轉動小於 30 度"); }
    // 10 事件的強度包絡與時段界線：事件不跨時段
    { bool Ok = true; for (int64_t Slot = 0; Slot < 3000; ++Slot) { const FSlotPlan P = PlanSlot(T, 7, 0, 0, Slot, Jungle); if (P.EventIdx >= 0 && (P.EventStart < 0 || P.EventStart + P.EventDur > SlotTicks)) Ok = false; } CHECK(Ok, "事件不會跨出時段"); }
    // 10b 強制天氣與混合
    { const int Rain = T.Find("heavy_rain"); const FSample F = Query(T, 1, 0, 0, 5000, Desert, Rain, 1.f);
      CHECK(F.DominantIdx == Rain && F.PrecipKind == 1 && F.PrecipIntensity > 0.99f && F.RainChancePct > 90.f, "強制暴雨：主天氣、降水強度與降雨機率");
      CHECK(T.Defs[size_t(F.AmbientIdx)].Id == "overcast", "強制暴雨時底色為陰天"); }
    { const FSample A = Query(T, 1, 0, 0, 5000, Desert, T.Find("sandstorm"), 1.f), B = Query(T, 1, 0, 0, 5000, Plain, -1);
      const FSample M = Blend(A, B, 0.5f); CHECK(M.Visibility > A.Visibility && M.Visibility < B.Visibility + 1e-4f, "交界混合：能見度介於兩者之間");
      CHECK(Blend(A, B, 0.f).DominantIdx == A.DominantIdx && Blend(A, B, 1.f).DominantIdx == B.DominantIdx, "混合權重 0／1 等於原樣本"); }
    // 11 標籤與標示
    CHECK(std::string(AqiLabel(30.f)) == "良好" && std::string(AqiLabel(260.f)) == "非常不健康", "空氣品質標示");
    CHECK(std::string(UvLabel(9.f)) == "過量" && std::string(WindDirLabel(0.f)) == "北" && std::string(WindDirLabel(92.f)) == "東", "紫外線與風向標示");
    std::printf("天氣模型測試：%d 項通過，%d 項失敗\n", Pass, Fail);
    return Fail ? 1 : 0;
}
#endif
