#include "EmotionModel.h"
#include "DiagLog.h"

namespace Emotion
{
    void FParams::Combine(const FParams& O, bool bOverrideScalars)
    {
        for (int32 i = 0; i < NumValues; ++i)
        {
            Baseline[i] += O.Baseline[i];
            React[i] *= O.React[i];
            HalfLifeMul[i] *= O.HalfLifeMul[i];
        }
        // κ：特質只在偏離預設時才生效（0.1 或 0.6 取代預設）；承受上限相加偏移（以 O.BreakLimit − 預設 表示）
        if (!FMath::IsNearlyEqual(O.Kappa, DefaultKappa) || bOverrideScalars) Kappa = O.Kappa;
        BreakLimit += O.BreakLimit - DefaultBreakLimit;
    }

    int32 TierOf(float M)
    {
        M = FMath::Abs(M);
        if (M < ActiveOn) { SC_EXIT(CoreExit, "檔案", "M_ActiveOn"); return 0; }
        return M < TierMid ? 1 : (M < TierHigh ? 2 : 3);
    }

    int32 TypeKeyOf(const int8 (&S)[NumPairs])
    {
        int32 Key = 0, Mul = 1;
        for (int32 k = 0; k < NumPairs; ++k) { Key += (int32(S[k]) + 1) * Mul; Mul *= 3; }
        return Key;
    }

    void FModel::Reset()
    {
        for (int32 i = 0; i < NumValues; ++i) { P[i] = 0.f; Stress[i] = 0.f; }
        Thoughts.Reset();
        for (int32 k = 0; k < NumPairs; ++k) { bActive[k] = false; bConf[k] = false; }
        Cls = FClassification();
    }

    void FModel::ApplyImpulse(const FDelta& D)
    {
        float Push[NumValues];
        for (int32 i = 0; i < NumValues; ++i)
        {
            const float Sat = FMath::Sqrt(FMath::Max(0.f, 1.f - P[i] / 100.f));   // 飽和係數：越滿越難再推
            Push[i] = D.V[i] > 0.f ? D.V[i] * Params.React[i] * Sat : 0.f;
        }
        for (int32 i = 0; i < NumValues; ++i) P[i] += Push[i];
        // 對立抵消：每個推力削掉對面 κ 倍（同時雙邊推時各自削對方）
        for (int32 i = 0; i < NumValues; ++i)
            if (Push[i] > 0.f) P[OppositeOf(i)] = FMath::Max(0.f, P[OppositeOf(i)] - Params.Kappa * D.V[i] * Params.React[i]);
        for (int32 i = 0; i < NumValues; ++i) P[i] = FMath::Clamp(P[i], 0.f, 100.f);
    }

    void FModel::AddThought(const FThought& T)
    {
        for (FThought& X : Thoughts) if (X.Id == T.Id) { X.Remaining = FMath::Max(X.Remaining, T.Remaining); return; }
        Thoughts.Add(T);
    }

    void FModel::ComputeBaseline(float Out[NumValues]) const
    {
        for (int32 i = 0; i < NumValues; ++i)
        {
            float B = Params.Baseline[i] + Stress[i];
            for (const FThought& T : Thoughts) B += T.Offset[i];
            Out[i] = FMath::Clamp(B, 0.f, BaselineMax);
        }
    }

    void FModel::Tick(float Dt, bool bSleeping)
    {
        if (Dt <= 0.f) { SC_EXIT(CoreExit, "檔案", "Dt_0_f"); return; }
        for (int32 n = Thoughts.Num() - 1; n >= 0; --n)
        {
            Thoughts[n].Remaining -= Dt;
            if (Thoughts[n].Remaining <= 0.f) Thoughts.RemoveAtSwap(n);
        }
        float B[NumValues];
        ComputeBaseline(B);
        for (int32 i = 0; i < NumValues; ++i)
        {
            float HL = DefaultHalfLife[i] * FMath::Max(0.05f, Params.HalfLifeMul[i]);
            if (bSleeping) HL /= SleepDecayMul;
            P[i] = FMath::Clamp(B[i] + (P[i] - B[i]) * FMath::Pow(0.5f, Dt / HL), 0.f, 100.f);
        }
    }

    float FModel::Total() const
    {
        float T = 0.f;
        for (int32 k = 0; k < NumPairs; ++k) T += FMath::Max(P[PosOf(k)], P[NegOf(k)]);
        return T;
    }

    float FModel::Share(int32 Value) const
    {
        float S = 0.f;
        for (int32 i = 0; i < NumValues; ++i) S += P[i];
        return S > 1e-3f ? P[Value] / S : 0.f;
    }

    void FModel::Vent(int32 Pair, float Factor)
    {
        P[PosOf(Pair)] *= Factor;
        P[NegOf(Pair)] *= Factor;
    }

    const FClassification& FModel::Classify()
    {
        FClassification C;
        float SumAbs = 0.f, Best = 0.f;
        for (int32 k = 0; k < NumPairs; ++k)
        {
            const float N = Net(k), Cf = Conflict(k);
            C.Net[k] = N; C.Conflict[k] = Cf;
            const float A = FMath::Abs(N);
            // 淨值活躍（遲滯）
            bActive[k] = bActive[k] ? (A >= ActiveOff) : (A >= ActiveOn);
            if (bActive[k]) { C.Sign[k] = N > 0.f ? 1 : -1; SumAbs += A; ++C.ActiveCount; }
            // 矛盾活躍（遲滯）
            bConf[k] = bConf[k] ? (Cf >= ActiveOff) : (Cf >= ActiveOn);
            if (bConf[k]) { C.bConflict[k] = true; C.ConflictTier[k] = FMath::Max(1, TierOf(Cf)); ++C.ConflictCount; }
            const float Mx = FMath::Max(P[PosOf(k)], P[NegOf(k)]);
            if (Mx > Best) { Best = Mx; C.DominantPair = k; }
        }
        C.TypeKey = TypeKeyOf(C.Sign);
        C.Tier = C.ActiveCount > 0 ? FMath::Max(1, TierOf(SumAbs / float(C.ActiveCount))) : 0;
        C.Total = Total();
        Cls = C;
        return Cls;
    }
}
