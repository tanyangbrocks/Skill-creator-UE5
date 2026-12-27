#pragma once
#include "CoreMinimal.h"
#include "Components/Button.h"
#include "UCallbackButton.generated.h"

// 程式化建 UI 用的按鈕：點擊時呼叫 TFunction（動態委派不能直接綁 lambda，所以每個按鈕自己轉呼叫；
// 同 UEquipmentSlotWidget 的慣例）。建立後呼叫 Init() 設定回呼。
UCLASS()
class SKILLCREATORRUNTIME_API UCallbackButton : public UButton
{
    GENERATED_BODY()
public:
    void Init(TFunction<void()> InOnPick)
    {
        OnPick = MoveTemp(InOnPick);
        OnClicked.AddDynamic(this, &UCallbackButton::HandleClick);
    }
private:
    TFunction<void()> OnPick;
    UFUNCTION() void HandleClick() { if (OnPick) OnPick(); }
};
