#include "UNPCDialogueWidget.h"
#include "ANPCCharacter.h"
#include "ASkillCreatorCharacter.h"
#include "SlateBrushHelpers.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/EditableText.h"
#include "Components/ScrollBox.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

TWeakObjectPtr<UNPCDialogueWidget> UNPCDialogueWidget::Current;

UNPCDialogueWidget* UNPCDialogueWidget::Open(ASkillCreatorCharacter* Player, ANPCCharacter* NPC)
{
    if (!Player || !NPC) return nullptr;
    APlayerController* PC = Cast<APlayerController>(Player->GetController());
    if (!PC) return nullptr;

    CloseCurrent();
    UNPCDialogueWidget* W = CreateWidget<UNPCDialogueWidget>(PC, UNPCDialogueWidget::StaticClass());
    if (!W) return nullptr;
    W->AddToViewport(60);
    W->Bind(NPC);
    Current = W;

    PC->SetShowMouseCursor(true);
    FInputModeGameAndUI Mode;
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    if (W->InputBox) Mode.SetWidgetToFocus(W->InputBox->TakeWidget());
    PC->SetInputMode(Mode);
    if (UGameViewportClient* GVC = W->GetWorld() ? W->GetWorld()->GetGameViewport() : nullptr)
        GVC->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);   // 同 HUD 面板：否則按鈕收不到 mouse-up
    return W;
}

void UNPCDialogueWidget::CloseCurrent()
{
    if (UNPCDialogueWidget* W = Current.Get())
    {
        W->ReleaseInput();
        if (ANPCCharacter* N = W->NPC.Get()) N->EndTalk();   // 會觸發 HandleTalkEnded → 移除 widget
        if (W->IsInViewport()) W->RemoveFromParent();
    }
    Current.Reset();
}

static UTextBlock* MakeText(UWidgetTree* Tree, const FString& S, int32 Size, const FLinearColor& Col)
{
    UTextBlock* T = Tree->ConstructWidget<UTextBlock>();
    T->SetText(FText::FromString(S));
    FSlateFontInfo F = T->GetFont(); F.Size = Size; T->SetFont(F);
    T->SetColorAndOpacity(FSlateColor(Col));
    T->SetAutoWrapText(true);
    return T;
}

void UNPCDialogueWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);

    // 底部對話框：寬 640、高 260，置中偏下
    UBorder* Root = WidgetTree->ConstructWidget<UBorder>();
    Root->SetBrush(MakeSolidBrush(FLinearColor(0.04f, 0.05f, 0.08f, 0.92f)));
    Root->SetPadding(FMargin(14.f));
    WidgetTree->RootWidget = Root;

    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
    Root->SetContent(Col);

    TitleText = MakeText(WidgetTree, TEXT("對話"), 20, FLinearColor(0.95f, 0.85f, 0.5f));
    Col->AddChildToVerticalBox(TitleText);

    LogBox = WidgetTree->ConstructWidget<UScrollBox>();
    USizeBox* LogSize = WidgetTree->ConstructWidget<USizeBox>();
    LogSize->SetMinDesiredWidth(640.f);
    LogSize->SetMinDesiredHeight(180.f);
    LogSize->SetMaxDesiredHeight(180.f);
    LogSize->AddChild(LogBox);
    UVerticalBoxSlot* LogSlot = Col->AddChildToVerticalBox(LogSize);
    LogSlot->SetPadding(FMargin(0.f, 8.f));

    UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    Col->AddChildToVerticalBox(Row);

    InputBox = WidgetTree->ConstructWidget<UEditableText>();
    InputBox->SetHintText(FText::FromString(TEXT("輸入想說的話，Enter 送出，Esc 離開")));
    InputBox->OnTextCommitted.AddDynamic(this, &UNPCDialogueWidget::OnInputCommitted);
    UHorizontalBoxSlot* InSlot = Row->AddChildToHorizontalBox(InputBox);
    InSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

    SendButton = WidgetTree->ConstructWidget<UButton>();
    SendButton->AddChild(MakeText(WidgetTree, TEXT("送出"), 16, FLinearColor::White));
    SendButton->OnClicked.AddDynamic(this, &UNPCDialogueWidget::OnSendClicked);
    Row->AddChildToHorizontalBox(SendButton)->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));

    CloseButton = WidgetTree->ConstructWidget<UButton>();
    CloseButton->AddChild(MakeText(WidgetTree, TEXT("離開"), 16, FLinearColor::White));
    CloseButton->OnClicked.AddDynamic(this, &UNPCDialogueWidget::OnCloseClicked);
    Row->AddChildToHorizontalBox(CloseButton)->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));

    SetAnchorsInViewport(FAnchors(0.5f, 1.f));
    SetAlignmentInViewport(FVector2D(0.5f, 1.f));
    SetPositionInViewport(FVector2D(0.f, -40.f), false);
}

void UNPCDialogueWidget::Bind(ANPCCharacter* InNPC)
{
    NPC = InNPC;
    if (!InNPC) return;
    if (TitleText) TitleText->SetText(FText::FromString(
        InNPC->Identity.Name.IsEmpty() ? TEXT("對話") : InNPC->Identity.Name));
    ReplyHandle = InNPC->OnReply.AddUObject(this, &UNPCDialogueWidget::HandleReply);
    EndedHandle = InNPC->OnTalkEnded.AddUObject(this, &UNPCDialogueWidget::HandleTalkEnded);
    AppendLine(TEXT("系統"), TEXT("你走近了對方。輸入想說的話。"), FLinearColor(0.6f, 0.6f, 0.65f));
    if (InputBox) InputBox->SetKeyboardFocus();
}

void UNPCDialogueWidget::AppendLine(const FString& Speaker, const FString& Text, const FLinearColor& Color)
{
    if (!LogBox) return;
    LogBox->AddChild(MakeText(WidgetTree, FString::Printf(TEXT("%s：%s"), *Speaker, *Text), 16, Color));
    LogBox->ScrollToEnd();
}

void UNPCDialogueWidget::SendInput()
{
    if (!InputBox || bWaitingReply) return;
    const FString Msg = InputBox->GetText().ToString().TrimStartAndEnd();
    ANPCCharacter* N = NPC.Get();
    if (Msg.IsEmpty() || !N) return;

    InputBox->SetText(FText::GetEmpty());
    AppendLine(TEXT("你"), Msg, FLinearColor(0.7f, 0.9f, 1.f));
    if (N->TriggerDialogue(Msg))
    {
        bWaitingReply = true;
        AppendLine(TEXT("系統"), TEXT("……"), FLinearColor(0.5f, 0.5f, 0.55f));
    }
    else
        AppendLine(TEXT("系統"), TEXT("對方沒有回應。"), FLinearColor(0.9f, 0.5f, 0.4f));
}

void UNPCDialogueWidget::HandleReply(const FString& Dialogue, const FString& /*Emotion*/)
{
    bWaitingReply = false;
    const ANPCCharacter* N = NPC.Get();
    AppendLine(N ? N->Identity.Name : TEXT("對方"), Dialogue, FLinearColor(1.f, 0.95f, 0.8f));
}

void UNPCDialogueWidget::HandleTalkEnded()
{
    // NPC 端結束（走太遠、受傷、死亡）：關閉介面
    ReleaseInput();
    if (IsInViewport()) RemoveFromParent();
    if (Current.Get() == this) Current.Reset();
}

void UNPCDialogueWidget::ReleaseInput()
{
    if (APlayerController* PC = GetOwningPlayerController())
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

void UNPCDialogueWidget::OnSendClicked()  { SendInput(); }
void UNPCDialogueWidget::OnCloseClicked() { CloseCurrent(); }
void UNPCDialogueWidget::OnInputCommitted(const FText& /*Text*/, ETextCommit::Type Method)
{
    if (Method == ETextCommit::OnEnter) SendInput();
}

FReply UNPCDialogueWidget::NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key)
{
    if (Key.GetKey() == EKeys::Escape) { CloseCurrent(); return FReply::Handled(); }
    return Super::NativeOnKeyDown(Geo, Key);
}

void UNPCDialogueWidget::NativeDestruct()
{
    if (ANPCCharacter* N = NPC.Get())
    {
        N->OnReply.Remove(ReplyHandle);
        N->OnTalkEnded.Remove(EndedHandle);
    }
    Super::NativeDestruct();
}
