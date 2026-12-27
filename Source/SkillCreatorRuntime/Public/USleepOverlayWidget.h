#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "USleepOverlayWidget.generated.h"

// 睡眠提示畫面（2026-12-27；仿泰拉瑞亞）：畫面變暗，提示「按 S 直接跳到隔天清晨」。由 C++ 建出，不需 .uasset。
UCLASS()
class SKILLCREATORRUNTIME_API USleepOverlayWidget : public UUserWidget
{
    GENERATED_BODY()
protected:
    virtual void NativeOnInitialized() override;
};
