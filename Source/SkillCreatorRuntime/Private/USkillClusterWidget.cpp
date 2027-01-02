#include "USkillClusterWidget.h"
#include "DiagLog.h"
#include "Styling/CoreStyle.h"
#include "Rendering/DrawElements.h"
#include "Misc/App.h"

namespace
{
    constexpr float TileR = 26.f;      // 圖示半徑
    constexpr float TileGap = 64.f;    // 相鄰兩格的最小中心距離
    constexpr float EdgeMargin = 26.f; // 離螢幕右下邊緣

    void Circle(TArray<FVector2D>& Pts, FVector2f C, float R, float A0, float A1, int32 Seg)
    {
        for (int32 i = 0; i <= Seg; ++i)
        {
            const float a = A0 + (A1 - A0) * (float)i / (float)Seg;
            Pts.Add(FVector2D(C.X + FMath::Cos(a) * R, C.Y + FMath::Sin(a) * R));
        }
    }
}

void USkillClusterWidget::LayoutPositions(int32 N, float Spacing, TArray<FVector2f>& P)
{
    P.Reset();
    if (N <= 0) { SC_EXIT(RuntimeExit, "USkillClusterWidget::LayoutPositions", "N_0"); return; }
    auto Ring = [&](int32 K, float R)
    {
        for (int32 i = 0; i < K; ++i)
        {
            const float a = -HALF_PI + 2.f * PI * (float)i / (float)K;   // 從最上面的點順時針
            P.Add(FVector2f(R * FMath::Cos(a), R * FMath::Sin(a)));
        }
    };
    auto Columns = [&](int32 Rows)
    {
        for (int32 c = 0; c < 2; ++c)
            for (int32 r = 0; r < Rows; ++r)
                P.Add(FVector2f((c == 0 ? -0.5f : 0.5f), (float)r - (float)(Rows - 1) * 0.5f));
    };
    switch (N)
    {
    case 1:  P.Add(FVector2f(0.f, 0.f)); break;
    case 2:  P.Add(FVector2f(0.f, -0.5f)); P.Add(FVector2f(0.f, 0.5f)); break;
    case 3:  Ring(3, 1.f); break;
    case 4:  P.Add(FVector2f(-0.5f, -0.5f)); P.Add(FVector2f(0.5f, -0.5f)); P.Add(FVector2f(0.5f, 0.5f)); P.Add(FVector2f(-0.5f, 0.5f)); break;
    case 5:  Ring(5, 1.f); break;
    case 6:  Ring(6, 1.f); break;
    case 7:  Ring(6, 1.f); P.Add(FVector2f(0.f, 0.f)); break;
    case 8:  Columns(4); break;
    case 10: Columns(5); break;
    case 9:
        for (int32 r = 0; r < 3; ++r) for (int32 c = 0; c < 3; ++c) P.Add(FVector2f((float)c - 1.f, (float)r - 1.f));
        break;
    default:   // 超過 10 個：方格
    {
        const int32 Cols = FMath::CeilToInt(FMath::Sqrt((float)N));
        const int32 Rows = FMath::DivideAndRoundUp(N, Cols);
        for (int32 i = 0; i < N; ++i)
            P.Add(FVector2f((float)(i % Cols) - (float)(Cols - 1) * 0.5f, (float)(i / Cols) - (float)(Rows - 1) * 0.5f));
        break;
    }
    }
    // 縮放到相鄰兩格的最小距離＝Spacing
    float MinD = TNumericLimits<float>::Max();
    for (int32 i = 0; i < P.Num(); ++i)
        for (int32 j = i + 1; j < P.Num(); ++j)
            MinD = FMath::Min(MinD, FVector2f::Distance(P[i], P[j]));
    const float Scale = (P.Num() > 1 && MinD > KINDA_SMALL_NUMBER) ? Spacing / MinD : 1.f;
    for (FVector2f& V : P) V *= Scale;
}

int32 USkillClusterWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo,
    const FSlateRect& MyCullingRect, FSlateWindowElementList& Out,
    int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    const int32 Base = Super::NativePaint(Args, Geo, MyCullingRect, Out, LayerId, InWidgetStyle, bParentEnabled);
    if (Tiles.IsEmpty()) { SC_EXIT(RuntimeExit, "USkillClusterWidget::NativePaint", "Tiles_IsEmpty"); return Base; }

    const FVector2f LS = (FVector2f)Geo.GetLocalSize();
    TArray<FVector2f> Pos;
    LayoutPositions(Tiles.Num(), TileGap, Pos);
    // 整個叢集貼齊右下角
    FVector2f Max(-FLT_MAX, -FLT_MAX);
    for (const FVector2f& V : Pos) { Max.X = FMath::Max(Max.X, V.X); Max.Y = FMath::Max(Max.Y, V.Y); }
    const FVector2f Shift(LS.X - EdgeMargin - TileR - Max.X, LS.Y - EdgeMargin - TileR - Max.Y);

    FSlateBrush Disc;
    Disc.DrawAs = ESlateBrushDrawType::RoundedBox;
    Disc.OutlineSettings.RoundingType = ESlateBrushRoundingType::HalfHeightRadius;
    const double Now = FApp::GetCurrentTime();
    const FSlateFontInfo BigFont = FCoreStyle::GetDefaultFontStyle("Bold", 20);
    const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);
    const FSlateFontInfo TimerFont = FCoreStyle::GetDefaultFontStyle("Bold", 15);

    auto DrawDisc = [&](int32 Layer, FVector2f C, float R, const FLinearColor& Col)
    {
        FSlateDrawElement::MakeBox(Out, Layer, Geo.ToPaintGeometry(FVector2D(R * 2.f, R * 2.f), FSlateLayoutTransform(FVector2f(C.X - R, C.Y - R))),
            &Disc, ESlateDrawEffect::None, Col);
    };
    auto DrawLine = [&](int32 Layer, const TArray<FVector2D>& Pts, const FLinearColor& Col, float W, bool bAA = true)
    {
        FSlateDrawElement::MakeLines(Out, Layer, Geo.ToPaintGeometry(), Pts, ESlateDrawEffect::None, Col, bAA, W);
    };
    auto DrawText = [&](int32 Layer, FVector2f C, const FString& S, const FSlateFontInfo& F, const FLinearColor& Col)
    {
        const float W = (float)S.Len() * (float)F.Size * 0.62f, H = (float)F.Size * 1.3f;
        FSlateDrawElement::MakeText(Out, Layer, Geo.ToPaintGeometry(FVector2D(W + 4.f, H), FSlateLayoutTransform(FVector2f(C.X - W * 0.5f, C.Y - H * 0.5f))),
            S, F, ESlateDrawEffect::None, Col);
    };

    for (int32 i = 0; i < Tiles.Num(); ++i)
    {
        const FSkillTileData& T = Tiles[i];
        const FVector2f C = Pos[i] + Shift;
        const bool bCd = T.CooldownRemaining > 0.f;
        const bool bDim = !T.bUsable || bCd;
        const bool bToggleOff = T.bToggle && !T.bToggleOn && !bDim;
        const float A = bDim ? 0.38f : (bToggleOff ? 0.68f : 1.f);   // 不能用就變暗；開關切換的關閉狀態只稍微變暗（比冷卻亮）
        int32 L = Base + 1;

        DrawDisc(L++, C, TileR + 1.5f, FLinearColor(0.f, 0.f, 0.f, 0.55f * A));                       // 外緣陰影
        DrawDisc(L++, C, TileR, FLinearColor(0.10f * A, 0.14f * A, 0.26f * A, 0.95f));                   // 底
        DrawDisc(L++, C - FVector2f(0.f, TileR * 0.25f), TileR * 0.62f, FLinearColor(0.28f * A, 0.40f * A, 0.70f * A, 0.35f));   // 高光
        DrawText(L++, C, T.Label.IsEmpty() ? FString(TEXT("?")) : T.Label.Left(1), BigFont, FLinearColor(1.f * A, 0.96f * A, 0.80f * A, 1.f));

        // 外框（選中的主動技能是金色）
        {
            TArray<FVector2D> Ring; Circle(Ring, C, TileR, 0.f, 2.f * PI, 40);
            DrawLine(L++, Ring, T.bActive ? FLinearColor(1.f, 0.82f, 0.25f, 0.95f * (bDim ? 0.6f : 1.f)) : FLinearColor(0.7f, 0.75f, 0.85f, 0.55f * A), T.bActive ? 2.5f : 1.5f);
        }

        // 冷卻：圖示變暗，中間顯示倒數計時
        if (bCd)
        {
            DrawDisc(L++, C, TileR, FLinearColor(0.f, 0.f, 0.f, 0.35f));
            const FString Txt = T.CooldownRemaining >= 10.f ? FString::Printf(TEXT("%d"), FMath::CeilToInt(T.CooldownRemaining)) : FString::Printf(TEXT("%.1f"), T.CooldownRemaining);
            DrawText(L++, C, Txt, TimerFont, FLinearColor(1.f, 1.f, 1.f, 1.f));
        }

        // 集氣：外圍能量環（集滿完全亮、沒滿變暗）
        float OuterR = TileR + 5.f;
        if (T.GatherPct >= 0.f)
        {
            const float P = FMath::Clamp(T.GatherPct, 0.f, 1.f);
            TArray<FVector2D> Back; Circle(Back, C, OuterR, 0.f, 2.f * PI, 48);
            DrawLine(L++, Back, FLinearColor(0.15f, 0.25f, 0.35f, 0.6f), 3.f);
            if (P > 0.005f)
            {
                TArray<FVector2D> Fill; Circle(Fill, C, OuterR, -HALF_PI, -HALF_PI + 2.f * PI * P, FMath::Max(2, (int32)(48.f * P)));
                DrawLine(L++, Fill, P >= 1.f ? FLinearColor(0.45f, 0.95f, 1.f, 1.f) : FLinearColor(0.25f, 0.6f, 0.8f, 0.8f), 3.f);
            }
            OuterR += 5.f;
        }

        // 分段進行中（不是最後一段）：外圍旋轉光環
        if (T.bStageRing || (T.bToggle && T.bToggleOn))   // 分段進行中、或開關切換開著：同一個旋轉光環
        {
            const float Rot = (float)FMath::Fmod(Now * 3.2, 2.0 * PI);
            for (int32 k = 0; k < 3; ++k)
            {
                const float A0 = Rot + 2.f * PI * (float)k / 3.f;
                TArray<FVector2D> Arc; Circle(Arc, C, OuterR, A0, A0 + 0.9f, 10);
                DrawLine(L++, Arc, FLinearColor(1.f, 0.9f, 0.45f, 0.95f), 3.f);
            }
        }

        // 可儲存式：右上角小計數（有一次以上就不變暗）
        if (T.MaxCharges > 1)
        {
            const FVector2f BC = C + FVector2f(TileR * 0.72f, -TileR * 0.72f);
            DrawDisc(L++, BC, 9.5f, FLinearColor(0.05f, 0.05f, 0.1f, 0.95f));
            DrawDisc(L++, BC, 8.f, T.Charges > 0 ? FLinearColor(0.95f, 0.75f, 0.2f, 1.f) : FLinearColor(0.35f, 0.35f, 0.4f, 1.f));
            DrawText(L++, BC, FString::FromInt(T.Charges), SmallFont, FLinearColor(0.1f, 0.06f, 0.f, 1.f));
        }
    }
    return Base + 1 + Tiles.Num() * 16;
}
