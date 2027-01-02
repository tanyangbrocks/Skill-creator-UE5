#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UPlantSubsystem.generated.h"

class UInstancedStaticMeshComponent;
class AVoxelWorldActor;
class APlayerController;

// 世界植物（雜草、採集植物）的實例句柄。Slot＝ISM 實例索引（不會因刪除而搬動），Gen＝世代（槽位重用後舊句柄失效）。
struct FPlantRef
{
    int32 Slot = -1;
    int32 Gen  = 0;
    bool IsValid() const { return Slot >= 0; }
    bool operator==(const FPlantRef& O) const { return Slot == O.Slot && Gen == O.Gen; }
    bool operator!=(const FPlantRef& O) const { return !(*this == O); }
};

// 雜草與採集植物（野莓叢等）的統一管理（2027-01-02；取代每棵一個 AWeedEntity／AForageEntity Actor）：
// 所有植物共用一個 InstancedStaticMeshComponent，不再有上千個 Actor（每個各一次繪製呼叫、每幀一次 Tick）。
// - 資料驅動：Kind＝NAME_Weed 是雜草；其他 Kind 是 FForageRegistry 的 Id。以後新增採集植物只多一列資料。
// - 槽位（＝ISM 實例索引）建立後不搬動：刪除時把實例縮到幾乎看不見並放進空槽清單，下次新增時重用，避開 RemoveInstance 的換位語意。
// - 腳下地表被挖掉／蓋住就消失、採集植物的重生計時，都改成每秒掃一次（上限 WeedMax 只有幾百筆，很便宜），不用每棵每幀 Tick。
// - 沒有碰撞。採集改由角色以距離查詢 FindNearestCollectible（原本是球形 overlap 找 Actor）。
UCLASS()
class SKILLCREATORRUNTIME_API UPlantSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static const FName KindWeed;

    // 新增一棵。Tile＝錨定格（腳下那格地表）；Loc＝世界座標（公分，底面中心）。同一格已有就回 false。
    bool AddPlant(FName Kind, const FIntVector& Tile, const FVector& Loc);
    bool HasTile(const FIntVector& Tile) const { return TileToSlot.Contains(Tile); }
    int32 Num() const { return TileToSlot.Num(); }

    // 清掉離 Center（水平）超過 RadiusCm 的雜草（採集植物不動）。回傳清掉幾棵。
    int32 PruneWeedsFar(const FVector& Center, float RadiusCm);

    // 離 From 最近、範圍內、現在可採的植物（雜草永遠可採；採集植物要結果）。找不到回 false。
    bool FindNearestCollectible(const FVector& From, float RangeCm, FPlantRef& Out, float& OutDistCm) const;
    // 沿視線找：視線上（離視線 AimRadiusCm 以內）、前方 RangeCm 以內、最靠近起點的可採植物。採掘時用這個，不然身邊一有雜草就永遠在「採集」、挖不到地形。
    bool FindAlongRay(const FVector& Origin, const FVector& Dir, float RangeCm, float AimRadiusCm, FPlantRef& Out, float& OutAlongCm) const;
    bool IsAlive(const FPlantRef& R) const;
    void Collect(const FPlantRef& R, APlayerController* Collector);

    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPlantSubsystem, STATGROUP_Tickables); }
    virtual void Deinitialize() override;

private:
    struct FPlant
    {
        bool        bAlive = false;
        int32       Gen = 0;
        FName       Kind;
        FIntVector  Tile = FIntVector::ZeroValue;
        FVector     Loc = FVector::ZeroVector;
        bool        bRipe = true;
        float       RegrowTimer = 0.f;
    };

    UInstancedStaticMeshComponent* GetISM();
    AVoxelWorldActor* GetVoxelWorld();
    float ScaleFor(const FPlant& P) const;
    void  ApplyTransform(int32 Slot);
    void  RemoveSlot(int32 Slot);

    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ISM;
    TWeakObjectPtr<AVoxelWorldActor> CachedVWA;
    TArray<FPlant> Plants;          // 索引＝ISM 實例索引
    TArray<int32>  FreeSlots;
    TMap<FIntVector, int32> TileToSlot;
    float SweepAccum = 0.f;
};
