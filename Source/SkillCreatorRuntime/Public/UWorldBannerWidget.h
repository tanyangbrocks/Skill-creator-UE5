#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UWorldBannerWidget.generated.h"

class UBorder;
class UTextBlock;

// 世界重大事件的頂端橫幅（2027-01-02；docs/plan-事件播報系統.md）：有「世界」頻道且訊息表標了 bBanner 的訊息出現時，
// 在畫面上方中央淡入 0.4 秒、停 3.5 秒、淡出 1 秒；多則排隊依序顯示。文字與顏色跟聊天室一致（資料表決定）。
// 純 C++ 程式化建構（NativeOnInitialized），不需要 .uasset；完全穿透滑鼠。
UCLASS()
class SKILLCREATORRUNTIME_API UWorldBannerWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static constexpr float FadeIn = 0.4f, Hold = 3.5f, FadeOut = 1.0f;
    static constexpr float BannerWidth = 900.f, BannerHeight = 70.f;
protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Dt) override;
private:
    UPROPERTY() TObjectPtr<UBorder>    Panel;
    UPROPERTY() TObjectPtr<UTextBlock> Text;
    TArray<FString>      Queue;
    TArray<FLinearColor> QueueColor;
    uint64 LastTotal = 0;
    float  Elapsed = -1.f;   // <0＝目前沒有在顯示
};
