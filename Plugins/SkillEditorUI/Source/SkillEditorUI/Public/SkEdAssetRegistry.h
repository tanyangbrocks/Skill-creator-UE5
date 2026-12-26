// 技能面板的素材登記表（專案通用的「素材參照系統」做法，見 docs/plan-asset-registry.md）：
// C++ 只用名稱（圖示 key、底圖名）查表，路徑與貼圖對應放在 DataAsset，可以在資料裡替換，不必改程式。
// 這張表只依賴引擎（不依賴遊戲模組），所以面板外掛維持獨立；結構與遊戲的 UTileMaterialRegistry 同一套思路。
// 資產位置：/Game/SkEdAssets/DA_SkEdAssetRegistry，由 scripts/make_skedit_registry.py 建立並填滿（可重複執行）。
// 表裡找不到時，呼叫端會退回舊的慣例路徑（/Game/SkEdIcons、/Game/SkEdUiBases），所以表還沒建好也不會壞。
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/Texture2D.h"
#include "SkEdAssetRegistry.generated.h"

UCLASS(BlueprintType)
class SKILLEDITORUI_API USkEdAssetRegistry : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 圖示 key（同網頁原型的 ICON 表，如 act_area:fan）→ 貼圖 */
	UPROPERTY(EditAnywhere, Category = "SkillEditorUI")
	TMap<FName, TSoftObjectPtr<UTexture2D>> Icons;

	/** 元件底圖名（UIB_Tile…）→ 貼圖 */
	UPROPERTY(EditAnywhere, Category = "SkillEditorUI")
	TMap<FName, TSoftObjectPtr<UTexture2D>> UiBases;

	/** 載入（並快取）預設登記表；沒有就回傳 nullptr */
	static const USkEdAssetRegistry* Get();

	/** 查表並載入貼圖；表裡沒有或貼圖載不到回傳 nullptr */
	UTexture2D* ResolveIcon(FName Key) const;
	UTexture2D* ResolveUiBase(FName Name) const;

	static const TCHAR* DefaultPath() { return TEXT("/Game/SkEdAssets/DA_SkEdAssetRegistry.DA_SkEdAssetRegistry"); }
};
