#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ManaSlot.h"
#include "Styling/SlateBrush.h"
class UMaterialInstanceDynamic;
#include "UHpMpCircleWidget.generated.h"

// HP 圓形水缸 + MP 外環（NativePaint 程式化繪製，不需 WBP）
// HP：水位從底部往上填充（橫切弦掃描線）；MP：外環等分弧段，逆時針耗盡。
UCLASS(BlueprintType, Blueprintable)
class SKILLCREATORRUNTIME_API UHpMpCircleWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void UpdateHp(float HpPct, float MpPct);
    void UpdateManaSlots(const TArray<FManaSlot>& Slots);

protected:
    virtual void NativeOnInitialized() override;
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
        int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
    // 2026-12-29 UI 換皮：血球與 MP 環改用材質（M_UI_HpBlood／M_UI_MpArc，Domain=UI）。
    // 材質載不到時沿用下面原本的掃描線與弧段繪製。路徑暫時寫在 .cpp 常數（素材登記表 plan-asset-registry 尚未涵蓋 UI 材質）。
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BloodMID;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MpArcMID;
    FSlateBrush BloodBrush;
    FSlateBrush MpArcBrush;

    float             HpPercent  = 1.f;
    float             MpPercent  = 1.f;
    TArray<FManaSlot> ManaSlots;

    static FLinearColor SegColor(int32 Idx, const TArray<FManaSlot>& Slots);

    static void DrawArcSeg(FSlateWindowElementList& Out, int32 Layer,
        const FGeometry& Geo, FVector2D Center, float MidR, float Thickness,
        float A0, float A1, FLinearColor Col);
};
