#include "ProjectilePatterns.h"
#include "DiagLog.h"

namespace ProjectilePatterns
{
    FBasis BasisOf(const FVector& Fwd)
    {
        FBasis B; B.Forward = Fwd.GetSafeNormal();
        if (B.Forward.IsNearlyZero()) B.Forward = FVector(1, 0, 0);
        const FVector Ref = FMath::Abs(B.Forward.Z) < 0.9f ? FVector::UpVector : FVector::RightVector;
        B.Right = FVector::CrossProduct(B.Forward, Ref).GetSafeNormal();
        B.Up = FVector::CrossProduct(B.Right, B.Forward).GetSafeNormal();
        return B;
    }

    FBasis TileBasisOf(const FVector& Fwd)
    {
        FBasis B; B.Forward = Fwd.GetSafeNormal();
        if (B.Forward.IsNearlyZero()) B.Forward = FVector(1, 0, 0);
        const FVector TileUp(0, -1, 0);
        FVector R = FVector::CrossProduct(B.Forward, TileUp);
        if (R.SizeSquared() < 1e-4f) R = FVector::CrossProduct(B.Forward, FVector(0, 0, 1));   // 幾乎垂直往上／下：改用 Z 當參考
        B.Right = R.GetSafeNormal();
        B.Up = FVector::CrossProduct(B.Right, B.Forward).GetSafeNormal();
        if (B.Up.Y > 0.f) B.Up = -B.Up;   // 保證 Up 朝 tile 的上（-Y）
        return B;
    }

    bool IsScatterAngle(float D) { return FMath::IsNearlyEqual(D, 30.f) || FMath::IsNearlyEqual(D, 60.f) || FMath::IsNearlyEqual(D, 90.f) || FMath::IsNearlyEqual(D, 120.f) || FMath::IsNearlyEqual(D, 360.f); }
    int32 ClampCount(float N) { return FMath::Clamp(FMath::RoundToInt(N), MinCount, MaxCount); }

    TArray<FVector> ScatterDirections(const FBasis& B, int32 N, float SpreadDeg)
    {
        TArray<FVector> Out;
        if (N <= 0) { SC_EXIT(SpellExit, "檔案", "N_0"); return Out; }
        if (N == 1) { SC_EXIT(SpellExit, "檔案", "N_1"); Out.Add(B.Forward); return Out; }
        const float Spread = SpreadDeg <= 0.f ? 5.f : SpreadDeg;
        for (int32 i = 0; i < N; ++i)
        {
            float A;   // 水平角（相對前進方向，弧度）
            if (Spread >= 360.f) A = 2.f * PI * float(i) / float(N);
            else A = FMath::DegreesToRadians(-Spread * 0.5f + Spread * float(i) / float(N - 1));
            Out.Add((B.Forward * FMath::Cos(A) + B.Right * FMath::Sin(A)).GetSafeNormal());
        }
        return Out;
    }

    const TArray<FName>& AllFormations()
    {
        static const TArray<FName> V = { FName(TEXT("row")), FName(TEXT("column")), FName(TEXT("grid")), FName(TEXT("ring")), FName(TEXT("wedge")), FName(TEXT("orbit")) };
        return V;
    }

    TArray<FVector> FormationOffsets(FName F, const FBasis& B, int32 N)
    {
        TArray<FVector> Out;
        if (N <= 0) { SC_EXIT(SpellExit, "檔案", "N_0"); return Out; }
        const float S = FormationSpacing;
        auto Centered = [&](int32 i, int32 Count) { return (float(i) - float(Count - 1) * 0.5f) * S; };
        if (F == FName(TEXT("row")))         for (int32 i = 0; i < N; ++i) Out.Add(B.Right * Centered(i, N));
        else if (F == FName(TEXT("column"))) for (int32 i = 0; i < N; ++i) Out.Add(B.Up * Centered(i, N));
        else if (F == FName(TEXT("grid")))
        {
            const int32 Cols = FMath::CeilToInt(FMath::Sqrt(float(N)));
            const int32 Rows = FMath::CeilToInt(float(N) / float(Cols));
            for (int32 i = 0; i < N; ++i) Out.Add(B.Right * Centered(i % Cols, Cols) + B.Up * Centered(i / Cols, Rows));
        }
        else if (F == FName(TEXT("ring")) || F == FName(TEXT("orbit")))
            for (int32 i = 0; i < N; ++i) { const float A = 2.f * PI * float(i) / float(N); Out.Add(B.Right * FMath::Cos(A) + B.Up * FMath::Sin(A)); }   // 半徑 1 格
        else if (F == FName(TEXT("wedge")))   // 箭頭：中心（第 0 發）領先，其餘左右交錯往後退
            for (int32 i = 0; i < N; ++i)
            {
                const int32 Rank = (i + 1) / 2;
                const float Side = i == 0 ? 0.f : (i % 2 == 1 ? 1.f : -1.f);
                Out.Add(B.Right * (Side * float(Rank) * S) - B.Forward * (float(Rank) * S));
            }
        else for (int32 i = 0; i < N; ++i) Out.Add(FVector::ZeroVector);
        return Out;
    }

    const TArray<FName>& AllPaths()
    {
        static const TArray<FName> V = { FName(TEXT("pingpong")), FName(TEXT("snake")), FName(TEXT("spiral")), FName(TEXT("chaos")),
            FName(TEXT("gravity_left")), FName(TEXT("gravity_right")), FName(TEXT("anti_gravity")), FName(TEXT("super_gravity")) };
        return V;
    }

    float EffectiveForward(FName Path, float D)
    {
        if (Path != FName(TEXT("pingpong"))) { SC_EXIT(SpellExit, "檔案", "Path_FName_TEXT_pingpong"); return D; }
        // 週期 6 格：前進 4、後退 2；每週期淨前進 2
        const float Cycle = 6.f, Net = 2.f;
        const float Full = FMath::FloorToFloat(D / Cycle), Rem = D - Full * Cycle;
        return Full * Net + (Rem <= 4.f ? Rem : 4.f - (Rem - 4.f));
    }

    FVector PathOffset(FName P, const FBasis& B, float D, float T, uint32 Seed)
    {
        if (P == FName(TEXT("snake"))) { SC_EXIT(SpellExit, "檔案", "P_FName_TEXT_snake"); return B.Right * (1.f * FMath::Sin(2.f * PI * D / 4.f)); }
        if (P == FName(TEXT("spiral"))) { SC_EXIT(SpellExit, "檔案", "P_FName_TEXT_spiral"); return B.Right * (0.8f * FMath::Cos(2.f * PI * D / 3.f)) + B.Up * (0.8f * FMath::Sin(2.f * PI * D / 3.f)); }
        if (P == FName(TEXT("chaos")))
        {
            // 每 0.2 秒隨機偏轉 ±25°：累積成橫向位移（種子決定，可重現）
            FRandomStream R(static_cast<int32>(Seed));   // 不用 int32(Seed)：會被當成函式宣告（most vexing parse）
            float Lateral = 0.f, Vert = 0.f;
            const int32 Steps = FMath::FloorToInt(T / 0.2f);
            for (int32 i = 0; i < Steps; ++i) { Lateral += FMath::Tan(FMath::DegreesToRadians(R.FRandRange(-25.f, 25.f))) * 0.2f * 12.5f; Vert += FMath::Tan(FMath::DegreesToRadians(R.FRandRange(-25.f, 25.f))) * 0.2f * 12.5f; }
            SC_EXIT(SpellExit, "檔案", "P_FName_TEXT");
            return B.Right * Lateral + B.Up * Vert;
        }
        // 重力類：位移＝½at²（格）
        const float H = 0.5f * T * T;
        if (P == FName(TEXT("gravity_left"))) { SC_EXIT(SpellExit, "檔案", "P_FName_TEXT_gravity_left"); return B.Right * (-6.f * H); }
        if (P == FName(TEXT("gravity_right"))) { SC_EXIT(SpellExit, "檔案", "P_FName_TEXT_gravity_right"); return B.Right * (6.f * H); }
        if (P == FName(TEXT("anti_gravity"))) { SC_EXIT(SpellExit, "檔案", "P_FName_TEXT_anti_gravity"); return B.Up * (6.f * H); }
        if (P == FName(TEXT("super_gravity"))) { SC_EXIT(SpellExit, "檔案", "P_FName_TEXT_super_gravity"); return B.Up * (-30.f * H); }
        return FVector::ZeroVector;   // 乒乓：只改前進距離，沒有側向偏移
    }

    const TArray<FName>& AllHomingLevels()
    {
        static const TArray<FName> V = { FName(TEXT("small")), FName(TEXT("long")), FName(TEXT("absolute")) };
        return V;
    }
    FHoming HomingOf(FName L)
    {
        FHoming H;
        if (L == FName(TEXT("small")))     { H.DetectUnits = 6.f;  H.TurnDegPerSec = 90.f; }
        else if (L == FName(TEXT("long"))) { H.DetectUnits = 20.f; H.TurnDegPerSec = 180.f; H.bLockAtCast = true; }   // 目標死了找 20 格內最近的敵方單位
        else if (L == FName(TEXT("absolute"))) { H.DetectUnits = 20.f; H.TurnDegPerSec = 360.f; H.bLockAtCast = true; H.bIgnoreEverything = true; }
        return H;
    }

    float AccelerateMul(float Cur, float Percent) { return FMath::Min(4.f, Cur * (1.f + Percent / 100.f)); }

    FVector RotateDirection(const FVector& Dir, TCHAR Axis, float Deg)
    {
        const FVector A = (Axis == 'x' || Axis == 'X') ? FVector(1, 0, 0) : (Axis == 'y' || Axis == 'Y') ? FVector(0, 1, 0) : FVector(0, 0, 1);
        return Dir.RotateAngleAxis(Deg, A);
    }
}
