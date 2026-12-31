#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UStyleAGrandTransitionWidget.h"
#include "UStyleAGrandTransitionSubsystem.generated.h"

// 大轉場入口。覆層 widget 掛在 GameInstance 上，不綁 Level／HUD，換關或 HUD 重建都不會連帶消失。
// 用法：if (!UStyleAGrandTransitionSubsystem::Get(this)->Play(EGrandVariant::Standard, [..]{ 換畫面 })) { 轉場進行中，忽略這次操作 }
UCLASS()
class SKILLCREATORRUNTIME_API UStyleAGrandTransitionSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    static UStyleAGrandTransitionSubsystem* Get(const UObject* WorldContext);

    /** 回 false＝已有轉場進行中（呼叫端應忽略此次操作，不要自己先換畫面）。
     *  動畫關閉（ui.GrandTransition.Enabled 0）或貼圖缺時：直接呼叫 OnCovered 與 OnFinished，回 true。 */
    bool Play(EGrandVariant Variant, TFunction<void()> OnCovered, TFunction<bool()> IsReady = nullptr, TFunction<void()> OnFinished = nullptr);
    bool IsActive() const;

private:
    UPROPERTY() TObjectPtr<UStyleAGrandTransitionWidget> Widget;
};
