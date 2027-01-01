#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "EntityActionLog.h"
#include "UActivityFeedWidget.generated.h"

class UBorder;
class UVerticalBox;
class UHorizontalBox;
class UTextBlock;
class UButton;
class UCheckBox;
class UEditableTextBox;

DECLARE_DELEGATE(FOnActivityFeedToggle);

// 活動紀錄的畫面動態（docs/plan-實體行為事件.md A4，2026-12-31；未編譯未實測）：附近的人做了什麼事，像聊天室。
// 平常：左下角最近 6 行，每行 8 秒後淡出（活動紀錄關閉時整個不顯示）。
// 展開：覆盤視窗。只建看得到的 16 行（虛擬化），滾輪上下捲，可捲過整份歷史（筆數上限內的全部；更早的可「載入更早的」從檔案讀）。
//   篩選：八個類別核取方塊＋名稱篩選（主詞或對象的名稱包含）。展開方式：控制器快捷鍵（;）或有游標時點一下動態區；收起：再按快捷鍵或「收起」。
// 語句由 Activity::Describe 組（主詞＋動詞＋對象，樣板在動作表資料）。純 C++ 程式化建構（NativeOnInitialized）。
UCLASS()
class SKILLCREATORRUNTIME_API UActivityFeedWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static constexpr int32 CompactLines = 6;      // 平常最多幾行
    static constexpr float FadeSeconds = 8.f;     // 平常每行保留幾秒
    static constexpr int32 ViewLines = 16;        // 展開時同時顯示的行數（虛擬化：只建這麼多）
    static constexpr int32 ArchiveMax = 5000;     // 「載入更早的」一次最多讀幾筆

    /** 按了標題上的「收起」或點了動態區（平常模式）時呼叫；由控制器綁定切換 */
    FOnActivityFeedToggle OnToggleRequested;

    void SetExpanded(bool bInExpanded);
    bool IsExpanded() const { return bExpanded; }

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Dt) override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Ev) override;
    virtual FReply NativeOnMouseWheel(const FGeometry& Geo, const FPointerEvent& Ev) override;

private:
    UFUNCTION() void OnCloseClicked();
    UFUNCTION() void OnLoadEarlierClicked();
    UFUNCTION() void OnJumpLatestClicked();

    void RefreshCompact();
    void RefreshExpanded(bool bForce);
    const Activity::FEvent& EventAt(int32 Combined) const;   // 合併索引：先是載入的舊檔資料，再是記憶體裡的紀錄
    bool Passes(const Activity::FEvent& E) const;
    bool FilterChanged();

    UPROPERTY() TObjectPtr<UBorder>        Panel;
    UPROPERTY() TObjectPtr<UHorizontalBox> Head;
    UPROPERTY() TObjectPtr<UHorizontalBox> FilterRow;
    UPROPERTY() TObjectPtr<UButton>        CloseButton;
    UPROPERTY() TObjectPtr<UButton>        EarlierButton;
    UPROPERTY() TObjectPtr<UButton>        LatestButton;
    UPROPERTY() TObjectPtr<UEditableTextBox> NameFilter;
    UPROPERTY() TArray<TObjectPtr<UCheckBox>> CategoryChecks;
    UPROPERTY() TObjectPtr<UVerticalBox>   Lines;
    UPROPERTY() TObjectPtr<UTextBlock>     FooterText;
    UPROPERTY() TArray<TObjectPtr<UTextBlock>> LineTexts;

    TArray<Activity::FEvent> Archive;   // 從檔案載入的、比記憶體裡最舊的還早的事件
    TArray<int32> Filtered;             // 通過篩選的合併索引（由舊到新）
    uint32 CategoryMask = 0xFFFFFFFFu;  // 目前勾選的類別
    FString NameFilterText;
    bool bExpanded = false;
    uint32 LastVersion = 0;
    double LastRebuildTime = 0.0;
    int32  ScrollFromEnd = 0;           // 0＝貼著最新；越大越往舊
    int32  LastShown = -1;
};
