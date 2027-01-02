#pragma once
#include "CoreMinimal.h"
#include "UTerrainImpactSubsystem.h"
#include "GameFramework/Actor.h"
#include "IPhysicalPickable.h"
#include "ItemId.h"
#include "APhysicalItemActor.generated.h"

class AVoxelWorldActor;
class ASkillCreatorCharacter;
class USphereComponent;

UCLASS()
class SKILLCREATORRUNTIME_API APhysicalItemActor : public AActor, public IPhysicalPickable
{
    GENERATED_BODY()
public:
    APhysicalItemActor();

    // 初始化（由投擲邏輯或 G-9 呼叫）
    void Init(EItemId InItemId, int32 InCount, FVector InitialVelocityCms = FVector::ZeroVector);

    // 實體物品與掉落物共用的展示模型查找（素材登記表→MeshPath→慣例路徑→基本形狀）；
    // bOutNeedBasicShapeScale＝找不到真模型、退回 100cm 基本形狀（呼叫端要縮小）
    static UStaticMesh* ResolveItemDisplayMesh(EItemId InItemId, bool& bOutNeedBasicShapeScale);

    // IPhysicalPickable
    float   GetMass()            const override;
    EItemId GetInventoryItemId() const override { return ItemId; }
    int32   GetInventoryCount()  const override { return Count; }
    FText   GetPickupHintText()  const override;
    void    OnCarried(ASkillCreatorCharacter* Carrier) override;
    void    OnReleased(FVector ThrowVelocityCms) override;
    bool    IsPickable()         const override { return !bBeingCarried; }

    virtual void Tick(float DeltaTime) override;
    virtual void BeginPlay() override;

private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> MeshComp;
    UPROPERTY() TObjectPtr<USphereComponent>     PickupSphere;
    UPROPERTY() TWeakObjectPtr<AVoxelWorldActor> CachedVoxelWorld;
    UPROPERTY() TWeakObjectPtr<ASkillCreatorCharacter> Carrier;

    EItemId ItemId  = EItemId::None;
    int32   Count   = 1;
    bool    bBeingCarried = false;

    // PHYS-3: Chaos Physics 取代手動模擬（Velocity/bLanded 已移除）
    // PHYS-4: 液體浮力狀態（Tick 查 tile → SetLinearDamping + AddForce）
    bool bIsInLiquid = false;

    // 投擲物撞擊（2026-12-24；docs/設定-擊退.md §九）：每幀取位移速度，快的時候沿位移取樣檢查是否撞到實體
    FVector LastSampleLoc  = FVector::ZeroVector;
    bool    bHasLastSample = false;
    FTerrainBodyProbe TerrainProbe;   // 撞地形偵測（docs/plan-地形受擊與形式.md §3-1）
    float   HitLockout     = 0.f;      // 撞到後 0.5 秒內不再撞（避免連續每幀撞同一個）
    float   ThrowerGrace   = 0.f;      // 剛丟出的 1 秒內不會撞到丟出的人
    UPROPERTY() TWeakObjectPtr<AActor> Thrower;
    void TickItemImpact(float DeltaTime);
};
