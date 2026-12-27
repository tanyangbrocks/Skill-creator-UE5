#include "UMapWidget.h"
#include "UMapComponent.h"
#include "ASkillCreatorCharacter.h"
#include "SlateBrushHelpers.h"
#include "WorldScale.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"

void UMapWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::HitTestInvisible);   // 地圖不擋遊戲操作；再按 M 關閉

    Tex = UTexture2D::CreateTransient(UMapComponent::WindowCells, UMapComponent::WindowCells, PF_B8G8R8A8);
    Tex->Filter = TF_Nearest;
    Tex->NeverStream = true;
    Tex->UpdateResource();

    UBorder* Root = WidgetTree->ConstructWidget<UBorder>();
    Root->SetBrush(MakeSolidBrush(FLinearColor(0.02f, 0.03f, 0.05f, 0.92f)));
    Root->SetPadding(FMargin(10.f));
    WidgetTree->RootWidget = Root;

    UVerticalBox* Col = WidgetTree->ConstructWidget<UVerticalBox>();
    Root->SetContent(Col);

    auto Text = [this](const FString& S, int32 Size, const FLinearColor& C)
    {
        UTextBlock* T = WidgetTree->ConstructWidget<UTextBlock>();
        T->SetText(FText::FromString(S));
        FSlateFontInfo F = T->GetFont(); F.Size = Size; T->SetFont(F);
        T->SetColorAndOpacity(FSlateColor(C));
        return T;
    };
    Col->AddChildToVerticalBox(Text(TEXT("地圖（北在上）　M 關閉"), 16, FLinearColor(0.85f, 0.95f, 0.8f)));

    USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>();
    Box->SetWidthOverride(512.f); Box->SetHeightOverride(512.f);
    MapImage = WidgetTree->ConstructWidget<UImage>();
    FSlateBrush B; B.SetResourceObject(Tex); B.ImageSize = FVector2D(512.f, 512.f); B.DrawAs = ESlateBrushDrawType::Image;
    MapImage->SetBrush(B);
    Box->AddChild(MapImage);
    Col->AddChildToVerticalBox(Box)->SetPadding(FMargin(0.f, 6.f));

    InfoText = Text(TEXT(""), 13, FLinearColor(0.8f, 0.85f, 0.9f));
    Col->AddChildToVerticalBox(InfoText);
    Col->AddChildToVerticalBox(Text(TEXT("白＝你　金＝商人　橘紅＝追蹤中的任務目標　青＝你的床　深色＝還沒走過"), 12, FLinearColor(0.65f, 0.7f, 0.75f)));

    SetAnchorsInViewport(FAnchors(0.5f, 0.5f));
    SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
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
        if (InfoText) InfoText->SetText(FText::FromString(FString::Printf(TEXT("你的位置：東西 %d　南北 %d（格）　已探索 %d 個區塊"),
            FMath::RoundToInt(G.X / U), FMath::RoundToInt(G.Z / U), C->Explored.Num())));
    }
}
