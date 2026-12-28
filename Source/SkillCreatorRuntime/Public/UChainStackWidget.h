#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UChainStackWidget.generated.h"

// 連鎖 UI（docs/plan-roadmap.md「連鎖系統 UI（對戰中）」；2026-12-28）：
// 只提供資訊，不降低操作門檻——顯示「誰宣告了什麼」與「剩餘窗口的時間條」；玩家用自己技能的按鍵直接連鎖，不彈選擇介面。
//  - 堆疊開著時：標題（連鎖 N／上限）、時間條（窗口越短消失越快）、每一層（最上面＝先結算；你＝青色、對方＝橘色）、提示
//  - 堆疊結算後：每一層的結果顯示 3 秒（結算、被無效化或打斷、被壓制）
// NativePaint 程式化繪製，每幀直接讀 UChainSubsystem（沒有資料時什麼都不畫）。
UCLASS()
class SKILLCREATORRUNTIME_API UChainStackWidget : public UUserWidget
{
    GENERATED_BODY()
protected:
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
};
