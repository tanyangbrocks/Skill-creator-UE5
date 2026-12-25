#include "GreedyMesher.h"
#include "TileWorld3D.h"
#include "MaterialType.h"
#include "MaterialRegistry.h"
#include "WorldScale.h"
#include "RealtimeMeshSimple.h"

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

FGreedyMeshInput FGreedyMesher::Capture(const FTileWorld3D& World, FIntVector MegaChunkCoord)
{
    constexpr int32 MegaSize = WorldScale::MegaChunkMult * WorldScale::ChunkSize;
    const FIntVector MinTile = MegaChunkCoord * MegaSize;
    constexpr int32 Pad = MegaSize + 2;   // local 索引 -1..MegaSize 映射到 0..Pad-1
    FGreedyMeshInput In;
    In.MegaChunkCoord = MegaChunkCoord;
    In.WorldHeight    = World.Height;
    {
        const FIntVector MinChunk = MegaChunkCoord * WorldScale::MegaChunkMult;
        for (int32 cx = -1; cx <= WorldScale::MegaChunkMult; ++cx)
        for (int32 cy = -1; cy <= WorldScale::MegaChunkMult; ++cy)
        for (int32 cz = -1; cz <= WorldScale::MegaChunkMult; ++cz)
        {
            const bool bOwn = cx >= 0 && cx < WorldScale::MegaChunkMult && cy >= 0 && cy < WorldScale::MegaChunkMult && cz >= 0 && cz < WorldScale::MegaChunkMult;
            const FIntVector CC = MinChunk + FIntVector(cx, cy, cz);
            if (CC.Y < 0 || CC.Y * WorldScale::ChunkSize >= World.Height) continue;   // 世界上下界外不算缺
            if (!World.GetChunkAt(CC)) { if (bOwn) ++In.MissingOwnChunks; else ++In.MissingNbrChunks; }
        }
    }
    In.Mat.SetNumUninitialized(Pad * Pad * Pad);
    In.Variant.SetNumUninitialized(Pad * Pad * Pad);
    for (int32 lx = -1; lx <= MegaSize; ++lx)
    for (int32 ly = -1; ly <= MegaSize; ++ly)
    for (int32 lz = -1; lz <= MegaSize; ++lz)
    {
        const FTileCell C = World.GetCell(MinTile.X + lx, MinTile.Y + ly, MinTile.Z + lz);
        const int32 Idx = ((lx + 1) * Pad + (ly + 1)) * Pad + (lz + 1);
        In.Mat[Idx]     = C.MaterialID;
        In.Variant[Idx] = C.Variant;
    }
    return In;
}

FRealtimeMeshStreamSet FGreedyMesher::Build(const FTileWorld3D& World, FIntVector MegaChunkCoord, EGreedyMeshFilter Filter)
{
    return BuildFromInput(Capture(World, MegaChunkCoord), Filter);
}

// 2026-12-25：只讀 Input 的連續陣列，不碰 FTileWorld3D，可在背景執行緒執行
FRealtimeMeshStreamSet FGreedyMesher::BuildFromInput(const FGreedyMeshInput& In, EGreedyMeshFilter Filter, FGreedyMeshStats* OutStats)
{
    FGreedyMeshStats LocalStats;
    const FIntVector MegaChunkCoord = In.MegaChunkCoord;
    constexpr int32 MegaSize = WorldScale::MegaChunkMult * WorldScale::ChunkSize; // 64
    const float     S        = WorldScale::TileSizeCm;                             // cm per tile
    const FIntVector MinTile  = MegaChunkCoord * MegaSize;

    // voxel(X,Y,Z) → UE5(X,Z,-Y)
    // voxel Y=0 是天頂（向下增大），UE5 Z 向上，需反向並加 WorldHeight 偏移
    auto VoxToUE5Local = [](FVector3f V) -> FVector3f {
        return FVector3f(V.X, V.Z, -V.Y);
    };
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

    // ── Stream setup ─────────────────────────────────────────────────────────
    FRealtimeMeshStreamSet StreamSet;

    TRealtimeMeshStreamBuilder<FVector3f>
        PosBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Position,
                                       GetRealtimeMeshBufferLayout<FVector3f>()));

    TRealtimeMeshStreamBuilder<FRealtimeMeshTangentsHighPrecision,
                               FRealtimeMeshTangentsNormalPrecision>
        TangentBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Tangents,
                                           GetRealtimeMeshBufferLayout<FRealtimeMeshTangentsNormalPrecision>()));

    TRealtimeMeshStreamBuilder<FVector2f, FVector2DHalf>
        UVBuilder(StreamSet.AddStream(FRealtimeMeshStreams::TexCoords,
                                      GetRealtimeMeshBufferLayout<FVector2DHalf>()));

    TRealtimeMeshStreamBuilder<FColor>
        ColorBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Color,
                                         GetRealtimeMeshBufferLayout<FColor>()));

    // 32 位元索引：渲染網格加大到 48³ 後頂點數可超過 65535，16 位元會被截斷成錯的索引（log 有 clamped 警告）
    TRealtimeMeshStreamBuilder<TIndex3<uint32>>
        TriBuilder(StreamSet.AddStream(FRealtimeMeshStreams::Triangles,
                                       GetRealtimeMeshBufferLayout<TIndex3<uint32>>()));

    TRealtimeMeshStreamBuilder<uint32, uint16>
        PolyGroupBuilder(StreamSet.AddStream(FRealtimeMeshStreams::PolyGroups,
                                             GetRealtimeMeshBufferLayout<uint16>()));

    // ── Mask buffer (reused for every slice) ─────────────────────────────────
    TArray<uint8> Mask;
    Mask.SetNumUninitialized(MegaSize * MegaSize);

    // H-4：每格 Variant（色差）。Greedy 合併只比對 MaterialID，同一個合併後的 quad
    // 仍只能呈現「一個」Variant 值（取該 quad 起點格），無法做到逐格獨立色差——
    // 這是 Mega-Chunk greedy meshing 為了大世界效能合併同材質面的必然取捨。
    TArray<uint8> VariantMask;
    VariantMask.SetNumUninitialized(MegaSize * MegaSize);

    // ── 預載整個 mega-chunk（含 ±1 邊界）到平面陣列 ───────────────────────────
    // 原本下方 6 方向掃描每格都呼叫 World.GetCell()/GetTile()（各含 WorldToChunk 整數
    // 除法 + Chunks.Find() TMap 雜湊查詢），單次 Build 共 6×64×64×64×2 ≈ 3.1M 次查詢，
    // 而 sand CA 每幀都讓玩家周遭 mega-chunk 變髒 → 每幀重建 → 實測卡在 ~5 FPS。
    // 改為先一次性把 (MegaSize+2)³ = 66³ ≈ 287K 格載入連續陣列（TMap 查詢少 ~11×），
    // 之後掃描純陣列索引、零 TMap 查詢。邊界 ±1 供鄰格遮擋判斷；未載入 chunk 的
    // GetCell 回傳 Air(MaterialID=0) 同樣存進 cache，與原本逐格查詢輸出完全一致。
    constexpr int32 Pad = MegaSize + 2;
    const TArray<uint8>& CacheMat     = In.Mat;
    const TArray<uint8>& CacheVariant = In.Variant;

    // ── 6 face directions ────────────────────────────────────────────────────
    // d  = slice axis  (0=X, 1=Y, 2=Z)
    // u  = first perpendicular axis  (d+1)%3
    // v  = second perpendicular axis (d+2)%3
    // facing: +1 → positive-d face, -1 → negative-d face
    for (int32 d = 0; d < 3; ++d)
    {
        const int32 u = (d + 1) % 3;
        const int32 v = (d + 2) % 3;

        for (int32 facing = -1; facing <= 1; facing += 2)
        {
            for (int32 s = 0; s < MegaSize; ++s)
            {
                // ── Build visibility mask for this slice ──────────────────
                for (int32 i = 0; i < MegaSize; ++i)
                {
                    for (int32 j = 0; j < MegaSize; ++j)
                    {
                        // Self tile in mega-chunk local coords
                        FIntVector Self(0, 0, 0);
                        Self[d] = s; Self[u] = i; Self[v] = j;

                        // Neighbour tile (one step in the facing direction)
                        FIntVector Nbr = Self;
                        Nbr[d] += facing;

                        // 讀預載快取（取代每格 World.GetCell/GetTile 的 TMap 雜湊查詢）。
                        // Self 各分量 ∈ [0,MegaSize-1]，Nbr[d] 因 facing 可達 -1 或 MegaSize，
                        // 都落在 padded cache 的 -1..MegaSize 範圍內。
                        const int32 SelfIdx = ((Self.X + 1) * Pad + (Self.Y + 1)) * Pad + (Self.Z + 1);
                        const uint8 SelfMat = CacheMat[SelfIdx];

                        // Neighbour may cross the mega-chunk boundary; cache 的 ±1 邊界已涵蓋，
                        // 未載入 chunk 在預載時即存成 Air(0) — 與原 GetTile 行為一致。
                        const uint8 NbrMat = CacheMat[((Nbr.X + 1) * Pad + (Nbr.Y + 1)) * Pad + (Nbr.Z + 1)];

                        // P-18: filter by PlatformType
                        bool bSelfVisible = IsOpaque(SelfMat) && !IsOpaque(NbrMat);
                        if (bSelfVisible && SelfMat != 0)
                        {
                            const uint8 PT = FMaterialRegistry::Get(
                                static_cast<EMaterialType>(SelfMat)).PlatformType;
                            if (Filter == EGreedyMeshFilter::SolidOnly       && PT != 0) bSelfVisible = false;
                            if (Filter == EGreedyMeshFilter::PassthroughOnly && PT != 1) bSelfVisible = false;
                        }
                        if (bSelfVisible && SelfMat != 0) ++LocalStats.Exposed;
                        Mask[i * MegaSize + j] = bSelfVisible ? SelfMat : 0;
                        VariantMask[i * MegaSize + j] = CacheVariant[SelfIdx];
                    }
                }

                // ── Greedy merge ──────────────────────────────────────────
                for (int32 i = 0; i < MegaSize; ++i)
                {
                    int32 j = 0;
                    while (j < MegaSize)
                    {
                        const uint8 Mat = Mask[i * MegaSize + j];
                        if (Mat == 0) { ++j; continue; }

                        // Extend width (v direction, j)
                        int32 w = 1;
                        while (j + w < MegaSize && Mask[i * MegaSize + j + w] == Mat)
                            ++w;

                        // Extend height (u direction, i)
                        int32 h = 1;
                        while (i + h < MegaSize)
                        {
                            bool bOk = true;
                            for (int32 k = 0; k < w; ++k)
                                if (Mask[(i + h) * MegaSize + j + k] != Mat)
                                    { bOk = false; break; }
                            if (!bOk) break;
                            ++h;
                        }

                        // ── Emit quad ─────────────────────────────────────
                        // Face plane position along d (in cm from mega-chunk origin)
                        const float face_d = static_cast<float>(facing == 1 ? s + 1 : s) * S;

                        FVector3f NormalVox(0.f, 0.f, 0.f); NormalVox[d] = static_cast<float>(facing);
                        FVector3f TangentVox(0.f, 0.f, 0.f); TangentVox[u] = 1.f;
                        const FVector3f Normal  = VoxToUE5Local(NormalVox);
                        const FVector3f Tangent = VoxToUE5Local(TangentVox);
                        const FRealtimeMeshTangentsHighPrecision Tang(Normal, Tangent);
                        // R = MaterialID；G = Variant（quad 起點格的色差值，H-4。
                        // Material 端要看到效果，需在對應材質的 Material Graph 讀
                        // VertexColor.G 做基色微調——這部分屬美術資產編輯，需手動）
                        const FColor Col(Mat, VariantMask[i * MegaSize + j], 0, 255);

                        // 4 corners: u ∈ [i, i+h], v ∈ [j, j+w]
                        auto MakePos = [&](float uc, float vc) -> FVector3f
                        {
                            FVector3f P(0.f, 0.f, 0.f);
                            P[d] = face_d;
                            P[u] = uc * S;
                            P[v] = vc * S;
                            return Origin + VoxToUE5Local(P);
                        };

                        // 先只記錄 quad，迴圈結束後依 Mat 排序再寫入：
                        // RMC 要求同一 PolyGroup 的三角形連續，否則該材質只畫第一段。
                        FPendingQuad& Q = PendingQuads.AddDefaulted_GetRef();
                        Q.P[0] = MakePos(    i,     j);
                        Q.P[1] = MakePos(i + h,     j);
                        Q.P[2] = MakePos(i + h, j + w);
                        Q.P[3] = MakePos(    i, j + w);
                        Q.Tang = Tang; Q.Col = Col;
                        Q.H = (float)h; Q.W = (float)w;
                        Q.Facing = facing; Q.Mat = Mat;

                        LocalStats.QuadCells += w * h; ++LocalStats.Quads;
                        // Clear consumed mask cells
                        for (int32 di = 0; di < h; ++di)
                            for (int32 dj = 0; dj < w; ++dj)
                                Mask[(i + di) * MegaSize + j + dj] = 0;

                        j += w;
                    }
                }
            }
        }
    }

    // 依 Mat 穩定排序後寫入，讓每個 PolyGroup 的三角形連續
    PendingQuads.StableSort([](const FPendingQuad& A, const FPendingQuad& B){ return A.Mat < B.Mat; });
    for (const FPendingQuad& Q : PendingQuads)
    {
        const int32 V0 = PosBuilder.Add(Q.P[0]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(0.f, 0.f));  ColorBuilder.Add(Q.Col);
        const int32 V1 = PosBuilder.Add(Q.P[1]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(Q.H, 0.f));  ColorBuilder.Add(Q.Col);
        const int32 V2 = PosBuilder.Add(Q.P[2]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(Q.H, Q.W));  ColorBuilder.Add(Q.Col);
        const int32 V3 = PosBuilder.Add(Q.P[3]); TangentBuilder.Add(Q.Tang); UVBuilder.Add(FVector2f(0.f, Q.W));  ColorBuilder.Add(Q.Col);
        if (Q.Facing == 1)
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
    UE_LOG(LogTemp, Log, TEXT("[Mesher] MC(%d,%d,%d) Filter=%d Triangles=%d Vertices=%d"),
        MegaChunkCoord.X, MegaChunkCoord.Y, MegaChunkCoord.Z,
        static_cast<int32>(Filter), TriBuilder.Num(), PosBuilder.Num());

    if (OutStats) *OutStats = LocalStats;
    return MoveTemp(StreamSet);
}
