#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PlacementShape.h"
#include "UShapeMenuWidget.generated.h"

class UButton;
class UTextBlock;

// 形狀選擇面板（N 鍵開關）：5 種放置形狀
UCLASS()
class SKILLCREATORRUNTIME_API UShapeMenuWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    EPlacementShape ActiveShape = EPlacementShape::Single;

    // 選擇形狀後通知 HUD
    TDelegate<void(EPlacementShape)> OnShapeSelected;
    TDelegate<void()>                OnCloseRequested;

    void SetActiveShape(EPlacementShape Shape);

    // 大小（格）：邊長／直徑，可為 0.5 等非整數；形狀選單下方一排按鈕選（2026-12-27）
    float ActiveSize = 1.f;
    TDelegate<void(float)> OnSizeSelected;
    void SetActiveSize(float SizeUnits);

protected:
    virtual void NativeOnInitialized() override;

private:
    static const int32 ShapeCount = 5;
    TObjectPtr<UButton>    ShapeButtons[ShapeCount];
    TObjectPtr<UTextBlock> ShapeButtonTexts[ShapeCount];
    TObjectPtr<UTextBlock> CurrentShapeLabel = nullptr;
    static const int32 SizeCount = 4;
    TObjectPtr<UButton>    SizeButtons[SizeCount];
    TObjectPtr<UTextBlock> SizeButtonTexts[SizeCount];
    static float SizeValue(int32 I);   // 0.5 / 1 / 2 / 3 格
    void SelectSize(float S);
    UFUNCTION() void OnSize0Clicked();
    UFUNCTION() void OnSize1Clicked();
    UFUNCTION() void OnSize2Clicked();
    UFUNCTION() void OnSize3Clicked();

    UFUNCTION() void OnShape0Clicked();
    UFUNCTION() void OnShape1Clicked();
    UFUNCTION() void OnShape2Clicked();
    UFUNCTION() void OnShape3Clicked();
    UFUNCTION() void OnShape4Clicked();
    UFUNCTION() void OnCloseClicked();

    void SelectShape(EPlacementShape S);
    void RefreshButtonHighlight();
    static FString ShapeName(EPlacementShape S);
};
