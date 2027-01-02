#include "ChunkStreamingManager.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "Misc/Paths.h"
#include "Async/Async.h"
#include "Tasks/Task.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "DiagLog.h"

// ── 診斷：磁碟讀存耗時（[DiskDiag]，每 10 秒一行）──
static int32 GDiskTry = 0, GDiskHit = 0, GDiskMiss = 0, GEvictCalls = 0, GEvictChunks = 0; static double GDiskMsSum = 0, GDiskMsMax = 0, GEvictMsSum = 0, GEvictMsMax = 0, GDiskLogT = 0;
static void DiskDiagMaybeLog(int32 DiskAttemptedNum)
{
    const double Now = FPlatformTime::Seconds();
    if (GDiskLogT == 0.0) GDiskLogT = Now;
    if (Now - GDiskLogT < 10.0) { SC_DECISION_CHANGE(VoxelExit, "DiskDiagMaybeLog", false, "Now_GDiskLogT_10_0", TEXT("")); return; }
    SC_DIAG(DiskDiag, Info, TEXT("近10秒：嘗試讀檔 %d 次（命中 %d、沒檔 %d）耗時 合計%.1fms 單次最長%.2fms｜淘汰 %d 次、淘汰 chunk %d 個（含存檔）耗時 合計%.1fms 單次最長%.2fms｜已嘗試集合=%d"),
        GDiskTry, GDiskHit, GDiskMiss, GDiskMsSum, GDiskMsMax, GEvictCalls, GEvictChunks, GEvictMsSum, GEvictMsMax, DiskAttemptedNum);
    GDiskTry = GDiskHit = GDiskMiss = GEvictCalls = GEvictChunks = 0; GDiskMsSum = GDiskMsMax = GEvictMsSum = GEvictMsMax = 0; GDiskLogT = Now;
}

void FChunkStreamingManager::Init(int32 WorldW, int32 WorldH, int32 WorldD,
                                    int32 Seed, const FString& InWorldDir)
{
    WorldDir = InWorldDir;
    DiskAttempted.Empty();
    DebugLoadLogCount = 0;
    LoadQueue = MakeShared<TQueue<FPendingLoad, EQueueMode::Mpsc>>();   // 換世界：丟掉舊世界還在飛的讀檔結果
    InFlightLoads = 0;
    WorldHChunks  = FMath::Max(1, (WorldH + WorldScale::ChunkSize - 1) / WorldScale::ChunkSize);
    OffsetsRadius = -1;
    ScanCursor    = 0;
    LastCenter    = FIntPoint(MIN_int32, MIN_int32);
    MapGen.InitTerrainParams(WorldW, WorldH, WorldD, Seed);
    MapGen.SetStructureSaveDir(WorldDir);   // 結構占領／解放狀態（structures.txt）
    SC_DIAG(Streaming, Info, TEXT("Init: WorldDir=%s Seed=%d"), *WorldDir, Seed);

    // 2026-06-23：換世界（AVoxelWorldActor::ReinitializeForWorld）也會呼叫到這裡。
    // InitTerrainParams() 只重設地表水池佈局，沒有清 GeneratedChunks——這個 TSet 紀錄
    // 「哪些 chunk 座標已經生成過」，不會因為換了 seed 自動失效，玩家進新世界走到舊世界
    // 探索過的同一個相對座標時，IsChunkGenerated() 會誤判「已生成」，導致那個座標的地形
    // 永遠生不出來（一直是空氣，TileWorld 已經被清空但沒人觸發重新生成）。
    MapGen.ResetGenerationState();
}

void FChunkStreamingManager::Tick(FTileWorld3D& World, int32 CX, int32 CY, int32 CZ,
                                   int32 StreamRadiusH, int32 CARadius, float DeltaTime, int32 MaxNewPerFrame)
{
    // 1. Promote async-generated chunks into the world.
    //    視野拉大後同時有數萬個 chunk 要套用，預設每幀 4 個要排幾分鐘，提高到 24。
    { TRACE_CPUPROFILER_EVENT_SCOPE_STR("VWS_ApplyPending"); MapGen.ApplyPendingChunks(World, 24); }

    // 1b. 套用背景讀好的 chunk（讀檔命中＝複製進世界；沒檔／格式過期＝改排程序生成）。每幀限量，避免一次套太多。
    if (!WorldDir.IsEmpty())
    {
        TRACE_CPUPROFILER_EVENT_SCOPE_STR("VWS_ApplyLoads");
        FPendingLoad L; int32 N = 0; const double AT0 = FPlatformTime::Seconds();
        while (N < 48 && LoadQueue->Dequeue(L))
        {
            ++N; --InFlightLoads;
            ++GDiskTry; L.bHit ? ++GDiskHit : ++GDiskMiss;
            if (World.GetActiveChunks().Contains(L.CC)) { SC_EXIT(VoxelExit, "FChunkStreamingManager::Tick", "World_GetActiveChunks_Contains_L_CC"); continue; }
            if (L.bHit) World.ApplyLoadedChunk(L.CC.X, L.CC.Y, L.CC.Z, L.Cells);
            else MapGen.EnsureChunksAround(World, L.CC.X, L.CC.Y, L.CC.Z, 0, 1);
        }
        if (N > 0) { const double Ms = (FPlatformTime::Seconds() - AT0) * 1000.0; GDiskMsSum += Ms; GDiskMsMax = FMath::Max(GDiskMsMax, Ms); }
    }
    TRACE_CPUPROFILER_EVENT_SCOPE_STR("VWS_ScanColumns");
    // 2. 以玩家為中心的圓形水平範圍、整根垂直範圍：讀檔或排非同步生成。
    //    水平偏移表依距離排序，游標逐幀推進；每幀有「查表次數」與「新啟動 chunk 數」兩個上限，
    //    不會因一次掃描 (2R+1)²×層數 個格子而卡頓。玩家換 chunk 時游標歸零重掃（已載入的只是查 hash）。
    if (!WorldDir.IsEmpty())
    {
        if (OffsetsRadius != StreamRadiusH)
        {
            ColumnOffsets.Reset();
            for (int32 dx = -StreamRadiusH; dx <= StreamRadiusH; ++dx)
            for (int32 dz = -StreamRadiusH; dz <= StreamRadiusH; ++dz)
                if (dx * dx + dz * dz <= StreamRadiusH * StreamRadiusH)
                    ColumnOffsets.Add(FIntPoint(dx, dz));
            ColumnOffsets.Sort([](const FIntPoint& A, const FIntPoint& B)
            {
                return A.X * A.X + A.Y * A.Y < B.X * B.X + B.Y * B.Y;
            });
            OffsetsRadius = StreamRadiusH;
            ScanCursor    = 0;
        }
        if (LastCenter != FIntPoint(CX, CZ))
        {
            LastCenter = FIntPoint(CX, CZ);
            ScanCursor = 0;
        }

        const TMap<FIntVector, FChunk3D*>& Active = World.GetActiveChunks();
        constexpr int32 MaxLookups = 3000;
        int32 Lookups = 0, NewStarted = 0;
        while (ScanCursor < ColumnOffsets.Num() && Lookups < MaxLookups && NewStarted < MaxNewPerFrame)
        {
            const FIntPoint O = ColumnOffsets[ScanCursor];
            bool bColumnDone = true;
            for (int32 cy = 0; cy < WorldHChunks; ++cy)
            {
                const FIntVector CC(CX + O.X, cy, CZ + O.Y);
                ++Lookups;
                if (Active.Contains(CC) || DiskAttempted.Contains(CC)) { SC_EXIT(VoxelExit, "FChunkStreamingManager::Tick", "Active_Contains_CC_DiskAttempted_Contains_CC"); continue; }
                if (NewStarted >= MaxNewPerFrame) { SC_EXIT(VoxelExit, "FChunkStreamingManager::Tick", "NewStarted_MaxNewPerFrame"); bColumnDone = false; break; }

                if (InFlightLoads >= 384) { SC_EXIT(VoxelExit, "FChunkStreamingManager::Tick", "InFlightLoads_384"); bColumnDone = false; break; }
                DiskAttempted.Add(CC);
                ++NewStarted; ++InFlightLoads;
                {
                    TSharedPtr<TQueue<FPendingLoad, EQueueMode::Mpsc>> Q = LoadQueue;
                    const FString Dir = WorldDir;
                    UE::Tasks::Launch(UE_SOURCE_LOCATION, [Q, Dir, CC]()
                    {
                        TRACE_CPUPROFILER_EVENT_SCOPE_STR("VWS_BgReadChunk");
                        FPendingLoad L; L.CC = CC;
                        L.bHit = FTileWorld3D::ReadChunkFileCells(CC.X, CC.Y, CC.Z, Dir, L.Cells);
                        Q->Enqueue(MoveTemp(L));
                    });
                }
            }
            if (bColumnDone) ++ScanCursor; else break;
        }
    }
    else
    {
        // No save directory configured — just generate.
        MapGen.EnsureChunksAround(World, CX, CY, CZ, StreamRadiusH);
    }

    // 3. Run CA simulation.
    { TRACE_CPUPROFILER_EVENT_SCOPE_STR("VWS_TickCa"); World.TickCa(DeltaTime, CX, CY, CZ, CARadius); }
}

void FChunkStreamingManager::SaveAndEvict(FTileWorld3D& World,
                                           int32 CX, int32 CY, int32 CZ,
                                           int32 KeepRadius)
{
    // EvictFarChunks saves dirty chunks before removing them from memory.
    const double EV0 = FPlatformTime::Seconds();
    TArray<FIntVector> Evicted = World.EvictFarChunks(CX, CY, CZ, KeepRadius, WorldDir);
    { const double Ms = (FPlatformTime::Seconds() - EV0) * 1000.0; ++GEvictCalls; GEvictChunks += Evicted.Num(); GEvictMsSum += Ms; GEvictMsMax = FMath::Max(GEvictMsMax, Ms); DiskDiagMaybeLog(DiskAttempted.Num()); }

    // Forget disk-attempted status for evicted chunks so they can be
    // reloaded from disk next time they enter the streaming radius.
    for (const FIntVector& CC : Evicted)
        DiskAttempted.Remove(CC);

    // 清除 DiskAttempted 中超出 KeepRadius 的殭屍條目
    // （非同步生成從未完成的 chunk 永遠不在 Active，EvictFarChunks 不會處理它們）
    TArray<FIntVector> Stale;
    for (const FIntVector& CC : DiskAttempted)
        if (FMath::Abs(CC.X - CX) > KeepRadius ||
            FMath::Abs(CC.Y - CY) > KeepRadius ||
            FMath::Abs(CC.Z - CZ) > KeepRadius)
            Stale.Add(CC);
    for (const FIntVector& CC : Stale)
        DiskAttempted.Remove(CC);
}
