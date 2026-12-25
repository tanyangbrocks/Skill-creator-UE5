#pragma once
#include "CoreMinimal.h"

// 世界存檔元資料（純文字 key=value 格式）
// 注意：chunk 二進制存檔由 FTileWorld3D::SaveChunk/TryLoadChunk 管理
struct VOXELWORLD_API FWorldSaveData
{
    FString    Id;
    FString    Name;
    int32      Seed          = 12345;
    FString    WorldDir;
    FIntVector PlayerSpawn   = FIntVector(0, 0, 0);
    bool       bIsFirstEnter  = true;
    FDateTime  LastPlayed;
    int64      ElapsedTicks   = 0;
    // 存檔當時的 Grain（一遊戲單位的單邊 tile 數）。舊存檔沒有此欄位，讀檔時視為 16（當時唯一的值）。
    // 與目前 WorldScale::GrainCurrent 不同 → tile 座標對應的實際位置不同，LoadMeta 會重設出生點。
    int32      Grain          = 0;

    // chunks/{cx}_{cy}_{cz}.bin 路徑計算
    static FString GetChunkPath(const FString& InWorldDir, int32 cx, int32 cy, int32 cz);

    bool        SaveMeta(const FString& Path) const;
    static bool LoadMeta(const FString& Path, FWorldSaveData& Out);
};
