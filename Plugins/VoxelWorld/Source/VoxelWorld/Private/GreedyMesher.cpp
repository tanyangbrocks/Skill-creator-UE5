#include "GreedyMesher.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TileWorld3D.h"
#include "MaterialType.h"
#include "MaterialRegistry.h"
#include "WorldScale.h"
#include "RealtimeMeshSimple.h"
#include "Chunk3D.h"
#include "DiagLog.h"

using namespace RealtimeMesh;

// Air, Fire, Steam do not occlude neighbouring faces.
// 2026-06-23：Fixture（寶箱/工作臺等 PlacedFixtureActor 腳下占位格，docs/plan-item-crafting-system.md
// §六）也不該被 Greedy Meshing 渲染——Actor 自己有 mesh，腳下那格純粹標記占用，視覺上應該
// 維持跟 Air 一樣不顯示任何方塊面；沒排除的話會被當成一般實心材質，Mesh 出來但
// TileMaterialRegistry 沒有對應 Entry（Entries.Num()=17，Fixture=17 超出範圍），
// fallback 到 VoxelMaterial，在腳下憑空多一塊外觀不一致的方塊。
static bool IsOpaque(uint8 MatID)
{
    const EMaterialType M = static_cast<EMaterialType>(MatID);
    return M != EMaterialType::Air
        && M != EMaterialType::Fire
        && M != EMaterialType::Steam
        && M != EMaterialType::Mist
        && M != EMaterialType::Miasma
        && M != EMaterialType::Fixture;
}

// 世界座標（任意整數，含負數）→ chunk 座標與 chunk 內座標
static FORCEINLINE int32 FloorDivI(int32 A, int32 B) { return A / B - ((A % B != 0) && ((A ^ B) < 0) ? 1 : 0); }

FGreedyMeshInput FGreedyMesher::CaptureRegion(const FTileWorld3D& World, FIntVector MinTile, FIntVector Dim, int32 Step, FIntVector LogCoord)
{
    constexpr int32 CS = WorldScale::ChunkSize;
    FGreedyMeshInput In;
    In.MegaChunkCoord = LogCoord;
    In.WorldHeight    = World.Height;
    In.MinTile = MinTile; In.Dim = Dim; In.Step = Step;
    const int32 PX = Dim.X + 2, PY = Dim.Y + 2, PZ = Dim.Z + 2;
    In.Mat.SetNumZeroed(PX * PY * PZ);
    In.Variant.SetNumZeroed(PX * PY * PZ);

    // 區域（含外圍 1 格）涵蓋的 tile 範圍 [Lo, Hi]
    const FIntVector Lo(MinTile.X - 1, MinTile.Y - 1, MinTile.Z - 1);
    const FIntVector Hi(MinTile.X + Dim.X, MinTile.Y + Dim.Y, MinTile.Z + Dim.Z);
    const FIntVector CLo(FloorDivI(Lo.X, CS), FloorDivI(Lo.Y, CS), FloorDivI(Lo.Z, CS));
    const FIntVector CHi(FloorDivI(Hi.X, CS), FloorDivI(Hi.Y, CS), FloorDivI(Hi.Z, CS));
    const int32 OwnCLoX = FloorDivI(MinTile.X, CS), OwnCHiX = FloorDivI(MinTile.X + Dim.X - 1, CS);
    const int32 OwnCLoY = FloorDivI(MinTile.Y, CS), OwnCHiY = FloorDivI(MinTile.Y + Dim.Y - 1, CS);
    const int32 OwnCLoZ = FloorDivI(MinTile.Z, CS), OwnCHiZ = FloorDivI(MinTile.Z + Dim.Z - 1, CS);

    for (int32 cx = CLo.X; cx <= CHi.X; ++cx)
    for (int32 cy = CLo.Y; cy <= CHi.Y; ++cy)
    for (int32 cz = CLo.Z; cz <= CHi.Z; ++cz)
    {
        const bool bOwn = cx >= OwnCLoX && cx <= OwnCHiX && cy >= OwnCLoY && cy <= OwnCHiY && cz >= OwnCLoZ && cz <= OwnCHiZ;
        const bool bInWorld = !(cy < 0 || cy * CS >= World.Height);   // 世界上下界外不算缺
        const FChunk3D* Chunk = World.GetChunkAt(FIntVector(cx, cy, cz));
        if (!Chunk)
        {
            if (bInWorld) { if (bOwn) ++In.MissingOwnChunks; else ++In.MissingNbrChunks; }
            SC_EXIT(VoxelExit, "FGreedyMesher::CaptureRegion", "Chunk");
            continue;   // 未載入＝Air（陣列已清成 0）
        }
        // 這個 chunk 與區域的交集（世界 tile 座標）
        const int32 X0 = FMath::Max(cx * CS, Lo.X), X1 = FMath::Min(cx * CS + CS - 1, Hi.X);
        const int32 Y0 = FMath::Max(cy * CS, Lo.Y), Y1 = FMath::Min(cy * CS + CS - 1, Hi.Y);
        const int32 Z0 = FMath::Max(cz * CS, Lo.Z), Z1 = FMath::Min(cz * CS + CS - 1, Hi.Z);
        for (int32 wx = X0; wx <= X1; ++wx)
        for (int32 wy = Y0; wy <= Y1; ++wy)
        {
            const int32 lx = wx - cx * CS, ly = wy - cy * CS;
            const int32 Base = ((wx - MinTile.X + 1) * PY + (wy - MinTile.Y + 1)) * PZ + (Z0 - MinTile.Z + 1);
            for (int32 wz = Z0; wz <= Z1; ++wz)
            {
                const FTileCell& C = Chunk->Cells[FChunk3D::Idx(lx, ly, wz - cz * CS)];
                In.Mat[Base + (wz - Z0)]     = C.MaterialID;
                In.Variant[Base + (wz - Z0)] = C.Variant;
            }
        }
    }
    return In;
}

FGreedyMeshInput FGreedyMesher::Capture(const FTileWorld3D& World, FIntVector MegaChunkCoord)
{
    constexpr int32 MegaSize = WorldScale::MegaChunkMult * WorldScale::ChunkSize;
    return CaptureRegion(World, MegaChunkCoord * MegaSize, FIntVector(MegaSize, MegaSize, MegaSize), 1, MegaChunkCoord);
}

FRealtimeMeshStreamSet FGreedyMesher::Build(const FTileWorld3D& World, FIntVector MegaChunkCoord, EGreedyMeshFilter Filter)
{
    return BuildFromInput(Capture(World, MegaChunkCoord), Filter);
}

// 2026-12-25：只讀 Input 的連續陣列，不碰 FTileWorld3D，可在背景執行緒執行
// 2026-12-26：支援長方體區域與取樣步長（Step＞1 時每 Step³ 個 tile 併成一格再做貪婪合併，用於中圈遠景）
FRealtimeMeshStreamSet FGreedyMesher::BuildFromInput(const FGreedyMeshInput& In, EGreedyMeshFilter Filter, FGreedyMeshStats* OutStats)
{
    FGreedyMeshStats LocalStats;
    const FIntVector MegaChunkCoord = In.MegaChunkCoord;
    const int32 Step = FMath::Max(1, In.Step);
    const float S  = WorldScale::TileSizeCm;                 // 每個 tile 的公分
    const float Sc = S * Step;                               // 每個（粗）格的公分
    const FIntVector MinTile = In.MinTile;
    const int32 Nd[3] = { In.Dim.X / Step, In.Dim.Y / Step, In.Dim.Z / Step };   // 粗格數

    auto VoxToUE5Local = [](FVector3f V) -> FVector3f { return FVector3f(V.X, V.Z, -V.Y); };
    const float WorldHcm = static_cast<float>(In.WorldHeight) * S;
    const FVector3f Origin(MinTile.X * S, MinTile.Z * S, WorldHcm - MinTile.Y * S);

    struct FPendingQuad
    {
        FVector3f P[4];
        FRealtimeMeshTangentsHighPrecision Tang;
        FColor Col;
        float H = 0.f, W = 0.f;
        int32 Facing = 1;
        uint8 Mat = 0;
    };
    TArray<FPendingQuad> PendingQuads;

    FRealtimeMeshStreamSet StreamSet;
    TRealtimeMeshStreamBuilder<FVector3f>
        PosBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Position, GetRealtimeMeshBufferLayout<FVector3f>()));
    TRealtimeMeshStreamBuilder<FRealtimeMeshTangentsHighPrecision, FRealtimeMeshTangentsNormalPrecision>
        TangentBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Tangents, GetRealtimeMeshBufferLayout<FRealtimeMeshTangentsNormalPrecision>()));
    TRealtimeMeshStreamBuilder<FVector2f, FVector2DHalf>
        UVBuilder(StreamSet.AddStream(FRealtimeMeshStreams::TexCoords, GetRealtimeMeshBufferLayout<FVector2DHalf>()));
    TRealtimeMeshStreamBuilder<FColor>
        ColorBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Color, GetRealtimeMeshBufferLayout<FColor>()));
    // 32 位元索引：渲染網格加大到 48³ 後頂點數可超過 65535，16 位元會被截斷成錯的索引
    TRealtimeMeshStreamBuilder<TIndex3<uint32>>
        TriBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Triangles, GetRealtimeMeshBufferLayout<TIndex3<uint32>>()));
    TRealtimeMeshStreamBuilder<uint32, uint16>
        PolyGroupBuilder(StreamSet.AddStream(FRealtimeMeshStreams::PolyGroups, GetRealtimeMeshBufferLayout<uint16>()));

    // ── 粗格陣列（含外圍 1 格）。Step＝1 時直接用輸入的陣列 ──────────────────────
    TArray<uint8> CoarseMat, CoarseVar;
    const TArray<uint8>* PMat = &In.Mat;
    const TArray<uint8>* PVar = &In.Variant;
    const int32 CY = Nd[1] + 2, CZ = Nd[2] + 2;
    auto CIdx = [&](int32 x, int32 y, int32 z) { return ((x + 1) * CY + (y + 1)) * CZ + (z + 1); };
    if (Step > 1)
    {
        CoarseMat.SetNumZeroed((Nd[0] + 2) * CY * CZ);
        CoarseVar.SetNumZeroed((Nd[0] + 2) * CY * CZ);
        const int32 RY = In.Dim.Y + 2, RZ = In.Dim.Z + 2;
        auto RIdx = [&](int32 x, int32 y, int32 z) { return ((x + 1) * RY + (y + 1)) * RZ + (z + 1); };
        for (int32 cx = -1; cx <= Nd[0]; ++cx)
        for (int32 cy = -1; cy <= Nd[1]; ++cy)
        for (int32 cz = -1; cz <= Nd[2]; ++cz)
        {
            // 這格涵蓋的 tile（外圈超出資料的部分夾到最近的鄰居 tile）
            uint8 Mats[64]; int32 Cnts[64]; uint8 Vars[64];   // Cnts 用 int32：一格併 Step³ 個 tile，Step≥7 時 8 位元會溢位（審查-距離單位 §20.2）
            int32 NM = 0; int32 Opaque = 0, Total = 0;
            for (int32 ox = 0; ox < Step; ++ox)
            for (int32 oy = 0; oy < Step; ++oy)
            for (int32 oz = 0; oz < Step; ++oz)
            {
                const int32 lx = FMath::Clamp(cx * Step + ox, -1, In.Dim.X);
                const int32 ly = FMath::Clamp(cy * Step + oy, -1, In.Dim.Y);
                const int32 lz = FMath::Clamp(cz * Step + oz, -1, In.Dim.Z);
                const int32 RI = RIdx(lx, ly, lz);
                const uint8 M = In.Mat[RI];
                ++Total;
                if (!IsOpaque(M)) { SC_EXIT(VoxelExit, "FGreedyMesher::BuildFromInput", "IsOpaque_M"); continue; }
                ++Opaque;
                int32 k = 0;
                for (; k < NM; ++k) if (Mats[k] == M) break;
                if (k == NM && NM < 64) { Mats[NM] = M; Cnts[NM] = 0; Vars[NM] = In.Variant[RI]; ++NM; }
                if (k < NM) ++Cnts[k];
            }
            if (Opaque * 2 >= Total && NM > 0)
            {
                int32 Best = 0;
                for (int32 k = 1; k < NM; ++k) if (Cnts[k] > Cnts[Best]) Best = k;
                CoarseMat[CIdx(cx, cy, cz)] = Mats[Best];
                CoarseVar[CIdx(cx, cy, cz)] = Vars[Best];
            }
        }
        PMat = &CoarseMat; PVar = &CoarseVar;
    }
    const TArray<uint8>& CacheMat = *PMat;
    const TArray<uint8>& CacheVariant = *PVar;

    TArray<uint8> Mask, VariantMask;
    Mask.SetNumUninitialized(FMath::Max3(Nd[0] * Nd[1], Nd[1] * Nd[2], Nd[0] * Nd[2]));
    VariantMask.SetNumUninitialized(Mask.Num());

    // ── 6 個面方向（d＝切片軸，u、v＝另外兩軸）──────────────────────────────
    for (int32 d = 0; d < 3; ++d)
    {
        const int32 u = (d + 1) % 3;
        const int32 v = (d + 2) % 3;
        const int32 Du = Nd[u], Dv = Nd[v];

        for (int32 facing = -1; facing <= 1; facing += 2)
        {
            for (int32 s = 0; s < Nd[d]; ++s)
            {
                for (int32 i = 0; i < Du; ++i)
                {
                    for (int32 j = 0; j < Dv; ++j)
                    {
                        int32 Self[3]; Self[d] = s; Self[u] = i; Self[v] = j;
                        int32 Nbr[3] = { Self[0], Self[1], Self[2] };
                        Nbr[d] += facing;
                        const int32 SelfIdx = CIdx(Self[0], Self[1], Self[2]);
                        const uint8 SelfMat = CacheMat[SelfIdx];
                        const uint8 NbrMat = CacheMat[CIdx(Nbr[0], Nbr[1], Nbr[2])];

                        bool bSelfVisible = IsOpaque(SelfMat) && !IsOpaque(NbrMat);
                        if (bSelfVisible && SelfMat != 0)
                        {
                            const uint8 PT = FMaterialRegistry::Get(static_cast<EMaterialType>(SelfMat)).PlatformType;
                            if (Filter == EGreedyMeshFilter::SolidOnly       && PT != 0) bSelfVisible = false;
                            if (Filter == EGreedyMeshFilter::PassthroughOnly && PT != 1) bSelfVisible = false;
                        }
                        if (bSelfVisible && SelfMat != 0) ++LocalStats.Exposed;
                        Mask[i * Dv + j] = bSelfVisible ? SelfMat : 0;
                        VariantMask[i * Dv + j] = CacheVariant[SelfIdx];
                    }
                }

                // ── 貪婪合併 ──────────────────────────────────────────────
                for (int32 i = 0; i < Du; ++i)
                {
                    int32 j = 0;
                    while (j < Dv)
                    {
                        const uint8 Mat = Mask[i * Dv + j];
                        if (Mat == 0) { SC_EXIT(VoxelExit, "FGreedyMesher::BuildFromInput", "Mat_0"); ++j; continue; }

                        int32 w = 1;
                        while (j + w < Dv && Mask[i * Dv + j + w] == Mat) ++w;

                        int32 h = 1;
                        while (i + h < Du)
                        {
                            bool bOk = true;
                            for (int32 k = 0; k < w; ++k)
                                if (Mask[(i + h) * Dv + j + k] != Mat) { SC_EXIT(VoxelExit, "FGreedyMesher::BuildFromInput", "Mask_i_h_Dv_j_k_Mat"); bOk = false; break; }
                            if (!bOk) { SC_EXIT(VoxelExit, "FGreedyMesher::BuildFromInput", "bOk"); break; }
                            ++h;
                        }

                        const float face_d = static_cast<float>(facing == 1 ? s + 1 : s) * Sc;

                        FVector3f NormalVox(0.f, 0.f, 0.f); NormalVox[d] = static_cast<float>(facing);
                        FVector3f TangentVox(0.f, 0.f, 0.f); TangentVox[u] = 1.f;
                        const FVector3f Normal  = VoxToUE5Local(NormalVox);
                        const FVector3f Tangent = VoxToUE5Local(TangentVox);
                        const FRealtimeMeshTangentsHighPrecision Tang(Normal, Tangent);
                        const FColor Col(Mat, VariantMask[i * Dv + j], 0, 255);

                        auto MakePos = [&](float uc, float vc) -> FVector3f
                        {
                            FVector3f P(0.f, 0.f, 0.f);
                            P[d] = face_d;
                            P[u] = uc * Sc;
                            P[v] = vc * Sc;
                            return Origin + VoxToUE5Local(P);
                        };

                        // 先只記錄 quad，迴圈結束後依 Mat 排序再寫入：RMC 要求同一 PolyGroup 的三角形連續
                        FPendingQuad& Q = PendingQuads.AddDefaulted_GetRef();
                        Q.P[0] = MakePos(    i,     j);
                        Q.P[1] = MakePos(i + h,     j);
                        Q.P[2] = MakePos(i + h, j + w);
                        Q.P[3] = MakePos(    i, j + w);
                        Q.Tang = Tang; Q.Col = Col;
                        Q.H = (float)h * Step; Q.W = (float)w * Step;   // UV 以 tile 為單位，粗格要乘步長
                        Q.Facing = facing; Q.Mat = Mat;

                        LocalStats.QuadCells += w * h; ++LocalStats.Quads;
                        for (int32 di = 0; di < h; ++di)
                            for (int32 dj = 0; dj < w; ++dj)
                                Mask[(i + di) * Dv + j + dj] = 0;

                        j += w;
                    }
                }
            }
        }
    }

    static const bool bOldWinding = FParse::Param(FCommandLine::Get(), TEXT("OldWinding"));
    PendingQuads.StableSort([](const FPendingQuad& A, const FPendingQuad& B){ return A.Mat < B.Mat; });
    for (const FPendingQuad& Q : PendingQuads)
    {
        const int32 V0 = PosBuilder.Add(Q.P[0]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(0.f, 0.f));  ColorBuilder.Add(Q.Col);
        const int32 V1 = PosBuilder.Add(Q.P[1]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(Q.H, 0.f));  ColorBuilder.Add(Q.Col);
        const int32 V2 = PosBuilder.Add(Q.P[2]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(Q.H, Q.W));  ColorBuilder.Add(Q.Col);
        const int32 V3 = PosBuilder.Add(Q.P[3]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(0.f, Q.W));  ColorBuilder.Add(Q.Col);
        // 2026-12-27 修正：UE 的正面是「一般叉積 (b-a)×(c-a) 與法線反向」（引擎 KismetProceduralMeshLibrary::GenerateBoxMesh 的 +Z 面：
    // v0=(-X,+Y,+Z) v1=(+X,+Y,+Z) v3=(-X,-Y,+Z)，叉積 = -Z，法線 = +Z）。先前的繞向讓叉積與法線同向，六個方向全是背面，
    // 單面材質下朝向相機的面全被剔除（頂面不顯示、只看到遠側內面）。預設改為引擎正確繞向；-OldWinding 可退回舊繞向做對照。
    if ((Q.Facing == 1) == bOldWinding)
        {
            TriBuilder.Add(TIndex3<uint32>(V0, V1, V2));
            TriBuilder.Add(TIndex3<uint32>(V0, V2, V3));
        }
        else
        {
            TriBuilder.Add(TIndex3<uint32>(V0, V2, V1));
            TriBuilder.Add(TIndex3<uint32>(V0, V3, V2));
        }
        PolyGroupBuilder.Add(Q.Mat);
        PolyGroupBuilder.Add(Q.Mat);
    }
    if (Step == 1)
        SC_DIAG(Mesher, Detail, TEXT("MC(%d,%d,%d) Filter=%d Triangles=%d Vertices=%d"),
            MegaChunkCoord.X, MegaChunkCoord.Y, MegaChunkCoord.Z,
            static_cast<int32>(Filter), TriBuilder.Num(), PosBuilder.Num());

    if (OutStats) *OutStats = LocalStats;
    return MoveTemp(StreamSet);
}
