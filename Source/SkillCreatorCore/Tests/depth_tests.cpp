#ifndef UE_MODULE_NAME   // 獨立測試程式（有 main，用 g++ 跑），不進 UBT 編譯
// 地下深度帶規則層測試（純 C++，g++ 跑：sh Source/SkillCreatorCore/Tests/run_depth_tests.sh）
#include "DepthBands.h"
#include <cstdio>
using namespace Depth;
static int Fail = 0, Pass = 0;
#define CHECK(c, m) do { if (c) ++Pass; else { ++Fail; std::printf("  [失敗] %s\n", m); } } while (0)

// 世界高度 192 tile、1 格＝6 tile（同目前 Grain 6）；地表 Y＝48（25%）
static FReading Rd(float BodyY, bool bSkyExposed, float SurfaceY = 48.f) { FReading R; R.BodyY = BodyY; R.WorldHeight = 192.f; R.SurfaceY = SurfaceY; R.UnitTiles = 6.f; R.bSkyExposed = bSkyExposed; return R; }

int main()
{
    const FTable T = DefaultTable();
    // 1 查表與優先序
    CHECK(T.Bands[size_t(BandAt(T, 0.10f))].Id == "shallow", "0.10 是淺層地下");
    CHECK(T.Bands[size_t(BandAt(T, 0.40f))].Id == "mine", "0.40 是礦坑帶");
    CHECK(T.Bands[size_t(BandAt(T, 0.50f))].Id == "aquifer", "0.50 地下水層蓋過礦坑帶（優先序高）");
    CHECK(T.Bands[size_t(BandAt(T, 0.60f))].Id == "mine", "0.60 回到礦坑帶");
    CHECK(T.Bands[size_t(BandAt(T, 0.70f))].Id == "caverns" && T.Bands[size_t(BandAt(T, 0.90f))].Id == "deep" && T.Bands[size_t(BandAt(T, 0.99f))].Id == "core", "地穴、深層、核心");
    CHECK(BandAt(T, 1.5f) < 0 && BandAt(T, -0.1f) < 0, "範圍外查不到");
    // 2 深度與比例
    { const FReading R = Rd(96.f, false); CHECK(std::fabs(DepthUnits(R) - 8.f) < 1e-4f && std::fabs(Fraction(R) - 0.5f) < 1e-4f, "身體 Y＝96、地表 48、1 格＝6 tile → 深 8 格、比例 0.5"); }
    // 3 進入地下需要：夠深＋頭頂有遮蔽＋持續 0.75 秒
    { FTracker K; double Now = 0; K.Update(T, Rd(40.f, true), Now);
      CHECK(!K.IsUnderground() && K.GetBand() < 0, "地表上不在地下");
      for (int i = 0; i < 10; ++i) { Now += 0.1; K.Update(T, Rd(90.f, true), Now); }   // 夠深但頭頂是天空（深坑）
      CHECK(!K.IsUnderground(), "開放深坑（頭頂沒遮蔽）不算在地下");
      for (int i = 0; i < 4; ++i) { Now += 0.1; K.Update(T, Rd(90.f, false), Now); }
      CHECK(!K.IsUnderground(), "進入地下要持續 0.75 秒（0.4 秒還不算）");
      for (int i = 0; i < 6; ++i) { Now += 0.1; K.Update(T, Rd(90.f, false), Now); }
      CHECK(K.IsUnderground() && K.GetBand() >= 0, "持續夠久就進入地下並有層");
      CHECK(T.Bands[size_t(K.GetBand())].Id == "aquifer", "Y＝90（0.47）落在地下水層（蓋過礦坑帶）"); }
    // 4 淺處不算（低於地表不到 3 格）
    { FTracker K; double Now = 0; for (int i = 0; i < 30; ++i) { Now += 0.1; K.Update(T, Rd(60.f, false), Now); }   // 深 2 格
      CHECK(!K.IsUnderground(), "低於地表 2 格（＜3）不算在地下"); }
    // 5 換層的遲滯：在礦坑／地穴邊界（0.65）附近來回晃，不會一直切
    { FTracker K; double Now = 0; for (int i = 0; i < 40; ++i) { Now += 0.1; K.Update(T, Rd(110.f, false), Now); }   // 0.573 礦坑
      const int Start = K.GetBand(); int Changes = 0;
      for (int i = 0; i < 200; ++i) { Now += 0.1; const float Y = (i % 2) ? 124.0f : 125.5f; K.Update(T, Rd(Y, false), Now); if (K.ChangedBand()) ++Changes; }   // 0.646／0.654 來回
      CHECK(Start >= 0 && Changes <= 1, "邊界 ±0.5 格來回晃，換層次數不超過 1"); }
    // 6 真的走過去會換層，且轉場進度 0→1
    { FTracker K; double Now = 0; for (int i = 0; i < 40; ++i) { Now += 0.1; K.Update(T, Rd(110.f, false), Now); }
      const int From = K.GetBand(); bool bChanged = false; float AlphaAtChange = -1.f;
      for (int i = 0; i < 60; ++i) { Now += 0.1; K.Update(T, Rd(140.f, false), Now); if (K.ChangedBand()) { bChanged = true; AlphaAtChange = K.GetTransitionAlpha(); } }   // 0.73 地穴
      CHECK(bChanged && K.GetBand() != From && T.Bands[size_t(K.GetBand())].Id == "caverns", "走到 0.73 換成地穴帶");
      CHECK(AlphaAtChange == 0.f && K.GetPrevBand() == From, "換層瞬間轉場進度 0、記得上一層");
      for (int i = 0; i < 40; ++i) { Now += 0.1; K.Update(T, Rd(140.f, false), Now); }
      CHECK(K.GetTransitionAlpha() >= 0.99f, "3 秒後轉場結束"); }
    // 7 離開地下：露出天空要持續 1.5 秒；混合值平滑
    { FTracker K; double Now = 0; for (int i = 0; i < 60; ++i) { Now += 0.1; K.Update(T, Rd(110.f, false), Now); }
      CHECK(K.IsUnderground() && K.GetUndergroundBlend() > 0.99f, "在地下且混合值 1");
      for (int i = 0; i < 10; ++i) { Now += 0.1; K.Update(T, Rd(110.f, true), Now); }   // 1.0 秒露天（走到洞口）
      CHECK(K.IsUnderground(), "露天 1 秒還算在地下（去彈跳 1.5 秒）");
      float Prev = 1.f; bool Mono = true;
      for (int i = 0; i < 40; ++i) { Now += 0.1; K.Update(T, Rd(110.f, true), Now); if (K.GetUndergroundBlend() > Prev + 1e-5f) Mono = false; Prev = K.GetUndergroundBlend(); }
      CHECK(!K.IsUnderground() && K.GetBand() < 0, "露天夠久就離開地下");
      CHECK(Mono && K.GetUndergroundBlend() < 0.01f, "混合值單調下降到 0（約 3 秒）"); }
    // 8 世界高度不同比例照算
    { FReading R; R.BodyY = 200.f; R.WorldHeight = 400.f; R.SurfaceY = 100.f; R.UnitTiles = 10.f; R.bSkyExposed = false; FTracker K; double Now = 0; for (int i = 0; i < 30; ++i) { Now += 0.1; K.Update(T, R, Now); }
      CHECK(K.IsUnderground() && T.Bands[size_t(K.GetBand())].Id == "aquifer", "Y＝200／高度 400＝0.5 → 地下水層"); }
    // 9 生成風格（資料）：各層有各自的洞穴與材質設定
    { const FGenStyle& Sh = StyleAt(T, 0.10f); CHECK(T.SurfaceGraceUnits >= 2.f && Sh.Tunnel < 0.02f, "離地表 2 格內不挖洞（全部層）、淺層洞較少");
      const FGenStyle& Aq = StyleAt(T, 0.50f); CHECK(Aq.FloodKind == 1 && Aq.FloodFrac > 0.5f, "地下水層：洞穴多半灌水");
      const FGenStyle& Ca = StyleAt(T, 0.75f); CHECK(Ca.Wide < 0.7f && Ca.WideYScale < 0.5f, "地穴帶：大廳多而高");
      const FGenStyle& De = StyleAt(T, 0.90f); CHECK(De.bAncientStone && De.FloodKind == 0, "深層帶：古岩、不灌水");
      const FGenStyle& Co = StyleAt(T, 0.97f); CHECK(Co.bAncientStone && Co.FloodKind == 2, "核心：古岩、部分灌岩漿");
      const FGenStyle& Out = StyleAt(T, 1.5f); CHECK(Out.Tunnel == 0.02f && Out.Wide == 0.75f && Out.FloodKind == 0, "查不到的層用舊版固定參數"); }
    std::printf("地下深度帶測試：%d 項通過，%d 項失敗\n", Pass, Fail);
    return Fail ? 1 : 0;
}
#endif
