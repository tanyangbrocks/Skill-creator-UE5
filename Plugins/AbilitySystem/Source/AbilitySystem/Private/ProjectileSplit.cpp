#include "ProjectileSplit.h"
#include "DiagLog.h"

namespace ProjectileSplit
{
    int32 ClampPieces(float N) { return FMath::Clamp(FMath::RoundToInt(N), MinPieces, MaxPieces); }
    float DamageEach(float Damage, int32 N) { return N > 0 ? Damage / float(N) : Damage; }
    int32 MpCost(int32 N) { return 3 + FMath::Clamp(N, MinPieces, MaxPieces); }

    TArray<FVector> Directions(const FVector& Forward, int32 N, float SpreadDeg)
    {
        TArray<FVector> Out;
        const FVector F = Forward.GetSafeNormal();
        if (N <= 0 || F.IsNearlyZero()) { SC_EXIT(SpellExit, "檔案", "N_0_F_IsNearlyZero"); return Out; }
        // 與 F 垂直的兩個基底
        FVector Ref = FMath::Abs(F.Z) < 0.9f ? FVector::UpVector : FVector::RightVector;
        const FVector U = FVector::CrossProduct(F, Ref).GetSafeNormal();
        const FVector V = FVector::CrossProduct(F, U).GetSafeNormal();
        const float Half = FMath::DegreesToRadians(SpreadDeg * 0.5f);
        const float Cos = FMath::Cos(Half), Sin = FMath::Sin(Half);
        for (int32 i = 0; i < N; ++i)
        {
            const float A = 2.f * PI * float(i) / float(N);
            Out.Add((F * Cos + (U * FMath::Cos(A) + V * FMath::Sin(A)) * Sin).GetSafeNormal());
        }
        return Out;
    }
}
