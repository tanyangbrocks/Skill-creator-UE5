#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "UChantInputWidget.generated.h"

class UEditableTextBox;
class UTextBlock;
class UBorder;
class FChantKeyWatcher;

// 詠唱輸入視窗（輸入詠唱；docs/plan-chant-engraving.md，2026-12-27）。
// 技能執行到詠唱時彈出：玩家要輸入對應的咒語才能繼續；暫時接管鍵盤（輸入框自動取得焦點、游標不出現、不用先點輸入框）。
// 長按「該技能用的按鍵」就取消：技能直接取消、不退 MP，取消當下跳出提示。
// 純 C++ 程式化建構，不需要 WBP。
UCLASS()
class SKILLCREATORRUNTIME_API UChantInputWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    // 開啟輸入詠唱視窗。Target＝正確的咒語（不顯示給玩家，比對在這裡做）；CancelKeys＝長按取消要按住的鍵。
    // OnDone(true)＝輸入正確；OnDone(false)＝玩家取消（長按）。回傳視窗（失敗回傳 nullptr）
    static UChantInputWidget* OpenTyped(APlayerController* PC, const FString& Title, const FString& Target,
                                        const TArray<FKey>& CancelKeys, TFunction<void(bool bSuccess)> OnDone);
    // 開啟發聲詠唱視窗：開麥克風聽玩家唸咒語，辨識結果與咒語夠接近（SkillChant::SpokenMatches）才通過；唸錯或沒聽到就再聽一次，可一直重試到長按取消。
    // 需要語音辨識後端（USpeechSubsystem）；呼叫前請先確認 IsVoiceAvailable。
    static UChantInputWidget* OpenVoice(APlayerController* PC, const FString& Title, const FString& Target,
                                        const TArray<FKey>& CancelKeys, TFunction<void(bool bSuccess)> OnDone);
    // 只顯示一段提示文字（幾秒後自動消失）：例如「還不能發聲詠唱」
    static void ShowNotice(APlayerController* PC, const FString& Text, float Seconds = 2.5f);

    // 外部取消（被擊退打斷等）：同長按取消，會跳出提示
    void CancelBy(const FString& Why);
    // 立刻關掉（不跳提示）
    void CloseNow();

    static constexpr double LongPressSeconds = 1.0;   // 長按多久算取消【我補的】

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Delta) override;
    virtual void NativeDestruct() override;

private:
    UFUNCTION() void HandleCommitted(const FText& Text, ETextCommit::Type CommitType);
    void Finish(bool bSuccess, const FString& CancelText);
    void RestoreInput();

    UPROPERTY() TObjectPtr<UBorder> Panel;
    UPROPERTY() TObjectPtr<UTextBlock> TitleText;
    UPROPERTY() TObjectPtr<UTextBlock> HintText;
    UPROPERTY() TObjectPtr<UEditableTextBox> Edit;

    void ListenOnce();
    bool bVoice = false;
    float RetryTimer = -1.f;   // 發聲：聽不到或唸錯後，隔一下再聽
    FString Target;
    TArray<FKey> CancelKeys;
    TFunction<void(bool)> OnDone;
    TSharedPtr<FChantKeyWatcher> Watcher;
    bool bFinished = false;
    bool bWantFocus = false;     // 輸入詠唱：持續要求輸入框拿到鍵盤焦點（不需要玩家點一下）
    bool bFocusLogged = false;
    int32 FocusTries = 0;
    float CloseTimer = -1.f;   // > 0＝顯示完提示後自動關掉的倒數
    TWeakObjectPtr<APlayerController> OwnerPC;
};
