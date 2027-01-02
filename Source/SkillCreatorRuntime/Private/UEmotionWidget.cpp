#include "UEmotionWidget.h"
#include "DiagLog.h"
#include "UEmotionComponent.h"
#include "EmotionData.h"
#include "Blueprint/WidgetTree.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Spacer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

using namespace Emotion;

namespace
{
    // 八角圖頂點順序（上方開始、順時針）：喜 → 樂 → 興 → 怒 → 厭 → 哀 → 懼 → 漠；對面（差 4）剛好是對角線
    const int32 GOrder[8] = { 0, 2, 4, 6, 1, 3, 5, 7 };
    FVector2D VertexDir(int32 Slot) { const float A = FMath::DegreesToRadians(-90.f + 45.f * float(Slot)); return FVector2D(FMath::Cos(A), FMath::Sin(A)); }
    UTextBlock* MakeText(UWidgetTree* Tree, UVerticalBox* Box, int32 Size, FLinearColor Col, bool bWrap = false, float PadTop = 4.f)
    {
        UTextBlock* T = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
        FSlateFontInfo F = T->GetFont(); F.Size = Size; T->SetFont(F);
        T->SetColorAndOpacity(FSlateColor(Col));
        T->SetAutoWrapText(bWrap);
        if (UVerticalBoxSlot* S = Box->AddChildToVerticalBox(T)) S->SetPadding(FMargin(8.f, PadTop, 8.f, 0.f));
        return T;
    }
}

void UEmotionWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Box"));
    WidgetTree->RootWidget = Box;
    UTextBlock* Title = MakeText(WidgetTree, Box, 18, FLinearColor(0.15f, 0.25f, 0.5f));
    Title->SetText(FText::FromString(TEXT("情緒")));
    USpacer* Sp = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
    Sp->SetSize(FVector2D(1.0, RadarSize + 24.f));   // 留給八角圖（NativePaint 畫在這塊）
    Box->AddChildToVerticalBox(Sp);
    TypeText    = MakeText(WidgetTree, Box, 16, FLinearColor(0.1f, 0.1f, 0.15f));
    InfoText    = MakeText(WidgetTree, Box, 11, FLinearColor(0.35f, 0.38f, 0.45f));
    ShareText   = MakeText(WidgetTree, Box, 11, FLinearColor(0.35f, 0.38f, 0.45f), true);
    ProfileText = MakeText(WidgetTree, Box, 13, FLinearColor(0.12f, 0.12f, 0.18f), true, 10.f);
}

UEmotionComponent* UEmotionWidget::FindComp() const
{
    const APawn* P = GetOwningPlayerPawn();
    return P ? P->FindComponentByClass<UEmotionComponent>() : nullptr;
}

void UEmotionWidget::NativeTick(const FGeometry& Geo, float Dt)
{
    Super::NativeTick(Geo, Dt);
    UEmotionComponent* Em = FindComp();
    if (!Em) { SC_EXIT(RuntimeExit, "UEmotionWidget::NativeTick", "Em"); TypeText->SetText(FText::FromString(TEXT("（沒有情緒資料）"))); return; }
    const FModel& M = Em->GetModel();
    const FClassification& C = Em->GetClassification();
    const float K = 1.f - FMath::Exp(-8.f * Dt);   // 平滑追值
    for (int32 i = 0; i < 8; ++i) Shown[i] = FMath::Lerp(Shown[i], M.P[i], K);
    for (int32 k = 0; k < 4; ++k) ConflictShown[k] = FMath::Lerp(ConflictShown[k], M.Conflict(k), K);

    const FProfile Prof = Em->GetProfile(TEXT("你"), true);
    TypeText->SetText(FText::FromString(Prof.TypeLabel));
    FString Info = FString::Printf(TEXT("總強度 %d／400　複雜度 %d 組"), FMath::RoundToInt(C.Total), C.ActiveCount + C.ConflictCount);
    if (Em->IsBreaking() && Em->GetBreak()) Info += FString::Printf(TEXT("　【失控：%s（剩 %d 秒）】"), *Em->GetBreak()->Name, FMath::CeilToInt(Em->BreakRemaining()));
    else if (C.Total >= M.Params.BreakLimit * 0.8f) Info += TEXT("　【快要失控了】");   // 預警：達到承受上限 8 成
    InfoText->SetText(FText::FromString(Info));

    // 占比：由大到小列出非零的前 4 項
    TArray<TPair<int32, float>> Order;
    for (int32 i = 0; i < 8; ++i) if (M.Share(i) >= 0.02f) Order.Add(TPair<int32, float>(i, M.Share(i)));
    Order.Sort([](const TPair<int32, float>& A, const TPair<int32, float>& B) { return A.Value > B.Value; });
    FString Share;
    for (int32 n = 0; n < Order.Num() && n < 4; ++n) Share += FString::Printf(TEXT("%s%s %d%%"), n ? TEXT("、") : TEXT("占比："), *ValueName(Order[n].Key), FMath::RoundToInt(Order[n].Value * 100.f));
    ShareText->SetText(FText::FromString(Share.IsEmpty() ? FString(TEXT("占比：—")) : Share));

    FString Text = Prof.Headline;
    for (const FString& R : Prof.Reasons) Text += TEXT("\n") + R;
    ProfileText->SetText(FText::FromString(Text));
}

int32 UEmotionWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
                                  int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    Layer = Super::NativePaint(Args, Geo, Cull, Out, Layer, Style, bParentEnabled);
    const FVector2D Size = Geo.GetLocalSize();
    const float R = RadarSize * 0.38f;
    const FVector2D Center(Size.X * 0.5f, 34.f + RadarSize * 0.5f);   // 標題下方
    auto Pt = [&](int32 VIdx, float Frac) { return Center + VertexDir(VIdx) * R * Frac; };
    // 格線：25／50／75／100
    for (int32 Ring = 1; Ring <= 4; ++Ring)
    {
        TArray<FVector2D> L;
        for (int32 s = 0; s <= 8; ++s) L.Add(Pt(s % 8, float(Ring) / 4.f));
        FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), L, ESlateDrawEffect::None, FLinearColor(0.6f, 0.65f, 0.75f, Ring == 4 ? 0.8f : 0.4f), true, 1.f);
    }
    for (int32 s = 0; s < 8; ++s)
        FSlateDrawElement::MakeLines(Out, Layer + 1, Geo.ToPaintGeometry(), TArray<FVector2D>{ Center, Pt(s, 1.f) }, ESlateDrawEffect::None, FLinearColor(0.6f, 0.65f, 0.75f, 0.35f), true, 1.f);
    // 矛盾：對角線（差 4 的兩頂點）依矛盾量發亮
    for (int32 k = 0; k < 4; ++k)
    {
        const float Cf = ConflictShown[k];
        if (Cf < 5.f) { SC_EXIT(RuntimeExit, "UEmotionWidget::NativePaint", "Cf_5_f"); continue; }
        int32 SlotA = 0; for (int32 s = 0; s < 8; ++s) if (GOrder[s] == PosOf(k)) SlotA = s;
        const float A = FMath::Clamp(Cf / 60.f, 0.15f, 1.f);
        FSlateDrawElement::MakeLines(Out, Layer + 2, Geo.ToPaintGeometry(), TArray<FVector2D>{ Pt(SlotA, 1.f), Pt((SlotA + 4) % 8, 1.f) }, ESlateDrawEffect::None, FLinearColor(1.f, 0.65f, 0.15f, A), true, 2.f + 3.f * A);
    }
    // 多邊形：八項值
    TArray<FVector2D> Poly;
    for (int32 s = 0; s <= 8; ++s) Poly.Add(Pt(s % 8, FMath::Clamp(Shown[GOrder[s % 8]] / 100.f, 0.f, 1.f)));
    FSlateDrawElement::MakeLines(Out, Layer + 3, Geo.ToPaintGeometry(), Poly, ESlateDrawEffect::None, FLinearColor(0.15f, 0.4f, 0.85f, 1.f), true, 2.5f);
    // 標籤（名稱＋數值）
    const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Regular", 12);
    for (int32 s = 0; s < 8; ++s)
    {
        const int32 V = GOrder[s];
        const FString Label = FString::Printf(TEXT("%s %d"), *ValueName(V), FMath::RoundToInt(Shown[V]));
        const FVector2D P = Pt(s, 1.18f) - FVector2D(22.f, 8.f);
        FSlateDrawElement::MakeText(Out, Layer + 4, Geo.ToPaintGeometry(FVector2D(60.f, 18.f), FSlateLayoutTransform(P)), Label, Font, ESlateDrawEffect::None, (V % 2 == 0) ? FLinearColor(0.1f, 0.35f, 0.65f) : FLinearColor(0.55f, 0.25f, 0.2f));
    }
    return Layer + 5;
}
