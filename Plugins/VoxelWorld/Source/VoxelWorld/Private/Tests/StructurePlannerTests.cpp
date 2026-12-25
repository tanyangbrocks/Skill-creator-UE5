// 結構規劃器測試（2026-12-25；docs/設定-生物群系與地形.md §10-7、docs/plan-biome-structure-generation.md P2-5）
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "StructurePlanner.h"
#include "StructureRegistry.h"
#include "WorldNoise.h"

namespace
{
    constexpr int32 TestSeeds = 20;
    int32 SeedOf(int32 i) { return 1000 + i * 7919; }

    double Dist2D(const FStructurePlacement& A, const FStructurePlacement& B)
    {
        const double DX = (double)A.Center.X - B.Center.X, DZ = (double)A.Center.Z - B.Center.Z;
        return FMath::Sqrt(DX * DX + DZ * DZ);
    }
    int32 CrossCells(const FStructureDef& A, const FStructureDef& B)
    {
        int32 C = 0;
        for (const FStructureCrossDistance& X : A.CrossDistances) if (X.OtherId == B.Id) C = FMath::Max(C, X.Cells);
        for (const FStructureCrossDistance& X : B.CrossDistances) if (X.OtherId == A.Id) C = FMath::Max(C, X.Cells);
        return C;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStructurePlannerBoundsTest, "VoxelWorld.Structure.BoundsSpacingOverlap",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FStructurePlannerBoundsTest::RunTest(const FString&)
{
    const TArray<FStructureDef> Defs = FStructureRegistry::BuildDefaultDefs();
    for (int32 si = 0; si < TestSeeds; ++si)
    {
        const FStructurePlanner Planner(Defs, SeedOf(si), WorldScale::DefaultWorldHeight, FIntPoint(0, 0));
        const TArray<FStructureDef>& D = Planner.GetDefs();

        // ① 每個區域（4×4）每種結構的數量在 [下限, 上限]（下限只在合格單元數夠時；強制的出生點保證可多 1）
        for (int32 rz = -2; rz <= 1; ++rz)
        for (int32 rx = -2; rx <= 1; ++rx)
        for (int32 d = 0; d < D.Num(); ++d)
        {
            FStructurePlanner::FDiag Diag;
            const TArray<FStructurePlacement> P = Planner.PlanRegionForDef(d, FIntPoint(rx, rz), &Diag);
            int32 Forced = 0; for (const FStructurePlacement& X : P) if (X.bForced) ++Forced;
            TestTrue(*FString::Printf(TEXT("%s 不超過上限（種子 %d 區域 %d,%d）"), *D[d].Id.ToString(), SeedOf(si), rx, rz), P.Num() <= FMath::Max(D[d].RegionMax, Forced));
            if (Diag.Eligible >= D[d].MinEligibleForMin)
                TestTrue(*FString::Printf(TEXT("%s 達到下限（種子 %d 區域 %d,%d）"), *D[d].Id.ToString(), SeedOf(si), rx, rz), P.Num() >= FMath::Min(D[d].RegionMin, Diag.Eligible));
        }

        // 收集 6×6 區域的全部結構，做成對檢查
        TArray<FStructurePlacement> All;
        for (int32 rz = -3; rz <= 2; ++rz) for (int32 rx = -3; rx <= 2; ++rx) All.Append(Planner.PlanRegion(FIntPoint(rx, rz)));
        for (int32 i = 0; i < All.Num(); ++i)
        for (int32 j = i + 1; j < All.Num(); ++j)
        {
            const int32 di = Planner.FindDefIndex(All[i].DefId), dj = Planner.FindDefIndex(All[j].DefId);
            const double Dist = Dist2D(All[i], All[j]);
            if (di == dj)
            {
                // ② 同類間距：單元邊長 × 1/2（抖動網格的保證）
                TestTrue(*FString::Printf(TEXT("%s 同類間距"), *D[di].Id.ToString()), Dist >= D[di].SpacingCells * FStructurePlanner::CellSize / 2.0 - 0.5);
            }
            else
            {
                // ③ 跨類距離
                const int32 Need = CrossCells(D[di], D[dj]) * FStructurePlanner::CellSize;
                TestTrue(*FString::Printf(TEXT("%s／%s 跨類距離"), *D[di].Id.ToString(), *D[dj].Id.ToString()), Dist >= Need - 0.5);
                // ④ 同層占地不重疊（地下層垂直錯開則不算）
                if (D[di].Layer == D[dj].Layer)
                {
                    const bool bVerticalApart = D[di].Layer == EStructureLayer::Underground
                        && FMath::Abs(All[i].Center.Y - All[j].Center.Y) >= All[i].HalfHeight + All[j].HalfHeight + 4;
                    if (!bVerticalApart)
                        TestTrue(*FString::Printf(TEXT("%s／%s 占地不重疊"), *D[di].Id.ToString(), *D[dj].Id.ToString()), Dist >= All[i].Radius + All[j].Radius + 8 - 0.5);
                }
            }
        }

        // ⑤ 出生點保護與保證
        for (const FStructurePlacement& P : All)
        {
            const FStructureDef& Def = D[Planner.FindDefIndex(P.DefId)];
            if (Def.SpawnProtectRadius > 0)
                TestTrue(*FString::Printf(TEXT("%s 出生點保護"), *Def.Id.ToString()), FMath::Sqrt((double)P.Center.X * P.Center.X + (double)P.Center.Z * P.Center.Z) >= Def.SpawnProtectRadius);
        }
        const TArray<FStructurePlacement> NearGoblin = [&]() {
            TArray<FStructurePlacement> R;
            for (const FStructurePlacement& P : All) if (P.DefId == FName("GoblinStronghold") && FMath::Sqrt((double)P.Center.X * P.Center.X + (double)P.Center.Z * P.Center.Z) <= (double)D[Planner.FindDefIndex(FName("GoblinStronghold"))].SpawnGuaranteeRadius) R.Add(P);
            return R; }();
        TestTrue(*FString::Printf(TEXT("出生點保證半徑內有哥布林據點（種子 %d）"), SeedOf(si)), NearGoblin.Num() >= 1);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStructurePlannerDeterministicTest, "VoxelWorld.Structure.Deterministic",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FStructurePlannerDeterministicTest::RunTest(const FString&)
{
    const TArray<FStructureDef> Defs = FStructureRegistry::BuildDefaultDefs();
    const FStructurePlanner A(Defs, 777, WorldScale::DefaultWorldHeight, FIntPoint(0, 0));
    const FStructurePlanner B(Defs, 777, WorldScale::DefaultWorldHeight, FIntPoint(0, 0));
    for (int32 rz = -2; rz <= 2; ++rz)
    for (int32 rx = -2; rx <= 2; ++rx)
    {
        // B 先從別的區域算起，驗證結果跟計算順序無關
        B.PlanRegion(FIntPoint(rx + 1, rz - 1));
        const TArray<FStructurePlacement> PA = A.PlanRegion(FIntPoint(rx, rz)), PB = B.PlanRegion(FIntPoint(rx, rz));
        TestEqual(TEXT("同種子同區域數量一致"), PA.Num(), PB.Num());
        for (int32 i = 0; i < FMath::Min(PA.Num(), PB.Num()); ++i)
        {
            TestEqual(TEXT("結構 Id 一致"), PA[i].StructureId, PB[i].StructureId);
            TestTrue(TEXT("中心一致"), PA[i].Center == PB[i].Center);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStructurePlannerStressTest, "VoxelWorld.Structure.StressClampedByMax",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FStructurePlannerStressTest::RunTest(const FString&)
{
    // 壓力測試：機率 100％、條件放寬、不保護出生點 → 數量仍被上限夾住（防「生出 100 個哥布林據點」）
    TArray<FStructureDef> Defs = FStructureRegistry::BuildDefaultDefs();
    for (FStructureDef& D : Defs)
    {
        D.UnitProb = 1.f; D.BiomeIds.Empty(); D.MaxHeightDelta = 0; D.SpawnProtectRadius = 0; D.SpawnGuaranteeRadius = 0;
        if (D.Layer == EStructureLayer::Sky) D.Layer = EStructureLayer::Underground, D.DepthMin = 0.5f, D.DepthMax = 0.6f;
    }
    for (int32 si = 0; si < 5; ++si)
    {
        const FStructurePlanner Planner(Defs, SeedOf(si), WorldScale::DefaultWorldHeight, FIntPoint(0, 0));
        for (int32 rz = -1; rz <= 1; ++rz)
        for (int32 rx = -1; rx <= 1; ++rx)
        for (int32 d = 0; d < Planner.GetDefs().Num(); ++d)
        {
            const TArray<FStructurePlacement> P = Planner.PlanRegionForDef(d, FIntPoint(rx, rz));
            TestTrue(*FString::Printf(TEXT("%s 壓力下仍不超過上限"), *Planner.GetDefs()[d].Id.ToString()), P.Num() <= Planner.GetDefs()[d].RegionMax);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStructurePlannerSeaSkyTest, "VoxelWorld.Structure.ShipwreckAndSkyTowerConditions",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FStructurePlannerSeaSkyTest::RunTest(const FString&)
{
    const TArray<FStructureDef> Defs = FStructureRegistry::BuildDefaultDefs();
    int32 Ships = 0, Towers = 0;
    for (int32 si = 0; si < TestSeeds; ++si)
    {
        const FStructurePlanner Planner(Defs, SeedOf(si), WorldScale::DefaultWorldHeight, FIntPoint(0, 0));
        const FWorldNoise N(SeedOf(si), WorldScale::DefaultWorldHeight, FIntPoint(0, 0));
        for (int32 rz = -5; rz <= 4; ++rz)
        for (int32 rx = -5; rx <= 4; ++rx)
        for (const FStructurePlacement& P : Planner.PlanRegion(FIntPoint(rx, rz)))
        {
            if (P.DefId == FName("Shipwreck"))
            {
                ++Ships;
                TestTrue(TEXT("沉船水深 ≥ 20"), N.WaterDepth(P.Center.X, P.Center.Z) >= 20);
                TestEqual(TEXT("沉船在海床上"), P.Center.Y, N.SeabedY(P.Center.X, P.Center.Z));
            }
            if (P.DefId == FName("SkyTower"))
            {
                ++Towers;
                TestTrue(TEXT("浮空塔站在浮空島上"), N.IsIsland(P.Center.X, P.Center.Z, 0.55f));
                TestEqual(TEXT("浮空塔在島頂"), P.Center.Y, N.IslandTopY());
            }
        }
    }
    AddInfo(FString::Printf(TEXT("取樣：沉船 %d 座、浮空塔 %d 座（0 代表取樣範圍內沒有海或浮空島，不算失敗）"), Ships, Towers));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
