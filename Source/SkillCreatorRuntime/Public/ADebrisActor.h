#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemId.h"
#include "IPhysicalPickable.h"
#include "UTerrainImpactSubsystem.h"
#include "ADebrisActor.generated.h"

class USphereComponent;
class UMaterialInstanceDynamic;
class ASkillCreatorCharacter;

// 物理碎塊實體（docs/plan-debris-fragment.md §D-1）
// 爆炸/斬擊/碾壓產生；UE5 Chaos 剛體物理（SimulatePhysics=true）。
// G-10：實作 IPhysicalPickable，讓碎塊可被 G 鍵撿取並轉換為物品欄碎片物品。
// Phase 2：Mesh 換成 Chaos Fracture 幾何碎片，其餘介面不變。
UCLASS()
class SKILLCREATORRUNTIME_API ADebrisActor : public AActor, public IPhysicalPickable
{
    GENERATED_BODY()
public:
    ADebrisActor();

    UPROPERTY(EditAnywhere, Category="Debris")
    EItemId FragmentItemId = EItemId::None;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Debris")
    int32 FragmentCount = 0;

    // 撿取半徑（cm）
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debris")
    float PickupRadius = 80.f;

    // 存活時間（秒；0=不消失）
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Debris")
    float Lifetime = 30.f;

    // 連鎖世代（碎塊砸地再生的碎塊＝父世代＋1；上限見 TerrainHit::MaxChainDepth）
    int32 ChainGeneration = 0;

    void Init(EItemId InId, int32 InCount);

    // 新裂面外觀（plan-terrain-fracture.md §九）：地形破裂噴出的碎塊，新裂面先燒紅、再焦黑。
    // 目前是整顆碎塊的色調近似（單一球形 mesh 無法逐面上色）；煙需要粒子資產，尚未接。
    void SetNewFaceInfo(int32 InNewFaces, int32 InTiles);

    // 給予初始速度（cm/s，bVelChange=true 略過質量直接設速度）
    void LaunchImpulse(FVector VelocityCms);

    bool CanPickup(FVector PlayerWorldPos) const;

    // IPhysicalPickable
    float   GetMass()            const override { return 0.5f; }  // 碎塊固定質量（輕）
    EItemId GetInventoryItemId() const override { return FragmentItemId; }
    int32   GetInventoryCount()  const override { return FragmentCount; }
    FText   GetPickupHintText()  const override;
    void    OnCarried(ASkillCreatorCharacter* Carrier) override;
    void    OnReleased(FVector ThrowVelocityCms) override;
    bool    IsPickable()         const override { return !bBeingCarried; }

    virtual void Tick(float DeltaTime) override;
    virtual void BeginPlay() override;

private:
    // 飛行撞擊（2026-12-25）：與 APhysicalItemActor::TickItemImpact 共用 FCombatResolver::ProbeFlyingBodyImpact
    FVector LastSampleLoc  = FVector::ZeroVector;
    bool    bHasLastSample = false;
    float   HitLockout     = 0.f;
    FTerrainBodyProbe TerrainProbe;   // 撞地形偵測（docs/plan-地形受擊與形式.md §3-3）
    void    TickFlightImpact(float DeltaTime);

    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UStaticMeshComponent> Mesh;

    UPROPERTY(VisibleAnywhere)
    TObjectPtr<USphereComponent> PickupSphere;

    float Age = 0.f;
    bool  bBeingCarried = false;

    // 新裂面外觀
    bool  bHeat = false;
    float HeatAge = 0.f;
    float HeatWeight = 1.f;   // 新裂面占比決定套用多少（0.4～1）
    TObjectPtr<UMaterialInstanceDynamic> HeatMid;
    void  TickHeat(float DeltaTime);
    TWeakObjectPtr<ASkillCreatorCharacter> Carrier;
};
