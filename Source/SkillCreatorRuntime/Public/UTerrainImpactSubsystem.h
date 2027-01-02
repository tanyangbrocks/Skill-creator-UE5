#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerrainFracture.h"
#include "TerrainImpactModel.h"
#include "UTerrainImpactSubsystem.generated.h"

// 地形衝擊事件的單一入口（docs/plan-terrain-fracture.md §八）。
// 攻擊類來源（爆炸、戰技、重攻擊、投射物命中…）不再自己動地形，一律送 FImpact：
//   Volume 模式：由體積＋力道算出被破壞的 tile（吃材質抗爆門檻）→ 依材質分塊 → 每塊各自套用碎片公式 → 生成碎塊。
//   Explicit 模式（挖掘、放置物、樹木倒塌）：第一階段不搬，維持原路徑（plan §8.4）。
// 飛行物體的「撞到東西」偵測狀態（物理物品、碎塊各持有一份）
struct FTerrainBodyProbe
{
    FVector PrevVelocityCm = FVector::ZeroVector;   // 上一幀的線速度（cm/s）
    bool    bHasPrev = false;
};

UCLASS()
class SKILLCREATORRUNTIME_API UTerrainImpactSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    static UTerrainImpactSubsystem* Get(UWorld* World);

    // Volume 模式：以球形體積（半徑 tile）破壞地形並分塊。Strength＜0＝不吃抗爆門檻。
    // 回傳實際被破壞的 tile 數（bDestroyTerrain＝false 回傳 0）。
    int32 SubmitVolume(TerrainFracture::FImpact Impact, int32 RadiusTiles, float Strength);

    // ── 地形受擊（docs/plan-地形受擊與形式.md）：由動能換算強度／半徑／力道，形式依方向判定（由上而下＝碾壓，其他＝衝擊）──
    // 通用入口。Center＝被撞的 tile；TileDir＝撞擊方向（tile 座標，Y 向下；零向量＝衝擊）；SpeedUnitsPerSec＝格/秒。
    // SourceId＝來源識別（冷卻用）；Generation＝連鎖世代；SpecifiedForm＝來源指定的形式（NAME_None＝依方向）。
    // 回傳破壞的 tile 數；0 也可能是「被擋下」（原因見 TerrainDiag 決策 log）。
    int32 SubmitKinetic(const FIntVector& Center, const FVector& TileDir, float MassKg, float SpeedUnitsPerSec,
                        uint32 SourceId, int32 Generation = 0, FName SpecifiedForm = NAME_None, const TCHAR* SourceTag = TEXT("kinetic"));

    // 墜落落地：FeetTile＝腳所在的 tile，FallTiles＝落下了幾個 tile（生物用；落速由 v＝√(2gh) 推得）
    int32 SubmitFall(const FIntVector& FeetTile, int32 FallTiles, float MassKg, uint32 SourceId, const TCHAR* SourceTag);

    // 世界座標版（玩家落地、物理物品、碎塊）：VelocityCmPerSec 是撞擊前的速度（UE 世界座標）
    int32 SubmitBodyImpact(const FVector& WorldLocCm, const FVector& VelocityCmPerSec, float MassKg,
                           uint32 SourceId, int32 Generation, const TCHAR* SourceTag);

    // 每幀呼叫：偵測物理剛體「高速突然減速」＝撞到地形，送 SubmitBodyImpact。bSkip＝這幀別判（例如剛撞到實體）。
    void ProbeBody(FTerrainBodyProbe& Probe, UPrimitiveComponent* Body, float DeltaTime, float MassKg,
                   uint32 SourceId, int32 Generation, bool bSkip, const TCHAR* SourceTag);

    // 最近一次事件的統計（測試與診斷用）
    int32 LastTiles = 0, LastFragments = 0, LastSpawned = 0, LastNewFaces = 0;

private:
    uint32 EventCounter = 0;
    TerrainHit::FGate Gate;
    TMap<uint32, float> LastSendBySource;   // 同來源冷卻
};
