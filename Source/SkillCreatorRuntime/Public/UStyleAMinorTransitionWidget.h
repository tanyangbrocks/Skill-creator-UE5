#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "UStyleAMinorTransitionWidget.generated.h"

class UOverlay;
class URetainerBox;
class UTexture2D;

// Style A 小轉場「靈墨輕拂」（GPT 包 StyleA-MinorTransition-v1）。
// 新舊兩個 View 疊在同一個 Overlay：舊的留在底層，新的放進 URetainerBox，用 M_UI_MinorWipe 沿前緣方向把新內容掃出來；
// 本 widget 蓋在最上層（同時擋住輸入），畫煙帶／亮絲／黑墨／飛白與幾何粒子。公式照 INTEGRATION.md 與 runtime/renderer.js。
// 同一個 widget 可重複使用；播放中又要播時先 FinishNow()。降級（動畫關閉、貼圖缺、版面還沒算好）一律直接換內容。
UCLASS()
class SKILLCREATORRUNTIME_API UStyleAMinorTransitionWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    enum class EMode : uint8 { Content, Full };

    /**
     * Stack：新舊 View 所在的 Overlay（舊的已在裡面）。EffectHost：本 widget 要蓋在哪個 Overlay 上（特效座標範圍＝該 Overlay 全區；
     * 內容版傳 Stack 自己，整頁版傳整頁根 Overlay）。Direction：+1 往前、−1 返回（前緣方向鏡射）。
     * OnFinished 在新 View 歸位後呼叫（降級直接換時也會立即呼叫），舊 View 的收尾（隱藏／移除）由呼叫端在這裡做。
     */
    void Play(UOverlay* Stack, UOverlay* EffectHost, UWidget* OldView, UWidget* NewView, EMode Mode, int32 Direction, TFunction<void()> OnFinished);
    /** 立刻結束進行中的轉場（新 View 歸位、呼叫 OnFinished）；沒在播什麼都不做 */
    void FinishNow();
    bool IsPlaying() const { return bPlaying; }

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
        FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
    struct FMetrics { float K, CX, CY, W, H, Start, End, Feather, ScreenW; };
    FMetrics ComputeMetrics(const FGeometry& G) const;
    float Distance(float T01, const FMetrics& M) const;
    void Instant(UOverlay* Stack, UWidget* OldView, UWidget* NewView, TFunction<void()>& OnFinished);

    UPROPERTY() TArray<TObjectPtr<UTexture2D>> LayerTex;
    UPROPERTY() TObjectPtr<UTexture2D> AtlasTex;
    UPROPERTY() TObjectPtr<UMaterialInterface> WipeMat;
    UPROPERTY() TObjectPtr<UOverlay> StackW;
    UPROPERTY() TObjectPtr<UOverlay> HostW;
    UPROPERTY() TObjectPtr<UWidget> OldW;
    UPROPERTY() TObjectPtr<UWidget> NewW;
    UPROPERTY() TObjectPtr<URetainerBox> Retainer;
    TArray<FSlateBrush> LayerBrush;
    TArray<FSlateBrush> AtlasBrush;      // 4 格
    TFunction<void()> Finished;

    bool bPlaying = false;
    bool bAssetsOk = false;
    EMode CurMode = EMode::Content;
    int32 Dir = 1;
    double StartMs = 0.0;
    float TimeMs = 0.f;
    bool bLoggedFirstTick = false;
};
