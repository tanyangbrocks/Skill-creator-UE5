#include "UChantInputWidget.h"
#include "UiAnimator.h"
#include "SkillChant.h"
#include "USpeechSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Misc/App.h"
#include "GameFramework/InputSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericApplication.h"
#include "Engine/GameViewportClient.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

// 長按偵測：在 Slate 把按鍵交給輸入框之前先看到（輸入框會吃掉打字的按鍵）。
// 要求「所有取消鍵同時按住」連續超過門檻；打字時的單次按放不會觸發，按住不放的連發才會。
class FChantKeyWatcher : public IInputProcessor
{
public:
    TArray<FKey> Keys;
    TFunction<void()> OnLongPress;
    double Threshold = 1.0;
    bool bFired = false;

    // 實體按鍵狀態：輸入法（中日韓）組字時按鍵會變成 VK_PROCESSKEY，Slate 收不到 U／I／O／P 的按下事件，
    // 所以另外直接問系統這個鍵現在是不是被按住（只在視窗是前景時有效）。
    static bool PhysicallyDown(const FKey& K)
    {
#if PLATFORM_WINDOWS
        const uint32* KeyCode = nullptr; const uint32* CharCode = nullptr;
        FInputKeyManager::Get().GetCodesFromKey(K, KeyCode, CharCode);
        if (KeyCode) return (::GetAsyncKeyState((int)*KeyCode) & 0x8000) != 0;
#endif
        return false;
    }
    virtual void Tick(const float, FSlateApplication& App, TSharedRef<ICursor>) override
    {
        if (Keys.Num() == 0 || bFired) return;
        const bool bForeground = App.GetActiveTopLevelWindow().IsValid();
        bool bAll = true;
        for (const FKey& K : Keys)
        {
            const bool bDown = Down.Contains(K) || (bForeground && PhysicallyDown(K));
            if (!bDown) { bAll = false; break; }
        }
        const double Now = FApp::GetCurrentTime();
        if (Now - LastLog >= 0.5 && (bAll || HoldStart >= 0.0))
        {
            LastLog = Now;
            UE_LOG(LogTemp, Log, TEXT("[ChantDiag] 長按偵測：全部按住=%d 已按住=%.2f秒 門檻=%.1f 前景視窗=%d 事件記錄的按下鍵數=%d"),
                   bAll ? 1 : 0, HoldStart >= 0.0 ? Now - HoldStart : 0.0, Threshold, bForeground ? 1 : 0, Down.Num());
        }
        if (!bAll) { HoldStart = -1.0; return; }
        if (HoldStart < 0.0) { HoldStart = Now; return; }
        if (Now - HoldStart >= Threshold)
        {
            bFired = true;
            UE_LOG(LogTemp, Log, TEXT("[ChantDiag] 長按達標，取消詠唱（按住 %.2f 秒）"), Now - HoldStart);
            if (OnLongPress) OnLongPress();
        }
    }
    virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& E) override { if (Keys.Contains(E.GetKey())) Down.Add(E.GetKey()); return false; }
    virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& E) override { Down.Remove(E.GetKey()); return false; }
    virtual const TCHAR* GetDebugName() const override { return TEXT("ChantKeyWatcher"); }
private:
    TSet<FKey> Down;
    double HoldStart = -1.0;
    double LastLog = 0.0;
};

UChantInputWidget* UChantInputWidget::OpenTyped(APlayerController* PC, const FString& Title, const FString& Target,
    const TArray<FKey>& CancelKeys, TFunction<void(bool)> OnDone)
{
    if (!PC) return nullptr;
    UChantInputWidget* W = CreateWidget<UChantInputWidget>(PC, UChantInputWidget::StaticClass());
    if (!W) return nullptr;
    W->Target = Target;
    W->CancelKeys = CancelKeys;
    W->OnDone = MoveTemp(OnDone);
    W->OwnerPC = PC;
    W->TitleText->SetText(FText::FromString(Title));
    W->HintText->SetText(FText::FromString(CancelKeys.Num() > 0 ? TEXT("輸入咒語後按 Enter；長按技能鍵可取消（MP 不退還）") : TEXT("輸入咒語後按 Enter")));
    W->AddToViewport(300);
    UiPop::Open(W);

    // 暫時接管鍵盤（2026-12-28 使用者要求）：不需要游標、不用先點輸入框，打字直接進輸入框。
    // 做法：只給介面的輸入模式（鍵盤全進介面）＋輸入框取得焦點＋游標維持隱藏；
    // 焦點在第一幀可能還設不上（視窗剛加入畫面、尚未排版），NativeTick 會一直重試到輸入框真的拿到焦點。
    PC->SetShowMouseCursor(false);
    FInputModeUIOnly Mode;
    Mode.SetWidgetToFocus(W->Edit->TakeWidget());
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PC->SetInputMode(Mode);
    W->Edit->SetKeyboardFocus();
    W->bWantFocus = true;
    UE_LOG(LogTemp, Log, TEXT("[ChantDiag] 開啟輸入詠唱視窗：取消鍵數=%d 咒語長度=%d 游標=%d 輸入框已有焦點=%d"),
           CancelKeys.Num(), Target.Len(), PC->bShowMouseCursor ? 1 : 0, W->Edit->HasKeyboardFocus() ? 1 : 0);

    if (CancelKeys.Num() > 0 && FSlateApplication::IsInitialized())
    {
        W->Watcher = MakeShared<FChantKeyWatcher>();
        W->Watcher->Keys = CancelKeys;
        W->Watcher->Threshold = LongPressSeconds;
        TWeakObjectPtr<UChantInputWidget> Weak(W);
        W->Watcher->OnLongPress = [Weak]() { if (UChantInputWidget* S = Weak.Get()) S->CancelBy(TEXT("詠唱取消了")); };
        FSlateApplication::Get().RegisterInputPreProcessor(W->Watcher);
    }
    return W;
}

UChantInputWidget* UChantInputWidget::OpenVoice(APlayerController* PC, const FString& Title, const FString& Target,
    const TArray<FKey>& CancelKeys, TFunction<void(bool)> OnDone)
{
    if (!PC) return nullptr;
    UChantInputWidget* W = CreateWidget<UChantInputWidget>(PC, UChantInputWidget::StaticClass());
    if (!W) return nullptr;
    W->bVoice = true;
    W->Target = Target;
    W->CancelKeys = CancelKeys;
    W->OnDone = MoveTemp(OnDone);
    W->OwnerPC = PC;
    W->TitleText->SetText(FText::FromString(Title));
    W->Edit->SetIsReadOnly(true);   // 發聲：這裡只顯示聽到的文字
    W->AddToViewport(300);
    UiPop::Open(W);
    if (CancelKeys.Num() > 0 && FSlateApplication::IsInitialized())
    {
        W->Watcher = MakeShared<FChantKeyWatcher>();
        W->Watcher->Keys = CancelKeys;
        W->Watcher->Threshold = LongPressSeconds;
        TWeakObjectPtr<UChantInputWidget> Weak(W);
        W->Watcher->OnLongPress = [Weak]() { if (UChantInputWidget* S = Weak.Get()) S->CancelBy(TEXT("詠唱取消了")); };
        FSlateApplication::Get().RegisterInputPreProcessor(W->Watcher);
    }
    W->ListenOnce();
    return W;
}

void UChantInputWidget::ListenOnce()
{
    if (bFinished) return;
    USpeechSubsystem* Speech = USpeechSubsystem::Get(this);
    if (!Speech) { Finish(false, TEXT("語音功能不能用")); return; }
    HintText->SetText(FText::FromString(TEXT("請唸出咒語…（長按技能鍵可取消，MP 不退還）")));
    FSpeechListenParams P;
    P.HintText = Target;   // 讓辨識引擎知道預期內容
    P.MaxSeconds = 8.f;
    TWeakObjectPtr<UChantInputWidget> Weak(this);
    Speech->Listen(P, [Weak](const FSpeechResult& R)
    {
        UChantInputWidget* S = Weak.Get();
        if (!S || S->bFinished) return;
        if (R.bOk && SkillChant::SpokenMatches(S->Target, R.Text)) { S->Finish(true, FString()); return; }
        S->Edit->SetText(FText::FromString(R.bOk ? R.Text : FString()));
        S->HintText->SetText(FText::FromString(R.bOk ? TEXT("聽到的和咒語不一樣，再唸一次（長按技能鍵可取消，MP 不退還）")
                                                      : (R.Error.IsEmpty() ? TEXT("沒聽到聲音，再唸一次") : *R.Error)));
        S->RetryTimer = 0.8f;   // 隔一下再聽，避免錯誤時瘋狂重試
    });
}

void UChantInputWidget::ShowNotice(APlayerController* PC, const FString& Text, float Seconds)
{
    if (!PC) return;
    UChantInputWidget* W = CreateWidget<UChantInputWidget>(PC, UChantInputWidget::StaticClass());
    if (!W) return;
    W->bFinished = true;
    W->TitleText->SetText(FText::FromString(Text));
    W->HintText->SetVisibility(ESlateVisibility::Collapsed);
    W->Edit->SetVisibility(ESlateVisibility::Collapsed);
    W->CloseTimer = Seconds;
    W->AddToViewport(300);
    UiPop::Open(W);
}

void UChantInputWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;

    Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Panel"));
    Panel->SetBrushColor(FLinearColor(0.03f, 0.05f, 0.12f, 0.92f));
    Panel->SetPadding(FMargin(18.f));
    Root->AddChild(Panel);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Panel->Slot))
    {
        S->SetAnchors(FAnchors(0.5f, 0.72f, 0.5f, 0.72f));
        S->SetAlignment(FVector2D(0.5, 0.0));
        S->SetSize(FVector2D(560.0, 150.0));
    }
    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Box"));
    Panel->SetContent(Box);

    TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Title"));
    { FSlateFontInfo F = TitleText->GetFont(); F.Size = 18; TitleText->SetFont(F); }
    TitleText->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.9f, 0.55f)));
    Box->AddChildToVerticalBox(TitleText);

    Edit = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("Edit"));
    Edit->OnTextCommitted.AddDynamic(this, &UChantInputWidget::HandleCommitted);
    if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(Edit)) S->SetPadding(FMargin(0.f, 10.f));

    HintText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Hint"));
    { FSlateFontInfo F = HintText->GetFont(); F.Size = 11; HintText->SetFont(F); }
    HintText->SetColorAndOpacity(FSlateColor(FLinearColor(0.7f, 0.75f, 0.85f)));
    Box->AddChildToVerticalBox(HintText);
}

void UChantInputWidget::NativeTick(const FGeometry& Geo, float Delta)
{
    Super::NativeTick(Geo, Delta);
    if (bWantFocus && !bFinished && !bVoice)
    {
        if (Edit->HasKeyboardFocus())
        {
            if (!bFocusLogged) { bFocusLogged = true; UE_LOG(LogTemp, Log, TEXT("[ChantDiag] 輸入框已取得鍵盤焦點（重試 %d 次）"), FocusTries); }
        }
        else
        {
            ++FocusTries;
            Edit->SetKeyboardFocus();
            if (FocusTries == 30 || FocusTries == 120)
                UE_LOG(LogTemp, Warning, TEXT("[ChantDiag] 輸入框仍沒有鍵盤焦點（已重試 %d 次）：目前焦點控制項=%s"), FocusTries,
                       FSlateApplication::IsInitialized() && FSlateApplication::Get().GetKeyboardFocusedWidget().IsValid()
                           ? *FSlateApplication::Get().GetKeyboardFocusedWidget()->GetTypeAsString() : TEXT("無"));
        }
    }
    if (RetryTimer > 0.f && !bFinished)
    {
        RetryTimer -= Delta;
        if (RetryTimer <= 0.f) ListenOnce();
    }
    if (CloseTimer > 0.f)
    {
        CloseTimer -= Delta;
        if (CloseTimer <= 0.f) UiPop::Close(this);
    }
}

void UChantInputWidget::NativeDestruct()
{
    if (Watcher.IsValid() && FSlateApplication::IsInitialized())
        FSlateApplication::Get().UnregisterInputPreProcessor(Watcher);
    Watcher.Reset();
    Super::NativeDestruct();
}

void UChantInputWidget::HandleCommitted(const FText& Text, ETextCommit::Type CommitType)
{
    if (bFinished || CommitType != ETextCommit::OnEnter) return;
    if (SkillChant::Matches(Target, Text.ToString()))
    {
        Finish(true, FString());
        return;
    }
    // 不對：清掉重來，仍可以一直重試（直到長按取消）
    HintText->SetText(FText::FromString(TEXT("不對，再試一次（長按技能鍵可取消，MP 不退還）")));
    Edit->SetText(FText::GetEmpty());
    Edit->SetKeyboardFocus();
}

void UChantInputWidget::CancelBy(const FString& Why)
{
    if (bFinished) return;
    Finish(false, Why);
}

void UChantInputWidget::CloseNow()
{
    bFinished = true;
    if (bVoice) if (USpeechSubsystem* S = USpeechSubsystem::Get(this)) S->StopListening();
    RestoreInput();
    UiPop::Close(this);
}

void UChantInputWidget::RestoreInput()
{
    if (Watcher.IsValid() && FSlateApplication::IsInitialized())
        FSlateApplication::Get().UnregisterInputPreProcessor(Watcher);
    Watcher.Reset();
    if (APlayerController* PC = OwnerPC.Get())
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

void UChantInputWidget::Finish(bool bSuccess, const FString& CancelText)
{
    if (bFinished) return;
    bFinished = true;
    if (bVoice) if (USpeechSubsystem* S = USpeechSubsystem::Get(this)) S->StopListening();
    RestoreInput();
    TFunction<void(bool)> Done = MoveTemp(OnDone);
    if (Done) Done(bSuccess);
    if (bSuccess) { RemoveFromParent(); return; }
    // 取消：當下跳出提示（技能已取消，不退 MP），一下子後自動消失
    TitleText->SetText(FText::FromString(CancelText.IsEmpty() ? TEXT("詠唱取消了") : CancelText));
    HintText->SetText(FText::FromString(TEXT("技能已取消，MP 不退還")));
    HintText->SetVisibility(ESlateVisibility::HitTestInvisible);
    Edit->SetVisibility(ESlateVisibility::Collapsed);
    CloseTimer = 1.8f;
}
