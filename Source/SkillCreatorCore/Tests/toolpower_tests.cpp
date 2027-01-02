#ifndef UE_MODULE_NAME   // 獨立測試程式（有 main，用 g++ 跑），不進 UBT 編譯
#include "ToolPower.h"
#include <cstdio>
#include <cmath>
static int Fails = 0, Passes = 0;
#define CHECK(c) do { if (c) ++Passes; else { ++Fails; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
using namespace ToolPower;
static bool Near(float A, float B, float E = 0.001f) { return std::fabs(A - B) <= E; }
int main()
{
    FContext C;
    CHECK(Apply("capture", 0.45f, C) == 0.45f && Apply("pick", 0.55f, C) == 0.55f);          // 沒有任何修飾＝原樣
    CHECK(Apply("capture", 0.f, C) == 0.f && Apply("pick", 0.f, C) == 0.f);                  // 沒工具不會憑空生力
    C.Tags = { "hunter_gloves" }; CHECK(Near(Apply("capture", 0.45f, C), 0.50f)); CHECK(Apply("pick", 0.55f, C) == 0.55f);   // 裝備只影響對應的力
    C.Weather = "light_rain"; CHECK(Near(Apply("capture", 0.45f, C), (0.45f + 0.05f) * 0.9f));   // 先加後乘
    FContext R; R.Weather = "heavy_rain"; CHECK(Near(Apply("net", 0.45f, R), 0.45f * 0.85f));
    FContext W; W.Weather = "windy"; CHECK(Near(Apply("net", 0.45f, W), 0.40f));
    FContext B; B.Weather = "blizzard"; CHECK(Near(Apply("pick", 0.60f, B), 0.54f) && Near(Apply("drill", 0.60f, B), 0.54f) && Apply("capture", 0.6f, B) == 0.6f);
    FContext S; S.Statuses = { "Blind", "Dizzy" }; CHECK(Near(Apply("capture", 0.45f, S), 0.25f));   // 狀態可疊加
    S.Statuses = { "Focus" }; CHECK(Near(Apply("capture", 0.45f, S), 0.50f));
    FContext L; L.Statuses = { "Blind", "Dizzy" }; CHECK(Apply("capture", 0.1f, L) == 0.f);        // 不會變負
    CHECK(Apply("nope", 0.5f, C) == 0.5f);
    // 自訂修飾表
    std::vector<FModifier> M = { { "pick", "測試夜間", 0.1f, 1.f, "", "", "", true } };
    FContext N; CHECK(Apply("pick", 0.5f, N, M) == 0.5f); N.bNight = true; CHECK(Near(Apply("pick", 0.5f, N, M), 0.6f));
    std::printf("toolpower tests: %d passed, %d failed\n", Passes, Fails);
    return Fails ? 1 : 0;
}
#endif
