#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UStyleATitleArtWidget.generated.h"

class UImage;

/**
 * 標題「技能創造者」美術：GPT 標題包 v2（asset/inbox/gpt/SkillCreator_Title_Animation_Complete_v2）。
 * 2048x1024 父畫布上疊 22 個圖層實例（配置來自 layout.json，見 TitleArtLayers.inc），整塊由外層 ScaleBox 等比縮放。
 * 目前只做不需遮罩的動態：出場淡入、光輪旋轉、神祇／龍珠／光點呼吸、碎片與精靈漂浮。
 * 需要遮罩材質的效果（內紋游移、筆勢掃光、電路、支故障、裂口亮紋）尚未做。
 */
UCLASS()
class SKILLCREATORRUNTIME_API UStyleATitleArtWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static constexpr float CanvasW = 2048.f;
    static constexpr float CanvasH = 1024.f;
protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
private:
    struct FLayerRt { UImage* Img = nullptr; FString Id; FVector2D Base = FVector2D::ZeroVector; int32 Index = 0; };
    TArray<FLayerRt> Layers;
    float Time = 0.f;
    bool bLogged = false;
};
