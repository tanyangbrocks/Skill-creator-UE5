#include "UNPCMenuWidget.h"
#include "ANPCCharacter.h"
#include "ASkillCreatorCharacter.h"
#include "UNPCDialogueWidget.h"
#include "UTradeWidget.h"
#include "UCallbackButton.h"
#include "NPCInteract.h"
#include "SlateBrushHelpers.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

TWeakObjectPtr<UNPCMenuWidget> UNPCMenuWidget::Current;

static UTextBlock* MakeMenuText(UWidgetTree* Tree, const FString& S, int32 Size, const FLinearColor& Col)
{
    UTextBlock* T = Tree->ConstructWidget<UTextBlock>();
    T->SetText(FText::FromString(S));
    FSlateFontInfo F = T->GetFont(); F.Size = Size; T->SetFont(F);
    T->SetColorAndOpacity(FSlateColor(Col));
    T->SetAutoWrapText(true);
    return T;
}

UNPCMenuWidget* UNPCMenuWidget::Open(ASkillCreatorCharacter* Player, ANPCCharacter* NPC)
{
    if (!Player || !NPC) return nullptr;
    APlayerController* PC = Cast<APlayerController>(Player->GetController());
    if (!PC) return nullptr;
    CloseCurrent(/*bEndTalk=*/false);
    UNPCMenuWidget* W = CreateWidget<UNPCMenuWidget>(PC, UNPCMenuWidget::StaticClass());
    if (!W) return nullptr;
    W->AddToViewport(60);
    W->Bind(Player, NPC);
    Current = W;

    PC->SetShowMouseCursor(true);
    FInputModeGameAndUI Mode;
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PC->SetInputMode(Mode);
    if (UGameViewportClient* GVC = W->GetWorld() ? W->GetWorld()->GetGameViewport() : nullptr)
        GVC->SetMouseCaptureMode(EMouseCaptureMode::NoCapture);
    return W;
}

void UNPCMenuWidget::CloseCurrent(bool bEndTalk)
{
    if (UNPCMenuWidget* W = Current.Get())
    {
        W->ReleaseInput();
        if (bEndTalk) if (ANPCCharacter* N = W->NPC.Get()) N->EndTalk();
        if (W->IsInViewport()) W->RemoveFromParent();
    }
    Current.Reset();
}

void UNPCMenuWidget::ReleaseInput()
{
    if (APlayerController* PC = GetOwningPlayer())
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

void UNPCMenuWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);

    UBorder* Root = WidgetTree->ConstructWidget<UBorder>();
    Root->SetBrush(MakeSolidBrush(FLinearColor(0.04f, 0.05f, 0.08f, 0.94f)));
    Root->SetPadding(FMargin(16.f));
    WidgetTree->RootWidget = Root;

    USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(360.f);
    Root->SetContent(Size);

    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
    Size->AddChild(Col);

    TitleText = MakeMenuText(WidgetTree, TEXT(""), 20, FLinearColor(0.95f, 0.85f, 0.5f));
    Col->AddChildToVerticalBox(TitleText);

    ButtonBox = WidgetTree->ConstructWidget<UVerticalBox>();
    Col->AddChildToVerticalBox(ButtonBox)->SetPadding(FMargin(0.f, 8.f));

    MessageText = MakeMenuText(WidgetTree, TEXT(""), 14, FLinearColor(0.95f, 0.92f, 0.8f));
    Col->AddChildToVerticalBox(MessageText)->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));

    SetAnchorsInViewport(FAnchors(0.5f, 0.5f));
    SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
}

void UNPCMenuWidget::Bind(ASkillCreatorCharacter* InPlayer, ANPCCharacter* InNPC)
{
    Player = InPlayer;
    NPC = InNPC;
    if (InNPC)
    {
        InNPC->BeginTalk(InPlayer);   // 選單開著時 NPC 站著不動
        if (TitleText)
        {
            FString T = InNPC->Identity.Name.IsEmpty() ? FString(TEXT("對方")) : InNPC->Identity.Name;
            if (!InNPC->Identity.Role.IsEmpty()) T += TEXT("（") + InNPC->Identity.Role + TEXT("）");
            TitleText->SetText(FText::FromString(T));
        }
    }
    Rebuild();
}

void UNPCMenuWidget::Rebuild()
{
    if (!ButtonBox) return;
    ButtonBox->ClearChildren();
    ANPCCharacter* N = NPC.Get();
    if (!N) return;

    NPCMenu::FContext Ctx;
    Ctx.bHostileOrFleeing = N->GetNPCState() == ENPCState::Combat || N->GetNPCState() == ENPCState::Flee || N->bSparring;
    Ctx.bUnconscious = N->bUnconscious;
    Ctx.Affection = N->GetAffection();

    for (const FName& Id : N->Behavior.MenuOptions)   // 順序＝資料裡的順序
    {
        const FNPCMenuOptionDef* Def = NPCMenu::Find(Id);
        if (!Def) continue;
        const NPCMenu::FAvail Av = NPCMenu::Availability(Id, Ctx);
        FString Label = Def->Label.ToString();
        if (!Av.bEnabled && !Av.Reason.IsEmpty()) Label += TEXT("　") + Av.Reason.ToString();
        UCallbackButton* Btn = WidgetTree->ConstructWidget<UCallbackButton>();
        Btn->AddChild(MakeMenuText(WidgetTree, Label, 16, Av.bEnabled ? FLinearColor::White : FLinearColor(0.5f, 0.5f, 0.55f)));
        Btn->SetIsEnabled(Av.bEnabled);
        const FName OptionId = Id;
        Btn->Init([this, OptionId]() { HandleOption(OptionId); });
        ButtonBox->AddChildToVerticalBox(Btn)->SetPadding(FMargin(0.f, 2.f));
    }
}

void UNPCMenuWidget::SetMessage(const FString& Text, const FLinearColor& Color)
{
    if (!MessageText) return;
    MessageText->SetText(FText::FromString(Text));
    MessageText->SetColorAndOpacity(FSlateColor(Color));
}

void UNPCMenuWidget::HandleOption(FName Id)
{
    ANPCCharacter* N = NPC.Get();
    ASkillCreatorCharacter* P = Player.Get();
    if (!N || !P) { CloseCurrent(); return; }

    if (Id == TEXT("Leave")) { CloseCurrent(); return; }
    if (Id == TEXT("Talk"))
    {
        CloseCurrent(/*bEndTalk=*/false);
        UNPCDialogueWidget::Open(P, N);
        return;
    }
    if (Id == TEXT("Trade"))
    {
        CloseCurrent(/*bEndTalk=*/false);
        UTradeWidget::Open(P, N);
        return;
    }
    if (Id == TEXT("Inspect"))
    {
        bool bOk = false;
        const FString Text = N->DoInspect(P, bOk);
        SetMessage(Text, bOk ? FLinearColor(0.7f, 0.9f, 1.f) : FLinearColor(1.f, 0.8f, 0.5f));
        Rebuild();
        return;
    }
    if (Id == TEXT("Spar"))
    {
        bool bStarted = false;
        const FString Line = N->TrySpar(P, bStarted);
        if (bStarted)
        {
            if (GEngine) GEngine->AddOnScreenDebugMessage(9911, 3.f, FColor::Yellow, FString::Printf(TEXT("%s：%s（切磋開始，HP 降到 20%% 就結束）"), *N->Identity.Name, *Line));
            N->EndTalk();
            CloseCurrent(/*bEndTalk=*/false);
            return;
        }
        SetMessage(Line);
        return;
    }
    if (Id == TEXT("Threaten"))
    {
        const FString Line = N->DoThreaten(P);
        SetMessage(Line, FLinearColor(1.f, 0.85f, 0.6f));
        Rebuild();   // 嚇退或激怒後選項會變灰
        return;
    }
    SetMessage(TEXT("（尚未開放）"), FLinearColor(0.7f, 0.7f, 0.75f));
}

void UNPCMenuWidget::NativeTick(const FGeometry& Geo, float Delta)
{
    Super::NativeTick(Geo, Delta);
    // NPC 端結束對話（走太遠、受傷、死亡）→ 關掉選單
    ANPCCharacter* N = NPC.Get();
    if (!N || !N->IsAlive()) { CloseCurrent(false); return; }
    if (!N->bTalking && !N->bSparring) CloseCurrent(false);
}

FReply UNPCMenuWidget::NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key)
{
    if (Key.GetKey() == EKeys::Escape) { CloseCurrent(); return FReply::Handled(); }
    return Super::NativeOnKeyDown(Geo, Key);
}
