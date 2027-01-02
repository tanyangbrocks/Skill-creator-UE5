#include "UUiGeoDecoWidget.h"
#include "DiagLog.h"
#include "Rendering/DrawElements.h"
#include "Misc/App.h"
#include "HAL/PlatformTime.h"

void UUiGeoDecoWidget::Setup(EKind InKind, const FLinearColor& InTint, float InPhase, float InSpin)
{
    Kind = InKind; Tint = InTint; Phase = InPhase; Spin = InSpin;
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

namespace
{
    // 3D 點繞 Y 軸轉、略前傾後做正交投影，回傳區域座標（0..Size）
    FVector2f Proj(const FVector3f& P, float Yaw, float Tilt, const FVector2f& Size)
    {
        const float cy = FMath::Cos(Yaw), sy = FMath::Sin(Yaw);
        const float x = P.X * cy + P.Z * sy;
        float z = -P.X * sy + P.Z * cy;
        const float ct = FMath::Cos(Tilt), st = FMath::Sin(Tilt);
        const float y = P.Y * ct - z * st;
        return FVector2f(Size.X * (0.5f + 0.46f * x), Size.Y * (0.5f + 0.46f * y));
    }
}

int32 UUiGeoDecoWidget::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull,
                                    FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    Layer = Super::NativePaint(Args, G, Cull, Out, Layer, Style, bParentEnabled);
    const FVector2f S = FVector2f(G.GetLocalSize());
    if (S.X < 2.f || S.Y < 2.f) { SC_EXIT(RuntimeExit, "UUiGeoDecoWidget::NativePaint", "S_X_2_f_S_Y_2_f"); return Layer; }
    const float T = static_cast<float>(FPlatformTime::Seconds()) + Phase;
    ++Layer;

    auto Line = [&](const FVector2f& A, const FVector2f& B, float Alpha, float W)
    {
        TArray<FVector2f> Pts; Pts.Add(A); Pts.Add(B);
        FLinearColor C = Tint; C.A *= Alpha;
        FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, W);
    };

    // 發光節點：暖橘亮點＋兩圈淡暈（示意圖 A14/A15 幾何頂點）
    auto Node = [&](const FVector2f& P, float R)
    {
        const FLinearColor Warm(1.f, 0.62f, 0.38f, 1.f);
        for (int32 k = 3; k >= 1; --k)
        {
            TArray<FVector2f> Pts; Pts.Add(P); Pts.Add(P + FVector2f(0.6f, 0.f));
            FLinearColor C = Warm; C.A = (k == 1 ? 0.95f : 0.16f / k);
            FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, R * (k == 1 ? 1.f : 2.2f * k));
        }
    };

    switch (Kind)
    {
    case Particles:
    {
        // 遠景稀疏星點：固定亂數種子，輕微閃爍
        FRandomStream R(7 + int32(Phase));
        for (int32 i = 0; i < 46; ++i)
        {
            const FVector2f P(S.X * R.FRand(), S.Y * R.FRand());
            const float Tw = 0.5f + 0.5f * FMath::Sin(T * (0.4f + R.FRand()) + R.FRand() * 6.f);
            Line(P, P + FVector2f(0.8f, 0.f), 0.55f + 0.45f * Tw, 2.4f + R.FRand() * 2.0f);   // 星點加亮加大（檢查表 A15 #40）
        }
        break;
    }
    case Ellipsoid:
    {
        // 背景大橢球投影：一圈外輪廓橢圓＋緯圈橢圓弧＋經線弧，極淡，向邊緣淡出
        const int32 N = 96;
        auto Ell = [&](float rx, float ry, float cy, float a) -> FVector2f
        { return FVector2f(S.X * (0.5f + rx * FMath::Cos(a)), S.Y * (cy + ry * FMath::Sin(a))); };
        for (int32 i = 0; i < N; ++i)
        {
            const float a0 = 2.f * PI * i / N, a1 = 2.f * PI * (i + 1) / N;
            Line(Ell(0.49f, 0.49f, 0.5f, a0), Ell(0.49f, 0.49f, 0.5f, a1), 1.f, 1.6f);
        }
        for (int32 k = -3; k <= 3; ++k)
        {   // 緯圈
            const float cy = 0.5f + k * 0.12f, rx = 0.49f * FMath::Sqrt(FMath::Max(0.f, 1.f - FMath::Square(k * 0.245f)));
            for (int32 i = 0; i < 64; ++i)
            {
                const float a0 = 2.f * PI * i / 64, a1 = 2.f * PI * (i + 1) / 64;
                const float front = FMath::Sin((a0 + a1) * 0.5f) > 0.f ? 0.7f : 0.25f;
                Line(Ell(rx, 0.055f, cy, a0), Ell(rx, 0.055f, cy, a1), front * 1.f, 1.2f);
            }
        }
        for (int32 k = 0; k < 7; ++k)
        {   // 經線：垂直方向橢圓，繞軸旋轉
            const float rx = 0.49f * FMath::Cos(PI * k / 7.f + T * 0.02f);
            for (int32 i = 0; i < 64; ++i)
            {
                const float a0 = 2.f * PI * i / 64, a1 = 2.f * PI * (i + 1) / 64;
                Line(Ell(rx, 0.49f, 0.5f, a0), Ell(rx, 0.49f, 0.5f, a1), 0.75f, 1.1f);
            }
        }
        break;
    }
    case Sliver:
    {   // 斜長薄片：細長平行四邊形，斜向 −25°，一條中線
        const FVector2f A(S.X * 0.04f, S.Y * 0.78f), B(S.X * 0.72f, S.Y * 0.04f), C(S.X * 0.96f, S.Y * 0.22f), D(S.X * 0.28f, S.Y * 0.96f);
        Line(A, B, 1.f, 1.f); Line(B, C, 0.9f, 1.f); Line(C, D, 1.f, 1.f); Line(D, A, 0.9f, 1.f); Line(A, C, 0.4f, 0.8f);
        break;
    }
    case Divider:
    {
        Line(FVector2f(S.X * 0.5f, 0.f), FVector2f(S.X * 0.5f, S.Y), 1.f, 0.7f);
        break;
    }
    case WaveMesh:
    {
        // 淡波面：u 橫向、v 縱深；z 以兩個正弦疊成緩慢起伏，向兩端與遠處淡出；細線、交點稍亮
        const int32 NU = 44, NV = 11;
        auto P = [&](float u, float v) -> FVector2f
        {
            const float w = FMath::Sin(u * 5.2f + T * 0.35f + v * 1.7f) * 0.5f + FMath::Sin(u * 2.3f - T * 0.22f + v * 3.1f) * 0.5f;
            const float x = u + (v - 0.5f) * 0.18f * (1.f - u * 0.4f);
            const float y = 0.62f - 0.30f * v + w * (0.12f + 0.06f * v) * 0.6f + (u - 0.5f) * (u - 0.5f) * -0.35f - 0.30f * u;   // 向右上凸起
            return FVector2f(S.X * FMath::Clamp(x, -0.1f, 1.1f), S.Y * (y + 0.2f));
        };
        auto Env = [&](float u, float v) { return FMath::Sin(u * PI) * (0.35f + 0.65f * (1.f - FMath::Abs(v - 0.5f) * 1.6f)); };
        for (int32 j = 0; j <= NV; ++j)
        {
            const float v = float(j) / NV;
            for (int32 i = 0; i < NU; ++i)
            {
                const float u0 = float(i) / NU, u1 = float(i + 1) / NU;
                { const float E = Env((u0 + u1) * 0.5f, v); Line(P(u0, v), P(u1, v), E * 0.22f, 3.2f); Line(P(u0, v), P(u1, v), E * 0.5f, 0.7f); }
            }
        }
        for (int32 i = 0; i <= NU; i += 2)
        {
            const float u = float(i) / NU;
            for (int32 j = 0; j < NV; ++j)
            {
                const float v0 = float(j) / NV, v1 = float(j + 1) / NV;
                { const float E = Env(u, (v0 + v1) * 0.5f); Line(P(u, v0), P(u, v1), E * 0.18f, 3.f); Line(P(u, v0), P(u, v1), E * 0.4f, 0.7f); }
            }
        }
        break;
    }
    case Bipyramid: case Tetra:
    {
        const float Yaw = T * Spin;
        TArray<FVector3f> V; TArray<TPair<int32,int32>> E;
        if (Kind == Bipyramid)
        {
            V = { {0.f,-1.f,0.f}, {0.f,1.f,0.f}, {0.7f,0.f,0.f}, {0.f,0.f,0.7f}, {-0.7f,0.f,0.f}, {0.f,0.f,-0.7f} };
            for (int32 k = 2; k < 6; ++k) { E.Add({0, k}); E.Add({1, k}); E.Add({k, k == 5 ? 2 : k + 1}); }
        }
        else
        {
            V = { {0.f,-0.9f,0.f}, {0.85f,0.55f,0.f}, {-0.45f,0.55f,0.75f}, {-0.45f,0.55f,-0.75f} };
            for (int32 a = 0; a < 4; ++a) for (int32 b = a + 1; b < 4; ++b) E.Add({a, b});
        }
        for (auto& e : E) Line(Proj(V[e.Key], Yaw, 0.35f, S), Proj(V[e.Value], Yaw, 0.35f, S), 0.9f, 1.f);
        for (auto& v : V) Node(Proj(v, Yaw, 0.35f, S), 3.4f);
        break;
    }
    case TiltedRing:
    {
        // 斜環：橢圓＋一個沿環移動的亮點
        const int32 N = 72; const float Rot = -0.38f;
        auto Pt = [&](float a) -> FVector2f
        {
            const float x = FMath::Cos(a) * 0.48f, y = FMath::Sin(a) * 0.17f;
            return FVector2f(S.X * (0.5f + x * FMath::Cos(Rot) - y * FMath::Sin(Rot)), S.Y * (0.5f + x * FMath::Sin(Rot) + y * FMath::Cos(Rot)));
        };
        for (int32 i = 0; i < N; ++i)
        {
            const float a0 = 2.f * PI * i / N, a1 = 2.f * PI * (i + 1) / N;
            { const float Al = 0.55f + 0.45f * FMath::Sin(a0 + 0.8f); Line(Pt(a0), Pt(a1), Al * 0.25f, 3.f); Line(Pt(a0), Pt(a1), Al, 1.1f); }
        }
        const FVector2f Dot = Pt(T * Spin * 2.f);
        Node(Dot, 4.f);
        break;
    }
    case Diamond:
    {
        // 菱片：薄菱形＋兩條對角線，緩慢左右傾
        const float Sk = -0.16f + FMath::Sin(T * Spin) * 0.03f;   // 上端偏左、下端偏右＝向右下斜（檢查表 A15 #36）
        const FVector2f A(S.X * (0.5f + Sk), 0.04f * S.Y), B(S.X * 0.96f, S.Y * 0.5f), C(S.X * (0.5f - Sk), S.Y * 0.96f), D(S.X * 0.04f, S.Y * 0.5f);
        Line(A, B, 1.f, 1.f); Line(B, C, 1.f, 1.f); Line(C, D, 1.f, 1.f); Line(D, A, 1.f, 1.f);
        Line(A, C, 0.45f, 0.8f); Line(B, D, 0.45f, 0.8f);
        break;
    }
    }
    return Layer;
}
