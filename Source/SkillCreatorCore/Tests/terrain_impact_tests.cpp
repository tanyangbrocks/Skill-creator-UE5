#include "TerrainImpactModel.h"
#include <cstdio>
static int Fails = 0, Passes = 0;
#define CHECK(c) do { if (c) ++Passes; else { ++Fails; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
using namespace TerrainHit;
static bool Near(float A, float B, float E = 0.02f) { return std::fabs(A - B) <= E; }
int main()
{
    // tile 座標：向下＝+Y
    CHECK(IsFromAbove(0, 1, 0, 0, 1, 0));
    CHECK(IsFromAbove(1, 1, 0, 0, 1, 0));                 // 剛好 45°（邊界算碾壓）
    CHECK(!IsFromAbove(1, 0.9f, 0, 0, 1, 0));
    CHECK(!IsFromAbove(1, 0, 0, 0, 1, 0));
    CHECK(!IsFromAbove(0, -1, 0, 0, 1, 0));
    CHECK(!IsFromAbove(0, 0, 0, 0, 1, 0));                // 零向量
    CHECK(IsFromAbove(0.5f, 2, 0.5f, 0, 1, 0));
    CHECK(FormForImpact("", true) == "crush");
    CHECK(FormForImpact("", false) == "impact");
    CHECK(FormForImpact("slash", true) == "slash");
    CHECK(FormForImpact("explosion", false) == "explosion");

    const FHit A = KineticToImpact(70.f, std::sqrt(2.f * 30.f * 10.f));   // 70 kg 從 10 格掉下（g=30）
    CHECK(Near(A.Energy, 21000.f, 100.f));
    CHECK(Near(A.Strength, 1.75f, 0.02f) && A.bSend);
    CHECK(Near(A.RadiusUnits, 0.82f, 0.01f));
    CHECK(Near(KineticToImpact(70.f, std::sqrt(2.f * 30.f * 20.f)).Strength, 3.5f, 0.02f));
    CHECK(Near(KineticToImpact(70.f, std::sqrt(2.f * 30.f * 30.f)).Strength, 5.25f, 0.05f));
    const FHit D = KineticToImpact(5.f, 20.f);
    CHECK(Near(D.Energy, 1000.f, 0.5f) && Near(D.Strength, 0.083f, 0.005f) && !D.bSend);
    CHECK(KineticToImpact(1.f, 0.f).Energy == 0.f && !KineticToImpact(1.f, 0.f).bSend);
    const FHit F = KineticToImpact(5000.f, 200.f);
    CHECK(F.Strength == MaxStrength && F.Force == MaxForce);
    CHECK(KineticToImpact(-5.f, 10.f).Energy == 0.f);
    CHECK(Near(KineticToImpact(500.f, 1.f).RadiusUnits, 1.52f, 0.01f));
    CHECK(RadiusTiles(0.82f, 6) == 5);
    CHECK(RadiusTiles(0.01f, 6) == 1);
    CHECK(RadiusTiles(0.82f, 16) == 13);

    FGate G;
    CHECK(CheckBudget(G, 0.f, 5) != nullptr);
    CHECK(CheckBudget(G, 0.f, 4) == nullptr);
    int Sent = 0;
    for (int i = 0; i < 40; ++i) if (CheckBudget(G, 0.5f, 1) == nullptr) ++Sent;
    CHECK(Sent == MaxEventsPerSec - 1);
    CHECK(CheckBudget(G, 0.6f, 1) != nullptr);
    CHECK(CheckBudget(G, 1.2f, 1) == nullptr);
    CHECK(CheckCooldown(0.f, 0.1f) != nullptr);
    CHECK(CheckCooldown(0.f, 0.31f) == nullptr);
    CHECK(ShouldMerge(0.5f, true) && !ShouldMerge(1.5f, true) && !ShouldMerge(0.5f, false));
    CHECK(Near(MergedEnergy(1000.f, 2000.f), 3000.f));
    std::printf("terrain_impact: %d passed, %d failed\n", Passes, Fails);
    return Fails ? 1 : 0;
}
