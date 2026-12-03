#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "USandboxHUDWidget.generated.h"

class UOverlay;
class UVerticalBox;
class UHorizontalBox;
class UTextBlock;
class UButton;
class UProgressBar;
class ASandboxWaveSpawner;

UCLASS()
class SKILLCREATORRUNTIME_API USandboxHUDWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

    // 外部呼叫點（由 ASandboxHUD 設定）
    void SetWaveSpawner(ASandboxWaveSpawner* Spawner);
    void ShowStartScreen();
    void ShowGameHUD();
    void ShowDeathScreen(int32 WaveSurvived);
    void ShowVictoryScreen();

private:
    // ── 根 overlay（三個 screen 疊在同一 root）────────────────────
    UOverlay* Root = nullptr;

    // ── 遊戲中 HUD（頂部橫條 + 底部提示）────────────────────────
    UOverlay*       GameHUD        = nullptr;
    UProgressBar*   HpBar          = nullptr;
    UTextBlock*     HpText         = nullptr;
    UTextBlock*     WaveText       = nullptr;
    UTextBlock*     EnemyText      = nullptr;

    // ── 開始畫面 ─────────────────────────────────────────────────
    UOverlay*       StartScreen    = nullptr;
    UButton*        StartBtn       = nullptr;

    // ── 死亡畫面 ─────────────────────────────────────────────────
    UOverlay*       DeathScreen    = nullptr;
    UTextBlock*     DeathWaveText  = nullptr;
    UTextBlock*     BestWaveText   = nullptr;
    UButton*        RetryBtn       = nullptr;

    // ── 通關畫面 ─────────────────────────────────────────────────
    UOverlay*       VictoryScreen  = nullptr;
    UButton*        VictoryRetryBtn = nullptr;

    TWeakObjectPtr<ASandboxWaveSpawner> CachedSpawner;
    int32 BestWave = 0;

    void BuildLayout();
    UOverlay*  MakeFullScreenOverlay(UWidget* Content, FLinearColor Tint);

    UFUNCTION() void OnStartClicked();
    UFUNCTION() void OnRetryClicked();
    UFUNCTION() void OnVictoryRetryClicked();
};
