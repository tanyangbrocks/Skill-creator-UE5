#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "UStyleASkillTransitionWidget.generated.h"

class UTexture2D;

// Style A 技能面板進出場「靈圖展界」（GPT 包 StyleA-SkillTransition-v1）。
// 從圓球中心 O 展開一片 32×16 程序曲面膜（紫膜＋經緯線＋前緣亮脊＋幾何碎片＋回流亮點＋圓球＋收筆墨絲），
// 新面板（Dest）與舊頁（Old）的透明度由這裡依時間軸驅動。公式照包內 ANIMATION.md／DESIGN.md／runtime.js，
// 曲面用 FSlateDrawElement::MakeCustomVerts 畫，不拉伸整張 PNG。
// 播放期間本 widget 是 Visible（擋住輸入）；不在播時不在視窗上。
UCLASS()
class SKILLCREATORRUNTIME_API UStyleASkillTransitionWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    enum class EMode : uint8 { Enter, Exit };

    /**
     * Dest：技能面板（進入時從 0 淡入、退出時淡出到 0）。Old：舊頁（可為空；進入時 1−dest 淡出、退出時淡入）。
     * OriginAbs／bHasOrigin：圓球中心的螢幕絕對座標；沒有時進入用固定入口 O，退出沿用上次進入時定下的 O。
     * FlowPathsDesign：節點回流路徑（設計座標 1586×992，每條由節點到入口）；空＝用 fallback 弧線並記 log。
     * OnFinished：轉場結束（含降級、被 FinishNow 打斷）時呼叫一次；退出時在這裡才讓面板真的關閉。
     */
    void Play(EMode Mode, UWidget* Dest, UWidget* Old, FVector2D OriginAbs, bool bHasOrigin, TFunction<void()> OnFinished);
    void FinishNow();
    bool IsPlaying() const { return bPlaying; }

    /** 之後外掛提供真實節點與連線時，用這個餵進來（設計座標，每條路徑第一點為節點、最後一點為入口附近） */
    TArray<TArray<FVector2f>> FlowPathsDesign;

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
        FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
    struct FState { float P = 0, Fold = 0, Mem = 0, Dest = 0, Orb = 0, Flow = 0, Finish = 0; };
    FState StateAt(EMode M, float TMs) const;
    FVector2f Pt(float U, float V, const FState& S) const;   // 設計座標曲面點
    FVector2f ToLocal(const FVector2f& D) const { return LocOff + D * LocScale; }

    UPROPERTY() TObjectPtr<UTexture2D> TexMembrane;
    UPROPERTY() TObjectPtr<UTexture2D> TexRidge;
    UPROPERTY() TObjectPtr<UTexture2D> TexInk;
    UPROPERTY() TObjectPtr<UTexture2D> TexRing;
    UPROPERTY() TObjectPtr<UTexture2D> TexInterior;
    FSlateBrush BrMembrane, BrRidge, BrInk, BrRing, BrInterior;
    bool bAssetsOk = false;

    TWeakObjectPtr<UWidget> DestW, OldW;
    TFunction<void()> Finished;
    EMode CurMode = EMode::Enter;
    bool bPlaying = false;
    bool bFadeOnly = false;       // 資源缺或總開關關：150ms 純透明度切換
    bool bReady = false;          // 第一個有效版面幀才開始計時
    bool bPendingOrigin = false;
    FVector2D PendingOriginAbs = FVector2D::ZeroVector;
    bool bLoggedFirst = false;
    double StartSec = 0.0;
    float TimeMs = 0.f;
    // 版面（NativeTick 更新，NativePaint 用）
    FVector2f LocOff = FVector2f::ZeroVector;
    float LocScale = 1.f;
    FVector2f Origin = FVector2f(237.9f, 496.f);   // 設計座標；進入時定下，退出沿用
};
