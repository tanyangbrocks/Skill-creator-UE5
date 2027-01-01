// 共用按鈕特效（2027-01-01 使用者要求）：游標移上去略為放大＋提亮發光，按下去縮小、放開時彈跳回來。
// 特效只寫在這一份，各畫面不自己寫：建好按鈕後呼叫 UiButtonFx::Attach(按鈕) 或 UiButtonFx::AttachAll(整個 Widget)。
// 動畫用彈簧模擬（欠阻尼，放開時會過衝一下再回穩），只動 RenderTransform 與 BackgroundColor，不改版面，也不改按鈕原本的樣式。
#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Containers/Ticker.h"
#include "UiButtonFx.generated.h"

class UButton;
class UUserWidget;

UCLASS()
class SKILLCREATORRUNTIME_API UUiButtonFxBinder : public UObject
{
    GENERATED_BODY()
public:
    void Init(UButton* InBtn);
    virtual void BeginDestroy() override;

    UFUNCTION() void OnHover();
    UFUNCTION() void OnUnhover();
    UFUNCTION() void OnPress();
    UFUNCTION() void OnRelease();

private:
    bool Step(float Dt);
    void EnsureTicking();
    void Apply();

    TWeakObjectPtr<UButton> Btn;
    FLinearColor BaseBg = FLinearColor::White;   // 按鈕原本的底色，發光時以它為基準
    bool bHover = false, bPress = false;
    float Scale = 1.f, Vel = 0.f;     // 彈簧狀態
    float Glow = 0.f;                 // 0～1 發光量
    FTSTicker::FDelegateHandle Handle;
};

namespace UiButtonFx
{
    // 單顆按鈕掛上特效；同一顆重複呼叫只會掛一次
    SKILLCREATORRUNTIME_API void Attach(UButton* Btn);
    // 把這個 Widget 樹裡現有的所有 UButton 都掛上（建好版面後呼叫一次）
    SKILLCREATORRUNTIME_API void AttachAll(UUserWidget* Owner);
    // 開啟自動掛載（AttachAll 第一次被呼叫時會自動開）：之後場上新出現的任何 UButton 都會在 0.5 秒內掛上特效
    SKILLCREATORRUNTIME_API void EnableAutoAttach();
}
