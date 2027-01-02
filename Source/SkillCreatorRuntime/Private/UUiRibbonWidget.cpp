#include "UUiRibbonWidget.h"
#include "DiagLog.h"
#include "UiStyleAssets.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Framework/Application/SlateApplication.h"

void UUiRibbonWidget::Setup(const FConfig& InConfig)
{
    Cfg = InConfig;
    BodyTex = UiStyle::Tex(Cfg.BodyKey);
    HeadTex = UiStyle::Tex(Cfg.HeadKey);
    BodyBrush = FSlateBrush(); BodyBrush.DrawAs = ESlateBrushDrawType::Image; BodyBrush.SetResourceObject(BodyTex);
    if (BodyTex) BodyBrush.ImageSize = FVector2D(BodyTex->GetSizeX(), BodyTex->GetSizeY());
    HeadBrush = FSlateBrush(); HeadBrush.DrawAs = ESlateBrushDrawType::Image; HeadBrush.SetResourceObject(HeadTex);
    if (HeadTex) HeadBrush.ImageSize = FVector2D(HeadTex->GetSizeX(), HeadTex->GetSizeY());
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

namespace
{
    float Smooth(float t) { t = FMath::Clamp(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }

    FVector2f CatmullRom(const FVector2f& P0, const FVector2f& P1, const FVector2f& P2, const FVector2f& P3, float t)
    {
        const float t2 = t * t, t3 = t2 * t;
        return 0.5f * ((2.f * P1) + (-P0 + P2) * t + (2.f * P0 - 5.f * P1 + 4.f * P2 - P3) * t2 + (-P0 + 3.f * P1 - 3.f * P2 + P3) * t3);
    }
}

int32 UUiRibbonWidget::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull,
                                   FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    Layer = Super::NativePaint(Args, G, Cull, Out, Layer, Style, bParentEnabled);
    if (!BodyTex || !HeadTex || Cfg.Pts.Num() < 3 || !FSlateApplication::IsInitialized()) { SC_EXIT(RuntimeExit, "UUiRibbonWidget::NativePaint", "BodyTex_HeadTex_Cfg_Pts_Num_3_FSlateApplication_IsInitia"); return Layer; }
    const FVector2f Size = FVector2f(G.GetLocalSize());
    if (Size.X < 2.f) { SC_EXIT(RuntimeExit, "UUiRibbonWidget::NativePaint", "Size_X_2_f"); return Layer; }
    const float Sx = Size.X / 1586.f, Sy = Size.Y / 992.f;

    // 1) 路徑取樣（Catmull-Rom，經過全部控制點）
    TArray<FVector2f> P;
    const int32 N = Cfg.Pts.Num();
    for (int32 i = 0; i < N - 1; ++i)
    {
        const FVector2f& A = Cfg.Pts[FMath::Max(i - 1, 0)], & B = Cfg.Pts[i], & C = Cfg.Pts[i + 1], & D = Cfg.Pts[FMath::Min(i + 2, N - 1)];
        for (int32 k = 0; k < 24; ++k) { const FVector2f Q = CatmullRom(A, B, C, D, k / 24.f); P.Add(FVector2f(Q.X * Sx, Q.Y * Sy)); }
    }
    P.Add(FVector2f(Cfg.Pts.Last().X * Sx, Cfg.Pts.Last().Y * Sy));
    TArray<float> S; S.Reserve(P.Num()); S.Add(0.f);
    for (int32 i = 1; i < P.Num(); ++i) S.Add(S[i - 1] + FVector2f::Distance(P[i], P[i - 1]));
    const float L = S.Last();
    if (L < 10.f) { SC_EXIT(RuntimeExit, "UUiRibbonWidget::NativePaint", "L_10_f"); return Layer; }
    auto Tangent = [&](int32 i) { const FVector2f D = P[FMath::Min(i + 1, P.Num() - 1)] - P[FMath::Max(i - 1, 0)]; return D.GetSafeNormal(); };

    // 2) 身條：每個平鋪週期一段網格，UV 0..1（不依賴 Wrap 取樣）
    const float Period = 450.56f * Sx;                 // 身條橫向自然週期（INTEGRATION.md §2）
    const float Fade = 120.f * Cfg.HeadK * Sx;         // 與捲頭重疊的長度
    const FSlateRenderTransform Xf = G.GetAccumulatedRenderTransform();
    const FSlateResourceHandle BH = FSlateApplication::Get().GetRenderer()->GetResourceHandle(BodyBrush);
    const int32 Periods = FMath::CeilToInt(L / Period);
    for (int32 pj = 0; pj < Periods; ++pj)
    {
        const float s0 = pj * Period, s1 = FMath::Min((pj + 1) * Period, L);
        TArray<FSlateVertex> V; TArray<SlateIndex> Ix;
        int32 i0 = 0; while (i0 < P.Num() - 1 && S[i0 + 1] < s0) ++i0;
        for (int32 i = i0; i < P.Num(); ++i)
        {
            if (S[i] > s1 + 0.01f && i > i0 + 1) { SC_EXIT(RuntimeExit, "UUiRibbonWidget::NativePaint", "S_i_s1_0_01f_i_i0_1"); break; }
            const float s = FMath::Clamp(S[i], s0, s1), t = S[i] / L;
            const float W = (t < Cfg.TPeak ? FMath::Lerp(Cfg.WStart, Cfg.WMax, Smooth(t / Cfg.TPeak)) : FMath::Lerp(Cfg.WMax, Cfg.WEnd, Smooth((t - Cfg.TPeak) / (1.f - Cfg.TPeak)))) * Sx;
            const FVector2f T = Tangent(i), Nm(-T.Y, T.X);
            const float U = (s - s0) / Period;
            float A = Cfg.Opacity;
            const float toEnd = L - S[i];
            if (toEnd < Fade) A *= 1.f - Smooth(1.f - toEnd / Fade);   // 尾端 120k 與捲頭互補淡出
            const FColor Col = FLinearColor(1.f, 1.f, 1.f, A).ToFColor(false);
            V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Xf, P[i] - Nm * (W * 0.5f), FVector2f(U, 0.f), Col));
            V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Xf, P[i] + Nm * (W * 0.5f), FVector2f(U, 1.f), Col));
            const int32 n = V.Num();
            if (n >= 4) { Ix.Add(n - 4); Ix.Add(n - 3); Ix.Add(n - 2); Ix.Add(n - 3); Ix.Add(n - 1); Ix.Add(n - 2); }
        }
        if (Ix.Num() > 0) FSlateDrawElement::MakeCustomVerts(Out, Layer, BH, V, Ix, nullptr, 0, 0);
    }

    // 3) 捲頭：接合面 (HeadEntry.x+120, HeadEntry.y) 對到路徑終點，依末段切線旋轉
    const FVector2f Tn = Tangent(P.Num() - 1);
    const float Ang = FMath::Atan2(Tn.Y, Tn.X);
    const float K = Cfg.HeadK * Sx;
    const FVector2f Anchor((Cfg.HeadEntry.X + 120.f) * K, Cfg.HeadEntry.Y * K);
    const FVector2f HSize(HeadBrush.ImageSize.X * K, HeadBrush.ImageSize.Y * K);
    const FVector2f TopLeft = P.Last() - Anchor;
    FSlateDrawElement::MakeRotatedBox(Out, Layer + 1, G.ToPaintGeometry(HSize, FSlateLayoutTransform(TopLeft)), &HeadBrush,
        ESlateDrawEffect::None, Ang, TOptional<FVector2f>(Anchor), FSlateDrawElement::RelativeToElement, FLinearColor(1.f, 1.f, 1.f, Cfg.Opacity));
    return Layer + 2;
}
