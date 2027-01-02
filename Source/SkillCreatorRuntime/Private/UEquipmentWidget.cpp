#include "UEquipmentWidget.h"
#include "DiagLog.h"
#include "UEquipmentComponent.h"
#include "UEquipmentSlotWidget.h"
#include "UInventoryWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "EquipmentSlot.h"
#include "ItemRegistry.h"
#include "ItemData.h"
#include "UiStyleAssets.h"
#include "Components/Image.h"
#include "Components/CanvasPanelSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "SlateBrushHelpers.h"

void UEquipmentWidget::SetInventoryTarget(UInventoryWidget* Target) { InventoryTarget = Target; }

void UEquipmentWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();

    const TArray<FEquipmentSlotDef>& Defs = FEquipmentSlotRegistry::GetAll();

    constexpr float PadX = 8.f, PadY = 8.f, RowH = 44.f, TitleH = 20.f;
    constexpr float PanelW = 8.f + 36.f + 4.f + 38.f + 4.f + 90.f + 8.f; // 對齊 UEquipmentSlotWidget 內部欄寬
    const float PanelH = PadY + TitleH + Defs.Num() * RowH + PadY;

    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;

    UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("EquipPanel"));
    Panel->SetBrush(MakeSolidBrush(FLinearColor(0.05f, 0.08f, 0.10f, 0.92f)));
    Panel->SetPadding(FMargin(0.f));
    Root->AddChild(Panel);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Panel->Slot))
    {
        S->SetAnchors(FAnchors(1.f, 0.f, 1.f, 0.f));
        S->SetPosition(FVector2D(-(PanelW + 8.f), 20.f));
        S->SetSize(FVector2D(PanelW, PanelH));
        S->SetAlignment(FVector2D::ZeroVector);
    }

    UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EquipContent"));
    Panel->AddChild(UiStyle::WrapWithFrame(WidgetTree, Content));   // 外框是面板的子元件，跟著面板位置與大小走

    UTextBlock* TitleLbl = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    TitleLbl->SetText(FText::FromString(TEXT("裝備欄  [X 關閉]")));
    {
        FSlateFontInfo F = TitleLbl->GetFont(); F.Size = 12; TitleLbl->SetFont(F);
    }
    TitleLbl->SetColorAndOpacity(FSlateColor(FLinearColor(0.75f, 0.90f, 0.75f)));
    if (UVerticalBoxSlot* S = Content->AddChildToVerticalBox(TitleLbl))
        S->SetPadding(FMargin(PadX, PadY, PadX, 4.f));

    SlotList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("SlotList"));
    Content->AddChildToVerticalBox(SlotList);

    SlotWidgets.Reset();
    for (const FEquipmentSlotDef& Def : Defs)
    {
        UEquipmentSlotWidget* SlotW = CreateWidget<UEquipmentSlotWidget>(this);
        SlotW->Setup(Def.Id, Def.DisplayName, [this](FName SlotId)
        {
            OnUnequipRequested.ExecuteIfBound(SlotId);
        });
        if (UVerticalBoxSlot* S = SlotList->AddChildToVerticalBox(SlotW))
            S->SetPadding(FMargin(PadX, 0.f, PadX, 0.f));
        SlotWidgets.Add(SlotW);
    }

    // 拖曳圖示（從裝備欄拖回背包時跟著滑鼠）
    DragIcon = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("EquipDragIcon"));
    DragIcon->SetBrush(MakeSolidBrush(FLinearColor(0.85f, 0.75f, 0.15f, 0.7f)));
    DragIcon->SetPadding(FMargin(0.f));
    DragIcon->SetVisibility(ESlateVisibility::Hidden);
    Root->AddChild(DragIcon);
    if (UCanvasPanelSlot* DS = Cast<UCanvasPanelSlot>(DragIcon->Slot))
    {
        DS->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
        DS->SetSize(FVector2D(30.f, 30.f));
    }

    // Tooltip（目前僅保留容器，內容由 Refresh 之外的 hover 邏輯後續填，跟原版行為一致先佔位）
    TooltipPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Tooltip"));
    TooltipPanel->SetBrush(MakeSolidBrush(FLinearColor(0.05f, 0.05f, 0.12f, 0.95f)));
    TooltipPanel->SetPadding(FMargin(8.f, 4.f));
    TooltipPanel->SetVisibility(ESlateVisibility::Hidden);
    Root->AddChild(TooltipPanel);

    TooltipText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
    {
        FSlateFontInfo F = TooltipText->GetFont(); F.Size = 12; TooltipText->SetFont(F);
    }
    TooltipText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.92f, 0.75f)));
    TooltipPanel->AddChild(TooltipText);
}

FName UEquipmentWidget::GetSlotUnderMouse() const
{
    APlayerController* PC = GetOwningPlayer();
    if (!PC || !IsVisible()) { SC_EXIT(RuntimeExit, "UEquipmentWidget::GetSlotUnderMouse", "PC_IsVisible"); return NAME_None; }
    float MX, MY;
    PC->GetMousePosition(MX, MY);
    const FVector2D MousePos(MX, MY);
    for (const TObjectPtr<UEquipmentSlotWidget>& W : SlotWidgets)
    {
        if (!W) { SC_EXIT(RuntimeExit, "UEquipmentWidget::GetSlotUnderMouse", "W"); continue; }
        const FGeometry Geo = W->GetCachedGeometry();
        const FVector2D Local = Geo.AbsoluteToLocal(MousePos);
        const FVector2D Size  = Geo.GetLocalSize();
        if (Local.X >= 0 && Local.Y >= 0 && Local.X < Size.X && Local.Y < Size.Y)
            { SC_EXIT(RuntimeExit, "UEquipmentWidget::GetSlotUnderMouse", "Local_X_0_Local_Y_0_Local_X_Size_X_Local_Y_Size_Y"); return W->GetSlotId(); }
    }
    return NAME_None;
}

void UEquipmentWidget::Refresh(const UEquipmentComponent* Equip)
{
    if (!Equip) { SC_EXIT(RuntimeExit, "UEquipmentWidget::Refresh", "Equip"); return; }
    const TArray<FEquipmentSlotDef>& Defs = FEquipmentSlotRegistry::GetAll();
    for (int32 i = 0; i < Defs.Num() && i < SlotWidgets.Num(); ++i)
    {
        CachedEquipped.Add(Defs[i].Id, Equip->GetEquipped(Defs[i].Id));
        if (SlotWidgets[i])
            SlotWidgets[i]->Refresh(Equip->GetEquipped(Defs[i].Id));
    }
}

void UEquipmentWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    APlayerController* PC = GetOwningPlayer();
    if (!PC) { SC_EXIT(RuntimeExit, "UEquipmentWidget::NativeTick", "PC"); return; }

    // 用 Slate 的滑鼠按鍵狀態輪詢（按鈕會吃掉按下事件，面板收不到）
    const bool bDown = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetPressedMouseButtons().Contains(EKeys::LeftMouseButton);
    float MX, MY; PC->GetMousePosition(MX, MY);
    const FVector2D Mouse(MX, MY);

    if (bDown && !bWasMouseDown && DragSlot.IsNone())
    {
        const FName Under = GetSlotUnderMouse();
        const EItemId* Eq = Under.IsNone() ? nullptr : CachedEquipped.Find(Under);
        if (Eq && *Eq != EItemId::None) { DragSlot = Under; DragStartPos = Mouse; bDragActive = false; }
    }
    if (!DragSlot.IsNone())
    {
        if (!bDragActive && FVector2D::Distance(Mouse, DragStartPos) > 6.f)
        {
            bDragActive = true;
            if (DragIcon) DragIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
        if (bDragActive && DragIcon)
            if (UCanvasPanelSlot* DS = Cast<UCanvasPanelSlot>(DragIcon->Slot))
                DS->SetPosition(Mouse - FVector2D(15.f, 15.f));
        if (!bDown)
        {
            if (bDragActive && InventoryTarget.IsValid())
            {
                const int32 Idx = InventoryTarget->GetSlotUnderMouse();
                if (Idx >= 0) OnUnequipDropRequested.ExecuteIfBound(DragSlot, Idx);
            }
            if (DragIcon) DragIcon->SetVisibility(ESlateVisibility::Hidden);
            DragSlot = NAME_None; bDragActive = false;
        }
    }
    bWasMouseDown = bDown;
}
