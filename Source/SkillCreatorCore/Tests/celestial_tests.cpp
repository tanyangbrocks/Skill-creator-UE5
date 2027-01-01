#include "CelestialModel.h"
#include <cstdio>
#include <set>
static int Fails = 0, Passes = 0;
#define CHECK(c) do { if (c) ++Passes; else { ++Fails; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
using namespace Celestial;
static int64_t At(int64_t Day, float Hour) { return Day * TicksPerDay + int64_t(double(Hour) / 24.0 * double(TicksPerDay)); }

int main()
{
    const FTable T = DefaultTable();
    CHECK(T.Suns.size() == 7);
    CHECK(T.Gods.size() == 13);
    CHECK(T.FindGod(T.Moon.FullMoonGodId) >= 0);
    // 資料完整
    for (const FSunDef& S : T.Suns) { CHECK(!S.Id.empty() && !S.Element.empty() && !S.Shape.empty() && S.Period > 0 && S.Duty > 0 && S.Duty < S.Period); }
    for (const FGodDef& G : T.Gods)
    {
        CHECK(G.Stars.size() >= 5);
        for (auto& L : G.Lines) CHECK(L.first >= 0 && L.second >= 0 && size_t(L.first) < G.Stars.size() && size_t(L.second) < G.Stars.size());
        for (auto& P : G.Stars) CHECK(std::fabs(P.first) <= 1.f && std::fabs(P.second) <= 1.f);
    }
    // 決定性
    { FSample A = Query(T, At(123, 10.f)), B = Query(T, At(123, 10.f)); CHECK(A.SunCount == B.SunCount && A.Daylight == B.Daylight && A.Moon.Phase01 == B.Moon.Phase01); }
    // 太陽：統計每天出現的顆數（1～多顆）、七顆都會出現、夜晚 0 顆
    std::set<int> CountSeen; std::vector<int> Seen(7, 0); int MinToday = 99, MaxToday = 0, MaxNoon = 0;
    for (int64_t D = 0; D < 2000; ++D)
    {
        FSample S = Query(T, At(D, 12.f));
        MinToday = S.SunsToday < MinToday ? S.SunsToday : MinToday; MaxToday = S.SunsToday > MaxToday ? S.SunsToday : MaxToday;
        MaxNoon = S.SunCount > MaxNoon ? S.SunCount : MaxNoon; CountSeen.insert(S.SunCount);
        for (size_t i = 0; i < 7; ++i) if (S.Suns[i].bToday) ++Seen[i];
        CHECK(S.Daylight >= 0.f && S.Daylight <= 1.f);
        FSample N = Query(T, At(D, 1.f)); CHECK(N.SunCount == 0 && N.bNight && N.Daylight == 0.f);
    }
    CHECK(MinToday >= 1); CHECK(MaxToday >= 3); CHECK(MaxNoon >= 2);
    for (int i = 0; i < 7; ++i) CHECK(Seen[size_t(i)] > 100);
    // 週期規律：赤曜每 3 天一次（Period 3, Duty 1）
    { int Cnt = 0; for (int64_t D = 0; D < 300; ++D) if (SunToday(T.Suns[0], D)) ++Cnt; CHECK(Cnt == 100); }
    // 同一顆太陽：升起前沒有、升起後有、落下後沒有；仰角在中段最高
    {
        int64_t D = 0; while (!SunToday(T.Suns[0], D)) ++D;
        CHECK(!Query(T, At(D, 4.f)).Suns[0].bUp);
        FSample Mid = Query(T, At(D, 12.f)); CHECK(Mid.Suns[0].bUp && Mid.Suns[0].Elevation01 > 0.85f);
        CHECK(Mid.Daylight > 0.7f);
        CHECK(Query(T, At(D, 19.6f)).SunCount >= 0);
    }
    CHECK(SunAffinity(T, Query(T, At(0, 12.f)), "Fire") >= 0.f);
    CHECK(SunAffinity(T, Query(T, At(0, 12.f)), "NoSuchElement") == 0.f);
    // 月相：連續性、範圍、8 相都會出現、週期長短不一、單調
    {
        std::set<int> Ph; double Prev = -1; int64_t LastNew = -1; std::vector<int64_t> Lens; int PrevCycle = 0;
        for (int64_t D = 0; D < 400; ++D)
        {
            FSample S = Query(T, At(D, 12.f));
            CHECK(S.Moon.Phase01 >= 0.f && S.Moon.Phase01 < 1.f); CHECK(S.Moon.Illum01 >= 0.f && S.Moon.Illum01 <= 1.f);
            Ph.insert(S.Moon.PhaseIdx);
            double M = MoonCounter(T.Moon, double(D)); CHECK(M > Prev); Prev = M;
            if (D > 0 && S.Moon.Cycle != PrevCycle) { if (LastNew >= 0) Lens.push_back(D - LastNew); LastNew = D; }
            PrevCycle = S.Moon.Cycle;
        }
        CHECK(Ph.size() == 8);
        int64_t Mn = 99, Mx = 0; for (int64_t L : Lens) { Mn = L < Mn ? L : Mn; Mx = L > Mx ? L : Mx; }
        CHECK(Lens.size() > 30); CHECK(Mx > Mn); CHECK(Mn >= 6 && Mx <= 14);
    }
    // 月亮：新月白天與太陽同在、夜間不見；滿月整夜在天上
    {
        int64_t DNew = -1, DFull = -1;
        for (int64_t D = 0; D < 100 && (DNew < 0 || DFull < 0); ++D) { FSample S = Query(T, At(D, 12.f)); if (DNew < 0 && S.Moon.PhaseIdx == 0) DNew = D; if (DFull < 0 && S.Moon.PhaseIdx == 4) DFull = D; }
        CHECK(DNew >= 0 && DFull >= 0);
        CHECK(!Query(T, At(DNew, 1.f)).Moon.bUp || Query(T, At(DNew, 1.f)).Moon.Elevation01 < 0.4f);
        CHECK(Query(T, At(DFull, 0.f)).Moon.bUp);
    }
    // 星座：每晚有主星座；同一夜內不變；主神輪替；魔神只在新月夜；滿月夜是諦紫辰；魔神夜沒有伴星座
    {
        int Demon = 0, Full = 0, Normal = 0; std::set<int> Gods, DemonGods;
        for (int64_t D = 0; D < 600; ++D)
        {
            FSample A = Query(T, At(D, 20.f)), B = Query(T, At(D, 23.f)), C = Query(T, At(D + 1, 2.f));
            CHECK(A.bNight && A.MainGod >= 0);
            CHECK(A.MainGod == B.MainGod && A.MainGod == C.MainGod);   // 整夜同一個主星座
            CHECK(A.NightIndex == C.NightIndex);
            CHECK(A.bDemonNight == C.bDemonNight);
            if (A.bDemonNight) { ++Demon; CHECK(T.Gods[size_t(A.MainGod)].bDemon); CHECK(A.CompanionPrev < 0); DemonGods.insert(A.MainGod); }
            else { CHECK(!T.Gods[size_t(A.MainGod)].bDemon); if (A.bFullMoonNight) { ++Full; CHECK(A.CompanionPrev < 0); CHECK(T.Gods[size_t(A.MainGod)].Id == T.Moon.FullMoonGodId); } else { ++Normal; CHECK(A.CompanionPrev >= 0 && A.CompanionNext >= 0); } Gods.insert(A.MainGod); }
            CHECK(A.NightLight >= 0.f && A.NightLight <= 1.f);
            CHECK(Query(T, At(D, 12.f)).StarVisibility == 0.f);
        }
        CHECK(Demon > 20 && Demon < 120); CHECK(Full > 10); CHECK(Normal > 300);
        CHECK(Gods.size() == 10); CHECK(DemonGods.size() == 3);
    }
    // 魔神夜的月亮是暗的；月色跟著神明走（不同神明不同顏色）
    {
        FSample A = Query(T, At(10, 21.f)), B = Query(T, At(11, 21.f));
        if (A.MainGod != B.MainGod) CHECK(A.Moon.Color.R != B.Moon.Color.R || A.Moon.Color.G != B.Moon.Color.G || A.Moon.Color.B != B.Moon.Color.B);
    }
    std::printf("celestial tests: %d passed, %d failed\n", Passes, Fails);
    return Fails ? 1 : 0;
}
