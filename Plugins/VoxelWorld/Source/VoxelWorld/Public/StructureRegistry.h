#pragma once
#include "CoreMinimal.h"
#include "StructureDef.h"

// 結構定義登錄表（靜態資料表，比照 FBiomeRegistry）。第一版資料來自 docs/設定-生物群系與地形.md §10-3、10-4、10-5；
// 數字全是【我補的，待確認】，世界觀調整時只改這張表。
class VOXELWORLD_API FStructureRegistry
{
public:
    static const TArray<FStructureDef>& GetAll();      // 依 Priority 由小到大排序
    static const FStructureDef* Find(FName Id);
    // 供測試：建立預設定義表（可被修改後交給 FStructurePlanner）
    static TArray<FStructureDef> BuildDefaultDefs();
};
