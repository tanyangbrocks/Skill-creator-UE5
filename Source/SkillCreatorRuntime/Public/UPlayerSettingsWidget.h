#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Types/SlateEnums.h"
#include "UPlayerSettingsWidget.generated.h"

class UCheckBox;
class UScrollBox;
class UVerticalBox;
class UInputSettingsWidget;
class UComboBoxString;
class USlider;
class UTextBlock;

// 設定全版介面（右上角「設定」按鈕觸發）。
// 包含：操作細節（長按連放 + 完美移除放置）+ 鍵位設定（UInputSettingsWidget）+ 畫面設定（解析度、視窗模式、算繪解析度、TSR、陰影、畫質預設檔）。
// Stage 4 完整實作；Stage 2~3 為空白佔位。
UCLASS()
class SKILLCREATORRUNTIME_API UPlayerSettingsWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    // ASkillCreatorHUD 呼叫，同步當前設定值到 Checkbox
    void SyncState(bool bHold, bool bPerfect);

    TDelegate<void(bool)> OnHoldToPlaceChanged;
    TDelegate<void(bool)> OnPerfectRemoveChanged;

protected:
    virtual void NativeOnInitialized() override;

private:
    UPROPERTY() TObjectPtr<UCheckBox>            HoldCheck      = nullptr;
    UPROPERTY() TObjectPtr<UCheckBox>            PerfectCheck   = nullptr;
    UPROPERTY() TObjectPtr<UInputSettingsWidget> KeybindSection = nullptr;

    UFUNCTION() void OnHoldToggled(bool b);
    UFUNCTION() void OnPerfectToggled(bool b);
    UPROPERTY() TObjectPtr<UCheckBox>            ActivityCheck  = nullptr;   // 活動紀錄（附近的人做了什麼）開關
    UFUNCTION() void OnActivityToggled(bool b);
    UPROPERTY() TObjectPtr<UCheckBox>            ActivityFileCheck = nullptr;   // 活動紀錄同時寫入檔案
    UFUNCTION() void OnActivityFileToggled(bool b);

    // ── 畫面設定 ──
    UPROPERTY() TObjectPtr<UComboBoxString> ResCombo        = nullptr;
    UPROPERTY() TObjectPtr<UComboBoxString> ModeCombo       = nullptr;
    UPROPERTY() TObjectPtr<USlider>         ScaleSlider     = nullptr;
    UPROPERTY() TObjectPtr<UTextBlock>      ScaleText       = nullptr;
    UPROPERTY() TObjectPtr<UCheckBox>       TsrCheck        = nullptr;
    UPROPERTY() TObjectPtr<UCheckBox>       ShadowCheck     = nullptr;
    UPROPERTY() TObjectPtr<UCheckBox>       CloudCheck      = nullptr;
    UPROPERTY() TObjectPtr<UTextBlock>      PresetText      = nullptr;
    bool bSyncingGfx = false;

    void BuildGraphicsSection(UVerticalBox* Root);
    void RefreshGraphicsControls();
    void ApplyGfxStateFromControls(int32 Preset);
    UFUNCTION() void OnResChanged(FString Item, ESelectInfo::Type Sel);
    UFUNCTION() void OnModeChanged(FString Item, ESelectInfo::Type Sel);
    UFUNCTION() void OnScaleChanged(float V);
    UFUNCTION() void OnTsrToggled(bool b);
    UFUNCTION() void OnShadowToggled(bool b);
    UFUNCTION() void OnCloudToggled(bool b);
    UFUNCTION() void OnAdvancedClicked();
    UFUNCTION() void OnPresetLow();
    UFUNCTION() void OnPresetMid();
    UFUNCTION() void OnPresetHigh();
};
