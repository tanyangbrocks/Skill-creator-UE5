#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UEmotionWidget.generated.h"

class UTextBlock;
class UEmotionComponent;

// 情緒面板（2026-12-31，docs/設定-情緒系統.md 第十節；未編譯未實測；注意：和「內部空間（舊名心象空間）」不是同一個東西）：放在角色面板的個人資訊頁。
// 八角圖（喜 樂 興 怒 厭 哀 懼 漠，對角線＝對立；對角兩點同時有值＝矛盾，對角線發亮）＋情緒名稱（含矛盾標籤）＋總強度＋占比＋心理側寫（定調一句＋最多兩句分層解釋）。
// 資料全部來自玩家 Pawn 的 UEmotionComponent，本面板不自己算。純 C++ 程式化建構。
UCLASS()
class SKILLCREATORRUNTIME_API UEmotionWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static constexpr float RadarSize = 260.f;   // 八角圖外框邊長（像素）

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Dt) override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
                              int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
    UPROPERTY() TObjectPtr<UTextBlock> TypeText;
    UPROPERTY() TObjectPtr<UTextBlock> InfoText;
    UPROPERTY() TObjectPtr<UTextBlock> ShareText;
    UPROPERTY() TObjectPtr<UTextBlock> ProfileText;
    float Shown[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };   // 畫面上的值（平滑追上真實值）
    float ConflictShown[4] = { 0, 0, 0, 0 };
    UEmotionComponent* FindComp() const;
};
