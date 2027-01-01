// 天氣畫面疊層（2027-01-01；docs/plan-天氣系統.md W2）：全螢幕的雨絲、雪花、沙塵、霧氣、閃電白閃與天色。
// 放在 HUD 最底層（同 UVisionOverlayWidget）；全部在 NativePaint 自己畫，不需要任何 .uasset。玩家在室內（頭頂有遮蔽）時淡出。
#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UWeatherOverlayWidget.generated.h"

UCLASS()
class SKILLCREATORRUNTIME_API UWeatherOverlayWidget : public UUserWidget
{
    GENERATED_BODY()
protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Dt) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
                              int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
private:
    struct FDrop { FVector2D P; float Speed, Len, Seed; };   // P、Len 是 0～1 的螢幕比例（Len 也以螢幕高度為比例）
    TArray<FDrop> Drops;
    float Spawn = 0.f;
    float PrecipIntensity = 0.f, OutdoorMix = 1.f, Haze = 0.f, Dim = 0.f, Flash = 0.f;
    int32 PrecipKind = 0;          // 1 雨、2 雪、3 沙塵
    FVector2D Wind = FVector2D::ZeroVector;   // 畫面上的風（比例／秒）
    float WindSpeed = 0.f;
    FLinearColor HazeColor = FLinearColor(0.8f, 0.8f, 0.85f, 1.f);
    float Time = 0.f;
    bool bBound = false;
    void OnLightning(float DistUnits);
};
