// 連擊追蹤器（2027-01-01；docs/plan-連擊系統.md）：純 C++、不含 UE 標頭，可用 g++ 單獨編譯與測試。
// 一個實體一份：記連擊數、每次打擊的時間間隔（給「按節拍打擊」用）。時間一律由呼叫端傳入（遊戲世界秒數），
// 連擊「逾時」採惰性判斷（讀的時候比對時間），不需要每幀 Tick。
#pragma once

#include <cmath>
#include <cstdint>

namespace Combo
{
    constexpr float MaxWindowSeconds = 3.f;   // 你 2027-01-01 定案：連擊視窗最多 3 秒
    constexpr int   DefaultMaxMultiple = 2;   // 休止（隔一拍再打）算準拍
    constexpr int   MaxGaps          = 16;    // 只保留最近 16 次打擊間隔
    constexpr float MinHitGapSeconds = 0.05f; // 小於這個間隔的打擊視為同一次出招（範圍攻擊同時打到多個目標只算一下；也避免兩個來源重複登記）

    struct FComboTracker
    {
        float  WindowSeconds = MaxWindowSeconds;   // 兩次打擊最長間隔；超過就中斷（上限 3 秒）
        bool   bBreakOnHurt  = true;               // 被打中斷（你 2027-01-01 決定：好）

        int32_t Count    = 0;          // 目前連擊數（逾時前有效；要用 CountAt 讀）
        int32_t Peak     = 0;          // 這一串連擊的最高值
        double  LastHitTime = -1.0e30; // 上一次打擊的時間
        float   Gaps[MaxGaps] = {};    // 最近的打擊間隔（秒），舊→新排列在 [0, GapNum)
        int32_t GapNum   = 0;

        float EffectiveWindow() const { return WindowSeconds < 0.05f ? 0.05f : (WindowSeconds > MaxWindowSeconds ? MaxWindowSeconds : WindowSeconds); }
        bool  IsExpired(double Now) const { return Count > 0 && (Now - LastHitTime) > double(EffectiveWindow()); }
        void  Reset() { Count = 0; Peak = 0; GapNum = 0; LastHitTime = -1.0e30; }

        // 打中一次。回傳這一擊距離上一擊的間隔（秒）；第一擊（或逾時重新起算）回傳 0；
        // 與上一擊相隔不到 MinHitGapSeconds 視為同一次出招，不登記，回傳 -1。
        float RegisterHit(double Now)
        {
            if (IsExpired(Now)) Reset();
            if (Count > 0 && (Now - LastHitTime) < double(MinHitGapSeconds)) return -1.f;
            float Gap = 0.f;
            if (Count > 0)
            {
                Gap = float(Now - LastHitTime);
                if (GapNum == MaxGaps) { for (int i = 1; i < MaxGaps; ++i) Gaps[i - 1] = Gaps[i]; GapNum = MaxGaps - 1; }
                Gaps[GapNum++] = Gap;
            }
            ++Count;
            if (Count > Peak) Peak = Count;
            LastHitTime = Now;
            return Gap;
        }

        // 被打：bBreakOnHurt 時連擊中斷
        void RegisterHurt() { if (bBreakOnHurt) Reset(); }

        int32_t CountAt(double Now) const { return IsExpired(Now) ? 0 : Count; }
        // 最近一次打擊距離前一次的間隔（秒）；連擊不足兩下或已逾時＝0
        float LastGapAt(double Now) const { return (CountAt(Now) >= 2 && GapNum > 0) ? Gaps[GapNum - 1] : 0.f; }
        // 視窗剩餘比例 0～1（給畫面的計時條用）
        float RemainingFraction(double Now) const
        {
            if (Count <= 0) return 0.f;
            const double R = 1.0 - (Now - LastHitTime) / double(EffectiveWindow());
            return R < 0.0 ? 0.f : (R > 1.0 ? 1.f : float(R));
        }

        // ── 節拍 ──────────────────────────────────────────────────
        // 這個間隔算不算「準拍」：與一拍（60／Bpm 秒）的誤差在 TolerancePct％以內。
        // MaxMultiple＝最多接受隔幾拍：2＝也接受隔一拍（休止）再打下一下（你 2027-01-01 決定：休止算準拍，預設 2）；1＝只接受剛好一拍。
        static bool IsOnBeat(float Gap, float Bpm, float TolerancePct, int MaxMultiple = DefaultMaxMultiple)
        {
            if (Gap <= 0.f || Bpm <= 0.f) return false;
            const float Period = 60.f / Bpm;
            const float Tol = Period * (TolerancePct < 0.f ? 0.f : TolerancePct) / 100.f;
            for (int K = 1; K <= (MaxMultiple < 1 ? 1 : MaxMultiple); ++K)
                if (std::fabs(Gap - Period * float(K)) <= Tol) return true;
            return false;
        }
        // 最近一次打擊是否準拍
        bool LastOnBeat(double Now, float Bpm, float TolerancePct, int MaxMultiple = DefaultMaxMultiple) const { return IsOnBeat(LastGapAt(Now), Bpm, TolerancePct, MaxMultiple); }
        // 從最新一次往回數，連續幾次間隔都準拍（斷一次就停）；逾時＝0
        int32_t BeatStreakAt(double Now, float Bpm, float TolerancePct, int MaxMultiple = DefaultMaxMultiple) const
        {
            if (CountAt(Now) < 2) return 0;
            int32_t N = 0;
            for (int i = GapNum - 1; i >= 0 && IsOnBeat(Gaps[i], Bpm, TolerancePct, MaxMultiple); --i) ++N;
            return N;
        }
    };
}
