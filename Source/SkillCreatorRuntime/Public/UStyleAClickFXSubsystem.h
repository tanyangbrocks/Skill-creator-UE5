#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UStyleAClickFXSubsystem.generated.h"

class UStyleAClickFXWidget;
class FClickFXInputProcessor;
struct FPointerEvent;

// 全域註冊一次左鍵按下（Slate 輸入預處理器，不攔截、不改按鈕行為），並在需要時建立／重建點擊特效 widget。
// 不依賴 HUD：標題畫面、面板、遊戲內都能用。開關與條件見 ui.ClickFX.* 主控台變數（定義在 .cpp）。
UCLASS()
class SKILLCREATORRUNTIME_API UStyleAClickFXSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;

    void OnLeftMouseDown(const FPointerEvent& E);

private:
    UPROPERTY() TObjectPtr<UStyleAClickFXWidget> Widget;
    TSharedPtr<FClickFXInputProcessor> Processor;
};
