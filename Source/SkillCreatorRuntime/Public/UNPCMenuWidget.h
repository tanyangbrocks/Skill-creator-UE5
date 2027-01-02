#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UNPCMenuWidget.generated.h"

class ANPCCharacter;
class ASkillCreatorCharacter;
class UVerticalBox;
class UCanvasPanel;
class UTextBlock;
class UCallbackButton;

// NPC 互動選單（2026-12-27；docs/設定-貨幣與交易.md §十二）：右鍵 NPC 開啟，選項由行為資料的 MenuOptions 決定，
// 灰色條件見 NPCMenu::Availability。UI 由 C++ 在 NativeOnInitialized() 建出（不需要 .uasset）。
UCLASS()
class SKILLCREATORRUNTIME_API UNPCMenuWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    static UNPCMenuWidget* Open(ASkillCreatorCharacter* Player, ANPCCharacter* NPC);
    static void CloseCurrent(bool bEndTalk = true);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Delta) override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key) override;

private:
    UPROPERTY() TObjectPtr<UTextBlock>   TitleText;
    UPROPERTY() TObjectPtr<UCanvasPanel> RingPanel;   // 周圍一圈圓按鈕（每次 Rebuild 重建）
    UPROPERTY() TObjectPtr<UTextBlock>   MessageText;
    UPROPERTY() TObjectPtr<UVerticalBox> ConfirmBox;   // 委託的「接受／拒絕」按鈕

    TWeakObjectPtr<ANPCCharacter> NPC;
    TWeakObjectPtr<ASkillCreatorCharacter> Player;
    static TWeakObjectPtr<UNPCMenuWidget> Current;

    void Bind(ASkillCreatorCharacter* InPlayer, ANPCCharacter* InNPC);
    void Rebuild();
    void FitToViewport();       // 畫面太小時整盤等比縮小（版面以 960×960 設計像素寫）
    void HandleOption(FName OptionId);
    void SetMessage(const FString& Text, const FLinearColor& Color = FLinearColor(0.95f, 0.92f, 0.8f));
    void ReleaseInput();
    void ShowOfferButtons();    // 有待接受的委託時顯示「接受委託」「拒絕」
    void ClearOfferButtons();
};
