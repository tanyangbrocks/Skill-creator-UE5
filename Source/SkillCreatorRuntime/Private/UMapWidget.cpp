#include "UMapWidget.h"
#include "UMapComponent.h"
#include "UCallbackButton.h"
#include "ASkillCreatorCharacter.h"
#include "ASkillCreatorHUD.h"
#include "SlateBrushHelpers.h"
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
    Root->SetBrush(MakeSolidBrush(FLinearColor(0.02f, 0.03f, 0.05f, 0.94f)));
    Root->SetPadding(FMargin(10.f));
    WidgetTree->RootWidget = Root;

    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
    Root->SetContent(Col);
    Col->AddChildToVerticalBox(MapText(WidgetTree, TEXT("地圖（北在上）　M 或 Esc 關閉　滾輪縮放"), 16, FLinearColor(0.85f, 0.95f, 0.8f)));

    USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
    Box->SetWidthOverride(512.f); Box->SetHeightOverride(512.f);
    MapImage = WidgetTree->ConstructWidget<UImage>();
    FSlateBrush B; B.SetResourceObject(Tex); B.ImageSize = FVector2D(512.f, 512.f); B.DrawAs = ESlateBrushDrawType::Image;
    MapImage->SetBrush(B);
    Box->AddChild(MapImage);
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

    Bar->AddChildToHorizontalBox(MapText(WidgetTree, TEXT("　　標記："), 14, FLinearColor(0.8f, 0.85f, 0.9f)));
    for (int32 t = 0; t < UMapComponent::MarkerTypeCount; ++t)
    {
        const int32 Type = t;
        AddBtn(UMapComponent::MarkerTypeName(t), [this, Type]() { PlaceType = Type; bPlacing = true; UpdateTexts(); }, 13);
    }
    AddBtn(TEXT("取消"), [this]() { bPlacing = false; UpdateTexts(); }, 13);

    UHorizontalBox* Row2 = WidgetTree->ConstructWidget<UHorizontalBox>();
    Col->AddChildToVerticalBox(Row2)->SetPadding(FMargin(0.f, 4.f));
    Row2->AddChildToHorizontalBox(MapText(WidgetTree, TEXT("標記名稱："), 13, FLinearColor(0.8f, 0.85f, 0.9f)));
    LabelBox = WidgetTree->ConstructWidget<UEditableText>();
    LabelBox->SetHintText(FText::FromString(TEXT("可留空，例如：家、礦坑")));
    USizeBox* LB = WidgetTree->ConstructWidget<USizeBox>();
    LB->SetWidthOverride(220.f); LB->AddChild(LabelBox);
    Row2->AddChildToHorizontalBox(LB)->SetPadding(FMargin(4.f, 0.f));
    ToolText = MapText(WidgetTree, TEXT(""), 13, FLinearColor(1.f, 0.85f, 0.4f));
    Row2->AddChildToHorizontalBox(ToolText)->SetPadding(FMargin(10.f, 0.f));

    InfoText = MapText(WidgetTree, TEXT(""), 13, FLinearColor(0.8f, 0.85f, 0.9f));
    Col->AddChildToVerticalBox(InfoText);
    Col->AddChildToVerticalBox(MapText(WidgetTree, TEXT("白＝你　金＝商人　橘紅＝追蹤中的任務目標　青＝你的床　深色＝還沒走過　右鍵點標記＝刪除"), 12, FLinearColor(0.65f, 0.7f, 0.75f)));

    SetAnchorsInViewport(FAnchors(0.5f, 0.5f));
    SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
}

void UMapWidget::Bind(UMapComponent* InComp) { Comp = InComp; bPlacing = false; RefreshNow(); }

void UMapWidget::RefreshNow() { Accum = 99.f; UpdateTexts(); }

void UMapWidget::UpdateTexts()
{
    UMapComponent* C = Comp.Get();
    if (ZoomText && C) ZoomText->SetText(FText::FromString(FString::Printf(TEXT("×%.1f"), C->ZoomFactor())));
    if (ToolText) ToolText->SetText(FText::FromString(bPlacing ? FString::Printf(TEXT("放置「%s」：點地圖任一處"), UMapComponent::MarkerTypeName(PlaceType)) : FString(TEXT("先選一個標記圖樣，再點地圖"))));
}

void UMapWidget::NativeTick(const FGeometry& Geo, float Delta)
{
    Super::NativeTick(Geo, Delta);
    Accum += Delta;
    if (Accum < 0.5f) return;   // 每 0.5 秒重畫
    Accum = 0.f;
    UMapComponent* C = Comp.Get();
    if (!C || !Tex) return;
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
    if (!C || !MapImage) return false;
    const FGeometry G = MapImage->GetCachedGeometry();
    const FVector2D Local = G.AbsoluteToLocal(ScreenPos);
    const FVector2D Size = G.GetLocalSize();
    if (Size.X <= 1.f || Local.X < 0.f || Local.Y < 0.f || Local.X >= Size.X || Local.Y >= Size.Y) return false;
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
            return FReply::Handled();
        }
        if (Ev.GetEffectingButton() == EKeys::LeftMouseButton && bPlacing)
        {
            C->AddMarker(Tile, static_cast<uint8>(PlaceType), LabelBox ? LabelBox->GetText().ToString().Left(24) : FString());
            if (LabelBox) LabelBox->SetText(FText::GetEmpty());
            bPlacing = false;   // 放一個就退出放置模式（文明 6 同樣：選圖樣、點地圖、完成）
            RefreshNow();
            return FReply::Handled();
        }
    }
    return Super::NativeOnMouseButtonDown(Geo, Ev);
}

FReply UMapWidget::NativeOnMouseWheel(const FGeometry& Geo, const FPointerEvent& Ev)
{
    if (UMapComponent* C = Comp.Get())
    {
        if (Ev.GetWheelDelta() > 0.f) C->ZoomIn(); else C->ZoomOut();
        RefreshNow();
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
    if (Key.GetKey() == EKeys::Escape) { CloseMap(); return FReply::Handled(); }
    return Super::NativeOnKeyDown(Geo, Key);
}
