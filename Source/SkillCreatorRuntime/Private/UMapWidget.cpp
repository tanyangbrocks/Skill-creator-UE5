#include "UMapWidget.h"
#include "DiagLog.h"
#include "UMapComponent.h"
#include "UCallbackButton.h"
#include "ASkillCreatorCharacter.h"
#include "ASkillCreatorHUD.h"
#include "SlateBrushHelpers.h"
#include "UiStyleAssets.h"
#include "WorldScale.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/EditableText.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"

static UTextBlock* MapText(UWidgetTree* Tree, const FString& S, int32 Size, const FLinearColor& C)
{
    UTextBlock* T = Tree->ConstructWidget<UTextBlock>();
    T->SetText(FText::FromString(S));
    FSlateFontInfo F = T->GetFont(); F.Size = Size; T->SetFont(F);
    T->SetColorAndOpacity(FSlateColor(C));
    return T;
}

void UMapWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);

    Tex = UTexture2D::CreateTransient(UMapComponent::WindowCells, UMapComponent::WindowCells, PF_B8G8R8A8);
    Tex->Filter = TF_Nearest;
    Tex->NeverStream = true;
    Tex->UpdateResource();

    UBorder* Root = WidgetTree->ConstructWidget<UBorder>();
    Root->SetBrush(FSlateNoResource());   // 不要比外框大的深色底：外框九宮格自帶內底，示意圖外圍是透明
    Root->SetPadding(FMargin(10.f));
    // B 風格地圖外框（GPT 純外框，九宮格；layout.json：邊距 260/240/520/180、透明留邊約 86 px、縮 0.4 倍）
    UWidget* Framed = UiStyle::FrameOverlay(WidgetTree, Root, TEXT("B_map_outer_nine_v1"), FVector2D(1722.f, 1294.f), FVector4(203.f, 347.f, 331.f, 247.f), 0.4f, 80.f);
    if (Framed != Root) Root->SetPadding(FMargin(84.f, 96.f, 84.f, 70.f));
    WidgetTree->RootWidget = Framed;

    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
    // 內底：只鋪在外框內側（外框是純框、中間透明），顏色深藍黑、圓角，比外框小
    UBorder* Inner = WidgetTree->ConstructWidget<UBorder>();
    {
        FSlateBrush IB; IB.DrawAs = ESlateBrushDrawType::RoundedBox; IB.TintColor = FSlateColor(FLinearColor(0.02f, 0.025f, 0.06f, 0.92f));
        IB.OutlineSettings.CornerRadii = FVector4(10.f, 10.f, 10.f, 10.f); IB.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        Inner->SetBrush(IB); Inner->SetPadding(FMargin(8.f, 4.f));
    }
    Root->SetContent(Inner);
    Inner->SetContent(Col);
    Col->AddChildToVerticalBox(MapText(WidgetTree, TEXT("地圖（北在上）　M 或 Esc 關閉　滾輪縮放　左鍵拖曳平移"), 16, FLinearColor(0.85f, 0.95f, 0.8f)));

    USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
    // 示意圖 B_13：地圖區為橫長矩形（compare_panels.py 量得寬約遊戲的 1.6 倍、高 1.26 倍）；地圖貼圖維持正方形置中
    Box->SetWidthOverride(830.f); Box->SetHeightOverride(645.f);
    USizeBox* SquareBox = WidgetTree->ConstructWidget<USizeBox>();
    SquareBox->SetWidthOverride(645.f); SquareBox->SetHeightOverride(645.f);
    MapImage = WidgetTree->ConstructWidget<UImage>();
    FSlateBrush B; B.SetResourceObject(Tex); B.ImageSize = FVector2D(512.f, 512.f); B.DrawAs = ESlateBrushDrawType::Image;
    MapImage->SetBrush(B);
    SquareBox->AddChild(MapImage);
    UBorder* MapBack = WidgetTree->ConstructWidget<UBorder>();
    MapBack->SetBrush(MakeSolidBrush(FLinearColor(0.02f, 0.02f, 0.04f, 1.f)));
    MapBack->SetHorizontalAlignment(HAlign_Center); MapBack->SetVerticalAlignment(VAlign_Center);
    MapBack->SetPadding(FMargin(0.f));
    MapBack->SetContent(SquareBox);
    Box->AddChild(MapBack);
    Col->AddChildToVerticalBox(Box)->SetPadding(FMargin(0.f, 6.f));

    // 工具列：左＝縮放（左下角）；右＝新增標記
    UHorizontalBox* Bar = WidgetTree->ConstructWidget<UHorizontalBox>();
    Col->AddChildToVerticalBox(Bar);
    auto AddBtn = [this, Bar](const FString& Label, TFunction<void()> Fn, int32 Size = 15)
    {
        UCallbackButton* Btn = WidgetTree->ConstructWidget<UCallbackButton>();
        Btn->AddChild(MapText(WidgetTree, Label, Size, FLinearColor::White));
        Btn->Init(MoveTemp(Fn));
        Bar->AddChildToHorizontalBox(Btn)->SetPadding(FMargin(2.f, 0.f));
    };
    Bar->AddChildToHorizontalBox(MapText(WidgetTree, TEXT("縮放："), 14, FLinearColor(0.8f, 0.85f, 0.9f)));
    AddBtn(TEXT("－"), [this]() { if (UMapComponent* C = Comp.Get()) { C->ZoomOut(); RefreshNow(); } });
    ZoomText = MapText(WidgetTree, TEXT("×1"), 14, FLinearColor(1.f, 0.9f, 0.5f));
    Bar->AddChildToHorizontalBox(ZoomText)->SetPadding(FMargin(6.f, 0.f));
    AddBtn(TEXT("＋"), [this]() { if (UMapComponent* C = Comp.Get()) { C->ZoomIn(); RefreshNow(); } });

    AddBtn(TEXT("回到我的位置"), [this]() { if (UMapComponent* C = Comp.Get()) { C->ResetPan(); RefreshNow(); } }, 13);
    Bar->AddChildToHorizontalBox(MapText(WidgetTree, TEXT("　"), 14, FLinearColor::White));
    AddBtn(TEXT("＋ 新增標記 ▾"), [this]()
    {
        if (!MarkerMenu) { SC_EXIT(RuntimeExit, "UMapWidget::NativeOnInitialized", "MarkerMenu"); return; }
        const bool bOpen = MarkerMenu->GetVisibility() == ESlateVisibility::Visible;
        MarkerMenu->SetVisibility(bOpen ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
        if (bOpen) bPlacing = false;
        UpdateTexts();
    });

    // 新增標記的展開選單（類似文明 6）：上面是名稱輸入框（選填），下面是標記類型清單；選一種後，在地圖上點一下放置
    MarkerMenu = WidgetTree->ConstructWidget<UVerticalBox>();
    UBorder* MenuFrame = WidgetTree->ConstructWidget<UBorder>();
    MenuFrame->SetBrush(MakeSolidBrush(FLinearColor(0.08f, 0.10f, 0.16f, 0.98f)));
    MenuFrame->SetPadding(FMargin(8.f));
    UVerticalBox* MenuCol = WidgetTree->ConstructWidget<UVerticalBox>();
    MenuFrame->SetContent(MenuCol);
    MarkerMenu->AddChildToVerticalBox(MenuFrame);
    {
        UHorizontalBox* NameRow = WidgetTree->ConstructWidget<UHorizontalBox>();
        NameRow->AddChildToHorizontalBox(MapText(WidgetTree, TEXT("名稱（選填）："), 13, FLinearColor(0.8f, 0.85f, 0.9f)));
        LabelBox = WidgetTree->ConstructWidget<UEditableText>();
        LabelBox->SetHintText(FText::FromString(TEXT("例如：家、礦坑")));
        USizeBox* LB = WidgetTree->ConstructWidget<USizeBox>();
        LB->SetWidthOverride(220.f); LB->AddChild(LabelBox);
        NameRow->AddChildToHorizontalBox(LB)->SetPadding(FMargin(4.f, 0.f));
        MenuCol->AddChildToVerticalBox(NameRow)->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
    }
    static const FLinearColor TypeColors[UMapComponent::MarkerTypeCount] = {
        FLinearColor(0.92f, 0.24f, 0.24f), FLinearColor(0.27f, 0.51f, 1.f), FLinearColor(0.31f, 0.82f, 0.35f),
        FLinearColor(0.98f, 0.86f, 0.16f), FLinearColor(1.f, 0.59f, 0.16f), FLinearColor(0.75f, 0.35f, 0.94f) };
    for (int32 t = 0; t < UMapComponent::MarkerTypeCount; ++t)
    {
        const int32 Type = t;
        UCallbackButton* Btn = WidgetTree->ConstructWidget<UCallbackButton>();
        UHorizontalBox* Item = WidgetTree->ConstructWidget<UHorizontalBox>();
        UBorder* Swatch = WidgetTree->ConstructWidget<UBorder>();
        Swatch->SetBrush(MakeSolidBrush(TypeColors[t]));
        USizeBox* SwBox = WidgetTree->ConstructWidget<USizeBox>();
        SwBox->SetWidthOverride(16.f); SwBox->SetHeightOverride(16.f); SwBox->AddChild(Swatch);
        Item->AddChildToHorizontalBox(SwBox)->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
        Item->AddChildToHorizontalBox(MapText(WidgetTree, UMapComponent::MarkerTypeName(t), 14, FLinearColor::White));
        Btn->AddChild(Item);
        Btn->Init([this, Type]() { PlaceType = Type; bPlacing = true; UpdateTexts(); });
        MenuCol->AddChildToVerticalBox(Btn)->SetPadding(FMargin(0.f, 1.f));
    }
    {
        UCallbackButton* Cancel = WidgetTree->ConstructWidget<UCallbackButton>();
        Cancel->AddChild(MapText(WidgetTree, TEXT("取消"), 13, FLinearColor(0.9f, 0.7f, 0.7f)));
        Cancel->Init([this]() { bPlacing = false; if (MarkerMenu) MarkerMenu->SetVisibility(ESlateVisibility::Collapsed); UpdateTexts(); });
        MenuCol->AddChildToVerticalBox(Cancel)->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));
    }
    MarkerMenu->SetVisibility(ESlateVisibility::Collapsed);
    Col->AddChildToVerticalBox(MarkerMenu)->SetPadding(FMargin(0.f, 4.f));

    ToolText = MapText(WidgetTree, TEXT(""), 13, FLinearColor(1.f, 0.85f, 0.4f));
    Col->AddChildToVerticalBox(ToolText);

    InfoText = MapText(WidgetTree, TEXT(""), 13, FLinearColor(0.8f, 0.85f, 0.9f));
    InfoText->SetAutoWrapText(true); InfoText->SetWrapTextAt(520.f);   // 文字不可超出外框
    Col->AddChildToVerticalBox(InfoText);
    { UTextBlock* Lg = MapText(WidgetTree, TEXT("白＝你　金＝商人　橘紅＝追蹤中的任務目標　青＝你的床　深色＝還沒走過　右鍵點標記＝刪除　左鍵拖曳＝平移"), 12, FLinearColor(0.65f, 0.7f, 0.75f)); Lg->SetAutoWrapText(true); Lg->SetWrapTextAt(520.f); Col->AddChildToVerticalBox(Lg); }

    SetAnchorsInViewport(FAnchors(0.5f, 0.5f));
    SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
}

void UMapWidget::Bind(UMapComponent* InComp) { Comp = InComp; bPlacing = false; bDragging = false; if (InComp) InComp->ResetPan(); if (MarkerMenu) MarkerMenu->SetVisibility(ESlateVisibility::Collapsed); RefreshNow(); }

void UMapWidget::RefreshNow() { Accum = 99.f; UpdateTexts(); }

void UMapWidget::UpdateTexts()
{
    UMapComponent* C = Comp.Get();
    if (ZoomText && C) ZoomText->SetText(FText::FromString(FString::Printf(TEXT("×%.1f"), C->ZoomFactor())));
    if (ToolText) ToolText->SetText(FText::FromString(bPlacing ? FString::Printf(TEXT("放置「%s」：在地圖上點一下（Esc 取消）"), UMapComponent::MarkerTypeName(PlaceType)) : FString()));
}

void UMapWidget::NativeTick(const FGeometry& Geo, float Delta)
{
    Super::NativeTick(Geo, Delta);
    Accum += Delta;
    if (Accum < 0.5f) { SC_EXIT(RuntimeExit, "UMapWidget::NativeTick", "Accum_0_5f"); return; }
    Accum = 0.f;
    UMapComponent* C = Comp.Get();
    if (!C || !Tex) { SC_EXIT(RuntimeExit, "UMapWidget::NativeTick", "C_Tex"); return; }
    C->Paint(Tex);
    if (const ASkillCreatorCharacter* P = Cast<ASkillCreatorCharacter>(C->GetOwner()))
    {
        const FGridPos G = P->GetPosition();
        const float U = FMath::Max(1.f, WorldScale::Units(1.f));
        FString Hover;
        APlayerController* PC = GetOwningPlayer();
        float MX = 0, MY = 0;
        if (PC && PC->GetMousePosition(MX, MY))
        {
            FIntPoint Tile; FVector2D Px;
            if (MouseToTile(Geo, FVector2D(MX, MY), Tile, Px))
            {
                Hover = FString::Printf(TEXT("　游標：東西 %d　南北 %d"), FMath::RoundToInt(Tile.X / U), FMath::RoundToInt(Tile.Y / U));
                const int32 M = C->FindMarkerNear(Tile, WorldScale::Units(3.f) * (C->ViewCells / 256.f));
                if (M != INDEX_NONE) Hover += FString::Printf(TEXT("　標記：%s%s%s"), UMapComponent::MarkerTypeName(C->UserMarkers[M].Type), C->UserMarkers[M].Label.IsEmpty() ? TEXT("") : TEXT("「"), *(C->UserMarkers[M].Label.IsEmpty() ? FString() : C->UserMarkers[M].Label + TEXT("」")));
            }
        }
        if (InfoText) InfoText->SetText(FText::FromString(FString::Printf(TEXT("你：東西 %d　南北 %d（格）　已探索 %d 個區塊　標記 %d 個%s"),
            FMath::RoundToInt(G.X / U), FMath::RoundToInt(G.Z / U), C->Explored.Num(), C->UserMarkers.Num(), *Hover)));
    }
    UpdateTexts();
}

bool UMapWidget::MouseToTile(const FGeometry& /*Geo*/, const FVector2D& ScreenPos, FIntPoint& OutTile, FVector2D& OutPx) const
{
    UMapComponent* C = Comp.Get();
    if (!C || !MapImage) { SC_EXIT(RuntimeExit, "UMapWidget::MouseToTile", "C_MapImage"); return false; }
    const FGeometry G = MapImage->GetCachedGeometry();
    const FVector2D Local = G.AbsoluteToLocal(ScreenPos);
    const FVector2D Size = G.GetLocalSize();
    if (Size.X <= 1.f || Local.X < 0.f || Local.Y < 0.f || Local.X >= Size.X || Local.Y >= Size.Y) { SC_EXIT(RuntimeExit, "UMapWidget::MouseToTile", "Size_X_1_f_Local_X_0_f_Local_Y_0_f_Local_X_Size_X_Local_"); return false; }
    OutPx = FVector2D(Local.X / Size.X * UMapComponent::WindowCells, Local.Y / Size.Y * UMapComponent::WindowCells);
    OutTile = C->PixelToTile(OutPx);
    return true;
}

FReply UMapWidget::NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Ev)
{
    UMapComponent* C = Comp.Get();
    FIntPoint Tile; FVector2D Px;
    if (C && MouseToTile(Geo, Ev.GetScreenSpacePosition(), Tile, Px))
    {
        const float Radius = WorldScale::Units(3.f) * (C->ViewCells / 256.f);   // 點中標記的距離（放大時更精準）
        if (Ev.GetEffectingButton() == EKeys::RightMouseButton)
        {
            if (C->RemoveMarkerNear(Tile, Radius)) RefreshNow();
            SC_EXIT(RuntimeExit, "UMapWidget::NativeOnMouseButtonDown", "Ev_GetEffectingButton_EKeys_RightMouseButton");
            return FReply::Handled();
        }
        if (Ev.GetEffectingButton() == EKeys::LeftMouseButton && bPlacing)
        {
            C->AddMarker(Tile, static_cast<uint8>(PlaceType), LabelBox ? LabelBox->GetText().ToString().Left(24) : FString());
            if (LabelBox) LabelBox->SetText(FText::GetEmpty());
            bPlacing = false;   // 放一個就退出放置模式（文明 6 同樣：選類型、點地圖、完成）
            if (MarkerMenu) MarkerMenu->SetVisibility(ESlateVisibility::Collapsed);
            RefreshNow();
            SC_EXIT(RuntimeExit, "UMapWidget::NativeOnMouseButtonDown", "Ev_GetEffectingButton_EKeys_LeftMouseButton_bPlacing");
            return FReply::Handled();
        }
    }
    // 左鍵在地圖上（沒在放置標記）＝開始拖曳平移
    if (C && !bPlacing && Ev.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        FIntPoint T2; FVector2D P2;
        if (MouseToTile(Geo, Ev.GetScreenSpacePosition(), T2, P2))
        {
            bDragging = true;
            DragLast = Ev.GetScreenSpacePosition();
            SC_EXIT(RuntimeExit, "UMapWidget::NativeOnMouseButtonDown", "MouseToTile_Geo_Ev_GetScreenSpacePosition_T2_P2");
            return FReply::Handled().CaptureMouse(TakeWidget());
        }
    }
    return Super::NativeOnMouseButtonDown(Geo, Ev);
}

FReply UMapWidget::NativeOnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& Ev)
{
    if (bDragging && Ev.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        bDragging = false;
        SC_EXIT(RuntimeExit, "UMapWidget::NativeOnMouseButtonUp", "bDragging_Ev_GetEffectingButton_EKeys_LeftMouseButton");
        return FReply::Handled().ReleaseMouseCapture();
    }
    return Super::NativeOnMouseButtonUp(Geo, Ev);
}

void UMapWidget::NativeOnMouseLeave(const FPointerEvent& Ev)
{
    Super::NativeOnMouseLeave(Ev);
    // 有抓住滑鼠時離開視窗不要中斷拖曳（CaptureMouse 會繼續收到移動）；沒抓住就收掉
}

FReply UMapWidget::NativeOnMouseMove(const FGeometry& Geo, const FPointerEvent& Ev)
{
    if (bDragging)
    {
        UMapComponent* C = Comp.Get();
        if (C && MapImage)
        {
            if (!Ev.IsMouseButtonDown(EKeys::LeftMouseButton)) { SC_EXIT(RuntimeExit, "UMapWidget::NativeOnMouseMove", "Ev_IsMouseButtonDown_EKeys_LeftMouseButton"); bDragging = false; return FReply::Handled().ReleaseMouseCapture(); }
            const FVector2D Cur = Ev.GetScreenSpacePosition();
            const FVector2D Delta = Cur - DragLast;
            DragLast = Cur;
            const float ImgW = FMath::Max(1.f, MapImage->GetCachedGeometry().GetLocalSize().X);
            const float CellsPerScreenPx = static_cast<float>(C->ViewCells) / ImgW;   // 影像 ImgW 像素＝ViewCells 個探索格
            C->PanCells -= FVector2D(Delta.X, Delta.Y) * CellsPerScreenPx;           // 往右拖＝地圖往右移＝中心往左
            RefreshNow();
            SC_EXIT(RuntimeExit, "UMapWidget::NativeOnMouseMove", "C_MapImage");
            return FReply::Handled();
        }
    }
    return Super::NativeOnMouseMove(Geo, Ev);
}

FReply UMapWidget::NativeOnMouseWheel(const FGeometry& Geo, const FPointerEvent& Ev)
{
    if (UMapComponent* C = Comp.Get())
    {
        if (Ev.GetWheelDelta() > 0.f) C->ZoomIn(); else C->ZoomOut();
        RefreshNow();
        SC_EXIT(RuntimeExit, "UMapWidget::NativeOnMouseWheel", "UMapComponent_C_Comp_Get");
        return FReply::Handled();
    }
    return Super::NativeOnMouseWheel(Geo, Ev);
}

void UMapWidget::CloseMap()
{
    if (ASkillCreatorHUD* HUD = GetOwningPlayer() ? GetOwningPlayer()->GetHUD<ASkillCreatorHUD>() : nullptr) HUD->ToggleMap();
}

FReply UMapWidget::NativeOnKeyDown(const FGeometry& Geo, const FKeyEvent& Key)
{
    // M 由 HUD 的按鍵轉送器處理（打字時不會誤關）；Esc 在這裡處理
    if (Key.GetKey() == EKeys::Escape)
    {
        if (bPlacing || (MarkerMenu && MarkerMenu->GetVisibility() == ESlateVisibility::Visible))   // 先取消放置／收起選單，再按才關地圖
        { bPlacing = false; if (MarkerMenu) MarkerMenu->SetVisibility(ESlateVisibility::Collapsed); UpdateTexts(); return FReply::Handled(); }
        CloseMap(); return FReply::Handled();
    }
    return Super::NativeOnKeyDown(Geo, Key);
}
