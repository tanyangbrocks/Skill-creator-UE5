// 地下深度帶（2027-01-01；docs/plan-地下管理.md）：純 C++、不含 UE 標頭，可用 g++ 單獨編譯與測試。
// 回答「玩家現在在地下的哪一層」：深度帶是資料表（Id 字串＋世界高度比例範圍＋標籤），演算法只認資料欄位，不認識「礦坑」「遠古深層」是什麼。
// 兩個判斷分開：
//   ① 是不是「在地下」：低於自然地表一段距離、而且頭頂有遮蔽（洞穴、礦坑、隧道）。站在地表以下的開放深坑不算。
//   ② 在哪一層：用身體中心的 Y ÷ 世界高度（Y 向下增大）查深度帶表；範圍重疊時取優先序高的（地下水層蓋在礦坑帶上）。
// 追蹤器加上遲滯（邊界附近來回走不會一直切）與去彈跳（要持續一小段時間才算換層），並輸出「轉場」資料（從哪層到哪層、進度 0～1）給音樂交叉淡入用。
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace Depth
{
    // 這一層的地形生成風格（資料；生成器只認欄位，不認識層的名字）：
    //   洞穴＝兩個噪聲場的 a²+b² < Tunnel 是細長隧道、寬洞噪聲 > Wide 是大廳（WideYScale 愈小愈高）；
    //   FloodFrac＝洞穴有多少比例被灌滿（FloodKind 1 水、2 岩漿）；
    //   bAncientStone＝這層的石頭換成古岩；FungusDenom＝每幾格石頭有 1 格螢光菌（0＝沒有）。
    struct FGenStyle
    {
        float Tunnel = 0.02f, Wide = 0.75f, WideYScale = 0.5f;
        float FloodFrac = 0.f; int FloodKind = 0;
        bool  bAncientStone = false;
        int   FungusDenom = 500;
    };

    struct FBandDef
    {
        std::string Id, Name;
        FGenStyle Gen;
        float Min01 = 0.f, Max01 = 1.f;       // 世界高度的比例（Y 向下增大：0＝頂、1＝底）
        int   Priority = 0;                    // 範圍重疊時，優先序高的贏
        std::vector<std::string> Tags;
        bool HasTag(const std::string& T) const { for (const auto& X : Tags) if (X == T) return true; return false; }
    };

    struct FTable
    {
        std::vector<FBandDef> Bands;
        float SurfaceGraceUnits     = 2.f;     // 生成：離自然地表這麼多格以內所有層都不挖洞（以前 16% 的欄位在地表下 2 格內就碰到洞，挖一下就是洞）
        float UndergroundEnterUnits = 3.f;     // 低於自然地表這麼多格才算「在地下」（進入門檻）
        float UndergroundExitUnits  = 1.f;     // 回到離地表這麼近才算離開（遲滯）
        float BandMarginUnits       = 1.f;     // 換層遲滯：目前這層的範圍向外各放寬這麼多格
        float EnterDebounceSec      = 0.75f;   // 新狀態要持續這麼久才算數
        float ExitDebounceSec       = 1.5f;    // 離開地下（露出天空）的去彈跳較長，避免洞口來回
        float TransitionSec         = 3.0f;    // 轉場進度 0→1 的時間（音樂交叉淡入）
        int Find(const std::string& Id) const { for (size_t i = 0; i < Bands.size(); ++i) if (Bands[i].Id == Id) return int(i); return -1; }
    };

    // 一次量測（由遊戲端算好傳入）
    struct FReading
    {
        float BodyY = 0.f;                 // 身體中心的 Y（tile；向下增大）
        float WorldHeight = 1.f;           // 世界高度（tile）
        float SurfaceY = 0.f;              // 這個水平位置的自然地表 Y（tile）
        float UnitTiles = 1.f;             // 一格＝幾 tile（WorldScale::GrainCurrent）
        bool  bSkyExposed = true;          // 頭頂到世界頂端全是空氣
    };

    inline float DepthUnits(const FReading& R) { return R.UnitTiles > 0.f ? (R.BodyY - R.SurfaceY) / R.UnitTiles : 0.f; }   // 低於地表為正
    inline float Fraction(const FReading& R) { return R.WorldHeight > 0.f ? R.BodyY / R.WorldHeight : 0.f; }

    // 這個比例落在哪一層（範圍重疊取優先序高的；同優先序取先列的）；都不在回 −1。MarginFrac＝範圍向外放寬的比例
    inline int BandAt(const FTable& T, float Frac, float MarginFrac = 0.f)
    {
        int Best = -1;
        for (size_t i = 0; i < T.Bands.size(); ++i)
        {
            const FBandDef& B = T.Bands[i];
            if (Frac < B.Min01 - MarginFrac || Frac >= B.Max01 + MarginFrac) continue;
            if (Best < 0 || B.Priority > T.Bands[size_t(Best)].Priority) Best = int(i);
        }
        return Best;
    }

    // 追蹤器：每次量測呼叫 Update；輸出目前的層、是否在地下、轉場與混合值
    class FTracker
    {
    public:
        // 回傳這次更新有沒有「狀態改變」（bChangedBand／bChangedUnderground 由 Get 讀）
        void Update(const FTable& T, const FReading& R, double Now)
        {
            const float Dt = bInit ? float(Now - LastNow) : 0.f; LastNow = Now;
            bChangedBand = bChangedUnderground = false;
            const float Depth = DepthUnits(R);
            // ① 在不在地下（遲滯＋去彈跳）
            const bool bCovered = !R.bSkyExposed;
            const bool bWantUnder = bUnderground ? (Depth >= T.UndergroundExitUnits && bCovered) : (Depth >= T.UndergroundEnterUnits && bCovered);
            Debounce(bWantUnder == bUnderground, Now, PendingUnderSince, bWantUnder ? T.EnterDebounceSec : T.ExitDebounceSec, [&]() { bUnderground = bWantUnder; bChangedUnderground = true; });
            // ② 哪一層（地表上＝−1；遲滯：目前這層範圍放寬 BandMarginUnits 格）
            int Want = -1;
            if (bUnderground)
            {
                const float Frac = Fraction(R);
                const float Margin = (R.WorldHeight > 0.f && R.UnitTiles > 0.f) ? T.BandMarginUnits * R.UnitTiles / R.WorldHeight : 0.f;
                Want = (Band >= 0 && Frac >= T.Bands[size_t(Band)].Min01 - Margin && Frac < T.Bands[size_t(Band)].Max01 + Margin && BandAt(T, Frac, 0.f) != Band && StillBest(T, Frac, Margin))
                       ? Band : BandAt(T, Frac, 0.f);
            }
            // ③ 轉場與混合（先推進，再處理換層：換層瞬間轉場進度剛好是 0）
            if (T.TransitionSec > 0.f) TransitionAlpha = Clamp01(TransitionAlpha + Dt / T.TransitionSec); else TransitionAlpha = 1.f;
            const float Target = bUnderground ? 1.f : 0.f;
            const float Step = T.TransitionSec > 0.f ? Dt / T.TransitionSec : 1.f;
            UndergroundBlend = UndergroundBlend < Target ? std::fmin(Target, UndergroundBlend + Step) : std::fmax(Target, UndergroundBlend - Step);
            if (!bInit) { bInit = true; Band = Want; PrevBand = Want; TransitionAlpha = 1.f; UndergroundBlend = bUnderground ? 1.f : 0.f; PendingBandSince = -1.0; return; }
            if (Want == Band) PendingBandSince = -1.0;
            else
            {
                if (PendingBand != Want || PendingBandSince < 0.0) { PendingBand = Want; PendingBandSince = Now; }
                // 進出地下（Band 或 Want 是 −1）已經過 ①的去彈跳，這裡立刻生效；只有「兩個真正的層之間」才要再持續一下
                const float Need = (Band < 0 || Want < 0) ? 0.f : T.EnterDebounceSec;
                if (Now - PendingBandSince >= double(Need)) { PrevBand = Band; Band = Want; TransitionAlpha = 0.f; PendingBandSince = -1.0; bChangedBand = true; }
            }
        }
        int   GetBand() const { return Band; }                 // −1＝不在地下
        int   GetPrevBand() const { return PrevBand; }
        bool  IsUnderground() const { return bUnderground; }
        float GetTransitionAlpha() const { return TransitionAlpha; }   // 0＝剛換層、1＝轉場結束
        float GetUndergroundBlend() const { return UndergroundBlend; } // 0＝地表、1＝完全在地下（平滑）
        bool  ChangedBand() const { return bChangedBand; }
        bool  ChangedUnderground() const { return bChangedUnderground; }
        void  Reset() { *this = FTracker(); }
    private:
        static float Clamp01(float V) { return V < 0.f ? 0.f : (V > 1.f ? 1.f : V); }
        // 目前層在放寬範圍內，且沒有「優先序更高」的層把它蓋掉時才維持（否則照實際查表）
        bool StillBest(const FTable& T, float Frac, float Margin) const
        {
            for (size_t i = 0; i < T.Bands.size(); ++i)
                if (int(i) != Band && Frac >= T.Bands[i].Min01 && Frac < T.Bands[i].Max01 && T.Bands[i].Priority > T.Bands[size_t(Band)].Priority) return false;
            (void)Margin; return true;
        }
        template <class F> void Debounce(bool bSame, double Now, double& Since, float Need, F OnConfirm)
        {
            if (bSame) { Since = -1.0; return; }
            if (Since < 0.0) Since = Now;
            if (Now - Since >= double(Need)) { OnConfirm(); Since = -1.0; }
        }
        bool bInit = false; double LastNow = 0.0;
        bool bUnderground = false; double PendingUnderSince = -1.0;
        int Band = -1, PrevBand = -1, PendingBand = -1; double PendingBandSince = -1.0;
        float TransitionAlpha = 1.f, UndergroundBlend = 0.f;
        bool bChangedBand = false, bChangedUnderground = false;
    };

    // 沒有落在任何層時用的風格（＝舊版生成的固定參數）
    inline FGenStyle DefaultGenStyle() { return FGenStyle(); }
    inline const FGenStyle& StyleAt(const FTable& T, float Frac)
    {
        static const FGenStyle Fallback;
        const int I = BandAt(T, Frac);
        return I >= 0 ? T.Bands[size_t(I)].Gen : Fallback;
    }

    // 預設深度帶（依 docs/設定-生物群系與地形.md §9-4；範圍與生成風格是【我補的；你 2027-01-01 決定「深度帶照你補的、生成也依層不同」】；資料之後可改成資料資產）
    inline FTable DefaultTable()
    {
        FTable T;
        auto Add = [&](const char* Id, const char* Name, float A, float B, int P, std::vector<std::string> Tags, FGenStyle G)
        { FBandDef D; D.Id = Id; D.Name = Name; D.Min01 = A; D.Max01 = B; D.Priority = P; D.Tags = std::move(Tags); D.Gen = G; T.Bands.push_back(std::move(D)); };
        FGenStyle G;
        // 淺層地下：洞較少（離地表 2 格內所有層都不挖洞，見 FTable::SurfaceGraceUnits）
        G = FGenStyle(); G.Tunnel = 0.010f; G.Wide = 0.85f;
        Add("shallow", "淺層地下", 0.00f, 0.35f, 0, { "shallow" }, G);
        // 礦坑帶：以長隧道為主（礦脈多在石層裡）
        G = FGenStyle(); G.Tunnel = 0.020f; G.Wide = 0.82f;
        Add("mine", "礦坑帶", 0.35f, 0.65f, 1, { "mine", "ore" }, G);
        // 地下水層（蓋在礦坑帶中段）：洞穴 60% 灌滿靜水（地下湖與暗河）
        G = FGenStyle(); G.Tunnel = 0.020f; G.Wide = 0.80f; G.FloodFrac = 0.6f; G.FloodKind = 1;
        Add("aquifer", "地下水層", 0.45f, 0.55f, 2, { "water" }, G);
        // 地穴帶：隧道少、高大的洞窟大廳多；螢光菌稍多
        G = FGenStyle(); G.Tunnel = 0.010f; G.Wide = 0.60f; G.WideYScale = 0.35f; G.FungusDenom = 300;
        Add("caverns", "地穴帶", 0.65f, 0.85f, 1, { "cavern" }, G);
        // 深層帶：古岩、洞少而大、螢光菌更多
        G = FGenStyle(); G.Tunnel = 0.008f; G.Wide = 0.68f; G.bAncientStone = true; G.FungusDenom = 200;
        Add("deep", "深層帶", 0.85f, 0.95f, 1, { "deep", "ancient" }, G);
        // 核心與地獄：古岩、大廳 25% 灌岩漿
        G = FGenStyle(); G.Tunnel = 0.006f; G.Wide = 0.55f; G.bAncientStone = true; G.FloodFrac = 0.25f; G.FloodKind = 2; G.FungusDenom = 0;
        Add("core", "核心與地獄", 0.95f, 1.01f, 1, { "core", "hot" }, G);
        return T;
    }
}
