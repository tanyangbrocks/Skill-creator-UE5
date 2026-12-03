#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ASandboxHUD.generated.h"

class USandboxHUDWidget;
class ASandboxWaveSpawner;

UCLASS()
class SKILLCREATORRUNTIME_API ASandboxHUD : public AHUD
{
    GENERATED_BODY()

public:
    virtual void BeginPlay() override;

    USandboxHUDWidget* GetSandboxWidget() const { return HUDWidget; }

private:
    UPROPERTY()
    USandboxHUDWidget* HUDWidget = nullptr;

    ASandboxWaveSpawner* WaveSpawner = nullptr;

    void OnPlayerDied();
    void OnAllWavesCleared();
};
