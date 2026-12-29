#pragma once
// A 風格 A14／A15 整頁「程序效果」：幾何線框、曲面網、斜環、星點。
// 數值全部來自 GPT「A14／A15 效果數值補訂 v1」（asset/inbox/gpt/StyleA-A14-A15-effects-v1），
// 由 scripts/ui-proc/gen_effects_header.py 轉成 Private/UiEffectsParams.generated.h；公式見該包 FORMULAS.md。
// 本控件只畫線，不擋點擊；覆蓋一個 1586×992 原圖座標的區域（SrcRect），由呼叫端用錨點放好。
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UUiFxPageWidget.generated.h"

UCLASS()
class SKILLCREATORRUNTIME_API UUiFxPageWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    /** Page：14 或 15；SrcRect＝(x,y,w,h)，此控件覆蓋的原圖區域 */
    void SetupPage(int32 InPage, const FVector4& InSrcRect);

protected:
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
                              FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
                              bool bParentEnabled) const override;

private:
    int32 Page = 14;
    FVector4 Src = FVector4(22.2, 16.9, 1544.8, 954.3);
    float T = 0.f;   // 面板可見累計秒（隱藏時不 Tick，自然凍結；切頁不重置）
};
