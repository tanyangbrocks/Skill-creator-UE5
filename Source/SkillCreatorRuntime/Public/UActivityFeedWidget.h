#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UActivityFeedWidget.generated.h"

class UBorder;
class UScrollBox;
class UVerticalBox;
class UTextBlock;
class UButton;

DECLARE_DELEGATE(FOnActivityFeedToggle);

// 活動紀錄的畫面動態（docs/plan-實體行為事件.md A4，2026-12-31；未編譯未實測）：附近的人做了什麼事，像聊天室。
// 平常：左下角最近 6 行，每行 8 秒後淡出（活動紀錄關閉時整個不顯示）。
// 展開：可捲動的視窗，列出保留時間內的完整歷史（不限 6 行）。展開方式：控制器的快捷鍵（;）、或在有滑鼠游標時點一下動態區；收起：再按快捷鍵或按視窗上的「收起」。
// 語句由 Activity::Describe 組（主詞＋動詞＋對象，樣板在動作表資料）；本面板不決定語句。純 C++ 程式化建構（NativeOnInitialized）。
UCLASS()
class SKILLCREATORRUNTIME_API UActivityFeedWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static constexpr int32 CompactLines = 6;      // 平常最多幾行
    static constexpr float FadeSeconds = 8.f;     // 平常每行保留幾秒
    static constexpr int32 ExpandedMaxLines = 200;

    /** 按了標題上的「收起」或點了動態區（平常模式）時呼叫；由控制器綁定切換 */
    FOnActivityFeedToggle OnToggleRequested;

    void SetExpanded(bool bInExpanded);
    bool IsExpanded() const { return bExpanded; }

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Dt) override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Ev) override;

private:
    UFUNCTION() void OnCloseClicked();
    void Refresh(bool bForce);

    UPROPERTY() TObjectPtr<UBorder>       Panel;
    UPROPERTY() TObjectPtr<UButton>       CloseButton;
    UPROPERTY() TObjectPtr<UScrollBox>    Scroll;
    UPROPERTY() TObjectPtr<UVerticalBox>  Lines;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> LineTexts;
    bool bExpanded = false;
    uint32 LastVersion = 0;
    int32  LastShown = -1;
};
