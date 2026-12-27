#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UMapWidget.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;
class UMapComponent;

// 地圖畫面（M 開關；2026-12-27）：UI 由 C++ 建出。貼圖由 UMapComponent::Paint 每 0.5 秒重畫。
UCLASS()
class SKILLCREATORRUNTIME_API UMapWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void Bind(UMapComponent* InComp) { Comp = InComp; }
protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Delta) override;
private:
    UPROPERTY() TObjectPtr<UImage> MapImage;
    UPROPERTY() TObjectPtr<UTextBlock> InfoText;
    UPROPERTY() TObjectPtr<UTexture2D> Tex;
    TWeakObjectPtr<UMapComponent> Comp;
    float Accum = 99.f;
};
