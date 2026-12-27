#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UMapWidget.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;
class UMapComponent;
class UEditableText;
class UCallbackButton;

// 地圖畫面（M 開關；2026-12-27）：HUD 面板（UI 專用輸入模式、游標、再按 M 由按鍵轉送器關閉）。UI 由 C++ 建出。
// 左下：縮放（－ ＋、滾輪）；旁邊：新增標記（選圖樣、輸入名稱、點地圖放置，右鍵點標記刪除），類似文明 6 的標記。
UCLASS()
class SKILLCREATORRUNTIME_API UMapWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void Bind(UMapComponent* InComp);
    void RefreshNow();          // 開啟時立刻重畫

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Delta) override;
    virtual FReply NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Ev) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& Ev) override;
    virtual FReply NativeOnMouseMove(const FGeometry& Geo, const FPointerEvent& Ev) override;
    virtual void   NativeOnMouseLeave(const FPointerEvent& Ev) override;
    virtual FReply NativeOnMouseWheel(const FGeometry& Geo, const FPointerEvent& Ev) override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key) override;

private:
    UPROPERTY() TObjectPtr<UImage> MapImage;
    UPROPERTY() TObjectPtr<UTextBlock> InfoText;
    UPROPERTY() TObjectPtr<UTextBlock> ZoomText;
    UPROPERTY() TObjectPtr<UTextBlock> ToolText;
    UPROPERTY() TObjectPtr<UTexture2D> Tex;
    UPROPERTY() TObjectPtr<UEditableText> LabelBox;
    TWeakObjectPtr<UMapComponent> Comp;
    float Accum = 99.f;
    bool  bPlacing = false;      // 新增標記模式：點地圖放一個
    bool  bDragging = false;     // 左鍵拖曳平移中
    FVector2D DragLast = FVector2D::ZeroVector;
    UPROPERTY() TObjectPtr<class UVerticalBox> MarkerMenu;   // 「新增標記」展開的選單（名稱輸入框在上、類型清單在下）
    int32 PlaceType = 0;         // 選的圖樣

    bool  MouseToTile(const FGeometry& Geo, const FVector2D& ScreenPos, FIntPoint& OutTile, FVector2D& OutPx) const;
    void  UpdateTexts();
    void  CloseMap();
};
