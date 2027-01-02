#include "FarTerrainMesher.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "WorldNoise.h"
#include "BiomeRegistry.h"
#include "MaterialType.h"
#include "WorldScale.h"
#include "StructurePlanner.h"
#include "StructureDef.h"
#include "StructureTemplate.h"
#include "MapGenerator3D.h"
#include "MaterialRegistry.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "DiagLog.h"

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
                                                     int32 PatchTiles, int32 StepTiles, int32 DropTiles, FFarPatchStats* OutStats, const FStructurePlanner* Planner, const FFarStructCache* StructCache)
{
    const FWorldNoise Noise(Seed, WorldHeight);
    const float S = WorldScale::TileSizeCm;
    const int32 N = PatchTiles / StepTiles;
    const int32 X0 = PX * PatchTiles, Z0 = PZ * PatchTiles;
    const int32 W = N + 2;   // 含外圍 1 格，用來判斷與鄰格的高度差
    const int32 SeaLevel = Noise.SeaLevelY();
    const int32 IsleTop = Noise.IslandTopY();

    struct FCol { int32 Top = 0; uint8 TopMat = 0; uint8 WallMat = 0; int32 IsleBottom = -1; int32 IsleTop = 0; uint8 IsleTopMat = (uint8)EMaterialType::Grass; };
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
        C.IsleTop = IsleTop;
    }

    // ── 結構遠景輪廓（2026-12-27，取代舊的「一座一個方塊」）──────────────────────────
    // 每個被畫的結構：有精確快取（B）就用快取的每格最高點與材質；沒有就用模板取樣（A）：
    // 在每個遠景格的中心，由高往低每 tile 呼叫 EvalStructureCell（原本材質＝自然地表以上空氣、以下為地表材質），
    // 第一個非空氣的格就是該柱的頂。結果覆寫階梯地表的高度與材質，所以輪廓就是結構真正的形狀，
    // 並且與近處真實結構同形（只比它低 DropTiles），不會再有突出近處地表的方塊。
    if (Planner)
    {
        const int32 CX = X0 + PatchTiles / 2, CZ = Z0 + PatchTiles / 2;
        const int32 Margin = (int32)(16 * StructureScale::Linear) + 8;
        for (const FStructurePlacement& P : Planner->PlacementsNear(CX, CZ, PatchTiles * 3 / 4))
        {
            const int32 DI = Planner->FindDefIndex(P.DefId);
            if (DI < 0) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "DI_0"); continue; }
            const FStructureDef& Def = Planner->GetDefs()[DI];
            if (!Def.bDrawInFarView) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "Def_bDrawInFarView"); continue; }
            const bool bSky = (Def.Layer == EStructureLayer::Sky);
            if (!bSky && Def.Layer != EStructureLayer::Surface) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "bSky_Def_Layer_EStructureLayer_Surface"); continue; }
            const FStructureTemplate* Tmpl = FStructureTemplateRegistry::Find(Def.TemplateId);
            if (!Tmpl) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "Tmpl"); continue; }
            const double T0 = FPlatformTime::Seconds();
            const TSharedPtr<const FFarStructShape> Shape = StructCache ? StructCache->Find(P.StructureId) : nullptr;
            const int32 yLo = FMath::Max(0, P.Center.Y - P.HalfHeight - 1), yHi = P.Center.Y + P.HalfHeight + 1;
            int32 Covered = 0, NoSolid = 0, MinTop = INT_MAX, MaxTop = INT_MIN;
            int32 CmpCells = 0, CmpHeightDiff = 0, CmpMatDiff = 0, CmpMaxDiff = 0, CmpOnlyOne = 0;   // A↔B 比對（只在有精確快取時）
            TMap<uint8, int32> MatHist;
            for (int32 cx = 0; cx < N; ++cx)
            for (int32 cz = 0; cz < N; ++cz)
            {
                const int32 WX = X0 + cx * StepTiles + StepTiles / 2, WZ = Z0 + cz * StepTiles + StepTiles / 2;
                if (FMath::Abs(WX - P.Center.X) > P.Radius + Margin || FMath::Abs(WZ - P.Center.Z) > P.Radius + Margin) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "FMath_Abs_WX_P_Center_X_P_Radius_Margin_FMath_Abs_WZ_P_C"); continue; }
                FCol& C = Cols[CI(cx, cz)];
                if (!bSky && C.TopMat == (uint8)EMaterialType::Water_Still) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "bSky_C_TopMat_uint8_EMaterialType_Water_Still"); continue; }
                if (bSky && C.IsleBottom < 0) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "bSky_C_IsleBottom_0"); continue; }
                int32 TopY = INT_MIN; uint8 TopM = 0;
                // A：模板取樣（由高往低找第一個非空氣、非水的格）
                auto SampleA = [&](int32& OutY, uint8& OutM)
                {
                    OutY = INT_MIN; OutM = 0;
                    const int32 Ground = bSky ? IsleTop : Noise.SurfaceY(WX, WZ);
                    const EMaterialType GroundMat = bSky ? EMaterialType::Grass : (EMaterialType)C.TopMat;
                    const int32 Bottom = bSky ? C.IsleBottom : INT_MAX;
                    for (int32 y = yLo; y <= yHi; ++y)
                    {
                        const EMaterialType Orig = (y < Ground || y > Bottom) ? EMaterialType::Air : GroundMat;
                        EMaterialType Out = Orig;
                        EMaterialType Res = Orig;
                        if (EvalStructureCell(*Tmpl, P, WX, y, WZ, Orig, (uint32)Seed, Out)) Res = Out;
                        if (Res != EMaterialType::Air && !FMaterialRegistry::IsWater(Res)) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "Res_EMaterialType_Air_FMaterialRegistry_IsWater_Res"); OutY = y; OutM = (uint8)Res; break; }
                    }
                };
                if (Shape.IsValid())
                {
                    if (const FFarStructCell* Cell = Shape->Cells.Find(FFarStructShape::Key(WX, WZ))) { TopY = Cell->Top; TopM = Cell->Mat; }
                    // 比對 B（精確）與 A（模板取樣）在同一格的差異，量化「A 夠不夠像」（診斷用，結果印在 [FarDiag] 輪廓行）
                    int32 AY; uint8 AM; SampleA(AY, AM);
                    ++CmpCells;
                    if ((AY == INT_MIN) != (TopY == INT_MIN)) ++CmpOnlyOne;
                    else if (AY != INT_MIN)
                    {
                        const int32 D = FMath::Abs(AY - TopY);
                        if (D > 0) { ++CmpHeightDiff; CmpMaxDiff = FMath::Max(CmpMaxDiff, D); }
                        if (AM != TopM) ++CmpMatDiff;
                    }
                }
                else
                {
                    SampleA(TopY, TopM);
                }
                if (TopY == INT_MIN) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "TopY_INT_MIN"); ++NoSolid; continue; }
                ++Covered; MinTop = FMath::Min(MinTop, TopY); MaxTop = FMath::Max(MaxTop, TopY); MatHist.FindOrAdd(TopM)++;
                if (bSky) { C.IsleTop = FMath::Min(C.IsleTop, TopY); C.IsleTopMat = TopM; }
                else
                {
                    C.Top = TopY + DropTiles; C.TopMat = TopM;
                    C.WallMat = ((EMaterialType)TopM == EMaterialType::Grass) ? (uint8)EMaterialType::Dirt_Dry : TopM;
                }
            }
            if (Covered > 0 || NoSolid > 0)
            {
                FString Mats;
                MatHist.ValueSort([](int32 A, int32 B) { return A > B; });
                int32 Shown = 0;
                for (const TPair<uint8, int32>& KV : MatHist) { if (Shown++ >= 3) break; Mats += FString::Printf(TEXT(" %d×%d"), (int32)KV.Key, KV.Value); }
                const float G = (float)WorldScale::GrainCurrent;
                SC_DIAG(FarDiag, Info, TEXT("輪廓 補丁(%d,%d) 結構=%s 來源=%s 中心=(%d,%d,%d)tile 半徑=%d tile(%.1f格) 半高=%d tile(%.1f格) A↔B比對(格=%d 一邊有一邊沒有=%d 高度不同=%d 最大差=%d tile 材質不同=%d) 覆蓋格=%d 無實體=%d 頂高=%d~%d tile 頂材質(材質×格數)=%s 下沉=%d 耗時=%.1fms"),
                    PX, PZ, *P.StructureId.ToString(), Shape.IsValid() ? TEXT("精確快取") : TEXT("模板取樣"),
                    P.Center.X, P.Center.Y, P.Center.Z, P.Radius, P.Radius / G, P.HalfHeight, P.HalfHeight / G,
                    CmpCells, CmpOnlyOne, CmpHeightDiff, CmpMaxDiff, CmpMatDiff, Covered, NoSolid, Covered ? MinTop : 0, Covered ? MaxTop : 0, *Mats, DropTiles, (FPlatformTime::Seconds() - T0) * 1000.0);
            }
        }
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
            if (O.Top <= C.Top) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "O_Top_C_Top"); continue; }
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
            Emit(1, -1, (float)C.IsleTop, z0, z1, x0, x1, C.IsleTopMat);
            Emit(1, +1, (float)(C.IsleBottom + 1), z0, z1, x0, x1, (uint8)EMaterialType::Stone_Cobble);
            for (const FN& Nb : Ns)
            {
                const FCol& O = Cols[CI(cx + Nb.dx, cz + Nb.dz)];
                if (O.IsleBottom >= 0) { SC_EXIT(VoxelExit, "FFarTerrainMesher::BuildPatch", "O_IsleBottom_0"); continue; }
                if (Nb.dx != 0) Emit(0, Nb.dx, Nb.dx > 0 ? x1 : x0, (float)C.IsleTop, (float)(C.IsleBottom + 1), z0, z1, (uint8)EMaterialType::Stone_Cobble);
                else            Emit(2, Nb.dz, Nb.dz > 0 ? z1 : z0, x0, x1, (float)C.IsleTop, (float)(C.IsleBottom + 1), (uint8)EMaterialType::Stone_Cobble);
            }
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

// ============================================================
// 結構精確快取（B）
// ============================================================
TSharedPtr<const FFarStructShape> FFarStructCache::Find(FName Id) const
{
    FScopeLock Lock(&Mutex);
    if (const TSharedPtr<const FFarStructShape>* P = Map.Find(Id)) { SC_EXIT(VoxelExit, "FFarStructCache::Find", "const_TSharedPtr_const_FFarStructShape_P_Map_Find_Id"); return *P; }
    return nullptr;
}
void FFarStructCache::Add(FName Id, TSharedPtr<const FFarStructShape> Shape)
{
    FScopeLock Lock(&Mutex);
    Map.Add(Id, MoveTemp(Shape));
}
int32 FFarStructCache::Num() const { FScopeLock Lock(&Mutex); return Map.Num(); }

FString FFarStructCache::DiskPath(int32 Seed, const FStructurePlacement& P)
{
    FString Id = P.StructureId.ToString();
    for (TCHAR& Ch : Id) if (!FChar::IsAlnum(Ch) && Ch != TEXT('_') && Ch != TEXT('-')) Ch = TEXT('_');
    return FPaths::ProjectSavedDir() / TEXT("FarCache") / FString::Printf(TEXT("v1_s%d_g%d_%s_r%d_h%d.bin"), Seed, WorldScale::GrainCurrent, *Id, P.Radius, P.HalfHeight);
}
bool FFarStructCache::LoadFromDisk(int32 Seed, const FStructurePlacement& P, FFarStructShape& Out)
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *DiskPath(Seed, P)) || Bytes.Num() < 8) { SC_EXIT(VoxelExit, "FFarStructCache::LoadFromDisk", "FFileHelper_LoadFileToArray_Bytes_DiskPath_Seed_P_Bytes_"); return false; }
    FMemoryReader Ar(Bytes);
    int32 Magic = 0, Count = 0; Ar << Magic << Count;
    if (Magic != 0x46415231 || Count < 0 || Bytes.Num() != 8 + Count * 12) { SC_EXIT(VoxelExit, "FFarStructCache::LoadFromDisk", "Magic_0x46415231_Count_0_Bytes_Num_8_Count_12"); return false; }
    for (int32 i = 0; i < Count; ++i) { int32 WX, WZ, Top; Ar << WX << WZ << Top; FFarStructCell C; C.Top = Top & 0xFFFFFF; C.Mat = (uint8)(Top >> 24); if (Top & 0x800000) C.Top |= 0xFF000000; Out.Cells.Add(FFarStructShape::Key(WX, WZ), C); }
    return true;
}
void FFarStructCache::SaveToDisk(int32 Seed, const FStructurePlacement& P, const FFarStructShape& Shape)
{
    TArray<uint8> Bytes; FMemoryWriter Ar(Bytes);
    int32 Magic = 0x46415231, Count = Shape.Cells.Num(); Ar << Magic << Count;
    for (const TPair<uint64, FFarStructCell>& KV : Shape.Cells)
    {
        int32 WX = (int32)(uint32)(KV.Key >> 32), WZ = (int32)(uint32)(KV.Key & 0xFFFFFFFFu);
        int32 Top = (KV.Value.Top & 0x00FFFFFF) | ((int32)KV.Value.Mat << 24);   // 頂高以 24 位元存（含符號，讀回時展開）
        if (KV.Value.Top < 0) Top |= 0x800000;
        Ar << WX << WZ << Top;
    }
    FFileHelper::SaveArrayToFile(Bytes, *DiskPath(Seed, P));
}

TSharedPtr<FFarStructShape> FFarStructCache::GenerateExact(const FStructurePlacement& P, int32 Seed, int32 WorldHeight, int32 StepTiles,
    const TArray<FSurfaceWaterPool::FPoolDesc>& Pools, const FStructurePlanner* Planner, const FStructureStateTable* States,
    double* OutChunkMs, int32* OutChunks)
{
    TSharedPtr<FFarStructShape> Shape = MakeShared<FFarStructShape>();
    if (LoadFromDisk(Seed, P, *Shape)) { SC_EXIT(VoxelExit, "FFarStructCache::GenerateExact", "LoadFromDisk_Seed_P_Shape"); if (OutChunks) *OutChunks = -1; return Shape; }
    const int32 S = WorldScale::ChunkSize;
    auto FD = [](int32 A, int32 B) { return A / B - ((A % B != 0) && ((A ^ B) < 0) ? 1 : 0); };
    const int32 Margin = (int32)(16 * StructureScale::Linear) + 8;
    const int32 xLo = P.Center.X - P.Radius - Margin, xHi = P.Center.X + P.Radius + Margin;
    const int32 zLo = P.Center.Z - P.Radius - Margin, zHi = P.Center.Z + P.Radius + Margin;
    const int32 yLo = FMath::Max(0, P.Center.Y - P.HalfHeight - 1), yHi = FMath::Min(WorldHeight - 1, P.Center.Y + P.HalfHeight + 1);
    const int32 cyMin = FD(yLo, S), cyMax = FD(yHi, S);
    int32 Chunks = 0; double Ms = 0.0;
    for (int32 ccz = FD(zLo, S); ccz <= FD(zHi, S); ++ccz)
    for (int32 ccx = FD(xLo, S); ccx <= FD(xHi, S); ++ccx)
    {
        TArray<TArray<FTileCell>> Col; Col.SetNum(cyMax - cyMin + 1);
        for (int32 cy = cyMin; cy <= cyMax; ++cy)
        {
            const double T0 = FPlatformTime::Seconds();
            FMapGenerator3D::ComputeChunkData(FIntVector(ccx, cy, ccz), Seed, WorldHeight, Pools, Col[cy - cyMin], Planner, States);
            Ms += (FPlatformTime::Seconds() - T0) * 1000.0; ++Chunks;
        }
        for (int32 kz = FD(FMath::Max(zLo, ccz * S), StepTiles); kz <= FD(FMath::Min(zHi, ccz * S + S - 1), StepTiles); ++kz)
        for (int32 kx = FD(FMath::Max(xLo, ccx * S), StepTiles); kx <= FD(FMath::Min(xHi, ccx * S + S - 1), StepTiles); ++kx)
        {
            const int32 WX = kx * StepTiles + StepTiles / 2, WZ = kz * StepTiles + StepTiles / 2;
            if (WX < FMath::Max(xLo, ccx * S) || WX > FMath::Min(xHi, ccx * S + S - 1) || WZ < FMath::Max(zLo, ccz * S) || WZ > FMath::Min(zHi, ccz * S + S - 1)) { SC_EXIT(VoxelExit, "FFarStructCache::GenerateExact", "WX_FMath_Max_xLo_ccx_S_WX_FMath_Min_xHi_ccx_S_S_1_WZ_FMa"); continue; }
            const int32 lx = WX - ccx * S, lz = WZ - ccz * S;
            for (int32 y = yLo; y <= yHi; ++y)
            {
                const int32 cy = FD(y, S);
                const TArray<FTileCell>& Cells = Col[cy - cyMin];
                if (Cells.Num() != S * S * S) { SC_EXIT(VoxelExit, "FFarStructCache::GenerateExact", "Cells_Num_S_S_S"); continue; }
                const EMaterialType M = (EMaterialType)Cells[lz * S * S + (y - cy * S) * S + lx].MaterialID;
                if (M != EMaterialType::Air && !FMaterialRegistry::IsWater(M)) { SC_EXIT(VoxelExit, "FFarStructCache::GenerateExact", "M_EMaterialType_Air_FMaterialRegistry_IsWater_M"); FFarStructCell C; C.Top = y; C.Mat = (uint8)M; Shape->Cells.Add(FFarStructShape::Key(WX, WZ), C); break; }
            }
        }
    }
    if (OutChunkMs) *OutChunkMs = Ms;
    if (OutChunks) *OutChunks = Chunks;
    SaveToDisk(Seed, P, *Shape);
    return Shape;
}
