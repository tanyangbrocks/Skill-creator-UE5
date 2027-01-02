#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DecorationRegistry.h"
#include "WorldTypes.h"
#include "UDecorationSubsystem.generated.h"

class AVoxelWorldActor;
class FTileWorld3D;

// DECO-3：地表裝飾管理器（UWorldSubsystem）
// 訂閱 AVoxelWorldActor::OnChunkApplied/OnChunkEvicted，
// 用 ISMC（Instanced Static Mesh）批次管理地表裝飾物件。
// 新增裝飾物件：只需在 FDecorationRegistry::Initialize() 加 Register()，此系統自動接管。
UCLASS()
class VOXELWORLD_API UDecorationSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;

    // 執行期放置一個裝飾（紮根的雜草等）：回傳是否成功（沒有該 PropId 或網格資產還沒匯入＝false，靜默略過）。
    // 放進 chunk 紀錄，所以 ISMC 重建時不會消失；chunk 被淘汰時一併移除。
    bool AddRuntimeDecoration(FName PropId, const FTransform& WorldTransform);

    // 2027-01-03：毀掉 WorldPos 附近（半徑 RadiusCm，UE 公分）最近的一個可毀壞裝飾。
    // 不存體素：用網格包圍盒體積 × DebrisFill ÷ tile 體積估算格數，以 Def.DebrisMaterial 走碎片管線。
    // 回傳是否毀掉了一個。診斷 log 前綴 [DecoDestroyDiag]。
    bool TryDestroyDecorationNear(const FVector& WorldPos, float RadiusCm,
                                  EDestroyReason Reason, float Intensity, FVector Dir);

private:
    // PropId → ISMC（一種 Mesh 一個 ISMC，跨所有 chunk 共用）
    UPROPERTY() TMap<FName, TObjectPtr<UInstancedStaticMeshComponent>> ISMCByProp;

    // 每個 chunk 放置了哪些裝飾（PropId + 世界變換），供 eviction 時重建用
    TMap<FIntVector, TArray<TPair<FName, FTransform>>> ChunkTransforms;

    UPROPERTY() TWeakObjectPtr<AVoxelWorldActor> CachedVWA;

    FDelegateHandle ChunkAppliedHandle;
    FDelegateHandle ChunkEvictedHandle;

    // ── chunk 事件 ──────────────────────────────────────────────────────
    void OnChunkApplied(FIntVector CC);
    void OnChunkEvicted(FIntVector CC);

    // ── 內部輔助 ────────────────────────────────────────────────────────
    UInstancedStaticMeshComponent* GetOrCreateISMC(const FDecorationDef& Def);
    void RebuildAllISMCs();

    // 確定性 hash 決定是否放置裝飾（DECO-4）
    bool ShouldPlace(FIntVector CC, int32 LX, int32 LZ,
                     const FDecorationDef& Def, float& OutScale) const;
};
