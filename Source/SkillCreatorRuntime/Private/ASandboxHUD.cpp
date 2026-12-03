#include "ASandboxHUD.h"
#include "USandboxHUDWidget.h"
#include "ASandboxWaveSpawner.h"
#include "ASkillCreatorCharacter.h"
#include "Blueprint/UserWidget.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

void ASandboxHUD::BeginPlay()
{
    Super::BeginPlay();

    APlayerController* PC = GetOwningPlayerController();
    if (!PC) return;

    // HUD Widget
    HUDWidget = CreateWidget<USandboxHUDWidget>(PC, USandboxHUDWidget::StaticClass());
    if (!HUDWidget) return;
    HUDWidget->AddToViewport();

    // 找場上的 WaveSpawner 並綁定
    for (TActorIterator<ASandboxWaveSpawner> It(GetWorld()); It; ++It)
    {
        WaveSpawner = *It;
        break;
    }
    if (WaveSpawner)
    {
        HUDWidget->SetWaveSpawner(WaveSpawner);

        WaveSpawner->OnAllWavesCleared.AddDynamic(this, &ASandboxHUD::OnAllWavesCleared);
    }

    // 玩家死亡通知
    if (ASkillCreatorCharacter* Char = Cast<ASkillCreatorCharacter>(PC->GetPawn()))
        Char->OnCharacterDied.AddDynamic(this, &ASandboxHUD::OnPlayerDied);

    // 開始畫面時切 UI 輸入
    PC->SetInputMode(FInputModeUIOnly());
    PC->bShowMouseCursor = true;
}

void ASandboxHUD::OnPlayerDied()
{
    if (!HUDWidget) return;
    int32 Wave = WaveSpawner ? WaveSpawner->GetCurrentWave() : 0;
    HUDWidget->ShowDeathScreen(Wave);

    if (APlayerController* PC = GetOwningPlayerController())
    {
        PC->SetInputMode(FInputModeUIOnly());
        PC->bShowMouseCursor = true;
    }
}

void ASandboxHUD::OnAllWavesCleared()
{
    if (!HUDWidget) return;
    HUDWidget->ShowVictoryScreen();

    if (APlayerController* PC = GetOwningPlayerController())
    {
        PC->SetInputMode(FInputModeUIOnly());
        PC->bShowMouseCursor = true;
    }
}
