// 天體貼圖登記表（2027-01-02；docs/plan-天體素材接線.md §三）：Id → 貼圖的查表，依 plan-asset-registry 不在程式裡寫路徑。
// Id 規則：Sun.<太陽Id去掉sun_>、Sun.<..>.Glow；Con.<神明Id>、.Projection、.Stars；Moon.<相名>、Moon.Ornaments、Moon.DarkSample。
// 由 scripts/make_celestial_registry.py 填寫（資產 /Game/Data/DA_CelestialTextures）。
#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UCelestialTextureRegistry.generated.h"

class UTexture2D;
class UMaterialInterface;

UCLASS(BlueprintType)
class SKILLCREATORRUNTIME_API UCelestialTextureRegistry : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category = "Celestial") TMap<FName, TSoftObjectPtr<UTexture2D>> Textures;
    // 天體面片共用的材質（參數：Tex 貼圖、Tint 顏色、Opacity 不透明度）
    UPROPERTY(EditAnywhere, Category = "Celestial") TSoftObjectPtr<UMaterialInterface> BillboardMaterial;

    static const UCelestialTextureRegistry* Get();
    UTexture2D* Resolve(FName Id) const;
    static FString DefaultPath() { return TEXT("/Game/Data/DA_CelestialTextures.DA_CelestialTextures"); }
};
