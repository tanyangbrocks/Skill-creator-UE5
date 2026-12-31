#pragma once
// 情緒系統純規則（主角與 NPC 共用；docs/設定-情緒系統.md，2026-12-31 設計已定，數值待實測）。
// 八項獨立心情值（0～100）：喜 厭 樂 哀 興 懼 怒 漠。對角線兩兩成「組」：親（喜厭）、悅（樂哀）、振（興懼）、火（怒漠）。
// 每組：淨值 N＝正側−負側（判定 81 種情緒類型）、矛盾量 C＝兩側較小者（≥25 掛矛盾標籤）。|N|＋C＝max(正側,負側)。
// 對立抵消：推一側時削掉對面 κ 倍（預設 0.3）。本檔不依賴任何遊戲類別，可自動測試。
#include "CoreMinimal.h"

namespace Emotion
{
    constexpr int32 NumValues = 8;   // 喜 厭 樂 哀 興 懼 怒 漠（偶數索引＝正側，奇數索引＝負側）
    constexpr int32 NumPairs  = 4;   // 親 悅 振 火
    inline int32 PosOf(int32 Pair) { return Pair * 2; }
    inline int32 NegOf(int32 Pair) { return Pair * 2 + 1; }
    inline int32 OppositeOf(int32 Value) { return Value ^ 1; }

    constexpr float ActiveOn  = 25.f;   // 淨值／矛盾量 ≥ 此值＝活躍
    constexpr float ActiveOff = 20.f;   // 活躍後掉到此值以下才解除（遲滯）
    constexpr float TierMid = 50.f, TierHigh = 75.f;   // 強度三級：淡 25～50、中 50～75、濃 75～100
    constexpr float DefaultKappa = 0.3f;               // 對立抵消率
    constexpr float DefaultBreakLimit = 220.f;         // 失控承受上限（總強度 T）
    constexpr float BaselineMax = 60.f;                // 基線上限（避免永遠鎖死）
    constexpr float SleepDecayMul = 3.f;               // 睡覺時衝擊衰減快 3 倍
    constexpr float DefaultHalfLife[NumValues] = { 240.f, 240.f, 120.f, 120.f, 45.f, 45.f, 30.f, 30.f };   // 秒

    // 一次衝擊：對八個值各推多少（非負）；兩側同時有值＝同時推兩側（會產生矛盾）
    struct SKILLCREATORCORE_API FDelta
    {
        float V[NumValues] = { 0, 0, 0, 0, 0, 0, 0, 0 };
        // 組別快捷：Axis 0～3；Signed>0 推正側、<0 推負側
        FDelta& Push(int32 Pair, float Signed) { if (Signed > 0.f) V[PosOf(Pair)] += Signed; else if (Signed < 0.f) V[NegOf(Pair)] += -Signed; return *this; }
        FDelta& Both(int32 Pair, float Pos, float Neg) { V[PosOf(Pair)] += Pos; V[NegOf(Pair)] += Neg; return *this; }
    };

    // 人格參數（八個值各一組）
    struct SKILLCREATORCORE_API FParams
    {
        float Baseline[NumValues]    = { 0, 0, 0, 0, 0, 0, 0, 0 };
        float React[NumValues]       = { 1, 1, 1, 1, 1, 1, 1, 1 };   // 衝擊倍率
        float HalfLifeMul[NumValues] = { 1, 1, 1, 1, 1, 1, 1, 1 };   // 衰減半衰期倍率（<1 恢復快）
        float Kappa = DefaultKappa;
        float BreakLimit = DefaultBreakLimit;
        void Combine(const FParams& Other, bool bOverrideScalars = false);   // 疊加另一個特質：基線相加、倍率相乘、κ 取較極端的
    };

    // 念頭（記憶）：持續把某些值的基線往上拉的偏移，到期消失
    struct SKILLCREATORCORE_API FThought
    {
        FName Id;
        float Remaining = 0.f;                       // 秒（遊戲時間）
        float Offset[NumValues] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    };

    // 分類結果
    struct SKILLCREATORCORE_API FClassification
    {
        int8  Sign[NumPairs] = { 0, 0, 0, 0 };        // 各組淨值活躍的方向（+1 正側／0 不活躍／−1 負側）
        int32 TypeKey = 40;                           // Σ(符號+1)×3^組，40＝平靜
        int32 Tier = 0;                               // 0 無、1 淡、2 中、3 濃（活躍淨值 |N| 平均）
        bool  bConflict[NumPairs] = { false, false, false, false };
        int32 ConflictTier[NumPairs] = { 0, 0, 0, 0 };   // 各組矛盾強度（1～3）
        int32 ConflictCount = 0;
        int32 ActiveCount = 0;                        // 活躍淨值的組數
        float Net[NumPairs] = { 0, 0, 0, 0 };
        float Conflict[NumPairs] = { 0, 0, 0, 0 };
        float Total = 0.f;                            // 總強度 T（0～400）
        int32 DominantPair = -1;                      // 影響最大的組（max(正側,負側) 最大者；全 0 為 −1）
    };

    // 依三級切點算強度級（1～3）；低於活躍門檻回 0
    SKILLCREATORCORE_API int32 TierOf(float Magnitude);
    // 由 Sign 算類型鍵
    SKILLCREATORCORE_API int32 TypeKeyOf(const int8 (&Sign)[NumPairs]);

    class SKILLCREATORCORE_API FModel
    {
    public:
        float P[NumValues] = { 0, 0, 0, 0, 0, 0, 0, 0 };   // 八項心情值 0～100
        FParams Params;
        TArray<FThought> Thoughts;
        float Stress[NumValues] = { 0, 0, 0, 0, 0, 0, 0, 0 };   // 壓力源對基線的偏移（外部每次 Tick 前設定）

        void Reset();
        // 衝擊（含飽和係數與對立抵消）
        void ApplyImpulse(const FDelta& D);
        void AddThought(const FThought& T);          // 同 Id 重複＝刷新時間（不疊加）
        // 推進時間；bSleeping 時衰減加快
        void Tick(float Dt, bool bSleeping = false);
        // 基線（人格＋念頭＋壓力源）
        void ComputeBaseline(float Out[NumValues]) const;

        float Net(int32 Pair) const { return P[PosOf(Pair)] - P[NegOf(Pair)]; }
        float Conflict(int32 Pair) const { return FMath::Min(P[PosOf(Pair)], P[NegOf(Pair)]); }
        float Total() const;
        float Share(int32 Value) const;              // 占比：該值 ÷ 八項總和（總和為 0 回 0）
        // 分類（含遲滯：以目前活躍狀態為準，並更新）
        const FClassification& Classify();
        const FClassification& Last() const { return Cls; }
        bool IsOverBreakLimit() const { return Total() >= Params.BreakLimit; }
        // 宣洩：把某組兩側都乘上 Factor（失控結束後用）
        void Vent(int32 Pair, float Factor);

    private:
        FClassification Cls;
        bool bActive[NumPairs] = { false, false, false, false };
        bool bConf[NumPairs] = { false, false, false, false };
    };
}
