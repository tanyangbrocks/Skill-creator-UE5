// 天氣模型測試（docs/plan-天氣系統.md；完整版在 Source/SkillCreatorCore/Tests/weather_tests.cpp，可用 g++ 跑）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "WeatherModel.h"
#include <map>
using namespace Weather;   // FTable、DefaultTable 另外寫全名：unity build 下會和 Depth:: 的同名項目衝突

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeatherModelTest, "SkillCreatorCore.Weather.Model",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FWeatherModelTest::RunTest(const FString&)
{
    const Weather::FTable T = Weather::DefaultTable();
    FClimate Desert; Desert.Temp = 0.8f; Desert.Humid = -0.5f; Desert.BiomeId = "Desert";
    FClimate Plain;  Plain.Temp = 0.2f;  Plain.Humid = 0.2f;  Plain.BiomeId = "Plain";
    FClimate Tundra; Tundra.Temp = -0.7f; Tundra.Humid = 0.f; Tundra.BiomeId = "SnowField";
    const FSample A = Weather::Query(T, 42, 3, -7, 123456, Plain), B = Weather::Query(T, 42, 3, -7, 123456, Plain);
    TestTrue(TEXT("決定性：同樣輸入同樣結果"), A.DominantIdx == B.DominantIdx && A.TemperatureC == B.TemperatureC);
    std::map<std::string, int> MD, MP, MT;
    for (int64_t Slot = 0; Slot < 2000; ++Slot)
        for (int64_t Off = 0; Off < SlotTicks; Off += 3000)
        {
            const int64_t Tk = Slot * SlotTicks + Off;
            const FSample D = Weather::Query(T, 7, 1, 1, Tk, Desert), P = Weather::Query(T, 7, 1, 1, Tk, Plain), U = Weather::Query(T, 7, 1, 1, Tk, Tundra);
            if (D.DominantIdx >= 0) MD[T.Defs[size_t(D.DominantIdx)].Id]++;
            if (P.DominantIdx >= 0) MP[T.Defs[size_t(P.DominantIdx)].Id]++;
            if (U.DominantIdx >= 0) MT[T.Defs[size_t(U.DominantIdx)].Id]++;
        }
    TestTrue(TEXT("沙漠會有沙塵暴"), MD.count("sandstorm") > 0);
    TestTrue(TEXT("草原與雪原沒有沙塵暴"), MP.count("sandstorm") == 0 && MT.count("sandstorm") == 0);
    TestTrue(TEXT("暴風雪只在雪原"), MT.count("blizzard") > 0 && MP.count("blizzard") == 0 && MD.count("blizzard") == 0);
    TestTrue(TEXT("沙漠不下雨不下雪"), MD.count("light_rain") == 0 && MD.count("heavy_rain") == 0 && MD.count("snow") == 0);
    TestTrue(TEXT("草原有晴、陰、大風、小雨"), MP.count("clear") && MP.count("overcast") && MP.count("windy") && MP.count("light_rain"));
    const FSample Forced = Weather::Query(T, 1, 0, 0, 5000, Desert, T.Find("heavy_rain"), 1.f);
    TestTrue(TEXT("強制暴雨：降水強度 1、降雨機率 ≥ 90%"), Forced.PrecipKind == 1 && Forced.PrecipIntensity > 0.99f && Forced.RainChancePct > 90.f);
    return true;
}
#endif
