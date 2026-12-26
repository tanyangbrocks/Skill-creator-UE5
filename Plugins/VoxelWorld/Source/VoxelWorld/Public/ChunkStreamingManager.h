#pragma once
#include "CoreMinimal.h"
#include "MapGenerator3D.h"
#include "Containers/Queue.h"

class FTileWorld3D;

// Wraps FMapGenerator3D and adds disk-load-first chunk streaming.
// On EnsureChunksAround: tries TileWorld::TryLoadChunk() before scheduling
// async terrain generation. On eviction: saves dirty chunks to disk.
class VOXELWORLD_API FChunkStreamingManager
{
public:
    FChunkStreamingManager() = default;

    // Must be called before Tick. WorldDir = absolute path to save folder.
    void Init(int32 WorldW, int32 WorldH, int32 WorldD, int32 Seed,
              const FString& InWorldDir);

    // Per-frame: apply pending async chunks, disk-load or generate nearby
    // chunks, run CA sim.
    // StreamRadiusH：水平串流半徑（chunk，圓形）。垂直方向一律載入整根（世界只有幾層 chunk 高）。
    // DeltaTime：CA 以固定頻率步進（TickCa），傳 0＝跑 1 步
    // MaxNewPerFrame：每幀最多新啟動幾個 chunk（讀檔或排生成），避免一次掃描卡頓。
    void Tick(FTileWorld3D& World, int32 CX, int32 CY, int32 CZ,
              int32 StreamRadiusH, int32 CARadius, float DeltaTime = 0.f, int32 MaxNewPerFrame = 64);

    // Save dirty chunks and evict far ones (saving on eviction).
    void SaveAndEvict(FTileWorld3D& World, int32 CX, int32 CY, int32 CZ,
                      int32 KeepRadius);

    const FString& GetWorldDir() const { return WorldDir; }

    // CreateWorld 出生點預生成需要直接驅動 MapGen（EnsureChunksAround/ApplyPendingChunks）
    FMapGenerator3D& GetMapGenerator() { return MapGen; }

private:
    FMapGenerator3D  MapGen;
    FString          WorldDir;
    TSet<FIntVector> DiskAttempted;   // chunks already tried from disk (hit or miss)
    int32            DebugLoadLogCount = 0;  // throttle diagnostic logs to first 30 hits
    int32            CATickCounter     = 0;  // CA simulation throttle counter

    // 串流掃描狀態：依距離排序的水平偏移表，游標逐幀推進（玩家換 chunk 時游標歸零重掃，已載入的很便宜）
    TArray<FIntPoint> ColumnOffsets;
    int32             OffsetsRadius = -1;
    FIntPoint         LastCenter    = FIntPoint(MIN_int32, MIN_int32);
    int32             ScanCursor    = 0;
    // 非同步讀檔：背景執行緒讀完丟進佇列，主執行緒每幀限量套用（原本主執行緒同步讀，一幀最多 64 個、每個約 5ms）
    struct FPendingLoad { FIntVector CC; bool bHit = false; TArray<uint8> Cells; };
    TSharedPtr<TQueue<FPendingLoad, EQueueMode::Mpsc>> LoadQueue = MakeShared<TQueue<FPendingLoad, EQueueMode::Mpsc>>();
    int32             InFlightLoads = 0;
    int32             WorldHChunks  = 0;   // 世界垂直 chunk 層數（Init 時由 WorldH 算出）
};
