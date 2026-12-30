#pragma once
// 流帶系統：沿一條路徑彎曲「身條」貼圖，尾端接「捲頭」（GPT StyleA-ribbon-kit-v1，接合約定見其 INTEGRATION.md）。
// 路徑控制點用示意圖座標（1586×992），控件依自身大小縮放。純裝飾，不擋點擊。
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UUiRibbonWidget.generated.h"

UCLASS()
class SKILLCREATORRUNTIME_API UUiRibbonWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    struct FConfig
    {
        TArray<FVector2f> Pts;                 // 路徑控制點（示意圖座標，由左到右）
        FName BodyKey = TEXT("R_body_med_v1"); // 身條貼圖（2048×256，橫向可平鋪）
        FName HeadKey = TEXT("R_head_single_v1");
        FVector2f HeadEntry = FVector2f(0.f, 474.f);   // 捲頭入口點（捲頭貼圖座標）；接合面在 x+120
        float WStart = 54.f, WMax = 120.f, WEnd = 56.32f, TPeak = 0.58f;   // 身條全畫布高度（示意圖像素）
        float HeadK = 0.22f;                   // 捲頭縮放（示意圖座標）
        float Opacity = 1.f;
    };
    void Setup(const FConfig& InConfig);

protected:
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
                              FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
                              bool bParentEnabled) const override;
private:
    FConfig Cfg;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> BodyTex;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> HeadTex;
    mutable FSlateBrush BodyBrush, HeadBrush;
};
