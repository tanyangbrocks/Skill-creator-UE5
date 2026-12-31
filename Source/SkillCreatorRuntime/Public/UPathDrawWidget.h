#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UPathDrawWidget.generated.h"

class UTextBlock;
class UBorder;

// 自訂路徑「臨時設置」的繪板（docs/設定-戰技與投射物修飾.md，2026-12-31）。
// 技能動作掛了〔自訂路徑：臨時設置〕時，發動前先彈出：在方塊裡按住左鍵畫一筆，放開就完成並發動；右鍵取消（MP 不退還，和詠唱一樣）。
// 遊戲不暫停、不減速；暫時顯示游標，結束後恢復。純 C++ 程式化建構，不需要 WBP。
// 座標：上＝面向前方；回傳的點為 (前 0～1，側 −1～1)，由 PathStroke 重採樣成最多 16 點。
UCLASS()
class SKILLCREATORRUNTIME_API UPathDrawWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    // OnDone：畫好＝帶路徑點；取消＝空陣列。回傳視窗（沒有玩家控制器回傳 nullptr）
    static UPathDrawWidget* Open(APlayerController* PC, TFunction<void(const TArray<FVector2D>& Path)> OnDone);
    void CancelBy(const FString& Why);   // 被打斷等：同右鍵取消

    static constexpr float BoardSize = 360.f;   // 方塊邊長（像素）【我補的】

protected:
    virtual void NativeOnInitialized() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
                              int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E) override;
    virtual FReply NativeOnMouseMove(const FGeometry& Geo, const FPointerEvent& E) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E) override;
    virtual void NativeTick(const FGeometry& Geo, float Delta) override;

private:
    FVector2D BoardOrigin(const FGeometry& Geo) const;   // 方塊左上角（本地座標）
    FVector2D ToNorm(const FGeometry& Geo, const FPointerEvent& E) const;
    void Finish(bool bOk, const FString& Text);
    void RestoreInput();

    UPROPERTY() TObjectPtr<UTextBlock> Hint;
    TArray<FVector2D> Pts;
    bool bDrawing = false, bFinished = false;
    float CloseTimer = -1.f;
    bool bPrevCursor = false;
    TFunction<void(const TArray<FVector2D>&)> OnDone;
    TWeakObjectPtr<APlayerController> OwnerPC;
};
