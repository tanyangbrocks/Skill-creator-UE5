#include "WorldSaveData.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "WorldScale.h"
#include "DiagLog.h"

FString FWorldSaveData::GetChunkPath(const FString& InWorldDir, int32 cx, int32 cy, int32 cz)
{
    return FString::Printf(TEXT("%s/chunks/%d_%d_%d.bin"), *InWorldDir, cx, cy, cz);
}

bool FWorldSaveData::SaveMeta(const FString& Path) const
{
    FString Content = FString::Printf(
        TEXT("Id=%s\nName=%s\nSeed=%d\nWorldDir=%s\n"
             "SpawnX=%d\nSpawnY=%d\nSpawnZ=%d\nFirstEnter=%d\nLastPlayed=%s\nElapsedTicks=%lld\nGrain=%d\n"),
        *Id, *Name, Seed, *WorldDir,
        PlayerSpawn.X, PlayerSpawn.Y, PlayerSpawn.Z,
        bIsFirstEnter ? 1 : 0,
        *LastPlayed.ToIso8601(), ElapsedTicks, WorldScale::GrainCurrent);
    return FFileHelper::SaveStringToFile(Content, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool FWorldSaveData::LoadMeta(const FString& Path, FWorldSaveData& Out)
{
    FString Content;
    if (!FFileHelper::LoadFileToString(Content, *Path)) { SC_DECISION_CHANGE(VoxelExit, "FWorldSaveData::LoadMeta", false, "FFileHelper_LoadFileToString_Content_Path", TEXT("")); return false; }

    Out.Grain = 16;  // 舊存檔沒有 Grain 欄位：當時唯一的 Grain 就是 16
    TArray<FString> Lines;
    Content.ParseIntoArrayLines(Lines);
    for (const FString& Line : Lines)
    {
        FString Key, Val;
        if (!Line.Split(TEXT("="), &Key, &Val)) { SC_EXIT(VoxelExit, "FWorldSaveData::LoadMeta", "Line_Split_TEXT_Key_Val"); continue; }
        if      (Key == TEXT("Id"))          Out.Id            = Val;
        else if (Key == TEXT("Name"))        Out.Name          = Val;
        else if (Key == TEXT("Seed"))        Out.Seed          = FCString::Atoi(*Val);
        else if (Key == TEXT("WorldDir"))    Out.WorldDir      = Val;
        else if (Key == TEXT("SpawnX"))      Out.PlayerSpawn.X = FCString::Atoi(*Val);
        else if (Key == TEXT("SpawnY"))      Out.PlayerSpawn.Y = FCString::Atoi(*Val);
        else if (Key == TEXT("SpawnZ"))      Out.PlayerSpawn.Z = FCString::Atoi(*Val);
        else if (Key == TEXT("FirstEnter"))  Out.bIsFirstEnter = FCString::Atoi(*Val) != 0;
        else if (Key == TEXT("LastPlayed"))   FDateTime::ParseIso8601(*Val, Out.LastPlayed);
        else if (Key == TEXT("ElapsedTicks")) Out.ElapsedTicks = FCString::Atoi64(*Val);
        else if (Key == TEXT("Grain"))        Out.Grain        = FCString::Atoi(*Val);
    }
    if (Out.Grain != WorldScale::GrainCurrent)
    {
        // tile 座標與 Grain 綁定：出生點（tile 座標）作廢，chunk 檔（Ver 3 檔頭有 Grain）讀檔時會被拒絕並重生成
        SC_DIAG(WorldSave, Warn, TEXT("%s 的 Grain=%d 與目前 Grain=%d 不同，重設出生點，chunk 重新生成"),
            *Path, Out.Grain, WorldScale::GrainCurrent);
        Out.PlayerSpawn   = FIntVector(0, 0, 0);
        Out.bIsFirstEnter = true;
        Out.Grain         = WorldScale::GrainCurrent;
    }
    return true;
}
