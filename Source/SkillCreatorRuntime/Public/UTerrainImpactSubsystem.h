#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerrainFracture.h"
#include "UTerrainImpactSubsystem.generated.h"

// 地形衝擊事件的單一入口（docs/plan-terrain-fracture.md §八）。
// 攻擊類來源（爆炸、戰技、重攻擊、投射物命中…）不再自己動地形，一律送 FImpact：
//   Volume 模式：由體積＋力道算出被破壞的 tile（吃材質抗爆門檻）→ 依材質分塊 → 每塊各自套用碎片公式 → 生成碎塊。
//   Explicit 模式（挖掘、放置物、樹木倒塌）：第一階段不搬，維持原路徑（plan §8.4）。
UCLASS()
class SKILLCREATORRUNTIME_API UTerrainImpactSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    static UTerrainImpactSubsystem* Get(UWorld* World);

    // Volume 模式：以球形體積（半徑 tile）破壞地形並分塊。Strength＜0＝不吃抗爆門檻。
    // 回傳實際被破壞的 tile 數（bDestroyTerrain＝false 回傳 0）。
    int32 SubmitVolume(TerrainFracture::FImpact Impact, int32 RadiusTiles, float Strength);

    // 最近一次事件的統計（測試與診斷用）
    int32 LastTiles = 0, LastFragments = 0, LastSpawned = 0, LastNewFaces = 0;

private:
    uint32 EventCounter = 0;
};
