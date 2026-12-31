// 地形破裂分塊純函數測試（2026-12-31；docs/plan-terrain-fracture.md）
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "TerrainFracture.h"

using namespace TerrainFracture;

static TArray<FTileRef> MakeCube(int32 N, EMaterialType Mat, int32 Ox = 0)
{
    TArray<FTileRef> T;
    for (int32 x = 0; x < N; ++x) for (int32 y = 0; y < N; ++y) for (int32 z = 0; z < N; ++z)
        T.Add({ FIntVector(Ox + x, y, z), Mat });
    return T;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainFractureSolveTest, "SkillCreatorCore.TerrainFracture.Solve",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FTerrainFractureSolveTest::RunTest(const FString&)
{
    const FFormDef* Slash = FFormRegistry::Find(FFormRegistry::Slash());
    const FFormDef* Mining = FFormRegistry::Find(FFormRegistry::Mining());
    TestNotNull(TEXT("斬擊形式存在"), Slash);
    TestNotNull(TEXT("挖掘形式存在"), Mining);
    if (!Slash || !Mining) return false;
    TestTrue(TEXT("挖掘是 Explicit 且不分塊"), Mining->Mode == EResolveMode::Explicit && !Mining->bFracture);
    TestTrue(TEXT("斬擊是 Volume"), Slash->Mode == EResolveMode::Volume);

    FSolveParams P;   // 預設參數；沒給回呼＝密度 1、脆性 1、鄰格一律實心
    const TArray<FTileRef> Cube = MakeCube(6, EMaterialType::Stone_Cobble);

    FImpact I; I.Center = FIntVector(3, 3, 3); I.Direction = FVector(1, 0, 0); I.Force = 12.f; I.FormId = FFormRegistry::Slash(); I.Seed = 42;
    TArray<FFragment> A; Solve(I, *Slash, Cube, P, A);
    TestTrue(TEXT("力道 12 會分成多塊"), A.Num() > 1);
    TestTrue(TEXT("塊數不超過上限"), A.Num() <= P.MaxPieces);
    int32 Total = 0; TSet<FIntVector> Seen; bool bDup = false;
    for (const FFragment& F : A) { Total += F.Tiles.Num(); for (const FIntVector& T : F.Tiles) { if (Seen.Contains(T)) bDup = true; Seen.Add(T); } }
    TestEqual(TEXT("tile 總數守恆"), Total, Cube.Num());
    TestFalse(TEXT("沒有 tile 出現在兩塊"), bDup);

    TArray<FFragment> B; Solve(I, *Slash, Cube, P, B);
    bool bSame = A.Num() == B.Num();
    for (int32 i = 0; bSame && i < A.Num(); ++i) bSame = A[i].Tiles == B[i].Tiles && A[i].Velocity.Equals(B[i].Velocity);
    TestTrue(TEXT("同種子同結果"), bSame);

    I.Seed = 43; TArray<FFragment> C; Solve(I, *Slash, Cube, P, C);
    bool bDiff = C.Num() != A.Num();
    for (int32 i = 0; !bDiff && i < A.Num(); ++i) bDiff = A[i].Tiles != C[i].Tiles;
    TestTrue(TEXT("不同種子結果不同"), bDiff);

    I.Force = 0.f; TArray<FFragment> Z; Solve(I, *Slash, Cube, P, Z);
    TestEqual(TEXT("力道 0 只有一塊"), Z.Num(), 1);

    TArray<FFragment> M; Solve(I, *Mining, Cube, P, M);
    TestEqual(TEXT("挖掘（Explicit）不分塊"), M.Num(), 1);

    // 材質分組：兩種材質各自成塊
    TArray<FTileRef> Mixed = MakeCube(2, EMaterialType::Stone_Cobble);
    Mixed.Append(MakeCube(2, EMaterialType::Dirt_Dry, 5));
    I.Force = 0.f; TArray<FFragment> G; Solve(I, *Slash, Mixed, P, G);
    TestEqual(TEXT("兩種材質至少兩塊"), G.Num(), 2);

    // 空輸入
    TArray<FFragment> E; Solve(I, *Slash, TArray<FTileRef>(), P, E);
    TestEqual(TEXT("空輸入沒有碎塊"), E.Num(), 0);

    // 飛行速度夾在最小與最大之間
    I.Force = 6.f; TArray<FFragment> V; Solve(I, *Slash, Cube, P, V);
    bool bOk = true;
    for (const FFragment& F : V) bOk &= F.Velocity.Size() >= P.MinSpeed - 0.01f && F.Velocity.Size() <= P.MaxSpeed + 0.01f;
    TestTrue(TEXT("速度在範圍內"), bOk);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainFractureFacesTest, "SkillCreatorCore.TerrainFracture.NewFaces",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FTerrainFractureFacesTest::RunTest(const FString&)
{
    const FFormDef* Ex = FFormRegistry::Find(FFormRegistry::Explosion());
    if (!Ex) return false;
    FImpact I; I.Center = FIntVector(1, 1, 1); I.Force = 0.f; I.FormId = Ex->Id;   // 力道 0 → 一整塊
    const TArray<FTileRef> Cube = MakeCube(3, EMaterialType::Stone_Cobble);

    FSolveParams Solid;   // 外面全是實心：3×3×3 立方體外殼 6 個面 × 9 格 ＝ 54 個新裂面，內部面不算
    TArray<FFragment> A; Solve(I, *Ex, Cube, Solid, A);
    TestEqual(TEXT("一塊"), A.Num(), 1);
    if (A.Num() == 1) TestEqual(TEXT("外殼 54 個新裂面"), A[0].NewFaceCount, 54);

    FSolveParams Air; Air.CoveredBefore = [](FIntVector) { return false; };   // 外面本來就是空氣：原本就裸露，不算新裂面
    TArray<FFragment> B; Solve(I, *Ex, Cube, Air, B);
    if (B.Num() == 1) TestEqual(TEXT("原本裸露的面不算新裂面"), B[0].NewFaceCount, 0);

    // 單一 tile：6 個面都是新裂面（外面都是實心時）
    TArray<FTileRef> One = { { FIntVector(0, 0, 0), EMaterialType::Stone_Cobble } };
    TArray<FFragment> C; Solve(I, *Ex, One, Solid, C);
    if (C.Num() == 1) TestEqual(TEXT("單 tile 6 面"), C[0].NewFaceCount, 6);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainFractureHeatTest, "SkillCreatorCore.TerrainFracture.Heat",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FTerrainFractureHeatTest::RunTest(const FString&)
{
    const FHeatStyle S;
    const FHeatSample A = SampleHeat(S, 0.f), B = SampleHeat(S, S.HotEnd), C = SampleHeat(S, S.CoolEnd + 0.1f), D = SampleHeat(S, S.SmokeEnd + 1.f);
    TestTrue(TEXT("剛噴發最亮"), FMath::IsNearlyEqual(A.Intensity, S.HotIntensity, 0.01f));
    TestTrue(TEXT("熾熱結束＝暖強度"), FMath::IsNearlyEqual(B.Intensity, S.WarmIntensity, 0.01f));
    TestTrue(TEXT("越來越暗"), A.Intensity > B.Intensity && B.Intensity > C.Intensity);
    TestTrue(TEXT("焦黑時不發光"), C.Intensity == 0.f && C.Color.Equals(S.CharColor));
    TestTrue(TEXT("煙停後結束"), D.Smoke == 0.f && D.bFinal);
    TestTrue(TEXT("熾熱期有煙"), A.Smoke > 0.f);
    return true;
}

#endif
