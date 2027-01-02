#include "UGameAssetRegistry.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UObjectGlobals.h"
#include "DiagLog.h"

const UGameAssetRegistry* UGameAssetRegistry::Get()
{
    static TWeakObjectPtr<UGameAssetRegistry> Cached;
    static bool bTried = false;
    if (!Cached.IsValid() && !bTried)
    {
        bTried = true;   // 找不到就別每次都再找一次
        UGameAssetRegistry* Loaded = LoadObject<UGameAssetRegistry>(nullptr, DefaultPath());
        if (Loaded)
        {
            Loaded->AddToRoot();
            Cached = Loaded;
        }
        else
        {
            SC_DIAG(GameAssetRegistry, Warn, TEXT("找不到 %s，改用慣例路徑（跑 scripts/make_game_asset_registry.py 建立）"), DefaultPath());
        }
    }
    return Cached.Get();
}

namespace
{
    template <typename T>
    T* ResolveSoft(const TMap<FName, TSoftObjectPtr<T>>& Map, FName Key)
    {
        const TSoftObjectPtr<T>* P = Map.Find(Key);
        return P ? P->LoadSynchronous() : nullptr;
    }
}

UStaticMesh*   UGameAssetRegistry::ResolveItemMesh(FName ItemName) const { return ResolveSoft(ItemMeshes, ItemName); }
UTexture2D*    UGameAssetRegistry::ResolveItemIcon(FName ItemName) const { return ResolveSoft(ItemIcons, ItemName); }
UTexture2D*    UGameAssetRegistry::ResolveStatusIcon(FName StatusId) const { return ResolveSoft(StatusIcons, StatusId); }
UTexture2D*    UGameAssetRegistry::ResolveUiTexture(FName Key) const { return ResolveSoft(UiTextures, Key); }
UMaterialInterface* UGameAssetRegistry::ResolveUiMaterial(FName Key) const { return ResolveSoft(UiMaterials, Key); }
USkeletalMesh* UGameAssetRegistry::ResolvePlayerMesh() const { return PlayerMesh.LoadSynchronous(); }
UAnimSequence* UGameAssetRegistry::ResolvePlayerAnim(FName Key) const { return ResolveSoft(PlayerAnims, Key); }
