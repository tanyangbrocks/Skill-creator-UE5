#pragma once
#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "UFrameKitBox.generated.h"

class UTexture2D;
class SFrameKitBox;

// 外框零件組框（第六輪 Phase1）：依所在空間的實際大小即時組裝外框——角固定、邊只沿長度平鋪／裁切、裝飾依面板大小顯示或隱藏，
// 所以面板縮放、HUD 版面重排時框自動跟著。是面板的「子元件」（放在 Overlay 的 Fill 槽，不另放座標），符合 R6。
// 矩形與圓環兩種家族；貼圖 /Game/UI/StyleA/Parts/A_R6_*（scripts/ui-proc/import_r6.py）。
UCLASS()
class SKILLCREATORRUNTIME_API UFrameKitBox : public UWidget
{
    GENERATED_BODY()
public:
    UFrameKitBox();
    bool bRing = false;          // true＝圓環（直徑取短邊）
    int32 ForcedTier = -1;       // -1＝依短邊自動；0／1／2＝r12／r24／r48
    bool bMidDiamonds = true;
    bool bOrnaments = true;      // 右上如意、左下火焰尾
    bool bThickRing = false;

    UTexture2D* GetKitTexture(const FName& Piece);     // 依零件 Id（如 K1_corner_r24）取貼圖；沒有就回傳 nullptr（只記一次警告）
    static bool KitAvailable();                        // 至少角與邊貼圖載得到

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
    TSharedPtr<SFrameKitBox> Slate;
    UPROPERTY() TMap<FName, TObjectPtr<UTexture2D>> TexCache;
    TSet<FName> Missing;
    friend class SFrameKitBox;
};
