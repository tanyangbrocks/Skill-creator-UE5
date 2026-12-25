#pragma once
#include "CoreMinimal.h"
#include "RealtimeMeshSimple.h"

class FTileWorld3D;

// P-18: controls which PlatformType tiles are included in the stream set.
// SolidOnly (default): PlatformType=0 tiles → visual + collision mesh
// PassthroughOnly:     PlatformType=1 tiles → visual-only mesh (RMCPassthroughComp 無碰撞)
enum class EGreedyMeshFilter : uint8 { SolidOnly = 0, PassthroughOnly = 1 };

// Pure-C++ greedy mesh builder.
// Scans the 64³ tile region (= one Mega-Chunk) and merges same-material faces
// into the fewest quads. All tile reads go through FTileWorld3D::GetTile()
// which returns Air for unloaded chunks — safe for both interior and boundary faces.
// 建網格需要的資料快照（周圍各多 1 格供鄰格遮擋判斷）。在主執行緒用 Capture() 取得，
// 之後 BuildFromInput() 只讀這份資料，可丟到背景執行緒。
// 建網格的完整性統計（診斷）：Exposed＝資料裡外露的面格數，QuadCells＝合併後方塊實際覆蓋的格數，兩者應相等
struct FGreedyMeshStats
{
    int32 Exposed = 0;
    int32 QuadCells = 0;
    int32 Quads = 0;
};

struct FGreedyMeshInput
{
    int32         MissingOwnChunks = 0;   // 這個 Mega-Chunk 自己的 chunk 有幾個還沒載入（建網格當下）
    int32         MissingNbrChunks = 0;   // 周圍一圈鄰居 chunk 有幾個還沒載入
    FIntVector    MegaChunkCoord = FIntVector::ZeroValue;
    int32         WorldHeight    = 0;
    TArray<uint8> Mat;
    TArray<uint8> Variant;
};

class VOXELWORLD_API FGreedyMesher
{
public:
    // MegaChunkCoord in mega-chunk space.
    // World tile range = [Coord * 64, (Coord+1) * 64) per axis.
    // Returns a FRealtimeMeshStreamSet with Position / Tangents / TexCoords /
    // Color (R=MaterialID) / Triangles / PolyGroups(每面 = MaterialID) streams.
    // Empty StreamSet if the whole region has no tiles matching the filter.
    static RealtimeMesh::FRealtimeMeshStreamSet Build(
        const FTileWorld3D& World,
        FIntVector          MegaChunkCoord,
        EGreedyMeshFilter   Filter = EGreedyMeshFilter::SolidOnly);

    // 主執行緒：複製周圍 tile 到連續陣列（約數毫秒）
    static FGreedyMeshInput Capture(const FTileWorld3D& World, FIntVector MegaChunkCoord);
    // 任意執行緒：只讀快照
    static RealtimeMesh::FRealtimeMeshStreamSet BuildFromInput(const FGreedyMeshInput& In, EGreedyMeshFilter Filter, FGreedyMeshStats* OutStats = nullptr);
};
