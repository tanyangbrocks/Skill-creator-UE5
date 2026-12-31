#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "UStyleAClickFXWidget.generated.h"

class UTexture2D;
class UMaterialInstanceDynamic;

// Style A 點擊特效（GPT 包 StyleA-click-v1「點破靈墨」）。全螢幕、不吃點擊，左鍵按下時在點擊點播 650ms 分層動畫。
// 曲線與時間照包內 ANIMATION.md／runtime.js；尺寸與水波資料由 ClickFXConfig.h（gen_clickfx_header.py 從 config.json 產生）。
// 繪製：Tick 算好每層的位置／縮放／角度／透明度，NativePaint 只負責畫（FSlateDrawElement）；三道筆絲用 M_UI_ClickInk 材質（進度遮罩顯露＋回捲位移）。
// 第一階段不含底層折射（需可採樣畫面），只畫輪廓水波；見 docs/plan-動畫包匯入.md。
UCLASS()
class SKILLCREATORRUNTIME_API UStyleAClickFXWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    /** 左鍵按下：ScreenPos 是 Slate 絕對座標（桌面像素）；widget 在下一個 Tick 轉成自己的區域座標。 */
    void SpawnAtScreen(const FVector2D& ScreenPos);
    /** 清空事件池（換頁／關閉時） */
    void ClearAll();
    bool HasLiveEvents() const { return Events.Num() > 0; }

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
        FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
    struct FEvent
    {
        double StartMs = 0.0;
        FVector2f Pos = FVector2f::ZeroVector;
        bool bLocal = false;          // Pos 是否已轉成區域座標
        int32 Variant = 0;
        int32 Serial = 0;
        int32 Slot = 0;               // 筆絲 MID 池位置（0..EventPoolCap-1）
        double FgRetireMs = -1.0;
        double WaterRetireMs = -1.0;
    };
    struct FDraw
    {
        const FSlateBrush* Brush = nullptr;
        FVector2f TopLeft = FVector2f::ZeroVector;
        FVector2f Size = FVector2f::ZeroVector;
        float AngleRad = 0.f;
        FVector2f RotPt = FVector2f::ZeroVector;
        float Alpha = 1.f;
    };
    struct FRing { FVector2f Center; float Radius; float Alpha; };
    struct FTrail { TArray<FVector2f> Pts; float Alpha; float Thickness; };
    struct FLayer { TArray<FRing> Rings; TArray<FTrail> Trails; TArray<FDraw> Draws; };

    void BuildEvent(const FEvent& E, double NowMs, FLayer& Out);
    void LogOnce(const FGeometry& G);

    UPROPERTY() TArray<TObjectPtr<UTexture2D>> ArtTex;
    UPROPERTY() TArray<TObjectPtr<UTexture2D>> MaskTex;            // C04／C05／C06 進度遮罩
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> InkMid; // EventPoolCap × 3
    TArray<FSlateBrush> ArtBrush;
    TArray<FSlateBrush> InkBrush;

    TArray<FEvent> Events;
    TArray<FLayer> Layers;   // 與 Events 一一對應（Tick 重建）
    int32 SerialCounter = 0;
    uint32 SlotMask = 0;
    bool bLogged = false;
    int32 LastLoggedEvents = -1;
};
