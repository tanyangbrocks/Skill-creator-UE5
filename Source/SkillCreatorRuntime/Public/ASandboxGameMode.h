#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ASandboxGameMode.generated.h"

class AStaticMeshActor;

UCLASS()
class SKILLCREATORRUNTIME_API ASandboxGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ASandboxGameMode();
    virtual void BeginPlay() override;

private:
    void SpawnArena();
    void SpawnWaveSystem();
    AStaticMeshActor* SpawnPlane(UWorld* W, UStaticMesh* Mesh,
        const FVector& Loc, const FRotator& Rot, const FVector& Scale);
};
