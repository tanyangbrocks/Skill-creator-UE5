#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/SlateWrapperTypes.h"
#include "UNPCDialogueWidget.generated.h"

class ANPCCharacter;
class ASkillCreatorCharacter;
class UScrollBox;
class UEditableText;
class UTextBlock;
class UButton;

// 玩家與 NPC 的對話介面（M-NPC-5；docs/plan-npc-framework.md §三）。
// 右鍵 NPC → ANPCCharacter::Interact → Open()。UI 完全由 C++ 在 NativeOnInitialized() 建出（不需要 .uasset）。
// 玩家輸入一句話 → ANPCCharacter::TriggerDialogue → 大腦回覆 → OnReply 委派 → 加進對話紀錄。
UCLASS()
class SKILLCREATORRUNTIME_API UNPCDialogueWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    // 開啟（已有一個開著就先關掉）。回傳開啟的 widget
    static UNPCDialogueWidget* Open(ASkillCreatorCharacter* Player, ANPCCharacter* NPC);
    static void CloseCurrent();

    void Bind(ANPCCharacter* InNPC);
    void AppendLine(const FString& Speaker, const FString& Text, const FLinearColor& Color);

protected:
    virtual void NativeOnInitialized() override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key) override;
    virtual void NativeDestruct() override;

private:
    UPROPERTY() TObjectPtr<UTextBlock>    TitleText;
    UPROPERTY() TObjectPtr<UScrollBox>    LogBox;
    UPROPERTY() TObjectPtr<UEditableText> InputBox;
    UPROPERTY() TObjectPtr<UButton>       SendButton;
    UPROPERTY() TObjectPtr<UButton>       MicButton;   // 語音打字
    UPROPERTY() TObjectPtr<UTextBlock>    MicLabel;
    bool bListening = false;      // 錄音中
    bool bTranscribing = false;   // 已按停止、辨識中
    UPROPERTY() TObjectPtr<UButton>       CloseButton;

    TWeakObjectPtr<ANPCCharacter> NPC;
    FDelegateHandle ReplyHandle;
    FDelegateHandle EndedHandle;
    bool bWaitingReply = false;

    static TWeakObjectPtr<UNPCDialogueWidget> Current;

    UFUNCTION() void OnMicClicked();
    UFUNCTION() void OnSendClicked();
    UFUNCTION() void OnCloseClicked();
    UFUNCTION() void OnInputCommitted(const FText& Text, ETextCommit::Type Method);

    void SendInput();
    void HandleReply(const FString& Dialogue, const FString& Emotion);
    void HandleTalkEnded();
    void ReleaseInput();
};
