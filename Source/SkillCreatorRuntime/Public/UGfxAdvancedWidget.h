#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UGfxAdvancedWidget.generated.h"

class UCheckBox;
class UTextBlock;

// 畫面設定「進階」彈出面板（2027-01-01）：列出所有單項會影響畫面與效能的選項，每項一個開關。
// 資料與預設檔都在 FSkillGraphics（SkillGraphicsSettings.h 的 AdvancedOptions）；這裡只是介面。
// 玩家動過的項目存成「覆寫」，沒動過的項目照預設檔（低／中／高）處理，預設檔本身的內容不變。
UCLASS()
class SKILLCREATORRUNTIME_API UGfxAdvancedWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    // 開啟並置中顯示；已開著就關閉（開關切換）。OnClosed 在關閉時呼叫（設定頁用來更新預設檔文字）。
    static UGfxAdvancedWidget* Open(APlayerController* PC, TFunction<void()> OnClosed = nullptr);

protected:
    virtual void NativeOnInitialized() override;

private:
    struct FRow { FName Id; TObjectPtr<UCheckBox> Check = nullptr; };
    TArray<FRow> Rows;
    UPROPERTY() TObjectPtr<UTextBlock> SummaryText = nullptr;
    TArray<TObjectPtr<UCheckBox>> CheckObjs;   // 讓 GC 看得到
    bool bSyncing = false;
    TFunction<void()> ClosedCb;

    void Refresh();
    UFUNCTION() void OnAnyToggled(bool b);
    UFUNCTION() void OnResetClicked();
    UFUNCTION() void OnCloseClicked();
};
