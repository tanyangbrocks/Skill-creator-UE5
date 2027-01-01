#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "UStyleAGrandTransitionWidget.generated.h"

class UTexture2D;

// 大轉場版本：標準版（無神手）／創世神版（光縫後雙手原位淡入）
enum class EGrandVariant : uint8 { Standard, Creator };

// Style A 大轉場「雲渡・靈墨開界」（GPT 包 StyleA-grand-transition-v1）。整個 Viewport 的覆層：
// 雲由左右湧入 → 350ms 遮滿舊畫面 → 此時呼叫 OnCovered（整合端在遮幕下換畫面，之後視為 commit）→ 沉入織界 → 目的畫面 ready 且 commit 後
// 才揭幕（光縫、神手、左右拉開）。事件狀態機與公式照包內 runtime.js、renderer.js、ANIMATION.md；網格／雲／收筆／幾何在拉開時
// 用「每行左右半幅壓縮」的連續變形（自訂頂點），不是整張縮放。同時只能有一個事件。
UCLASS()
class SKILLCREATORRUNTIME_API UStyleAGrandTransitionWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    /** 開始一次轉場。已有事件在進行回 false（不排隊）。
     *  OnCovered：遮滿（普通 350ms／低動態 120ms）後呼叫一次，整合端此時才換畫面；呼叫後自動視為 commit。
     *  IsReady：每幀輪詢，目的畫面資源與首個可呈現畫面都好了才回 true；空＝commit 後 3 幀即視為 ready。
     *  OnFinished：覆層移除時呼叫一次。 */
    bool Begin(EGrandVariant Variant, bool bReduced, TFunction<void()> OnCovered, TFunction<bool()> IsReady, TFunction<void()> OnFinished);
    bool IsActive() const { return bActive; }
    bool AssetsOk() const { return bAssetsOk; }

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
        FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
    struct FSample
    {
        float T = 0, Closed = 0, FilmMix = 0, CloudResidue = 1, CloudShift = 0, Mesh = 0, Seam = 0, Hand = 0, Overlay = 0, Geo = 0, Bloom = 0, Pull = 0, Tail = 0;
        bool bCovered = false, bReveal = false;
    };
    FSample Sample(double NowMs) const;
    void Finish();

    static constexpr int32 NumTex = 19;     // 0..13 原套件；14..18 為 R4 裂縫素材（可缺，缺就退回舊細線）
    UPROPERTY() TArray<TObjectPtr<UTexture2D>> Tex;
    FSlateBrush Br[NumTex];
    bool bAssetsOk = false;
    bool bRimOk = false;

    bool bActive = false;
    EGrandVariant Var = EGrandVariant::Standard;
    bool bReduced = false;
    double StartMs = 0.0;
    double VClockMs = 0.0;   // 虛擬時鐘（毫秒），每幀步進上限 66ms，見 NativeTick
    bool bCoverSent = false, bCommit = false, bReady = false;
    double CommitMs = 0.0, ReadyMs = 0.0;
    int32 FramesSinceCommit = 0;
    bool bLoggedReveal = false, bLoggedFirst = false;
    TFunction<void()> CoveredCb, FinishedCb;
    TFunction<bool()> ReadyFn;
    FSample Cur;
};
