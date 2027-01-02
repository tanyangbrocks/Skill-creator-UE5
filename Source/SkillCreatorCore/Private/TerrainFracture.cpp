#include "TerrainFracture.h"
#include "DiagLog.h"
#include "WorldScale.h"

namespace TerrainFracture
{
    const TArray<FFormDef>& FFormRegistry::All()
    {
        static const TArray<FFormDef> Table = []()
        {
            TArray<FFormDef> T;
            auto Add = [&](const TCHAR* Id, EResolveMode Mode, float Elong, float Mix, float Lo, float Hi, bool bFrac)
            {
                FFormDef D; D.Id = FName(Id); D.Mode = Mode; D.Elongation = Elong; D.DirectionMix = Mix; D.BaseRateMin = Lo; D.BaseRateMax = Hi; D.bFracture = bFrac;
                T.Add(D);
            };
            // 數值是我補的（待確認）；碎片 BaseRate 沿用現有 plan-debris-fragment §四
            Add(TEXT("explosion"), EResolveMode::Volume,   1.0f, 0.0f, 20.f,  80.f, true);
            Add(TEXT("slash"),     EResolveMode::Volume,   2.0f, 0.6f, 30.f,  70.f, true);
            Add(TEXT("crush"),     EResolveMode::Volume,   0.6f, 0.3f, 50.f, 100.f, true);
            Add(TEXT("impact"),    EResolveMode::Volume,   1.5f, 0.5f, 30.f,  70.f, true);
            Add(TEXT("mining"),    EResolveMode::Explicit, 1.0f, 0.0f, 100.f, 100.f, false);
            return T;
        }();
        return Table;
    }
    const FFormDef* FFormRegistry::Find(FName Id)
    {
        for (const FFormDef& D : All()) if (D.Id == Id) return &D;
        return nullptr;
    }
    FName FFormRegistry::Explosion() { return FName(TEXT("explosion")); }
    FName FFormRegistry::Slash()     { return FName(TEXT("slash")); }
    FName FFormRegistry::Crush()     { return FName(TEXT("crush")); }
    FName FFormRegistry::Impact()    { return FName(TEXT("impact")); }
    FName FFormRegistry::Mining()    { return FName(TEXT("mining")); }

    static const FIntVector kDirs[6] = { FIntVector(1,0,0), FIntVector(-1,0,0), FIntVector(0,1,0), FIntVector(0,-1,0), FIntVector(0,0,1), FIntVector(0,0,-1) };

    // 完成一塊：算新裂面、質心、質量
    static void Finish(FFragment& F, const FSolveParams& P)
    {
        TSet<FIntVector> Own;
        for (const FIntVector& T : F.Tiles) Own.Add(T);
        F.NewFaceMasks.SetNumZeroed(F.Tiles.Num());
        FVector Sum = FVector::ZeroVector;
        const float TilesPerUnit = FMath::Pow(WorldScale::Units(1.f), 3.f);
        const float Density = P.DensityOf ? P.DensityOf(F.Mat) : 1.f;
        for (int32 i = 0; i < F.Tiles.Num(); ++i)
        {
            const FIntVector& T = F.Tiles[i];
            Sum += FVector(T.X, T.Y, T.Z);
            for (int32 d = 0; d < 6; ++d)
            {
                const FIntVector N = T + kDirs[d];
                if (Own.Contains(N)) { SC_EXIT(CoreExit, "檔案", "Own_Contains_N"); continue; }
                const bool bWasCovered = P.CoveredBefore ? P.CoveredBefore(N) : true;
                if (bWasCovered) { F.NewFaceMasks[i] |= (1 << d); ++F.NewFaceCount; }
            }
        }
        F.Centroid = F.Tiles.Num() > 0 ? Sum / float(F.Tiles.Num()) : FVector::ZeroVector;
        F.Mass = Density * (float(F.Tiles.Num()) / TilesPerUnit);
    }

    void Solve(const FImpact& Impact, const FFormDef& Form, const TArray<FTileRef>& Destroyed,
               const FSolveParams& P, TArray<FFragment>& Out)
    {
        Out.Reset();
        if (Destroyed.Num() == 0) { SC_EXIT(CoreExit, "檔案", "Destroyed_Num_0"); return; }

        // 1) 依材質分組（材質編號排序，結果才穩定）
        TMap<uint8, TArray<int32>> Groups;
        for (int32 i = 0; i < Destroyed.Num(); ++i) Groups.FindOrAdd((uint8)Destroyed[i].Mat).Add(i);
        TArray<uint8> Keys; Groups.GetKeys(Keys); Keys.Sort();

        const FVector Center(Impact.Center.X, Impact.Center.Y, Impact.Center.Z);
        const FVector Dir = Impact.Direction.GetSafeNormal();
        const bool bHasDir = !Dir.IsNearlyZero();
        const bool bSplit = Form.Mode == EResolveMode::Volume && Form.bFracture;
        const float Elong = FMath::Max(0.05f, Form.Elongation);

        for (uint8 Key : Keys)
        {
            const EMaterialType Mat = (EMaterialType)Key;
            const TArray<int32>& Idx = Groups[Key];
            const float Brit = P.BrittlenessOf ? P.BrittlenessOf(Mat) : 1.f;

            // 2) 塊數
            int32 K = 1;
            if (bSplit)
            {
                K = 1 + FMath::FloorToInt(P.PiecesPerForce * Impact.Force * Brit);
                const int32 GroupCap = FMath::Max(1, FMath::RoundToInt(float(P.MaxPieces) * float(Idx.Num()) / float(Destroyed.Num())));
                K = FMath::Clamp(K, 1, FMath::Min(GroupCap, Idx.Num()));
            }

            TArray<FFragment> Frags; Frags.SetNum(K);
            for (FFragment& F : Frags) F.Mat = Mat;

            if (K == 1)
            {
                for (int32 i : Idx) Frags[0].Tiles.Add(Destroyed[i].Pos);
            }
            else
            {
                // 3) 種子：部分 Fisher-Yates 選 K 個不重複的 tile
                FRandomStream Rng(int32(Impact.Seed ^ (uint32(Key) * 7919u + 17u)));
                TArray<int32> Pool = Idx;
                TArray<FVector> Seeds;
                for (int32 s = 0; s < K; ++s)
                {
                    const int32 j = Rng.RandRange(s, Pool.Num() - 1);
                    Pool.Swap(s, j);
                    const FIntVector& T = Destroyed[Pool[s]].Pos;
                    Seeds.Add(FVector(T.X, T.Y, T.Z));
                }
                // 4) 每個 tile 歸最近的種子；距離沿力的方向縮放（拉長／壓扁）
                for (int32 i : Idx)
                {
                    const FIntVector& T = Destroyed[i].Pos;
                    const FVector V(T.X, T.Y, T.Z);
                    int32 Best = 0; float BestD = TNumericLimits<float>::Max();
                    for (int32 s = 0; s < K; ++s)
                    {
                        const FVector R = V - Seeds[s];
                        float D2 = R.SizeSquared();
                        if (bHasDir)
                        {
                            const float Along = FVector::DotProduct(R, Dir);
                            D2 = D2 - Along * Along + (Along / Elong) * (Along / Elong);
                        }
                        if (D2 < BestD) { BestD = D2; Best = s; }
                    }
                    Frags[Best].Tiles.Add(T);
                }
            }

            // 5) 完成每塊並算飛行速度
            for (FFragment& F : Frags)
            {
                if (F.Tiles.Num() == 0) { SC_EXIT(CoreExit, "檔案", "F_Tiles_Num_0"); continue; }
                Finish(F, P);

                FVector Radial = F.Centroid - Center;
                const float Dist = Radial.Size();
                Radial = Radial.GetSafeNormal();
                if (Radial.IsNearlyZero()) Radial = bHasDir ? Dir : FVector(0.f, -1.f, 0.f);
                FVector Fly = bHasDir ? FMath::Lerp(Radial, Dir, FMath::Clamp(Form.DirectionMix, 0.f, 1.f)) : Radial;
                Fly += FVector(0.f, -P.UpwardBias, 0.f);   // 上＝-Y
                Fly = Fly.GetSafeNormal();
                if (Fly.IsNearlyZero()) Fly = FVector(0.f, -1.f, 0.f);

                const float DistUnits = Dist / FMath::Max(1.f, WorldScale::Units(1.f));
                const float Falloff = 1.f / (1.f + DistUnits / FMath::Max(0.01f, P.FalloffRefUnits));
                float Speed = P.SpeedPerForce * Impact.Force * Falloff / (1.f + F.Mass / FMath::Max(0.01f, P.MassRef));
                Speed = FMath::Clamp(Speed, P.MinSpeed, P.MaxSpeed);
                F.Velocity = Fly * Speed;
                Out.Add(MoveTemp(F));
            }
        }
    }

    FHeatSample SampleHeat(const FHeatStyle& S, float Age)
    {
        FHeatSample R;
        Age = FMath::Max(0.f, Age);
        if (Age < S.HotEnd)
        {
            const float T = Age / FMath::Max(0.01f, S.HotEnd);
            R.Color = FMath::Lerp(S.HotColor, S.WarmColor, T);
            R.Intensity = FMath::Lerp(S.HotIntensity, S.WarmIntensity, T);
            R.Smoke = S.SmokeDense;
        }
        else if (Age < S.CoolEnd)
        {
            const float T = (Age - S.HotEnd) / FMath::Max(0.01f, S.CoolEnd - S.HotEnd);
            R.Color = T < 0.5f ? FMath::Lerp(S.WarmColor, S.DarkRed, T * 2.f) : FMath::Lerp(S.DarkRed, S.CharColor, (T - 0.5f) * 2.f);
            R.Intensity = FMath::Lerp(S.WarmIntensity, S.CoolIntensity, T);
            R.Smoke = S.SmokeDense * 0.5f * (Age < S.SmokeEnd ? 1.f : 0.f);
        }
        else
        {
            R.Color = S.CharColor; R.Intensity = 0.f;
            R.Smoke = Age < S.SmokeEnd ? S.SmokeDense * 0.25f : 0.f;
            R.bFinal = Age >= S.SmokeEnd;
        }
        return R;
    }
}
