#pragma once
// A 風格「程序幾何」裝飾（v9 A.geo／A.mesh：細線多面體、菱片、斜環、淡波面）。
// 純程式畫細線，不擋點擊；位置與大小由呼叫端用 CanvasPanel 錨點決定。
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UUiGeoDecoWidget.generated.h"

UCLASS()
class SKILLCREATORRUNTIME_API UUiGeoDecoWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    enum EKind : int32 { WaveMesh = 0, Bipyramid = 1, TiltedRing = 2, Tetra = 3, Diamond = 4, Divider = 5, Particles = 6, Ellipsoid = 7, Sliver = 8 };

    /** 一次設定種類、色與動態速度；Phase 讓同頁多個裝飾不同步 */
    void Setup(EKind InKind, const FLinearColor& InTint, float InPhase = 0.f, float InSpin = 0.25f);

protected:
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
                              FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
                              bool bParentEnabled) const override;

private:
    int32 Kind = 0;
    FLinearColor Tint = FLinearColor(0.8f, 0.6f, 1.f, 0.5f);
    float Phase = 0.f;
    float Spin = 0.25f;
};
