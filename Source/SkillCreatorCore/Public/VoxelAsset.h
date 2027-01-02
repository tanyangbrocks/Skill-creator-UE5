#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MaterialType.h"
#include "VoxelAsset.generated.h"

// 最小儲存單元：.vox 一個體素轉換後的結果（plan-voxelization.md §6-1）
USTRUCT(BlueprintType)
struct SKILLCREATORCORE_API FVoxelCell
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) int16         X        = 0;
    UPROPERTY(EditAnywhere) int16         Y        = 0;
    UPROPERTY(EditAnywhere) int16         Z        = 0;
    UPROPERTY(EditAnywhere) EMaterialType Material = EMaterialType::Air;
};

// 體素資產（可選 DataAsset 快取；正式流程直接 runtime 讀 .vox 檔案，不需 Editor 手動建立）
// 僅在需要 Editor 預覽或預烘焙時使用
UCLASS(BlueprintType)
class SKILLCREATORCORE_API UVoxelAsset : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere)
    TArray<FVoxelCell> Cells;

    UPROPERTY(EditAnywhere)
    FIntVector BoundsMin;

    UPROPERTY(EditAnywhere)
    FIntVector BoundsMax;

    UPROPERTY(EditAnywhere)
    TSoftObjectPtr<UStaticMesh> SourceMesh;
};

// 體素資產登記表（2027-01-03）：FName Id → UVoxelAsset。執行期只用 Id 查表，不寫字串路徑
// （plan-asset-registry.md）。登記表資產由 scripts/import_voxel_assets.py 產生，
// 位置 /Game/Data/DA_VoxelAssetRegistry；沒有這個資產時 Find 回傳 nullptr。
UCLASS(BlueprintType)
class SKILLCREATORCORE_API UVoxelAssetRegistry : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Voxelization")
    TMap<FName, TSoftObjectPtr<UVoxelAsset>> Assets;

    // 依 Id 取得體素資產（同步載入；毀壞瞬間允許同步）。找不到回傳 nullptr。
    static UVoxelAsset* Find(FName Id);
};
