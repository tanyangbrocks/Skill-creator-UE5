#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UVisionOverlayWidget.generated.h"

class UBackgroundBlur;
class UBorder;
class UImage;
class UTexture2D;

// 視覺類異常狀態的全螢幕疊層（設定：docs/設定-元素作用與克制.md §二）
//   視線遮蔽：霧 — 白霧＋模糊，很模糊但勉強看得見
//   視線遮蔽：黑 — 第 1 層約 15%、第 2 層約 30% 的不規則黑團，緩慢飄移；第 3 層會轉成失明（由狀態元件處理）
//   失明 — 畫面整片黑
// 疊層被 UPlayerHUDWidget 放在最底層，HUD（血條、技能列、狀態列）畫在它上面，所以 HUD 保留。
// 全部程式化建構，不需要任何 .uasset；黑團貼圖在執行期以程序化方式產生。
UCLASS()
class SKILLCREATORRUNTIME_API UVisionOverlayWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // 每幀由 HUD 傳入目前狀態（bFog：有霧；BlackLayers：0～3；bBlind：失明）
    void SetVisionState(bool bInFog, int32 InBlackLayers, bool bInBlind);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    UPROPERTY() TObjectPtr<UBackgroundBlur> FogBlur;
    UPROPERTY() TObjectPtr<UBorder>         FogTint;
    UPROPERTY() TObjectPtr<UImage>          BlackA;     // 第 1 層黑團
    UPROPERTY() TObjectPtr<UImage>          BlackB;     // 第 2 層黑團
    UPROPERTY() TObjectPtr<UBorder>         BlindCover;
    UPROPERTY() TObjectPtr<UTexture2D>      BlobTexA;
    UPROPERTY() TObjectPtr<UTexture2D>      BlobTexB;

    bool  bFogTarget   = false;
    int32 BlackTarget  = 0;
    bool  bBlindTarget = false;

    float FogAlpha    = 0.f;
    float BlackAAlpha = 0.f;
    float BlackBAlpha = 0.f;
    float BlindAlpha  = 0.f;
    float DriftTime   = 0.f;

    static UTexture2D* MakeBlobTexture(int32 Seed, int32 BlobCount);
};
