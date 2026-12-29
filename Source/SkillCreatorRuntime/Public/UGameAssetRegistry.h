#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UGameAssetRegistry.generated.h"

class UStaticMesh;
class USkeletalMesh;
class UAnimSequence;
class UTexture2D;
class UMaterialInterface;

// 遊戲本體的素材登記表（docs/plan-asset-registry.md AR-E）：物品模型、物品圖示、異常狀態圖示、玩家角色骨架與動畫。
// C++ 只用名稱（EItemId 的列舉名、狀態 Id、動畫代號）查表，不在邏輯裡組路徑字串；對應關係放在這張 DataAsset，用 TSoftObjectPtr 載入。
// 資產：/Game/Data/DA_GameAssetRegistry（/Game/Data 已在 AlwaysCook），由 scripts/make_game_asset_registry.py 掃資料夾建立並填滿，可重複執行，不必手動填表。
// 表裡查不到時，呼叫端會退回舊的慣例路徑做法，所以表還沒建好也不會壞（之後確認穩定再移除舊路徑）。
UCLASS(BlueprintType)
class SKILLCREATORRUNTIME_API UGameAssetRegistry : public UDataAsset
{
    GENERATED_BODY()
public:
    /** key＝EItemId 的列舉名（如 ToolBasicAxe） */
    UPROPERTY(EditAnywhere, Category = "Items") TMap<FName, TSoftObjectPtr<UStaticMesh>> ItemMeshes;
    UPROPERTY(EditAnywhere, Category = "Items") TMap<FName, TSoftObjectPtr<UTexture2D>>  ItemIcons;
    /** key＝異常狀態 Id（如 OnFire） */
    UPROPERTY(EditAnywhere, Category = "Status") TMap<FName, TSoftObjectPtr<UTexture2D>> StatusIcons;
    UPROPERTY(EditAnywhere, Category = "Player") TSoftObjectPtr<USkeletalMesh> PlayerMesh;
    /** 介面貼圖：key＝資產名（如 A_corner_left_1_v1、B_survival_frame_v1），由 make_game_asset_registry.py 掃 /Game/UI/StyleA／StyleB/Parts 填入 */
    UPROPERTY(EditAnywhere, Category = "UI") TMap<FName, TSoftObjectPtr<UTexture2D>> UiTextures;
    /** 介面動態材質：key＝資產名（如 M_UI_HpBlood），掃 /Game/VFX 的 M_UI_* */
    UPROPERTY(EditAnywhere, Category = "UI") TMap<FName, TSoftObjectPtr<UMaterialInterface>> UiMaterials;
    /** key＝Walk／Run／FastRun／Punch */
    UPROPERTY(EditAnywhere, Category = "Player") TMap<FName, TSoftObjectPtr<UAnimSequence>> PlayerAnims;

    /** 載入（並快取）預設登記表；資產還沒建立回傳 nullptr */
    static const UGameAssetRegistry* Get();

    // 查表並載入（LoadSynchronous）；表裡沒有或載不到回傳 nullptr
    UStaticMesh*   ResolveItemMesh(FName ItemName) const;
    UTexture2D*    ResolveItemIcon(FName ItemName) const;
    UTexture2D*    ResolveStatusIcon(FName StatusId) const;
    UTexture2D*    ResolveUiTexture(FName Key) const;
    UMaterialInterface* ResolveUiMaterial(FName Key) const;
    USkeletalMesh* ResolvePlayerMesh() const;
    UAnimSequence* ResolvePlayerAnim(FName Key) const;

    static const TCHAR* DefaultPath() { return TEXT("/Game/Data/DA_GameAssetRegistry.DA_GameAssetRegistry"); }
};
