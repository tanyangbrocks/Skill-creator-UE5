#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AMirrorImageActor.generated.h"

class USkeletalMeshComponent;
class UStaticMeshComponent;

// 鏡像假身（幻象反應；設定：docs/設定-元素作用與克制.md「鏡像」）
// 外觀複製來源（骨架網格＝以來源為主導姿勢，所以動作完全同步；沒有骨架網格就複製靜態網格），
// 位置＝來源位置＋固定偏移，朝向跟隨來源；不碰撞、不造成傷害、不觸發任何效果；壽命到就消失。
// 尚未做：被命中即消失、敵方 AI 選目標 1/3 機率換成假身、撞牆自行停住（見 docs/設定-現象.md §九）。
UCLASS()
class SKILLCREATORRUNTIME_API AMirrorImageActor : public AActor
{
    GENERATED_BODY()
public:
    AMirrorImageActor();

    // 建立後立刻呼叫；OffsetCm＝相對來源的固定偏移（世界座標、公分，內部用）；LifetimeSec＝壽命
    void Init(AActor* InSource, const FVector& OffsetCm, float LifetimeSec);

    virtual void Tick(float DeltaTime) override;

    // 敵方攻擊 Target 時：Target 身邊有假身，就有 1/3 機率打到假身（假身消失、這次攻擊落空）。回傳 true＝攻擊落空
    static bool TryRedirectAttack(UWorld* World, AActor* Target);
    // 摧毀以 Center（世界座標，公分）為中心、RadiusCm 內的假身（被近戰或爆炸打到即消失）；回傳摧毀數
    static int32 DestroyInRadius(UWorld* World, const FVector& Center, float RadiusCm, const AActor* IgnoreSource = nullptr);   // IgnoreSource：不打自己的假身

private:
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> SkelMesh;
    UPROPERTY() TObjectPtr<UStaticMeshComponent>   StaticMesh;
    TWeakObjectPtr<AActor> Source;
    TWeakObjectPtr<class AVoxelWorldActor> VoxelWorld;   // 撞牆判定用
    FVector Offset = FVector::ZeroVector;
};
