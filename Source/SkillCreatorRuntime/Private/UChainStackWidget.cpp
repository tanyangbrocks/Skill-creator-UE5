#include "UChainStackWidget.h"
#include "UChainSubsystem.h"
#include "Styling/CoreStyle.h"
#include "Rendering/DrawElements.h"
#include "Brushes/SlateColorBrush.h"

int32 UChainStackWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo,
    const FSlateRect& MyCullingRect, FSlateWindowElementList& Out,
    int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    const int32 Base = Super::NativePaint(Args, Geo, MyCullingRect, Out, LayerId, InWidgetStyle, bParentEnabled);
    const UChainSubsystem* CS = UChainSubsystem::Get(this);
    if (!CS) return Base;
    const FChainStack& Stack = CS->GetStack();
    const TArray<FChainLayer>& Layers = Stack.GetLayers();
    const TArray<UChainSubsystem::FResultLine>& Results = CS->GetResults();
    if (Layers.IsEmpty() && Results.IsEmpty()) return Base;

    const FVector2f LS = (FVector2f)Geo.GetLocalSize();
    const FSlateFontInfo Title = FCoreStyle::GetDefaultFontStyle("Bold", 14);
    const FSlateFontInfo Line = FCoreStyle::GetDefaultFontStyle("Regular", 12);
    const FSlateFontInfo Small = FCoreStyle::GetDefaultFontStyle("Regular", 10);
    static const FSlateColorBrush Fill(FLinearColor::White);
    int32 L = Base + 1;
    float Y = 4.f;
    const float W = LS.X - 8.f;

    auto Box = [&](float X, float Yb, float Wb, float Hb, const FLinearColor& Col)
    {
        FSlateDrawElement::MakeBox(Out, L, Geo.ToPaintGeometry(FVector2D(Wb, Hb), FSlateLayoutTransform(FVector2f(X, Yb))), &Fill, ESlateDrawEffect::None, Col);
    };
    auto Text = [&](float X, float Yt, const FString& S, const FSlateFontInfo& F, const FLinearColor& Col)
    {
        const float H = (float)F.Size * 1.4f, Wt = (float)S.Len() * (float)F.Size * 1.05f + 8.f;
        FSlateDrawElement::MakeText(Out, L + 1, Geo.ToPaintGeometry(FVector2D(Wt, H), FSlateLayoutTransform(FVector2f(X, Yt))), S, F, ESlateDrawEffect::None, Col);
    };

    if (!Layers.IsEmpty())
    {
        // 底板高度：標題 22 ＋ 時間條 12 ＋ 每層 20 ＋ 提示 16
        const float Panel = 22.f + 12.f + 20.f * (float)Layers.Num() + 16.f + 10.f;
        Box(4.f, Y, W, Panel, FLinearColor(0.03f, 0.05f, 0.12f, 0.78f));
        Text(12.f, Y + 3.f, FString::Printf(TEXT("連鎖　%d／%d 層"), Layers.Num(), FChainStack::MaxDepth), Title, FLinearColor(1.f, 0.9f, 0.5f));
        // 時間條：窗口越短，消失越快；快到期變紅
        const float Total = FMath::Max(0.01f, Stack.WindowTotal());
        const float Frac = FMath::Clamp(Stack.WindowRemaining() / Total, 0.f, 1.f);
        const float BarY = Y + 26.f;
        Box(12.f, BarY, W - 16.f, 6.f, FLinearColor(0.f, 0.f, 0.f, 0.6f));
        Box(12.f, BarY, (W - 16.f) * Frac, 6.f, Frac > 0.3f ? FLinearColor(0.95f, 0.8f, 0.3f) : FLinearColor(0.95f, 0.3f, 0.25f));
        float Ly = BarY + 12.f;
        for (int32 i = Layers.Num() - 1; i >= 0; --i)   // 最上面（最後宣告、先結算）在最上
        {
            const FChainLayer& C = Layers[i];
            const bool bDead = C.bNegated || C.bSuppressed;
            FLinearColor Col = C.bOwnerIsPlayer ? FLinearColor(0.35f, 0.9f, 0.95f) : FLinearColor(1.f, 0.65f, 0.3f);
            if (bDead) Col = FLinearColor(0.5f, 0.5f, 0.55f);
            FString Row = FString::Printf(TEXT("%s%s　%s"), i == Layers.Num() - 1 ? TEXT("▲ ") : TEXT("　"), *C.DisplayName, *C.OwnerName);
            if (C.bNegated) Row += TEXT("（無效）"); else if (C.bSuppressed) Row += TEXT("（被壓制）");
            Text(12.f, Ly, Row, Line, Col);
            Ly += 20.f;
        }
        Text(12.f, Ly, TEXT("按下宣告型技能的按鍵即可連鎖；▲ 最先結算"), Small, FLinearColor(0.7f, 0.75f, 0.85f));
        Y += Panel + 6.f;
    }

    // 剛剛的結果：每一層一行，3 秒後淡出
    for (const UChainSubsystem::FResultLine& R : Results)
    {
        const float A = FMath::Clamp(R.TimeLeft / 1.0f, 0.f, 1.f);
        FLinearColor Col = R.Outcome == EChainOutcome::Resolved ? FLinearColor(0.55f, 0.95f, 0.6f) : FLinearColor(1.f, 0.45f, 0.4f);
        Col.A = A;
        Text(12.f, Y, R.Text, Line, Col);
        Y += 18.f;
    }
    return L + 2;
}
