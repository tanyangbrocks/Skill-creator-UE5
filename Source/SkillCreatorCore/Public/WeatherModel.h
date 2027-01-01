// 天氣模型（2027-01-01；docs/plan-天氣系統.md）：純 C++、不含 UE 標頭，可用 g++ 單獨編譯與測試。
// 天氣是「(世界種子, 氣候區格, 遊戲 tick)」的純函數，不存狀態：存檔只要有種子與時鐘就能重現。
// 每個時段（SlotTicks）：
//   ① 抽一個「底色天氣」（ambient：晴、陰、大太陽、大風…），整個時段有效，時段開頭與上一時段的底色交叉淡入；
//   ② 依 EventChance 抽一個「事件天氣」（event：雨、雪、暴風雪、雷暴、沙塵暴…），在時段內的一段時間出現（強度包絡淡入淡出），
//      事件可指定這個時段的底色必須是某種（雨＝陰天）。
// 除了天氣種類，還算出預報會說的量：氣溫、風速、風向、濕度、紫外線、空氣品質、降雨機率、能見度。
// 世界觀相關的天氣（魔力風暴…）之後只是加資料列，不改演算法。
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace Weather
{
    constexpr int64_t TicksPerSecond = 20;        // 與 UGameClockSubsystem 一致
    constexpr int64_t TicksPerDay    = 28800;     // 24 遊戲小時
    constexpr int64_t SlotTicks      = 12000;     // 一個排程時段＝10 遊戲分鐘（現實約 10 分鐘）
    constexpr int64_t AmbientBlendTicks = 1200;   // 時段開頭 60 秒與上一時段的底色交叉淡入
    constexpr float   DawnFrac = 5400.f / 28800.f;    // 白天 04:30～19:30（同 UGameClockSubsystem）
    constexpr float   DuskFrac = 23400.f / 28800.f;

    // ── 氣候（由世界噪聲與群系決定；呼叫端算好傳入）──
    struct FClimate
    {
        float Temp = 0.f;          // 溫度 −1～1
        float Humid = 0.f;         // 濕度 −1～1
        std::string BiomeId;       // 氣候區中心的群系 Id（可空）
        float AqiBase = 25.f;      // 這個群系平時的空氣品質指數（瘴氣、灰燼地區較高）
        float Altitude01 = 0.f;    // 0＝低處、1＝高山（尖鋒山地高處用；目前沒有資料就傳 0）
    };

    // ── 效果：「種類 Id＋參數」，由遊戲端處理器登記表執行（演算法不認識種類）──
    struct FEffect
    {
        std::string Kind;          // apply_status、extinguish_fire、puddle、snow_layer、lightning、…
        std::string Id;            // 對象 Id（狀態 Id、現象 Id…）
        float A = 0.f, B = 0.f, C = 0.f;   // 參數（意義由 Kind 決定，見 docs/plan-天氣系統.md 第五節）
    };

    enum class EGroup : uint8_t { Ambient, Event };

    struct FWeatherDef
    {
        std::string Id, Name;
        EGroup Group = EGroup::Ambient;
        // 出現條件
        float TempMin = -1.f, TempMax = 1.01f, HumidMin = -1.f, HumidMax = 1.01f;
        float AltitudeMin = 0.f;                  // 高山條件（暴風雪：溫度夠低或高處）
        std::vector<std::string> BiomeIds;        // 空＝不限群系
        bool  bAltitudeOrClimate = false;         // true：氣候條件「或」高度條件成立即可（暴風雪在山地高處）
        float Weight = 1.f;
        // 事件才用
        int64_t DurationMin = 1200, DurationMax = 3600;   // tick
        std::string AmbientOverride;              // 事件進行的時段，底色強制為這個 Id（雨＝陰天）
        float RampInSec = 20.f, RampOutSec = 30.f;
        // 氣象量（底色完整時的值；事件以強度混入）
        float CloudCover = 0.f;                   // 雲量 0～1
        float WindBase = 2.f, WindGust = 1.f;     // 風速（格／秒＝公尺／秒）
        float HumidDelta = 0.f;                   // 相對濕度加減
        float TempDeltaC = 0.f;                   // 氣溫加減（°C）
        float UvMul = 1.f;                        // 紫外線倍率
        float AqiDelta = 0.f;                     // 空氣品質指數加減
        float Visibility = 1.f;                   // 能見度倍率 0～1
        float MoveSpeedMul = 1.f;
        int   PrecipKind = 0;                     // 0 無、1 雨、2 雪、3 沙塵
        bool  bNeedsSkyExposure = false;          // 效果只作用在頭頂沒遮蔽的地方
        std::string Visual;                       // 視覺種類 Id（rain、snow、dust、lightning…）
        std::vector<FEffect> Effects;
        std::vector<std::string> Tags;
        bool HasTag(const std::string& T) const { for (const auto& X : Tags) if (X == T) return true; return false; }
    };

    struct FTable
    {
        std::vector<FWeatherDef> Defs;
        float EventChance = 0.35f;                // 每個時段出現事件天氣的機率
        int Find(const std::string& Id) const { for (size_t i = 0; i < Defs.size(); ++i) if (Defs[i].Id == Id) return int(i); return -1; }
    };

    // ── 輸出 ──
    struct FSample
    {
        int   AmbientIdx = -1;            // 底色（混合後取權重大的）
        int   EventIdx = -1;              // 目前的事件天氣（沒有＝−1）
        float EventIntensity = 0.f;       // 事件強度 0～1
        int   DominantIdx = -1;           // 顯示用的主要天氣：事件強度 > 0.05 取事件，否則底色
        float DominantIntensity = 1.f;
        // 預報量
        float CloudCover = 0.f, TemperatureC = 15.f, WindSpeed = 2.f, WindDirDeg = 0.f;
        float Humidity = 0.5f, UvIndex = 0.f, Aqi = 25.f, RainChancePct = 0.f, Visibility = 1.f, MoveSpeedMul = 1.f;
        float PrecipIntensity = 0.f;      // 目前降水（雨／雪／沙塵）強度
        int   PrecipKind = 0;
        bool  bIsDay = true;
        float SunElevation01 = 0.f;       // 太陽高度 0～1（0＝地平線或夜晚）；之後由「天體系統」取代
    };

    // ── 雜湊（splitmix64）──
    inline uint64_t Mix(uint64_t X) { X += 0x9E3779B97F4A7C15ull; X = (X ^ (X >> 30)) * 0xBF58476D1CE4E5B9ull; X = (X ^ (X >> 27)) * 0x94D049BB133111EBull; return X ^ (X >> 31); }
    inline uint64_t Hash(uint64_t Seed, int64_t A, int64_t B, int64_t C, uint64_t Salt)
    {
        uint64_t H = Mix(Seed ^ 0xA5A5A5A5ull);
        H = Mix(H ^ uint64_t(A) * 0x9E3779B1ull); H = Mix(H ^ uint64_t(B) * 0x85EBCA77ull); H = Mix(H ^ uint64_t(C) * 0xC2B2AE3Dull); H = Mix(H ^ Salt * 0x27D4EB2Full);
        return H;
    }
    inline float Rand01(uint64_t Seed, int64_t A, int64_t B, int64_t C, uint64_t Salt) { return float(double(Hash(Seed, A, B, C, Salt) >> 11) / double(1ull << 53)); }

    inline float Clamp(float V, float Lo, float Hi) { return V < Lo ? Lo : (V > Hi ? Hi : V); }
    inline float Lerp(float A, float B, float T) { return A + (B - A) * T; }
    inline float Smooth(float T) { T = Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }

    // 這種天氣在這個氣候能不能出現
    inline bool Eligible(const FWeatherDef& D, const FClimate& C)
    {
        if (!D.BiomeIds.empty())
        {
            bool bIn = false; for (const auto& B : D.BiomeIds) if (B == C.BiomeId) { bIn = true; break; }
            if (!bIn) return false;
        }
        const bool bClimate = C.Temp >= D.TempMin && C.Temp <= D.TempMax && C.Humid >= D.HumidMin && C.Humid <= D.HumidMax;
        if (D.bAltitudeOrClimate) return bClimate || C.Altitude01 >= D.AltitudeMin;
        return bClimate && C.Altitude01 >= D.AltitudeMin;
    }

    // 依權重抽（R 為 0～1）；沒有符合者回 −1
    inline int PickWeighted(const FTable& T, const FClimate& C, EGroup G, float R, const std::string* OnlyId = nullptr)
    {
        float Sum = 0.f;
        for (const auto& D : T.Defs) if (D.Group == G && Eligible(D, C) && (!OnlyId || D.Id == *OnlyId)) Sum += D.Weight;
        if (Sum <= 0.f) return -1;
        float Acc = 0.f; const float Target = R * Sum; int Last = -1;
        for (size_t i = 0; i < T.Defs.size(); ++i)
        {
            const FWeatherDef& D = T.Defs[i];
            if (D.Group != G || !Eligible(D, C) || (OnlyId && D.Id != *OnlyId)) continue;
            Last = int(i); Acc += D.Weight; if (Target < Acc) return Last;
        }
        return Last;
    }

    struct FSlotPlan
    {
        int EventIdx = -1; int64_t EventStart = 0, EventDur = 0;   // 相對時段開頭的 tick
        int AmbientIdx = -1;
    };

    // 一個（氣候區格，時段）的排程：固定由雜湊決定
    inline FSlotPlan PlanSlot(const FTable& T, uint64_t Seed, int64_t CX, int64_t CZ, int64_t Slot, const FClimate& C)
    {
        FSlotPlan P;
        if (Rand01(Seed, CX, CZ, Slot, 2) < T.EventChance)
        {
            P.EventIdx = PickWeighted(T, C, EGroup::Event, Rand01(Seed, CX, CZ, Slot, 3));
            if (P.EventIdx >= 0)
            {
                const FWeatherDef& E = T.Defs[size_t(P.EventIdx)];
                int64_t Dur = E.DurationMin + int64_t(Rand01(Seed, CX, CZ, Slot, 5) * float(E.DurationMax - E.DurationMin));
                if (Dur > SlotTicks - 200) Dur = SlotTicks - 200;
                P.EventDur = Dur;
                P.EventStart = int64_t(Rand01(Seed, CX, CZ, Slot, 4) * float(SlotTicks - Dur));
            }
        }
        if (P.EventIdx >= 0 && !T.Defs[size_t(P.EventIdx)].AmbientOverride.empty())
            P.AmbientIdx = T.Find(T.Defs[size_t(P.EventIdx)].AmbientOverride);
        if (P.AmbientIdx < 0) P.AmbientIdx = PickWeighted(T, C, EGroup::Ambient, Rand01(Seed, CX, CZ, Slot, 1));
        return P;
    }

    // 事件強度包絡（tick 相對時段開頭）：淡入、持平、淡出
    inline float EventEnvelope(const FWeatherDef& E, const FSlotPlan& P, int64_t Offset)
    {
        if (P.EventIdx < 0) return 0.f;
        const double T = double(Offset - P.EventStart);
        if (T < 0 || T > double(P.EventDur)) return 0.f;
        const double In = double(E.RampInSec) * double(TicksPerSecond), Out = double(E.RampOutSec) * double(TicksPerSecond);
        double V = 1.0;
        if (In > 0 && T < In) V = std::fmin(V, T / In);
        if (Out > 0 && double(P.EventDur) - T < Out) V = std::fmin(V, (double(P.EventDur) - T) / Out);
        return float(V < 0 ? 0 : V);
    }

    // 風向：每 3 遊戲分鐘一個隨機角度節點，之間走最短弧度平滑插值
    inline float WindDirection(uint64_t Seed, int64_t CX, int64_t CZ, int64_t Ticks)
    {
        constexpr int64_t Knot = 3600;
        const int64_t K = Ticks / Knot; const float F = Smooth(float(Ticks % Knot) / float(Knot));
        const float A = Rand01(Seed, CX, CZ, K, 11) * 360.f, B = Rand01(Seed, CX, CZ, K + 1, 11) * 360.f;
        float D = B - A; while (D > 180.f) D -= 360.f; while (D < -180.f) D += 360.f;
        float R = A + D * F; while (R < 0.f) R += 360.f; while (R >= 360.f) R -= 360.f;
        return R;
    }
    // 陣風係數 0.7～1.3：每 30 秒一個節點
    inline float GustFactor(uint64_t Seed, int64_t CX, int64_t CZ, int64_t Ticks)
    {
        constexpr int64_t Knot = 600;
        const int64_t K = Ticks / Knot; const float F = Smooth(float(Ticks % Knot) / float(Knot));
        return 0.7f + 0.6f * Lerp(Rand01(Seed, CX, CZ, K, 12), Rand01(Seed, CX, CZ, K + 1, 12), F);
    }

    // 太陽高度（0～1）：白天 04:30～19:30 的正弦；之後由「天體系統」取代
    inline float SunElevation(float DayFrac)
    {
        if (DayFrac < DawnFrac || DayFrac > DuskFrac) return 0.f;
        return std::sin(3.14159265f * (DayFrac - DawnFrac) / (DuskFrac - DawnFrac));
    }

    inline const char* AqiLabel(float Aqi)
    {
        return Aqi <= 50.f ? "良好" : Aqi <= 100.f ? "普通" : Aqi <= 150.f ? "對敏感族群不健康" : Aqi <= 200.f ? "不健康" : Aqi <= 300.f ? "非常不健康" : "有害";
    }
    inline const char* UvLabel(float Uv) { return Uv < 3.f ? "低量" : Uv < 6.f ? "中量" : Uv < 8.f ? "高量" : Uv < 11.f ? "過量" : "危險"; }
    inline const char* WindDirLabel(float Deg)
    {
        static const char* N[8] = { "北", "東北", "東", "東南", "南", "西南", "西", "西北" };
        return N[int((Deg + 22.5f) / 45.f) % 8];   // 風向＝風「吹來」的方向
    }

    // 主函數。DayTicks＝Ticks % TicksPerDay 由函數自己算。
    // ForceEvent／ForceIntensity：強制某個事件天氣以固定強度出現（領域圖騰「天候操控」覆寫、Weather.Set 除錯指令用）；−1＝不強制
    inline FSample Query(const FTable& T, uint64_t Seed, int64_t CX, int64_t CZ, int64_t Ticks, const FClimate& C, int ForceEvent = -1, float ForceIntensity = 1.f)
    {
        FSample S;
        if (T.Defs.empty()) return S;
        const int64_t Slot = Ticks / SlotTicks, Off = Ticks % SlotTicks;
        FSlotPlan Cur = PlanSlot(T, Seed, CX, CZ, Slot, C);
        const bool bForced = ForceEvent >= 0 && size_t(ForceEvent) < T.Defs.size();
        if (bForced)
        {
            Cur.EventIdx = ForceEvent;
            const std::string& Ov = T.Defs[size_t(ForceEvent)].AmbientOverride;
            const int OvIdx = Ov.empty() ? -1 : T.Find(Ov);
            if (OvIdx >= 0) Cur.AmbientIdx = OvIdx;
        }
        // 底色：時段開頭與上一時段交叉淡入
        float BlendPrev = 0.f; int PrevIdx = -1;
        if (Off < AmbientBlendTicks && Slot > 0)
        {
            PrevIdx = PlanSlot(T, Seed, CX, CZ, Slot - 1, C).AmbientIdx;
            BlendPrev = 1.f - Smooth(float(Off) / float(AmbientBlendTicks));
        }
        const FWeatherDef* AC = Cur.AmbientIdx >= 0 ? &T.Defs[size_t(Cur.AmbientIdx)] : nullptr;
        const FWeatherDef* AP = PrevIdx >= 0 ? &T.Defs[size_t(PrevIdx)] : nullptr;
        S.AmbientIdx = (BlendPrev > 0.5f && AP) ? PrevIdx : Cur.AmbientIdx;
        const FWeatherDef* Ev = nullptr; float EI = 0.f;
        if (Cur.EventIdx >= 0) { Ev = &T.Defs[size_t(Cur.EventIdx)]; EI = bForced ? Clamp(ForceIntensity, 0.f, 1.f) : EventEnvelope(*Ev, Cur, Off); }
        // 氣象量：底色（含淡入）→ 事件混入
        auto Mixed = [&](float FWeatherDef::*Member, float Neutral) -> float
        {
            float V = AC ? AC->*Member : Neutral;
            if (AP) V = Lerp(V, AP->*Member, BlendPrev);
            if (Ev) V = Lerp(V, Ev->*Member, EI);
            return V;
        };
        auto MixedDelta = [&](float FWeatherDef::*Member) -> float   // 加減類：事件的值乘強度後疊上
        {
            float V = AC ? AC->*Member : 0.f;
            if (AP) V = Lerp(V, AP->*Member, BlendPrev);
            if (Ev) V += (Ev->*Member) * EI;
            return V;
        };
        const float DayFrac = float(Ticks % TicksPerDay) / float(TicksPerDay);
        S.SunElevation01 = SunElevation(DayFrac);
        S.bIsDay = S.SunElevation01 > 0.f;
        S.CloudCover = Clamp(Mixed(&FWeatherDef::CloudCover, 0.f), 0.f, 1.f);
        const float Wind = Mixed(&FWeatherDef::WindBase, 2.f) + Mixed(&FWeatherDef::WindGust, 1.f) * (GustFactor(Seed, CX, CZ, Ticks) - 0.7f) / 0.6f;
        S.WindSpeed = Wind < 0.f ? 0.f : Wind;
        S.WindDirDeg = WindDirection(Seed, CX, CZ, Ticks);
        const float Diurnal = 5.f * std::cos(6.2831853f * (DayFrac - 0.583f));   // 14:00 最熱
        S.TemperatureC = 12.5f + 32.5f * C.Temp + Diurnal + MixedDelta(&FWeatherDef::TempDeltaC);
        S.Humidity = Clamp(0.55f + 0.35f * C.Humid + (S.bIsDay ? 0.f : 0.08f) + MixedDelta(&FWeatherDef::HumidDelta), 0.05f, 1.f);
        const float UvMul = Mixed(&FWeatherDef::UvMul, 1.f);
        S.UvIndex = Clamp(11.f * S.SunElevation01 * (1.f - 0.75f * S.CloudCover) * UvMul, 0.f, 15.f);
        S.Aqi = Clamp(C.AqiBase + MixedDelta(&FWeatherDef::AqiDelta), 0.f, 500.f);
        S.Visibility = Clamp(Mixed(&FWeatherDef::Visibility, 1.f), 0.05f, 1.f);
        S.MoveSpeedMul = Clamp(Mixed(&FWeatherDef::MoveSpeedMul, 1.f), 0.2f, 1.5f);
        S.EventIdx = (Ev && EI > 0.f) ? Cur.EventIdx : -1;
        S.EventIntensity = S.EventIdx >= 0 ? EI : 0.f;
        if (Ev && EI > 0.f) { S.PrecipKind = Ev->PrecipKind; S.PrecipIntensity = Ev->PrecipKind ? EI : 0.f; }
        if (S.EventIdx >= 0 && EI > 0.05f) { S.DominantIdx = S.EventIdx; S.DominantIntensity = EI; }
        else { S.DominantIdx = S.AmbientIdx; S.DominantIntensity = 1.f; }
        // 降雨機率（未來一個時段內「有降水」的機率預報）：先驗＋對真實結果的不完全掌握（預報準確度 0.55）
        {
            float Pw = 0.f, Tot = 0.f;
            for (const auto& D : T.Defs) if (D.Group == EGroup::Event && Eligible(D, C)) { Tot += D.Weight; if (D.PrecipKind == 1 || D.PrecipKind == 2) Pw += D.Weight; }
            const float Prior = (Tot > 0.f) ? T.EventChance * (Pw / Tot) : 0.f;
            const FSlotPlan Next = PlanSlot(T, Seed, CX, CZ, Slot + 1, C);
            const bool bTruthNext = Next.EventIdx >= 0 && (T.Defs[size_t(Next.EventIdx)].PrecipKind == 1 || T.Defs[size_t(Next.EventIdx)].PrecipKind == 2);
            const bool bTruthNow = Cur.EventIdx >= 0 && (Ev->PrecipKind == 1 || Ev->PrecipKind == 2) && (bForced || Off + 2400 > Cur.EventStart);   // 這個時段的降水事件還沒結束或 2 分鐘內要開始
            float Truth = (bTruthNow || bTruthNext) ? 1.f : 0.f;
            float Chance = 0.45f * Prior + 0.55f * Truth;
            if (S.PrecipIntensity > 0.f && (S.PrecipKind == 1 || S.PrecipKind == 2)) Chance = Lerp(Chance, 1.f, S.PrecipIntensity);
            S.RainChancePct = Clamp(Chance, 0.02f, 0.99f) * 100.f;
            if (Prior <= 0.f && Truth <= 0.f) S.RainChancePct = 0.f;   // 這個氣候根本不降水
        }
        return S;
    }

    // 兩個樣本線性混合（氣候區交界淡入淡出用）：數值欄位插值，天氣種類取權重大的
    inline FSample Blend(const FSample& A, const FSample& B, float T)
    {
        if (T <= 0.f) return A;
        if (T >= 1.f) return B;
        FSample R = (T < 0.5f) ? A : B;   // 種類、旗標取權重大的一邊
        R.EventIntensity = Lerp(A.EventIntensity, B.EventIntensity, T);
        R.CloudCover = Lerp(A.CloudCover, B.CloudCover, T); R.TemperatureC = Lerp(A.TemperatureC, B.TemperatureC, T);
        R.WindSpeed = Lerp(A.WindSpeed, B.WindSpeed, T);
        float D = B.WindDirDeg - A.WindDirDeg; while (D > 180.f) D -= 360.f; while (D < -180.f) D += 360.f;
        R.WindDirDeg = A.WindDirDeg + D * T; while (R.WindDirDeg < 0.f) R.WindDirDeg += 360.f; while (R.WindDirDeg >= 360.f) R.WindDirDeg -= 360.f;
        R.Humidity = Lerp(A.Humidity, B.Humidity, T); R.UvIndex = Lerp(A.UvIndex, B.UvIndex, T); R.Aqi = Lerp(A.Aqi, B.Aqi, T);
        R.RainChancePct = Lerp(A.RainChancePct, B.RainChancePct, T); R.Visibility = Lerp(A.Visibility, B.Visibility, T);
        R.MoveSpeedMul = Lerp(A.MoveSpeedMul, B.MoveSpeedMul, T); R.PrecipIntensity = Lerp(A.PrecipIntensity, B.PrecipIntensity, T);
        R.DominantIntensity = Lerp(A.DominantIntensity, B.DominantIntensity, T); R.SunElevation01 = A.SunElevation01;
        return R;
    }

    // ── 預設資料表（第一批＋底色；數值【我補的】，待你確認）──
    inline FTable DefaultTable()
    {
        FTable T; T.EventChance = 0.35f;
        auto Add = [&](FWeatherDef D) { T.Defs.push_back(std::move(D)); };
        FWeatherDef D;
        // 底色
        D = FWeatherDef(); D.Id = "clear"; D.Name = "晴天"; D.Weight = 40.f; D.CloudCover = 0.1f; D.WindBase = 2.5f; D.WindGust = 2.f; D.TempDeltaC = 1.f; D.HumidDelta = -0.05f; D.Visual = ""; Add(D);
        D = FWeatherDef(); D.Id = "overcast"; D.Name = "陰天"; D.Weight = 18.f; D.HumidMin = -0.6f; D.CloudCover = 0.85f; D.WindBase = 3.f; D.WindGust = 2.f; D.TempDeltaC = -2.f; D.HumidDelta = 0.08f; D.UvMul = 0.55f; D.Tags = { "cloudy" }; Add(D);
        D = FWeatherDef(); D.Id = "scorching_sun"; D.Name = "大太陽"; D.Weight = 14.f; D.TempMin = 0.35f; D.CloudCover = 0.f; D.WindBase = 1.5f; D.WindGust = 1.f; D.TempDeltaC = 5.f; D.HumidDelta = -0.12f; D.UvMul = 1.35f; D.Tags = { "hot", "sunny" }; Add(D);
        D = FWeatherDef(); D.Id = "windy"; D.Name = "大風天"; D.Weight = 12.f; D.CloudCover = 0.35f; D.WindBase = 11.f; D.WindGust = 6.f; D.TempDeltaC = -1.f; D.AqiDelta = -12.f; D.Tags = { "windy" }; D.Visual = "wind"; Add(D);
        // 事件
        D = FWeatherDef(); D.Id = "light_rain"; D.Name = "小雨"; D.Group = EGroup::Event; D.Weight = 10.f; D.TempMin = -0.2f; D.TempMax = 0.8f; D.HumidMin = -0.1f; D.DurationMin = 2400; D.DurationMax = 6000; D.AmbientOverride = "overcast";
        D.CloudCover = 0.9f; D.WindBase = 4.f; D.WindGust = 2.f; D.HumidDelta = 0.25f; D.TempDeltaC = -3.f; D.UvMul = 0.35f; D.AqiDelta = -20.f; D.Visibility = 0.85f; D.PrecipKind = 1; D.bNeedsSkyExposure = true; D.Visual = "rain"; D.Tags = { "wet", "rain" };
        D.Effects = { { "apply_status", "Wet", 5.f, 2.f, 0.f }, { "extinguish_fire", "", 0.5f, 0.f, 0.f } }; Add(D);
        D = FWeatherDef(); D.Id = "heavy_rain"; D.Name = "暴雨"; D.Group = EGroup::Event; D.Weight = 5.f; D.TempMin = 0.2f; D.HumidMin = 0.35f; D.DurationMin = 1200; D.DurationMax = 3600; D.AmbientOverride = "overcast";
        D.CloudCover = 1.f; D.WindBase = 8.f; D.WindGust = 4.f; D.HumidDelta = 0.4f; D.TempDeltaC = -5.f; D.UvMul = 0.2f; D.AqiDelta = -30.f; D.Visibility = 0.8f; D.PrecipKind = 1; D.bNeedsSkyExposure = true; D.Visual = "rain"; D.Tags = { "wet", "rain", "stormy" };
        D.Effects = { { "apply_status", "Wet", 8.f, 2.f, 0.f }, { "extinguish_fire", "", 1.f, 0.f, 0.f }, { "puddle", "", 0.15f, 30.f, 0.f } }; Add(D);
        D = FWeatherDef(); D.Id = "snow"; D.Name = "降雪"; D.Group = EGroup::Event; D.Weight = 9.f; D.TempMax = -0.2f; D.DurationMin = 3600; D.DurationMax = 7200; D.AmbientOverride = "overcast";
        D.CloudCover = 0.95f; D.WindBase = 3.f; D.WindGust = 2.f; D.HumidDelta = 0.2f; D.TempDeltaC = -4.f; D.UvMul = 0.4f; D.Visibility = 0.8f; D.MoveSpeedMul = 0.95f; D.PrecipKind = 2; D.bNeedsSkyExposure = true; D.Visual = "snow"; D.Tags = { "cold", "snow" };
        D.Effects = { { "snow_layer", "", 40.f, 1.f, 0.f } }; Add(D);   // A＝每秒鋪幾欄（×強度）、B＝最多幾 tile 厚（第一版只鋪薄雪 1 tile）
        // 暴風雪：只在極寒地區（平坦雪原），或山地高處（尖鋒山地；目前還沒有高度資料，之後補）
        D = FWeatherDef(); D.Id = "blizzard"; D.Name = "暴風雪"; D.Group = EGroup::Event; D.Weight = 4.f; D.TempMax = -0.4f; D.BiomeIds = { "SnowField", "Peaks" }; D.AltitudeMin = 0.7f; D.bAltitudeOrClimate = true; D.DurationMin = 2400; D.DurationMax = 4800; D.AmbientOverride = "overcast";
        D.CloudCover = 1.f; D.WindBase = 16.f; D.WindGust = 8.f; D.HumidDelta = 0.2f; D.TempDeltaC = -10.f; D.UvMul = 0.2f; D.Visibility = 0.6f; D.MoveSpeedMul = 0.9f; D.PrecipKind = 2; D.bNeedsSkyExposure = true; D.Visual = "blizzard"; D.Tags = { "cold", "snow", "stormy" };
        D.Effects = { { "apply_status", "Frostbite", 10.f, 10.f, 0.f }, { "snow_layer", "", 80.f, 1.f, 0.f } }; Add(D);
        D = FWeatherDef(); D.Id = "thunderstorm"; D.Name = "雷暴"; D.Group = EGroup::Event; D.Weight = 5.f; D.TempMin = 0.1f; D.HumidMin = 0.2f; D.DurationMin = 1200; D.DurationMax = 3600; D.AmbientOverride = "overcast";
        D.CloudCover = 1.f; D.WindBase = 9.f; D.WindGust = 6.f; D.HumidDelta = 0.35f; D.TempDeltaC = -4.f; D.UvMul = 0.15f; D.AqiDelta = -25.f; D.Visibility = 0.8f; D.PrecipKind = 1; D.bNeedsSkyExposure = true; D.Visual = "rain"; D.Tags = { "wet", "rain", "stormy", "thunder" };
        D.Effects = { { "apply_status", "Wet", 8.f, 2.f, 0.f }, { "extinguish_fire", "", 1.f, 0.f, 0.f }, { "puddle", "", 0.15f, 30.f, 0.f }, { "lightning", "", 15.f, 30.f, 24.f } }; Add(D);   // puddle：A＝上限比例（×2000 tile）、B＝雨停後幾秒蒸發；lightning：A～B＝間隔秒、C＝半徑（格）
        // 乾燥雷暴：高溫乾燥（惡地之類），不下雨、只落雷（會點燃草木）
        D = FWeatherDef(); D.Id = "dry_thunderstorm"; D.Name = "乾燥雷暴"; D.Group = EGroup::Event; D.Weight = 3.f; D.TempMin = 0.45f; D.HumidMax = -0.1f; D.DurationMin = 1200; D.DurationMax = 2400; D.AmbientOverride = "overcast";
        D.CloudCover = 0.8f; D.WindBase = 10.f; D.WindGust = 6.f; D.TempDeltaC = -2.f; D.AqiDelta = 20.f; D.Visibility = 0.9f; D.Visual = "dry_lightning"; D.Tags = { "stormy", "thunder", "dry" };
        D.Effects = { { "lightning", "", 15.f, 30.f, 24.f } }; Add(D);
        // 沙塵暴：只在沙漠與惡地（高溫、乾、沙土地表）這類合理地區
        D = FWeatherDef(); D.Id = "sandstorm"; D.Name = "沙塵暴"; D.Group = EGroup::Event; D.Weight = 5.f; D.TempMin = 0.45f; D.HumidMax = 0.55f; D.BiomeIds = { "Desert", "Badlands" }; D.DurationMin = 1200; D.DurationMax = 2400; D.AmbientOverride = "windy";
        D.CloudCover = 0.6f; D.WindBase = 18.f; D.WindGust = 8.f; D.HumidDelta = -0.15f; D.TempDeltaC = -2.f; D.UvMul = 0.5f; D.AqiDelta = 250.f; D.Visibility = 0.45f; D.MoveSpeedMul = 0.92f; D.PrecipKind = 3; D.bNeedsSkyExposure = true; D.Visual = "dust"; D.Tags = { "dust", "stormy", "windy" };
        D.Effects = { { "apply_status", "Dust", 6.f, 2.f, 0.f } }; Add(D);
        return T;
    }
}
