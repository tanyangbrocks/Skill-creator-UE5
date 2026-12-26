#pragma once
#include "CoreMinimal.h"

// 暫時重傷的傷勢追蹤（2026-12-26；docs/設定-身體部位.md §八，方向＝A 暫時重傷，數值是我補的草案）
// 每個部位各一個「傷勢值」（單位＝最大生命的比例）：
//   該部位每次受到的最終物理／元素／能量傷害 ÷ 最大生命，累加進去；真實傷害不累計。
//   重傷門檻（任一）：①單次傷害 ≥ 該部位的 InjuryHitRatio（頭 0.20、其餘 0.25）②累計 ≥ CumulativeThreshold（0.6）。
//   達成後該部位傷勢值清零，由呼叫端套用該部位的重傷狀態（60 秒、同狀態重新計時）。
//   衰減：該部位 DecayDelay（10）秒沒被打，每秒 −DecayPerSec（0.5% 最大生命）。
struct FBodyInjuryTracker
{
    static constexpr float CumulativeThreshold = 0.6f;
    static constexpr float DecayDelay          = 10.f;
    static constexpr float DecayPerSec         = 0.005f;

    struct FEntry { FName PartId; float Ratio = 0.f; float SinceHit = 0.f; };
    TArray<FEntry> Entries;

    float GetRatio(FName PartId) const { for (const FEntry& E : Entries) if (E.PartId == PartId) return E.Ratio; return 0.f; }

    // 回傳 true＝這次達成重傷（該部位傷勢值已清零）
    bool AddDamage(FName PartId, float DamageRatio, float SingleHitThreshold)
    {
        if (DamageRatio <= 0.f) return false;
        FEntry* E = nullptr;
        for (FEntry& X : Entries) if (X.PartId == PartId) { E = &X; break; }
        if (!E) { Entries.Add(FEntry{ PartId, 0.f, 0.f }); E = &Entries.Last(); }
        E->SinceHit = 0.f;
        E->Ratio += DamageRatio;
        if (DamageRatio >= SingleHitThreshold || E->Ratio >= CumulativeThreshold)
        {
            E->Ratio = 0.f;
            return true;
        }
        return false;
    }

    void Tick(float DeltaTime)
    {
        for (FEntry& E : Entries)
        {
            E.SinceHit += DeltaTime;
            if (E.SinceHit > DecayDelay && E.Ratio > 0.f) E.Ratio = FMath::Max(0.f, E.Ratio - DecayPerSec * DeltaTime);
        }
    }
};
