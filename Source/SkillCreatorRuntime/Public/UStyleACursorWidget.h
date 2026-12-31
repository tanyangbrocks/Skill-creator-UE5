#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UStyleACursorWidget.generated.h"

class UImage;

// Style A 游標四態（GPT 包 StyleA-cursor-states-v1）：靜止／移動／懸停／按下，各一張 48×48 PNG，熱點 (3,3)。
// 當作軟體游標 widget 交給 GameViewportClient（EMouseCursor::Default）；狀態由 ASkillCreatorHUD::Tick 呼叫 UpdateState 更新
// （軟體游標 widget 不保證有自己的 Tick）。優先序：按下 > 懸停 > 移動 > 靜止。
UCLASS()
class SKILLCREATORRUNTIME_API UStyleACursorWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    enum class EState : uint8 { Idle, Moving, Hover, Pressed };

    void UpdateState(float DeltaSeconds);
    EState GetState() const { return State; }

protected:
    virtual void NativeOnInitialized() override;

private:
    void ApplyState(EState NewState);

    UPROPERTY() TObjectPtr<UImage> Img;
    UPROPERTY() TObjectPtr<UTexture2D> Tex[4];
    EState State = EState::Idle;
    FVector2D LastPos = FVector2D(-1.0, -1.0);
    float SinceMove = 10.f;
    bool bLogged = false;
};
