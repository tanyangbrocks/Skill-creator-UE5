#include "VoxelAsset.h"

UVoxelAsset* UVoxelAssetRegistry::Find(FName Id)
{
    static TWeakObjectPtr<UVoxelAssetRegistry> Cached;
    if (!Cached.IsValid())
        Cached = LoadObject<UVoxelAssetRegistry>(nullptr, TEXT("/Game/Data/DA_VoxelAssetRegistry.DA_VoxelAssetRegistry"));
    if (!Cached.IsValid() || Id.IsNone()) return nullptr;
    const TSoftObjectPtr<UVoxelAsset>* P = Cached->Assets.Find(Id);
    return P ? P->LoadSynchronous() : nullptr;
}
