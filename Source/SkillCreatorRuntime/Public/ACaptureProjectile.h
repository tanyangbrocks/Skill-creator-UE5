#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemId.h"
#include "ACaptureProjectile.generated.h"

class UStaticMeshComponent;
class UCaptureSubsystem;

// 被丟出的捕捉道具（捆繩、網；2027-01-02，docs/plan-生物捕捉系統.md §五）：有重力的小球，沿準心飛出，
// 打到可捕捉的生物就交給 UCaptureSubsystem 開始判定；碰到地形或飛太久＝落空（可撿回）。外觀先用引擎內建球體（素材記錄表 M30）。
UCLASS()
class SKILLCREATORRUNTIME_API ACaptureProjectile : public AActor
{
    GENERATED_BODY()
public:
    ACaptureProjectile();
    void Init(UCaptureSubsystem* InOwner, EItemId InItem, FName InDeviceId, AActor* InThrower, const FVector& VelocityCmPerSec, float InRangeCm);
    virtual void Tick(float DeltaTime) override;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
    TWeakObjectPtr<UCaptureSubsystem> Sys;
    TWeakObjectPtr<AActor> Thrower;
    EItemId ItemId = EItemId::None;
    FName DeviceId;
    FVector Velocity = FVector::ZeroVector, Start = FVector::ZeroVector;
    float RangeCm = 1200.f, Age = 0.f;
    bool bDone = false;
};
