#include "Chunk3D.h"
#include "DiagLog.h"
#include "HAL/PlatformStackWalk.h"

namespace
{
    // 只在 DirtySource 頻道開到 Trace 時才會呼叫：取呼叫堆疊的前幾層函式名，查「是誰把這個區塊標成要重建網格」
    FString DirtyCallers()
    {
        uint64 Pcs[16];
        const uint32 N = FPlatformStackWalk::CaptureStackBackTrace(Pcs, 16);
        FString Out;
        for (uint32 i = 2; i < N && i < 12; ++i)
        {
            FProgramCounterSymbolInfo Info;
            FPlatformStackWalk::ProgramCounterToSymbolInfo(Pcs[i], Info);
            Out += FString::Printf(TEXT("%hs<"), Info.FunctionName);
        }
        return Out;
    }
}

FChunk3D::FChunk3D(FIntVector InCoord)
    : ChunkCoord(InCoord)
{
    FMemory::Memzero(Cells,   sizeof(Cells));
    FMemory::Memzero(Updated, sizeof(Updated));
}

void FChunk3D::MarkDirty(int32 lx, int32 ly, int32 lz)
{
    bDirty            = true;
    bMeshNeedsRebuild = true;
    bNeedsSave        = true;
    SC_DIAG_EVERY(DirtySource, Trace, 0.25, TEXT("MarkDirty 區塊=(%d,%d,%d) 格=(%d,%d,%d) 來源=%s"), ChunkCoord.X, ChunkCoord.Y, ChunkCoord.Z, lx, ly, lz, *DirtyCallers());
    DirtyMin[0] = FMath::Min(DirtyMin[0], lx);
    DirtyMin[1] = FMath::Min(DirtyMin[1], ly);
    DirtyMin[2] = FMath::Min(DirtyMin[2], lz);
    DirtyMax[0] = FMath::Max(DirtyMax[0], lx);
    DirtyMax[1] = FMath::Max(DirtyMax[1], ly);
    DirtyMax[2] = FMath::Max(DirtyMax[2], lz);
}

void FChunk3D::FlagMeshRebuild()
{
    bMeshNeedsRebuild = true;
    SC_DIAG_EVERY(DirtySource, Trace, 0.25, TEXT("FlagMeshRebuild 區塊=(%d,%d,%d) 來源=%s"), ChunkCoord.X, ChunkCoord.Y, ChunkCoord.Z, *DirtyCallers());
}

void FChunk3D::ClearDirty()
{
    bDirty      = false;
    DirtyMin[0] = DirtyMin[1] = DirtyMin[2] = Size;
    DirtyMax[0] = DirtyMax[1] = DirtyMax[2] = -1;
}

void FChunk3D::ClearUpdated()
{
    FMemory::Memzero(Updated, sizeof(Updated));
}
