// 天體模型（2027-01-01；docs/plan-天體系統.md）：純 C++、不含 UE 標頭，可用 g++ 單獨編譯與測試。
// 白天：七顆太陽（各有元素、形狀、象徵、顏色），每天哪幾顆在天上依各自的週期規律決定（同時 1～多顆）；每顆有自己的升落時間與高度。
// 夜晚：一顆有顏色的月亮（月相不固定但有規律）＋依夜晚輪替的神明星座（星座排成的圖騰，月色跟著當晚的神明走）。
// 全部是「遊戲 tick」的純函數，不存狀態：有時鐘就能重現。天體種類、名稱、元素、規律參數都是資料（Id 字串），演算法不認識「赤曜」「瑟爾芙洛娜」是誰；
// 世界觀相關，之後會大幅調整。
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Celestial
{
    constexpr int64_t TicksPerDay = 28800;          // 與 UGameClockSubsystem 一致
    constexpr float   DawnHour = 4.5f, DuskHour = 19.5f;   // 白天視窗 04:30～19:30（之後由天體系統取代時鐘裡的寫死值）

    struct FColor { float R = 1.f, G = 1.f, B = 1.f; };

    // ── 太陽 ──
    struct FSunDef
    {
        std::string Id, Name, Element;    // Element＝遊戲元素 Id（Fire、Water…；世界觀對應，資料）
        std::string Shape, Symbol;        // 形狀（畫面用）、象徵（設定文字）
        FColor Color;
        int Period = 5, Duty = 1, Phase = 0;   // 出現規律：每 Period 天裡有 Duty 天在天上，Phase＝起算偏移（天）
        float RiseOffsetH = 0.f;          // 比 04:30 晚幾小時升起
        float SpanFrac = 1.f;             // 在天上停留的時間佔白天視窗（15 小時）的比例
        float PeakElev = 0.9f;            // 最高仰角 0～1
        std::vector<std::string> Tags;
    };

    // ── 神明星座 ──
    struct FGodDef
    {
        std::string Id, Name, Domain;     // Domain＝神職（設定集原文）
        bool bDemon = false;              // 魔神（只在新月夜出現）
        FColor Color;                     // 星座與月色的顏色
        std::vector<std::pair<float, float>> Stars;   // 星座圖騰：星的位置，範圍 −1～1（y 向上）
        std::vector<std::pair<int, int>> Lines;       // 連線（星的索引）
        std::string Blessing;             // 星恩／詛咒的效果 Id（查 FTable::Effects）
    };

    struct FMoonRule
    {
        float BasePeriodDays = 9.f;       // 平均每 9 天一個月相週期
        float Wobble = 0.12f;             // 「月行疾遲」：週期被慢波調變的幅度
        float WobblePeriodDays = 23.f;    // 慢波週期
        float DarkIllum = 0.06f;          // 亮面比例低於這個值＝新月夜（魔神夜）
        float FullIllum = 0.97f;          // 高於這個值＝滿月夜（諦紫辰垂象）
        std::string FullMoonGodId;        // 滿月夜固定出現的神明
        float PeakElev = 0.9f;
        std::string Id = "moon_main", Name, Lore;   // 月亮的名字與設定（資料）
        int ConjunctionPeriodDays = 360;  // 七曜連珠：每隔幾天一次（蒼和曆一年＝360 天）
        int ConjunctionDay = 180;         // 一年中的第幾天（0 起算）
    };

    // 星恩／詛咒：夜晚的效果（資料；Stat 是玩法端認的字串 Id，Value 是加成比例或倍率差，0.05＝+5%）
    struct FEffectDef { std::string Id, Name, Desc, Stat; float Value = 0.f; std::vector<std::pair<std::string, float>> Extra; };   // Extra＝同一個效果的附帶項目（詛咒的代價與獎勵）

    struct FTable
    {
        std::vector<FSunDef> Suns;
        std::vector<FGodDef> Gods;
        FMoonRule Moon;
        std::vector<FEffectDef> Effects;
        const FEffectDef* FindEffect(const std::string& Id) const { for (const FEffectDef& E : Effects) if (E.Id == Id) return &E; return nullptr; }
        int Find(const std::string& Id) const { for (size_t i = 0; i < Suns.size(); ++i) if (Suns[i].Id == Id) return int(i); return -1; }
        int FindGod(const std::string& Id) const { for (size_t i = 0; i < Gods.size(); ++i) if (Gods[i].Id == Id) return int(i); return -1; }
    };

    // ── 輸出 ──
    struct FSunState
    {
        int DefIdx = -1;
        bool bToday = false;              // 今天有出現
        bool bUp = false;                 // 現在在地平線上
        float Elevation01 = 0.f;          // 仰角 0～1
        float AzimuthDeg = 90.f;          // 方位角：東 90 → 南 180 → 西 270
        float Progress01 = 0.f;           // 在天上走了多少（0 升起、1 落下）
    };
    struct FMoonState
    {
        float Phase01 = 0.f;              // 0＝新月、0.5＝滿月、1＝回到新月
        float Illum01 = 0.f;              // 亮面比例
        int   PhaseIdx = 0;               // 0～7：朔、眉月、上弦、盈凸、望、虧凸、下弦、殘月
        bool  bUp = false;
        float Elevation01 = 0.f, AzimuthDeg = 90.f;
        FColor Color;
        int   Cycle = 0;                  // 第幾個月相週期（每逢新月 +1）
    };
    struct FSample
    {
        int64_t DayIndex = 0;             // 第幾天（0＝蒼和曆 5000 年 1 月 1 日）
        int Weekday = 0;                  // 0＝星期一
        float HourOfDay = 0.f;
        std::vector<FSunState> Suns;      // 每顆太陽一筆（與 Table.Suns 同序）
        int SunCount = 0;                 // 現在在天上的太陽數
        int SunsToday = 0;                // 今天有出現的太陽數
        bool bConjunction = false;        // 今天是七曜連珠（七顆太陽全部出現、整個白天同在天上）
        float Daylight = 0.f;             // 白天亮度 0～1（多顆太陽疊加、飽和）
        bool bNight = false;
        int64_t NightIndex = 0;           // 夜晚屬於哪一天（19:30 之後屬於當天；04:30 之前屬於前一天）
        FMoonState Moon;
        int MainGod = -1;                 // 今晚的主星座（神明索引）
        int CompanionPrev = -1, CompanionNext = -1;   // 兩側的伴星座（較暗）；魔神夜沒有伴星座
        bool bDemonNight = false, bFullMoonNight = false;
        float NightLight = 0.f;           // 夜晚環境光 0～1（月光）
        float NightProgress01 = 0.f;      // 夜晚過了多少（星座在天空的位置）
        float StarVisibility = 0.f;       // 星空可見度 0～1（白天 0；晨昏淡入淡出）
    };

    inline float Clamp(float V, float Lo, float Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
    inline float Frac(double V) { return float(V - std::floor(V)); }

    // 這顆太陽這一天有沒有出現（週期規律）
    inline bool SunToday(const FSunDef& S, int64_t Day)
    {
        if (S.Period <= 0) return false;
        int64_t M = (Day + S.Phase) % S.Period; if (M < 0) M += S.Period;
        return M < S.Duty;
    }

    // 月相：連續的「月相計數」m（整數部分＝第幾個週期，小數部分＝月相）。週期被慢波調變，所以每個月相長短不一（約 7～13 天），但完全可預測
    inline double MoonCounter(const FMoonRule& R, double DaysF)
    {
        const double TwoPi = 6.283185307179586;
        return DaysF / double(R.BasePeriodDays) + double(R.Wobble) * std::sin(TwoPi * DaysF / double(R.WobblePeriodDays));
    }
    inline float IllumOf(float Phase01) { return 0.5f * (1.f - std::cos(6.2831853f * Phase01)); }
    inline int PhaseIndexOf(float Phase01) { return int(std::floor(Phase01 * 8.f + 0.5f)) & 7; }   // 0 朔、2 上弦、4 望、6 下弦
    inline const char* PhaseName(int Idx)
    {
        static const char* N[8] = { "朔（新月）", "眉月", "上弦月", "盈凸月", "望（滿月）", "虧凸月", "下弦月", "殘月" };
        return N[Idx & 7];
    }
    inline const char* PhaseId(int Idx)
    {
        static const char* N[8] = { "new", "waxing_crescent", "first_quarter", "waxing_gibbous", "full", "waning_gibbous", "last_quarter", "waning_crescent" };
        return N[Idx & 7];
    }

    inline FSample Query(const FTable& T, int64_t Ticks)
    {
        FSample S;
        S.DayIndex = Ticks / TicksPerDay;
        const int64_t TickOfDay = Ticks % TicksPerDay;
        S.HourOfDay = float(double(TickOfDay) / double(TicksPerDay) * 24.0);
        S.Weekday = int(((S.DayIndex % 7) + 7) % 7);
        const float H = S.HourOfDay;
        const float DayWin = DuskHour - DawnHour;
        // ── 太陽 ──
        int Today = 0;
        std::vector<bool> Active(T.Suns.size(), false);
        for (size_t i = 0; i < T.Suns.size(); ++i) { Active[i] = SunToday(T.Suns[i], S.DayIndex); if (Active[i]) ++Today; }
        if (T.Moon.ConjunctionPeriodDays > 0 && !T.Suns.empty())
        {
            int64_t Cd = (S.DayIndex - T.Moon.ConjunctionDay) % T.Moon.ConjunctionPeriodDays; if (Cd < 0) Cd += T.Moon.ConjunctionPeriodDays;
            if (Cd == 0) { S.bConjunction = true; for (size_t i = 0; i < Active.size(); ++i) Active[i] = true; Today = int(Active.size()); }
        }
        if (Today == 0 && !T.Suns.empty()) { Active[size_t(S.Weekday) % T.Suns.size()] = true; Today = 1; }   // 保底：一週七天各有一顆「當值」的太陽（七曜）
        S.SunsToday = Today;
        float Unlit = 1.f;
        for (size_t i = 0; i < T.Suns.size(); ++i)
        {
            const FSunDef& D = T.Suns[i];
            FSunState St; St.DefIdx = int(i); St.bToday = Active[i];
            if (Active[i])
            {
                const float Rise = S.bConjunction ? DawnHour : DawnHour + D.RiseOffsetH;
                const float Span = S.bConjunction ? DayWin : DayWin * Clamp(D.SpanFrac, 0.05f, 1.f), Set = Rise + Span;
                if (H >= Rise && H < Set && Span > 0.f)
                {
                    const float U = (H - Rise) / Span;
                    St.bUp = true; St.Progress01 = U;
                    St.Elevation01 = D.PeakElev * std::sin(3.14159265f * U);
                    St.AzimuthDeg = 90.f + 180.f * U;
                    ++S.SunCount;
                    Unlit *= (1.f - 0.75f * St.Elevation01);
                }
            }
            S.Suns.push_back(St);
        }
        S.Daylight = Clamp(1.f - Unlit, 0.f, 1.f);
        // ── 月亮 ──
        const double DaysF = double(Ticks) / double(TicksPerDay);
        const double M = MoonCounter(T.Moon, DaysF);
        S.Moon.Cycle = int(std::floor(M)); S.Moon.Phase01 = Frac(M);
        S.Moon.Illum01 = IllumOf(S.Moon.Phase01); S.Moon.PhaseIdx = PhaseIndexOf(S.Moon.Phase01);
        // 月亮每天比太陽晚升約 (1/月相週期) 圈：新月與太陽同升同落，滿月整夜；中天時刻＝正午＋月相×24 小時
        {
            const float Transit = std::fmod(12.f + 24.f * S.Moon.Phase01, 24.f);
            float D = H - Transit; while (D > 12.f) D -= 24.f; while (D < -12.f) D += 24.f;
            const float C = std::cos(3.14159265f * D / 12.f);   // 中天 1、地平線 0
            if (C > 0.f) { S.Moon.bUp = true; S.Moon.Elevation01 = T.Moon.PeakElev * C; S.Moon.AzimuthDeg = 180.f + 90.f * (D / 6.f); if (S.Moon.AzimuthDeg < 90.f) S.Moon.AzimuthDeg = 90.f; if (S.Moon.AzimuthDeg > 270.f) S.Moon.AzimuthDeg = 270.f; }
        }
        // ── 夜晚與星座 ──
        S.bNight = (H >= DuskHour || H < DawnHour);
        S.NightIndex = (H < DawnHour) ? S.DayIndex - 1 : S.DayIndex;
        const float NightLen = 24.f - DayWin;
        const float SinceDusk = (H >= DuskHour) ? (H - DuskHour) : (H + 24.f - DuskHour);
        S.NightProgress01 = S.bNight ? Clamp(SinceDusk / NightLen, 0.f, 1.f) : 0.f;
        S.StarVisibility = Clamp(1.f - S.Daylight * 1.4f, 0.f, 1.f) * (S.bNight ? 1.f : 0.f);
        // 這個夜晚的月相（用當晚 19:30 的月相決定「今晚是哪種夜」，整夜不變）
        const double NightDaysF = double(S.NightIndex) + double(DuskHour) / 24.0;
        const double MN = MoonCounter(T.Moon, NightDaysF);
        const float NightPhase = Frac(MN); const float NightIllum = IllumOf(NightPhase);
        S.bDemonNight = NightIllum < T.Moon.DarkIllum; S.bFullMoonNight = NightIllum > T.Moon.FullIllum;
        std::vector<int> Main, Demons;
        for (size_t i = 0; i < T.Gods.size(); ++i) (T.Gods[i].bDemon ? Demons : Main).push_back(int(i));
        if (S.bDemonNight && !Demons.empty())
        {
            const int Cyc = int(std::floor(MN + 0.5));   // 新月附近的整數週期（朔前後兩個夜晚共用同一個數字）
            S.MainGod = Demons[size_t(((Cyc % int(Demons.size())) + int(Demons.size())) % int(Demons.size()))];
        }
        else if (!Main.empty())
        {
            const int64_t Idx = ((S.NightIndex % int64_t(Main.size())) + int64_t(Main.size())) % int64_t(Main.size());
            S.MainGod = Main[size_t(Idx)];
            S.CompanionPrev = Main[size_t((Idx + int64_t(Main.size()) - 1) % int64_t(Main.size()))];
            S.CompanionNext = Main[size_t((Idx + 1) % int64_t(Main.size()))];
            if (S.bFullMoonNight) { const int F = T.FindGod(T.Moon.FullMoonGodId); if (F >= 0) { S.MainGod = F; S.CompanionPrev = S.CompanionNext = -1; } }
        }
        // 月色：銀白，往當晚神明的顏色偏（魔神夜更濃）；魔神夜月亮更暗
        FColor Base; Base.R = 0.92f; Base.G = 0.94f; Base.B = 1.f;
        if (S.MainGod >= 0)
        {
            const FColor& G = T.Gods[size_t(S.MainGod)].Color; const float W = S.bDemonNight ? 0.85f : 0.6f;
            S.Moon.Color.R = Base.R + (G.R - Base.R) * W; S.Moon.Color.G = Base.G + (G.G - Base.G) * W; S.Moon.Color.B = Base.B + (G.B - Base.B) * W;
        }
        else S.Moon.Color = Base;
        S.NightLight = S.bNight ? Clamp(0.05f + 0.30f * S.Moon.Illum01 * (S.Moon.bUp ? S.Moon.Elevation01 : 0.f) * (S.bDemonNight ? 0.6f : 1.f), 0.f, 1.f) : 0.f;
        return S;
    }

    // 元素親和：現在「天上」與該元素相符的力量（0 沒有；1 約一顆正午的太陽）。
    // 7 種元素由太陽代表；光＝七曜連珠；暗＝魔神夜；冰＝月光（亮面×仰角）；毒＝貝拉詭達的魔神夜（背叛與虛偽）。【使用者 2027-01-01 同意】
    inline float SunAffinity(const FTable& T, const FSample& S, const std::string& Element)
    {
        float V = 0.f;
        for (const FSunState& St : S.Suns) if (St.bUp && T.Suns[size_t(St.DefIdx)].Element == Element) V += St.Elevation01;
        if (Element == "Light" && S.bConjunction && S.SunCount > 0) V += 1.5f;
        if (Element == "Dark" && S.bNight && S.bDemonNight) V += 1.f;
        if (Element == "Ice" && S.bNight && S.Moon.bUp) V += S.Moon.Illum01 * S.Moon.Elevation01;
        if (Element == "Poison" && S.bNight && S.bDemonNight && S.MainGod >= 0 && T.Gods[size_t(S.MainGod)].Id == "demon_beilaguida") V += 1.f;
        return V;
    }

    // 今晚的星恩／詛咒：主星座全效果，伴星座半效果（同一 Stat 相加）；回傳某 Stat 的總值
    inline float NightEffectValue(const FTable& T, const FSample& S, const std::string& Stat)
    {
        if (!S.bNight) return 0.f;
        float V = 0.f;
        auto Add = [&](int God, float W) { if (God < 0) return; const FEffectDef* E = T.FindEffect(T.Gods[size_t(God)].Blessing); if (!E) return; if (E->Stat == Stat) V += E->Value * W; for (const auto& X : E->Extra) if (X.first == Stat) V += X.second * W; };
        Add(S.MainGod, 1.f); Add(S.CompanionPrev, 0.5f); Add(S.CompanionNext, 0.5f);
        return V;
    }

    // 魔神夜怪物強度倍率（其他夜晚與白天 1）【我補的】
    inline float MonsterPowerMul(const FTable& T, const FSample& S) { return 1.f + NightEffectValue(T, S, "mob_power"); }

    // ── 預設資料表（七顆太陽＋十位主神＋三位魔神的星座；名稱與所有數值【我補的、待你調整】）──
    inline FTable DefaultTable()
    {
        FTable T;
        auto Sun = [&](const char* Id, const char* Name, const char* El, const char* Shape, const char* Sym, FColor C, int P, int D, int Ph, float Rise, float Span, float Peak, std::vector<std::string> Tags)
        { FSunDef S; S.Id = Id; S.Name = Name; S.Element = El; S.Shape = Shape; S.Symbol = Sym; S.Color = C; S.Period = P; S.Duty = D; S.Phase = Ph; S.RiseOffsetH = Rise; S.SpanFrac = Span; S.PeakElev = Peak; S.Tags = std::move(Tags); T.Suns.push_back(std::move(S)); };
        //         Id          名稱    元素      形狀      象徵                    顏色                      週期 出現 偏移 升起 停留 高度
        Sun("sun_fire",    "赤曜", "Fire",    "corona",  "燃燒與熾盛",   { 1.00f, 0.45f, 0.15f },  3, 1, 0, 0.0f, 1.00f, 0.95f, { "hot" });
        Sun("sun_water",   "瀾曜", "Water",   "ripple",  "潮汐與滋潤",   { 0.25f, 0.60f, 1.00f },  4, 1, 1, 1.0f, 0.85f, 0.80f, { "wet" });
        Sun("sun_wood",    "森曜", "Wood",    "leaf",    "生長與繁盛",   { 0.40f, 0.85f, 0.35f },  5, 2, 2, 0.5f, 0.90f, 0.85f, { "grow" });
        Sun("sun_metal",   "鋒曜", "Metal",   "blade",   "鋒銳與秩序",   { 0.92f, 0.92f, 0.85f },  6, 1, 3, 2.0f, 0.70f, 1.00f, { "sharp" });
        Sun("sun_earth",   "岳曜", "Earth",   "prism",   "穩固與承載",   { 0.85f, 0.65f, 0.25f },  7, 3, 4, 0.0f, 1.00f, 0.70f, { "steady" });
        Sun("sun_wind",    "嵐曜", "Wind",    "spiral",  "流動與自由",   { 0.60f, 0.95f, 0.90f },  9, 2, 5, 1.5f, 0.75f, 0.90f, { "windy" });
        Sun("sun_thunder", "霆曜", "Thunder", "zigzag",  "迅猛與震懾",   { 0.70f, 0.50f, 1.00f }, 11, 1, 6, 3.0f, 0.50f, 1.00f, { "storm" });
        auto God = [&](const char* Id, const char* Name, const char* Domain, bool Demon, FColor C, std::vector<std::pair<float, float>> Stars, std::vector<std::pair<int, int>> Lines, const char* Blessing)
        { FGodDef G; G.Id = Id; G.Name = Name; G.Domain = Domain; G.bDemon = Demon; G.Color = C; G.Stars = std::move(Stars); G.Lines = std::move(Lines); G.Blessing = Blessing; T.Gods.push_back(std::move(G)); };
        // 十位主神（設定集〈宗教信仰〉：常見十大主神教派；第十位用〈佩樂伊奇〉，待你確認）
        God("god_selvrona", "瑟爾芙洛娜", "職業與燈塔", false, { 1.00f, 0.85f, 0.40f },   // 燈塔
            { { -0.5f, -0.9f }, { 0.5f, -0.9f }, { -0.3f, -0.2f }, { 0.3f, -0.2f }, { -0.2f, 0.5f }, { 0.2f, 0.5f }, { 0.f, 0.85f }, { -0.75f, 0.85f }, { 0.75f, 0.85f } },
            { { 0, 2 }, { 1, 3 }, { 2, 4 }, { 3, 5 }, { 4, 5 }, { 4, 6 }, { 5, 6 }, { 6, 7 }, { 6, 8 } }, "bless_skill_exp");
        God("god_ergoris", "艾爾戈瑞斯", "戰爭與享樂", false, { 0.90f, 0.25f, 0.20f },   // 交叉雙劍與酒杯
            { { -0.8f, 0.8f }, { 0.25f, -0.45f }, { 0.8f, 0.8f }, { -0.25f, -0.45f }, { 0.f, 0.15f }, { 0.f, -0.6f }, { -0.25f, -0.95f }, { 0.25f, -0.95f } },
            { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 5, 6 }, { 5, 7 } }, "bless_attack");
        God("god_ruiyao", "瑞堯圖赫拓", "建設與豐饒", false, { 0.60f, 0.85f, 0.30f },   // 鎚與麥穗
            { { -0.65f, 0.6f }, { -0.05f, 0.6f }, { -0.35f, 0.6f }, { -0.35f, -0.85f }, { 0.5f, -0.85f }, { 0.5f, 0.45f }, { 0.3f, 0.1f }, { 0.7f, 0.1f }, { 0.3f, 0.4f }, { 0.7f, 0.4f } },
            { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 5, 6 }, { 5, 7 }, { 5, 8 }, { 5, 9 } }, "bless_harvest");
        God("god_evelifia", "伊薇莉菲婭", "愛、欲與美", false, { 1.00f, 0.50f, 0.75f },   // 愛心
            { { 0.f, -0.85f }, { -0.75f, 0.0f }, { -0.5f, 0.6f }, { 0.f, 0.3f }, { 0.5f, 0.6f }, { 0.75f, 0.0f } },
            { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 0 } }, "bless_charm");
        God("god_taijin", "泰金奧德蒙", "財富、貿易與權力", false, { 1.00f, 0.82f, 0.20f },   // 王冠
            { { -0.7f, -0.35f }, { -0.7f, 0.4f }, { -0.35f, 0.05f }, { 0.f, 0.65f }, { 0.35f, 0.05f }, { 0.7f, 0.4f }, { 0.7f, -0.35f } },
            { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 6 }, { 6, 0 } }, "bless_gold");
        God("god_fretorion", "弗雷托里恩", "自由與自我", false, { 0.50f, 0.80f, 1.00f },   // 展翅飛鳥
            { { -0.9f, 0.2f }, { -0.45f, 0.5f }, { 0.f, 0.f }, { 0.45f, 0.5f }, { 0.9f, 0.2f }, { 0.f, -0.7f } },
            { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 2, 5 } }, "bless_speed");
        God("god_sirenola", "賽蓮諾拉", "和平與驚喜", false, { 0.85f, 0.80f, 1.00f },   // 五芒星
            { { 0.f, 0.9f }, { 0.3f, 0.3f }, { 0.9f, 0.2f }, { 0.4f, -0.2f }, { 0.55f, -0.85f }, { 0.f, -0.45f }, { -0.55f, -0.85f }, { -0.4f, -0.2f }, { -0.9f, 0.2f }, { -0.3f, 0.3f } },
            { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 8 }, { 8, 9 }, { 9, 0 } }, "bless_calm");
        God("god_fonkarodi", "馮卡洛狄", "旅行與狩獵", false, { 0.30f, 0.70f, 0.50f },   // 弓箭
            { { -0.3f, 0.9f }, { -0.65f, 0.3f }, { -0.65f, -0.3f }, { -0.3f, -0.9f }, { -0.3f, 0.f }, { 0.9f, 0.f }, { 0.6f, 0.22f }, { 0.6f, -0.22f } },
            { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 0, 3 }, { 4, 5 }, { 5, 6 }, { 5, 7 } }, "bless_drop");
        God("god_dizichen", "諦紫辰", "星龍鳳神與究明", false, { 0.70f, 0.45f, 1.00f },   // 龍鳳環繞一星
            { { -0.9f, -0.5f }, { -0.5f, 0.3f }, { 0.f, 0.65f }, { 0.35f, 0.15f }, { 0.9f, -0.5f }, { 0.5f, 0.3f }, { 0.05f, -0.25f }, { 0.f, 0.05f } },
            { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 4, 5 }, { 5, 6 }, { 6, 3 } }, "bless_insight");
        God("god_pleyichi", "佩樂伊奇", "遊戲與幽默", false, { 1.00f, 0.60f, 0.10f },   // 骰子
            { { -0.6f, -0.6f }, { 0.6f, -0.6f }, { 0.6f, 0.6f }, { -0.6f, 0.6f }, { 0.f, 0.f }, { -0.3f, 0.3f }, { 0.3f, -0.3f } },
            { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 } }, "bless_luck");
        // 三位魔神（只在新月夜輪流出現）
        God("demon_gulewiks", "古雷維克斯", "貪婪與掠奪", true, { 0.75f, 0.35f, 0.10f },   // 利爪
            { { 0.f, -0.85f }, { -0.7f, 0.8f }, { -0.25f, 0.9f }, { 0.25f, 0.9f }, { 0.7f, 0.8f } },
            { { 0, 1 }, { 0, 2 }, { 0, 3 }, { 0, 4 } }, "curse_greed");
        God("demon_baloukusi", "巴羅庫肆", "暴食與虐殺", true, { 0.80f, 0.10f, 0.15f },   // 巨顎
            { { -0.8f, 0.2f }, { -0.4f, 0.6f }, { 0.f, 0.2f }, { 0.4f, 0.6f }, { 0.8f, 0.2f }, { -0.8f, -0.2f }, { -0.4f, -0.6f }, { 0.f, -0.2f }, { 0.4f, -0.6f }, { 0.8f, -0.2f } },
            { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 5, 6 }, { 6, 7 }, { 7, 8 }, { 8, 9 } }, "curse_hunger");
        God("demon_beilaguida", "貝拉詭達", "背叛與虛偽", true, { 0.55f, 0.30f, 0.70f },   // 雙面具與匕首
            { { -0.5f, 0.6f }, { 0.5f, 0.6f }, { 0.6f, -0.1f }, { 0.f, -0.8f }, { -0.6f, -0.1f }, { 0.f, 0.95f }, { 0.f, -0.3f } },
            { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 4, 0 }, { 5, 6 } }, "curse_betray");
        T.Moon.FullMoonGodId = "god_dizichen";
        T.Moon.Name = "映月";
        T.Moon.Lore = "異世界唯一的月亮，據說是眾神投向人間的鏡子：誰的星座當空，它就映出誰的顏色。月相忽快忽慢（月行疾遲），古人說那是諸神在輪流撥弄它。新月夜它隱沒，魔神的星座無人遮擋；滿月夜它圓滿，諦紫辰垂象。";
        auto Fx = [&](const char* Id, const char* Name, const char* Stat, float V, const char* Desc, std::vector<std::pair<std::string, float>> Extra = {}) { FEffectDef E; E.Id = Id; E.Name = Name; E.Desc = Desc; E.Stat = Stat; E.Value = V; E.Extra = std::move(Extra); T.Effects.push_back(std::move(E)); };
        // 星恩：主星座全效果、伴星座半效果，持續整夜。數值【我補的，待實測】
        Fx("bless_skill_exp", "燈塔指引", "skill_exp", 0.10f, "技能（職業）經驗 +10%");
        Fx("bless_attack", "戰意高昂", "attack", 0.05f, "攻擊力 +5%");
        Fx("bless_harvest", "豐饒祝福", "gather_drop", 0.10f, "採集與耕作掉落 +10%");
        Fx("bless_charm", "魅惑之夜", "npc_favor", 0.15f, "NPC 好感度獲得 +15%");
        Fx("bless_gold", "財運亨通", "gold_gain", 0.10f, "金幣獲得 +10%");
        Fx("bless_speed", "自由之風", "move_speed", 0.05f, "移動速度 +5%");
        Fx("bless_calm", "安寧之夜", "emotion_calm", 0.10f, "負面情緒累積 −10%");
        Fx("bless_drop", "狩獵順遂", "loot_drop", 0.10f, "怪物掉落率 +10%");
        Fx("bless_insight", "究明垂象", "skill_exp", 0.20f, "技能經驗 +20%（垂象夜，月光最亮）");
        Fx("bless_luck", "幸運骰子", "luck", 0.10f, "幸運 +10%（暴擊率 +5%、稀有掉落機率 ×1.1）");
        // 魔神詛咒（魔神夜：風險與獎勵並存；怪物強化另由 mob_power 提供）
        Fx("curse_greed", "貪婪之夜", "rare_drop", 0.25f, "稀有掉落 +25%，普通掉落 −15%，怪物強度 +20%", { { "common_drop", -0.15f }, { "mob_power", 0.20f } });
        Fx("curse_hunger", "暴食之夜", "hunger_rate", 0.50f, "飢餓速度 +50%，擊殺回復最大生命 3%，怪物強度 +20%", { { "kill_heal", 0.03f }, { "mob_power", 0.20f } });
        Fx("curse_betray", "背叛之夜", "npc_favor", -0.20f, "NPC 好感度獲得 −20%，毒系技能傷害 +20%，怪物強度 +20%", { { "poison_dmg", 0.20f }, { "mob_power", 0.20f } });
        return T;
    }
}
