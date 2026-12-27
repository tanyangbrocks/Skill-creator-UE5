#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "UMapComponent.generated.h"

// S-7 接口：地圖系統（stub）。完整系統完成後以子類覆寫虛擬方法。
// 備註（2026-12-27）：任務系統需要地圖標記（被追蹤任務的目標點與發布者位置；標記資料＝Id、世界座標、圖示 Id、顏色、來源任務 Id），
// 設計地圖時要留「標記層」，見 docs/設定-任務.md §七、docs/plan-player-actions.md S-7。
UCLASS(ClassGroup=(SkillCreator), meta=(BlueprintSpawnableComponent))
class SKILLCREATORRUNTIME_API UMapComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    // M：開/關地圖（stub — S-7 實作後覆寫）
    virtual void ToggleMap();
};
