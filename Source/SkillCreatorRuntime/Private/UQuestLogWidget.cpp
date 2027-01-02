#include "UQuestLogWidget.h"
#include "DiagLog.h"
#include "UQuestSubsystem.h"
#include "UGameClockSubsystem.h"
#include "UWalletComponent.h"
#include "Currency.h"
#include "WorldScale.h"
#include "ASkillCreatorCharacter.h"
#include "UCallbackButton.h"
#include "ItemRegistry.h"
#include "SlateBrushHelpers.h"
#include "UiStyleAssets.h"
#include "Components/Image.h"
#include "Components/CanvasPanelSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/ScrollBox.h"
#include "GameFramework/PlayerController.h"

static UTextBlock* QText(UWidgetTree* Tree, const FString& S, int32 Size, const FLinearColor& Col)
{
    UTextBlock* T = Tree->ConstructWidget<UTextBlock>();
    T->SetText(FText::FromString(S));
    FSlateFontInfo F = T->GetFont(); F.Size = Size; T->SetFont(F);
    T->SetColorAndOpacity(FSlateColor(Col));
    T->SetAutoWrapText(true);
    return T;
}

void UQuestLogWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;

    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
    Panel->SetBrush(MakeSolidBrush(FLinearColor(0.05f, 0.07f, 0.10f, 0.92f)));
    Panel->SetPadding(FMargin(10.f));
    Root->AddChild(Panel);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Panel->Slot))
    {
        S->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));   // 左側（背包在中間、裝備欄在右側，日誌放左側成為第三個面板）
        S->SetPosition(FVector2D(20.f, 175.f));
        S->SetSize(FVector2D(340.f, 440.f));
    }
    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
    Panel->SetContent(UiStyle::WrapWithFrame(WidgetTree, Col, 10.f));   // 外框是面板的子元件；面板 Padding 10，外擴 10 讓框貼著面板邊
    Header = QText(WidgetTree, TEXT("任務日誌"), 14, FLinearColor(0.85f, 0.95f, 0.8f));
    Col->AddChildToVerticalBox(Header);

    UHorizontalBox* Tabs = WidgetTree->ConstructWidget<UHorizontalBox>();
    Col->AddChildToVerticalBox(Tabs)->SetPadding(FMargin(0.f, 4.f));
    const TCHAR* Names[] = { TEXT("進行中"), TEXT("已完成"), TEXT("失敗/放棄") };
    for (int32 i = 0; i < 3; ++i)
    {
        UCallbackButton* B = WidgetTree->ConstructWidget<UCallbackButton>();
        B->AddChild(QText(WidgetTree, Names[i], 13, FLinearColor::White));
        B->Init([this, i]() { Page = i; SelectedId = NAME_None; Refresh(); });
        Tabs->AddChildToHorizontalBox(B)->SetPadding(FMargin(2.f, 0.f));
    }
    List = WidgetTree->ConstructWidget<UScrollBox>();
    USizeBox* LB = WidgetTree->ConstructWidget<USizeBox>();
    LB->SetHeightOverride(170.f);
    LB->AddChild(List);
    Col->AddChildToVerticalBox(LB);
    Detail = QText(WidgetTree, TEXT(""), 13, FLinearColor(0.95f, 0.92f, 0.8f));
    Col->AddChildToVerticalBox(Detail)->SetPadding(FMargin(0.f, 6.f));
}

void UQuestLogWidget::Refresh()
{
    if (!List) { SC_EXIT(RuntimeExit, "UQuestLogWidget::Refresh", "List"); return; }
    UQuestSubsystem* QS = UQuestSubsystem::Get(this);
    ASkillCreatorCharacter* P = GetOwningPlayer() ? Cast<ASkillCreatorCharacter>(GetOwningPlayer()->GetPawn()) : nullptr;
    if (!QS) { SC_EXIT(RuntimeExit, "UQuestLogWidget::Refresh", "QS"); return; }
    QS->ExpireOverdue(QS->NowTick());
    List->ClearChildren();
    auto InPage = [this](const FQuestInstance& Q)
    {
        if (Page == 0) { SC_EXIT(RuntimeExit, "UQuestLogWidget::Refresh", "Page_0"); return Q.State == EQuestState::Active; }
        if (Page == 1) { SC_EXIT(RuntimeExit, "UQuestLogWidget::Refresh", "Page_1"); return Q.State == EQuestState::Completed; }
        return Q.State == EQuestState::Failed || Q.State == EQuestState::Abandoned;
    };
    auto Bag = [P](EItemId I) { return UQuestSubsystem::CountInBag(P, I); };
    int32 Shown = 0;
    for (const FQuestInstance& Q : QS->Quests)
    {
        if (!InPage(Q)) { SC_EXIT(RuntimeExit, "UQuestLogWidget::Refresh", "InPage_Q"); continue; }
        ++Shown;
        const bool bDone = Q.State == EQuestState::Active && Quest::AllDone(Q, Bag);
        UCallbackButton* B = WidgetTree->ConstructWidget<UCallbackButton>();
        B->AddChild(QText(WidgetTree, FString::Printf(TEXT("%s%s%s"), Q.bTracked ? TEXT("★ ") : TEXT(""), *Q.Title, bDone ? TEXT("　【可交付】") : TEXT("")), 13,
                          bDone ? FLinearColor(1.f, 0.85f, 0.3f) : FLinearColor::White));
        const FName Id = Q.Id;
        B->Init([this, Id]() { SelectedId = Id; Refresh(); });
        List->AddChild(B);
    }
    if (Header) Header->SetText(FText::FromString(FString::Printf(TEXT("任務日誌　進行中 %d 個（追蹤 %d/%d）"), QS->ActiveCount(), QS->TrackedCount(), Quest::MaxTracked)));

    FString D;
    if (const FQuestInstance* Sel = QS->Find(SelectedId))
    {
        D = Quest::Describe(*Sel, Bag);
        if (Sel->DeadlineTick > 0 && Sel->State == EQuestState::Active)
        {
            const float DaysLeft = static_cast<float>(Sel->DeadlineTick - QS->NowTick()) / UGameClockSubsystem::TicksPerDay;
            D += FString::Printf(TEXT("\n  時限：剩 %.1f 遊戲日"), FMath::Max(0.f, DaysLeft));
        }
    }
    else D = Shown == 0 ? TEXT("（這一頁沒有任務）") : TEXT("點一個任務看詳情");
    if (Detail) Detail->SetText(FText::FromString(D));

    // 選到進行中的任務：追蹤／放棄鈕（放在詳情下方，每次重建）
    if (QS->Find(SelectedId) && QS->Find(SelectedId)->State == EQuestState::Active)
    {
        UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        UCallbackButton* T = WidgetTree->ConstructWidget<UCallbackButton>();
        T->AddChild(QText(WidgetTree, QS->Find(SelectedId)->bTracked ? TEXT("取消追蹤") : TEXT("追蹤"), 13, FLinearColor::White));
        const FName Id = SelectedId;
        T->Init([this, QS, Id]() { if (FQuestInstance* Q = QS->Find(Id)) QS->SetTracked(Id, !Q->bTracked); Refresh(); });
        Row->AddChildToHorizontalBox(T)->SetPadding(FMargin(2.f));
        UCallbackButton* A = WidgetTree->ConstructWidget<UCallbackButton>();
        A->AddChild(QText(WidgetTree, TEXT("放棄"), 13, FLinearColor(1.f, 0.6f, 0.6f)));
        A->Init([this, QS, Id]() { QS->Abandon(Id); SelectedId = NAME_None; Refresh(); });
        Row->AddChildToHorizontalBox(A)->SetPadding(FMargin(2.f));
        List->AddChild(Row);   // 放在列表最後（簡化）
    }
}

// ── 追蹤條 ─────────────────────────────────────────────────────────────────
void UQuestTrackerWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;
    Lines = QText(WidgetTree, TEXT(""), 13, FLinearColor(0.95f, 0.95f, 0.85f));
    Lines->SetJustification(ETextJustify::Right);
    Root->AddChild(Lines);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Lines->Slot))
    {
        S->SetAnchors(FAnchors(1.f, 0.f, 1.f, 0.f));
        S->SetAlignment(FVector2D(1.f, 0.f));
        S->SetPosition(FVector2D(-20.f, 380.f));
        S->SetSize(FVector2D(300.f, 100.f));
    }
    WalletLine = QText(WidgetTree, TEXT(""), 14, FLinearColor(0.95f, 0.85f, 0.45f));
    WalletLine->SetJustification(ETextJustify::Right);
    Root->AddChild(WalletLine);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(WalletLine->Slot))
    {
        S->SetAnchors(FAnchors(1.f, 0.f, 1.f, 0.f));
        S->SetAlignment(FVector2D(1.f, 0.f));
        S->SetPosition(FVector2D(-20.f, 350.f));
        S->SetSize(FVector2D(300.f, 24.f));
    }
}

void UQuestTrackerWidget::Refresh()
{
    UQuestSubsystem* QS = UQuestSubsystem::Get(this);
    ASkillCreatorCharacter* P = GetOwningPlayer() ? Cast<ASkillCreatorCharacter>(GetOwningPlayer()->GetPawn()) : nullptr;
    if (WalletLine && P && P->WalletComp)   // 錢袋顯示：大額用高階面額顯示（沒有錢就顯示 0）
        WalletLine->SetText(FText::FromString(TEXT("錢：") + FCurrencyRegistry::Describe(P->WalletComp->TotalVP())));
    if (!QS || !Lines) { SC_EXIT(RuntimeExit, "UQuestTrackerWidget::Refresh", "QS_Lines"); return; }
    if (P) QS->UpdateReach(FIntVector(P->GetPosition().X, P->GetPosition().Y, P->GetPosition().Z));
    auto Bag = [P](EItemId I) { return UQuestSubsystem::CountInBag(P, I); };
    FString Out; bool bAnyDone = false;
    for (const FQuestInstance& Q : QS->Quests)
    {
        if (Q.State != EQuestState::Active || !Q.bTracked) { SC_EXIT(RuntimeExit, "UQuestTrackerWidget::Refresh", "Q_State_EQuestState_Active_Q_bTracked"); continue; }
        const bool bDone = Quest::AllDone(Q, Bag);
        bAnyDone |= bDone;
        for (int32 i = 0; i < Q.Objectives.Num(); ++i)
        {
            const FQuestObjective& O = Q.Objectives[i];
            const int32 Have = O.Type == TEXT("Collect") ? FMath::Min(Bag(O.Item), O.Count) : (Q.Progress.IsValidIndex(i) ? Q.Progress[i] : 0);
            FString Verb = TEXT("擊敗"), Name = Quest::TargetName(O.Target);
            if (O.Type == TEXT("Collect")) { Verb = TEXT("收集"); Name = FItemRegistry::Get(O.Item).DisplayName.ToString(); }
            else if (O.Type == TEXT("Craft")) { Verb = TEXT("合成"); Name = FItemRegistry::Get(O.Item).DisplayName.ToString(); }
            else if (O.Type == TEXT("Gather")) Verb = TEXT("挖掘");
            else if (O.Type == TEXT("Reach")) { Verb = TEXT("前往"); Name = FString::Printf(TEXT("（%d, %d）"), FMath::RoundToInt(O.Pos.X / FMath::Max(1.f, WorldScale::Units(1.f))), FMath::RoundToInt(O.Pos.Z / FMath::Max(1.f, WorldScale::Units(1.f)))); }
            Out += FString::Printf(TEXT("%s %s %d/%d%s\n"), *Verb, *Name, Have, O.Count, bDone ? TEXT("（可交付）") : TEXT(""));
        }
    }
    Lines->SetText(FText::FromString(Out));
    Lines->SetColorAndOpacity(FSlateColor(bAnyDone ? FLinearColor(1.f, 0.85f, 0.3f) : FLinearColor(0.95f, 0.95f, 0.85f)));
}
