#include "UNPCDialogueWidget.h"
#include "UiAnimator.h"
#include "USpeechSubsystem.h"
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
#include "DiagLog.h"

TWeakObjectPtr<UNPCDialogueWidget> UNPCDialogueWidget::Current;

UNPCDialogueWidget* UNPCDialogueWidget::Open(ASkillCreatorCharacter* Player, ANPCCharacter* NPC)
{
    if (!Player || !NPC) { SC_DECISION_CHANGE(UiExit, "UNPCDialogueWidget::Open", false, "Player_NPC", TEXT("")); return nullptr; }
    APlayerController* PC = Cast<APlayerController>(Player->GetController());
    if (!PC) { SC_DECISION_CHANGE(UiExit, "UNPCDialogueWidget::Open", false, "PC", TEXT("")); return nullptr; }

    CloseCurrent();
    UNPCDialogueWidget* W = CreateWidget<UNPCDialogueWidget>(PC, UNPCDialogueWidget::StaticClass());
    if (!W) { SC_DECISION_CHANGE(UiExit, "UNPCDialogueWidget::Open", false, "W", TEXT("")); return nullptr; }
    W->AddToViewport(60);
    UiPop::Open(W);
    W->Bind(NPC);
    Current = W;

    PC->SetShowMouseCursor(true);
    FInputModeGameAndUI Mode;
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    if (W->InputBox) Mode.SetWidgetToFocus(W->InputBox->TakeWidget());
    PC->SetInputMode(Mode);
    SC_DIAG(NPCUiDiag, Info, TEXT("開啟對話視窗：NPC=%s 對話中=%d 游標=%d 輸入框=%d"), *NPC->GetName(), (int32)NPC->bTalking, (int32)PC->bShowMouseCursor, W->InputBox ? 1 : 0);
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
        if (W->IsInViewport()) UiPop::Close(W);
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

    // 語音打字：按「語音」開麥克風，把聽到的話填進輸入框（還要自己按送出；語音辨識沒接上時按了會說明原因）
    MicButton = WidgetTree->ConstructWidget<UButton>();
    MicLabel = MakeText(WidgetTree, TEXT("語音"), 16, FLinearColor::White);
    MicButton->AddChild(MicLabel);
    MicButton->OnClicked.AddDynamic(this, &UNPCDialogueWidget::OnMicClicked);
    Row->AddChildToHorizontalBox(MicButton)->SetPadding(FMargin(8.f, 0.f, 0.f, 0.f));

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
    if (!InNPC) { SC_DECISION_CHANGE(UiExit, "UNPCDialogueWidget::Bind", false, "InNPC", TEXT("")); return; }
    if (TitleText) TitleText->SetText(FText::FromString(
        InNPC->Identity.Name.IsEmpty() ? TEXT("對話") : InNPC->Identity.Name));
    ReplyHandle = InNPC->OnReply.AddUObject(this, &UNPCDialogueWidget::HandleReply);
    EndedHandle = InNPC->OnTalkEnded.AddUObject(this, &UNPCDialogueWidget::HandleTalkEnded);
    AppendLine(TEXT("系統"), TEXT("你走近了對方。輸入想說的話。"), FLinearColor(0.6f, 0.6f, 0.65f));
    if (InputBox) InputBox->SetKeyboardFocus();
}

void UNPCDialogueWidget::AppendLine(const FString& Speaker, const FString& Text, const FLinearColor& Color)
{
    if (!LogBox) { SC_DECISION_CHANGE(UiExit, "UNPCDialogueWidget::AppendLine", false, "LogBox", TEXT("")); return; }
    LogBox->AddChild(MakeText(WidgetTree, FString::Printf(TEXT("%s：%s"), *Speaker, *Text), 16, Color));
    LogBox->ScrollToEnd();
}

void UNPCDialogueWidget::SendInput()
{
    if (!InputBox || bWaitingReply) { SC_DECISION_CHANGE(UiExit, "UNPCDialogueWidget::SendInput", false, "InputBox_bWaitingReply", TEXT("")); return; }
    const FString Msg = InputBox->GetText().ToString().TrimStartAndEnd();
    ANPCCharacter* N = NPC.Get();
    if (Msg.IsEmpty() || !N) { SC_DECISION_CHANGE(UiExit, "UNPCDialogueWidget::SendInput", false, "Msg_IsEmpty_N", TEXT("")); return; }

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
    SC_DIAG(NPCUiDiag, Warn, TEXT("對話視窗因 NPC 結束對話而關閉"));
    ReleaseInput();
    if (IsInViewport()) UiPop::Close(this);
    if (Current.Get() == this) Current.Reset();
}

void UNPCDialogueWidget::ReleaseInput()
{
    if (APlayerController* PC = GetOwningPlayer())
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

void UNPCDialogueWidget::OnMicClicked()
{
    // 按一下麥克風鍵開始說話，再按一次才把這段語音轉成文字填進輸入框（還要自己按送出）
    USpeechSubsystem* Speech = USpeechSubsystem::Get(this);
    if (bListening)
    {
        // 第二次按：結束錄音，開始辨識
        bTranscribing = true;
        bListening = false;
        MicLabel->SetText(FText::FromString(TEXT("辨識中…")));
        InputBox->SetHintText(FText::FromString(TEXT("正在把語音轉成文字…")));
        if (Speech) Speech->StopListening();
        SC_EXIT(UiExit, "UNPCDialogueWidget::OnMicClicked", "bListening");
        return;
    }
    if (bTranscribing) { SC_DECISION_CHANGE(UiExit, "UNPCDialogueWidget::OnMicClicked", false, "bTranscribing", TEXT("")); return; }
    FString Why;
    if (!Speech || !Speech->IsVoiceAvailable(Why))
    {
        AppendLine(TEXT("系統"), Why.IsEmpty() ? FString(TEXT("語音還不能用")) : Why, FLinearColor(0.9f, 0.7f, 0.4f));
        SC_EXIT(UiExit, "UNPCDialogueWidget::OnMicClicked", "Speech_Speech_IsVoiceAvailable_Why");
        return;
    }
    bListening = true;
    MicLabel->SetText(FText::FromString(TEXT("停止")));
    InputBox->SetHintText(FText::FromString(TEXT("錄音中…請說話，說完再按一次「停止」才會轉成文字")));
    TWeakObjectPtr<UNPCDialogueWidget> Weak(this);
    FSpeechListenParams P;   // 語言：遊戲語言（USpeechSubsystem::GameLanguageId；空＝自動判斷）
    P.bManualStop = true;    // 不用靜音自動結束；玩家再按一次才結束並轉文字
    P.MaxSeconds = 60.f;     // 上限；到了也自動結束
    Speech->Listen(P, [Weak](const FSpeechResult& R)
    {
        UNPCDialogueWidget* S = Weak.Get();
        if (!S) { SC_DECISION_CHANGE(UiExit, "UNPCDialogueWidget::OnMicClicked", false, "S", TEXT("")); return; }
        S->bListening = false;
        S->bTranscribing = false;
        S->MicLabel->SetText(FText::FromString(TEXT("語音")));
        S->InputBox->SetHintText(FText::FromString(TEXT("輸入想說的話，Enter 送出，Esc 離開")));
        if (R.bOk && !R.Text.IsEmpty()) S->InputBox->SetText(FText::FromString(R.Text));
        else S->AppendLine(TEXT("系統"), R.Error.IsEmpty() ? FString(TEXT("沒聽到聲音")) : R.Error, FLinearColor(0.9f, 0.7f, 0.4f));
    });
}

void UNPCDialogueWidget::OnSendClicked()  { SendInput(); }
void UNPCDialogueWidget::OnCloseClicked() { CloseCurrent(); }
void UNPCDialogueWidget::OnInputCommitted(const FText& /*Text*/, ETextCommit::Type Method)
{
    if (Method == ETextCommit::OnEnter) SendInput();
}

FReply UNPCDialogueWidget::NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key)
{
    if (Key.GetKey() == EKeys::Escape) { SC_EXIT(UiExit, "UNPCDialogueWidget::NativeOnKeyDown", "Key_GetKey_EKeys_Escape"); CloseCurrent(); return FReply::Handled(); }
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
