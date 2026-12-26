#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "FarTerrainMesher.h"
#include "WorldNoise.h"
#include "BiomeRegistry.h"
#include "MaterialType.h"
#include "WorldScale.h"
#include "StructurePlanner.h"
#include "StructureDef.h"

using namespace RealtimeMesh;

namespace
{
    struct FFarQuad
    {
        FVector3f P[4];
        FRealtimeMeshTangentsHighPrecision Tang;
        FColor Col;
        float H = 0.f, W = 0.f;
        int32 Facing = 1;
        uint8 Mat = 0;
    };
}

FRealtimeMeshStreamSet FFarTerrainMesher::BuildPatch(int32 Seed, int32 WorldHeight, int32 PX, int32 PZ,
                                                     int32 PatchTiles, int32 StepTiles, int32 DropTiles, FFarPatchStats* OutStats, const FStructurePlanner* Planner)
{
    const FWorldNoise Noise(Seed, WorldHeight);
    const float S = WorldScale::TileSizeCm;
    const int32 N = PatchTiles / StepTiles;
    const int32 X0 = PX * PatchTiles, Z0 = PZ * PatchTiles;
    const int32 W = N + 2;   // 含外圍 1 格，用來判斷與鄰格的高度差
    const int32 SeaLevel = Noise.SeaLevelY();
    const int32 IsleTop = Noise.IslandTopY();

    struct FCol { int32 Top = 0; uint8 TopMat = 0; uint8 WallMat = 0; int32 IsleBottom = -1; };
    TArray<FCol> Cols; Cols.SetNum(W * W);
    auto CI = [&](int32 cx, int32 cz) { return (cx + 1) * W + (cz + 1); };
    for (int32 cx = -1; cx <= N; ++cx)
    for (int32 cz = -1; cz <= N; ++cz)
    {
        const int32 WX = X0 + cx * StepTiles + StepTiles / 2;
        const int32 WZ = Z0 + cz * StepTiles + StepTiles / 2;
        FCol& C = Cols[CI(cx, cz)];
        const FBiomeDef& B = FBiomeRegistry::QueryAt(Noise, WX, WZ);
        const bool bOcean = (&B == &FBiomeRegistry::GetOcean());
        if (bOcean)
        {
            C.Top = SeaLevel + DropTiles;                                   // 遠景只畫海面
            C.TopMat = (uint8)EMaterialType::Water_Still; C.WallMat = C.TopMat;
        }
        else
        {
            C.Top = Noise.SeabedY(WX, WZ) + DropTiles;
            C.TopMat = (uint8)B.SurfaceMat;
            C.WallMat = (B.SurfaceMat == EMaterialType::Grass) ? (uint8)EMaterialType::Dirt_Dry : C.TopMat;
        }
        C.IsleBottom = Noise.IsIsland(WX, WZ) ? Noise.IslandBottomY(WX, WZ) : -1;
    }

    TArray<FFarQuad> Quads;
    auto VoxToUE5Local = [](FVector3f V) { return FVector3f(V.X, V.Z, -V.Y); };
    const FVector3f Origin(X0 * S, Z0 * S, WorldHeight * S);   // 體素座標：X、Z 相對本區塊左上，Y 為絕對 tile（0＝天頂）
    // 輸出一個面：d＝法線軸（0=X,1=Y,2=Z）、facing＝法線方向、plane＝該軸上的位置（tile）、u/v 範圍（tile，相對區塊）
    auto Emit = [&](int32 d, int32 facing, float Plane, float U0, float U1, float V0, float V1, uint8 Mat)
    {
        const int32 u = (d + 1) % 3, v = (d + 2) % 3;
        FVector3f NV(0.f, 0.f, 0.f); NV[d] = (float)facing;
        FVector3f TV(0.f, 0.f, 0.f); TV[u] = 1.f;
        FFarQuad& Q = Quads.AddDefaulted_GetRef();
        Q.Tang = FRealtimeMeshTangentsHighPrecision(VoxToUE5Local(NV), VoxToUE5Local(TV));
        Q.Col = FColor(Mat, 0, 0, 255);
        auto P = [&](float uc, float vc)
        {
            FVector3f V3(0.f, 0.f, 0.f); V3[d] = Plane * S; V3[u] = uc * S; V3[v] = vc * S;
            return Origin + VoxToUE5Local(V3);
        };
        Q.P[0] = P(U0, V0); Q.P[1] = P(U1, V0); Q.P[2] = P(U1, V1); Q.P[3] = P(U0, V1);
        Q.H = U1 - U0; Q.W = V1 - V0; Q.Facing = facing; Q.Mat = Mat;
    };

    int32 CellCount = 0;
    const float St = (float)StepTiles;
    for (int32 cx = 0; cx < N; ++cx)
    for (int32 cz = 0; cz < N; ++cz)
    {
        const FCol& C = Cols[CI(cx, cz)];
        ++CellCount;
        const float x0 = cx * St, x1 = x0 + St, z0 = cz * St, z1 = z0 + St;
        // 頂面：法線朝上（體素 -Y）；d=1，u=Z，v=X → u 範圍給 Z、v 範圍給 X
        Emit(1, -1, (float)C.Top, z0, z1, x0, x1, C.TopMat);
        // 四個側面：只在鄰格比自己低（Y 較大）時畫，從自己的頂往下到鄰格的頂
        struct FN { int32 dx, dz; };
        const FN Ns[4] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
        for (const FN& Nb : Ns)
        {
            const FCol& O = Cols[CI(cx + Nb.dx, cz + Nb.dz)];
            if (O.Top <= C.Top) continue;
            const float yA = (float)C.Top, yB = (float)O.Top;
            if (Nb.dx != 0)   // 法線沿 X：d=0，u=Y，v=Z
                Emit(0, Nb.dx, Nb.dx > 0 ? x1 : x0, yA, yB, z0, z1, C.WallMat);
            else              // 法線沿 Z：d=2，u=X，v=Y
                Emit(2, Nb.dz, Nb.dz > 0 ? z1 : z0, x0, x1, yA, yB, C.WallMat);
        }
        // 浮空島：頂面（草）＋底面（圓石）＋朝無島鄰格的側面
        if (C.IsleBottom >= 0)
        {
            ++CellCount;
            Emit(1, -1, (float)IsleTop, z0, z1, x0, x1, (uint8)EMaterialType::Grass);
            Emit(1, +1, (float)(C.IsleBottom + 1), z0, z1, x0, x1, (uint8)EMaterialType::Stone_Cobble);
            for (const FN& Nb : Ns)
            {
                const FCol& O = Cols[CI(cx + Nb.dx, cz + Nb.dz)];
                if (O.IsleBottom >= 0) continue;
                if (Nb.dx != 0) Emit(0, Nb.dx, Nb.dx > 0 ? x1 : x0, (float)IsleTop, (float)(C.IsleBottom + 1), z0, z1, (uint8)EMaterialType::Stone_Cobble);
                else            Emit(2, Nb.dz, Nb.dz > 0 ? z1 : z0, x0, x1, (float)IsleTop, (float)(C.IsleBottom + 1), (uint8)EMaterialType::Stone_Cobble);
            }
        }
    }

    // ── 結構遠景方塊（階段 4）：只畫 bDrawInFarView 的地表／空中結構，一座一個方塊，不畫樹與裝飾 ──
    if (Planner)
    {
        const int32 CX = X0 + PatchTiles / 2, CZ = Z0 + PatchTiles / 2;
        for (const FStructurePlacement& P : Planner->PlacementsNear(CX, CZ, PatchTiles))
        {
            const int32 DI = Planner->FindDefIndex(P.DefId);
            if (DI < 0) continue;
            const FStructureDef& Def = Planner->GetDefs()[DI];
            if (!Def.bDrawInFarView) continue;
            if (P.Center.X < X0 || P.Center.X >= X0 + PatchTiles || P.Center.Z < Z0 || P.Center.Z >= Z0 + PatchTiles) continue;   // 只收中心落在本塊內的
            const float bx0 = (float)(P.Center.X - P.Radius - X0), bx1 = (float)(P.Center.X + P.Radius - X0);
            const float bz0 = (float)(P.Center.Z - P.Radius - Z0), bz1 = (float)(P.Center.Z + P.Radius - Z0);
            float yTop, yBot;
            if (Def.Layer == EStructureLayer::Sky) { yTop = (float)(IsleTop - P.HalfHeight * 2); yBot = (float)IsleTop; }
            else
            {
                const int32 Surf = Noise.SurfaceY(P.Center.X, P.Center.Z) + DropTiles;
                yTop = (float)(Surf - P.HalfHeight); yBot = (float)(Surf + 2);
            }
            const uint8 M = (uint8)Def.FarMat;
            Emit(1, -1, yTop, bz0, bz1, bx0, bx1, M);
            Emit(0, +1, bx1, yTop, yBot, bz0, bz1, M);
            Emit(0, -1, bx0, yTop, yBot, bz0, bz1, M);
            Emit(2, +1, bz1, bx0, bx1, yTop, yBot, M);
            Emit(2, -1, bz0, bx0, bx1, yTop, yBot, M);
            ++CellCount;
        }
    }

    FRealtimeMeshStreamSet StreamSet;
    TRealtimeMeshStreamBuilder<FVector3f> PosBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Position, GetRealtimeMeshBufferLayout<FVector3f>()));
    TRealtimeMeshStreamBuilder<FRealtimeMeshTangentsHighPrecision, FRealtimeMeshTangentsNormalPrecision>
        TangentBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Tangents, GetRealtimeMeshBufferLayout<FRealtimeMeshTangentsNormalPrecision>()));
    TRealtimeMeshStreamBuilder<FVector2f, FVector2DHalf> UVBuilder(StreamSet.AddStream(FRealtimeMeshStreams::TexCoords, GetRealtimeMeshBufferLayout<FVector2DHalf>()));
    TRealtimeMeshStreamBuilder<FColor> ColorBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Color, GetRealtimeMeshBufferLayout<FColor>()));
    TRealtimeMeshStreamBuilder<TIndex3<uint32>> TriBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Triangles, GetRealtimeMeshBufferLayout<TIndex3<uint32>>()));
    TRealtimeMeshStreamBuilder<uint32, uint16> PolyGroupBuilder(StreamSet.AddStream(FRealtimeMeshStreams::PolyGroups, GetRealtimeMeshBufferLayout<uint16>()));

    static const bool bOldWinding = FParse::Param(FCommandLine::Get(), TEXT("OldWinding"));
    Quads.StableSort([](const FFarQuad& A, const FFarQuad& B) { return A.Mat < B.Mat; });
    for (const FFarQuad& Q : Quads)
    {
        const int32 V0 = PosBuilder.Add(Q.P[0]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(0.f, 0.f));  ColorBuilder.Add(Q.Col);
        const int32 V1 = PosBuilder.Add(Q.P[1]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(Q.H, 0.f));  ColorBuilder.Add(Q.Col);
        const int32 V2 = PosBuilder.Add(Q.P[2]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(Q.H, Q.W));  ColorBuilder.Add(Q.Col);
        const int32 V3 = PosBuilder.Add(Q.P[3]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(0.f, Q.W));  ColorBuilder.Add(Q.Col);
        // 2026-12-27：同 GreedyMesher，UE 正面＝叉積與法線反向；預設改為正確繞向，-OldWinding 退回舊繞向
        if ((Q.Facing == 1) == bOldWinding) { TriBuilder.Add(TIndex3<uint32>(V0, V1, V2)); TriBuilder.Add(TIndex3<uint32>(V0, V2, V3)); }
        else               { TriBuilder.Add(TIndex3<uint32>(V0, V2, V1)); TriBuilder.Add(TIndex3<uint32>(V0, V3, V2)); }
        PolyGroupBuilder.Add(Q.Mat);
        PolyGroupBuilder.Add(Q.Mat);
    }
    if (OutStats) { OutStats->Cells = CellCount; OutStats->Triangles = TriBuilder.Num(); }
    return MoveTemp(StreamSet);
}
