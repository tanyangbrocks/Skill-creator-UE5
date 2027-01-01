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
DECLARE_DELEGATE_OneParam(FOnActivityChatSend, const FString&);   // 玩家在輸入框按 Enter 送出一則訊息
DECLARE_DELEGATE_OneParam(FOnActivityChatFocus, bool);            // 輸入框取得／失去鍵盤焦點（控制器據此切換輸入模式，打字時擋掉遊戲快捷鍵）

// 活動紀錄的畫面動態＋聊天室（docs/plan-實體行為事件.md A4；2027-01-01 改版為畫面最頂端中央的聊天室）：附近的人做了什麼事，加上玩家自己打的字。
// 平常：頂端中央最近 6 行，每行 8 秒後淡出（活動紀錄關閉時整個不顯示）。
// 展開＝聊天室：**向下展開**，可以用底部的拖曳把手**伸展或收縮高度**（顯示行數跟著變），有「收起」。
//   內容：標題列、類別篩選＋名稱篩選、虛擬化的行（滾輪上下捲，可捲過整份歷史；更早的可「載入更早的」）、頁尾、**輸入框**（Enter 送出，送出的字記成 chat 事件，顯示為「你：…」）。
//   展開方式：控制器快捷鍵（;）、Enter（同時把焦點放進輸入框）或有游標時點一下動態區；收起：再按快捷鍵或「收起」。
// 語句由 Activity::Describe 組（主詞＋動詞＋對象，樣板在動作表資料）。純 C++ 程式化建構（NativeOnInitialized）。
UCLASS()
class SKILLCREATORRUNTIME_API UActivityFeedWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static constexpr int32 CompactLines = 6;      // 平常最多幾行
    static constexpr float FadeSeconds = 8.f;     // 平常每行保留幾秒
    static constexpr int32 MaxViewLines = 40;     // 展開時最多同時顯示的行數（虛擬化：只建這麼多文字方塊）
    static constexpr float PanelWidth = 560.f;
    static constexpr float CompactHeight = 140.f;
    static constexpr float DefaultExpandedHeight = 420.f;
    static constexpr float MinExpandedHeight = 260.f;
    static constexpr float LineHeight = 19.f;     // 一行的高度（字級 13＋行距）
    static constexpr float ChromeHeight = 150.f;  // 標題、篩選、頁尾、輸入列、拖曳把手與邊距佔的高度
    static constexpr int32 ArchiveMax = 5000;     // 「載入更早的」一次最多讀幾筆

    /** 按了標題上的「收起」或點了動態區（平常模式）時呼叫；由控制器綁定切換 */
    FOnActivityFeedToggle OnToggleRequested;

    /** 玩家按 Enter 送出訊息時呼叫（已去頭尾空白、非空） */
    FOnActivityChatSend OnChatSend;
    /** 輸入框取得／失去鍵盤焦點時呼叫 */
    FOnActivityChatFocus OnChatFocus;

    void SetExpanded(bool bInExpanded);
    bool IsExpanded() const { return bExpanded; }
    /** 把鍵盤焦點放進輸入框（晚一兩幀執行，避免開啟用的那個 Enter 字元被輸入框吃掉） */
    void FocusInput();
    bool IsTyping() const { return bTyping; }
    TSharedPtr<SWidget> GetInputSlateWidget() const;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Dt) override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Ev) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& Ev) override;
    virtual FReply NativeOnMouseMove(const FGeometry& Geo, const FPointerEvent& Ev) override;
    virtual FReply NativeOnMouseWheel(const FGeometry& Geo, const FPointerEvent& Ev) override;

private:
    UFUNCTION() void OnCloseClicked();
    UFUNCTION() void OnLoadEarlierClicked();
    UFUNCTION() void OnJumpLatestClicked();
    UFUNCTION() void OnSendClicked();
    UFUNCTION() void OnInputCommitted(const FText& Text, ETextCommit::Type CommitMethod);
    void SubmitInput();
    void ApplyHeight();                    // 依 ExpandedHeight 設定視窗大小與顯示行數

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
    UPROPERTY() TObjectPtr<UHorizontalBox> InputRow;
    UPROPERTY() TObjectPtr<UEditableTextBox> InputBox;
    UPROPERTY() TObjectPtr<UButton>        SendButton;
    UPROPERTY() TObjectPtr<UBorder>        ResizeHandle;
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
    // 聊天室尺寸與拖曳伸縮
    float  ExpandedHeight = DefaultExpandedHeight;
    int32  VisibleLines = 16;           // 目前實際顯示的行數（由高度決定，≤ MaxViewLines）
    bool   bResizing = false;
    float  ResizeStartScreenY = 0.f, ResizeStartHeight = 0.f;
    // 輸入焦點
    bool   bTyping = false;
    int32  PendingFocusFrames = 0;
};
