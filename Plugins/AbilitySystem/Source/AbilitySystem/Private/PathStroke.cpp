#include "PathStroke.h"
#include "DiagLog.h"

namespace PathStroke
{
    TArray<FVector2D> Parse(const FString& Text)
    {
        TArray<FVector2D> Out;
        TArray<FString> Pairs;
        Text.ParseIntoArray(Pairs, TEXT(";"));
        for (const FString& P : Pairs)
        {
            FString A, B;
            if (!P.Split(TEXT(","), &A, &B)) { SC_EXIT(SpellExit, "檔案", "P_Split_TEXT_A_B"); continue; }
            Out.Add(FVector2D(FMath::Clamp(FCString::Atof(*A), 0.f, 1.f), FMath::Clamp(FCString::Atof(*B), -1.f, 1.f)));
        }
        return Out.Num() >= 2 ? Out : TArray<FVector2D>();
    }

    FString Serialize(const TArray<FVector2D>& Pts)
    {
        FString S;
        for (int32 i = 0; i < Pts.Num(); ++i)
            S += FString::Printf(TEXT("%s%.3f,%.3f"), i ? TEXT(";") : TEXT(""), Pts[i].X, Pts[i].Y);
        return S;
    }

    TArray<FVector2D> Resample(const TArray<FVector2D>& In, int32 MaxCount)
    {
        TArray<FVector2D> Pts;
        for (const FVector2D& P : In)
        {
            const FVector2D C(FMath::Clamp(P.X, 0.f, 1.f), FMath::Clamp(P.Y, -1.f, 1.f));
            if (Pts.Num() == 0 || !Pts.Last().Equals(C, 1e-4f)) Pts.Add(C);   // 去掉連續重複點
        }
        if (Pts.Num() < 2) { SC_EXIT(SpellExit, "檔案", "Pts_Num_2"); return TArray<FVector2D>(); }
        MaxCount = FMath::Max(2, MaxCount);
        TArray<float> Cum; Cum.Add(0.f);
        for (int32 i = 1; i < Pts.Num(); ++i) Cum.Add(Cum.Last() + FVector2D::Distance(Pts[i - 1], Pts[i]));
        const float Total = Cum.Last();
        if (Total <= 1e-5f) { SC_EXIT(SpellExit, "檔案", "Total_1e_5f"); return TArray<FVector2D>(); }
        const int32 N = FMath::Min(MaxCount, FMath::Max(2, Pts.Num()));
        TArray<FVector2D> Out;
        int32 Seg = 1;
        for (int32 k = 0; k < N; ++k)
        {
            const float T = Total * float(k) / float(N - 1);
            while (Seg < Pts.Num() - 1 && Cum[Seg] < T) ++Seg;
            const float Span = FMath::Max(1e-6f, Cum[Seg] - Cum[Seg - 1]);
            Out.Add(FMath::Lerp(Pts[Seg - 1], Pts[Seg], FMath::Clamp((T - Cum[Seg - 1]) / Span, 0.f, 1.f)));
        }
        return Out;
    }

    float DistanceToPolyline(const TArray<FVector2D>& Poly, const FVector2D& P)
    {
        float Best = TNumericLimits<float>::Max();
        for (int32 i = 1; i < Poly.Num(); ++i)
        {
            const FVector2D A = Poly[i - 1], B = Poly[i], AB = B - A;
            const float L2 = AB.SizeSquared();
            const float T = L2 > 1e-8f ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / L2, 0.f, 1.f) : 0.f;
            Best = FMath::Min(Best, FVector2D::Distance(P, A + AB * T));
        }
        return Poly.Num() == 1 ? FVector2D::Distance(P, Poly[0]) : Best;
    }
}
