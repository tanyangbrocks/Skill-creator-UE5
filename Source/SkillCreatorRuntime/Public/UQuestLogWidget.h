#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UQuestLogWidget.generated.h"

class UScrollBox;
class UTextBlock;

// 任務日誌（2026-12-27 你定：按 R 開背包與裝備欄時出現的第三個面板）：可捲動列表，三頁（進行中／已完成／失敗與放棄），
// 點任務＝顯示詳情；〔追蹤〕（最多 3 個）、〔放棄〕。HUD 每次開啟與每 0.5 秒刷新。
UCLASS()
class SKILLCREATORRUNTIME_API UQuestLogWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void Refresh();
protected:
    virtual void NativeOnInitialized() override;
private:
    UPROPERTY() TObjectPtr<UScrollBox> List;
    UPROPERTY() TObjectPtr<UTextBlock> Detail;
    UPROPERTY() TObjectPtr<UTextBlock> Header;
    int32 Page = 0;            // 0 進行中、1 已完成、2 失敗與放棄
    FName SelectedId;
};

// HUD 追蹤條（右側最多 3 行）：「收集 木板 3/10」；完成的整條變金色
UCLASS()
class SKILLCREATORRUNTIME_API UQuestTrackerWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void Refresh();
protected:
    virtual void NativeOnInitialized() override;
private:
    UPROPERTY() TObjectPtr<UTextBlock> Lines;
    UPROPERTY() TObjectPtr<UTextBlock> WalletLine;   // 錢袋顯示（右上角）
};
