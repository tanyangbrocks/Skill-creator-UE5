#include "UUiFxPageWidget.h"
#include "DiagLog.h"
#include "Rendering/DrawElements.h"
#include "UiEffectsParams.h"

void UUiFxPageWidget::SetupPage(int32 InPage, const FVector4& InSrcRect)
{
    Page = InPage; Src = InSrcRect;
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UUiFxPageWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    T += InDeltaTime;
}

namespace
{
    // 量測後的亮度校正：GPT 的線 alpha 是保守起始值，示意圖實際較亮（與 compare 並排圖對照後調整）
    constexpr float kLineGain = 2.2f;
    float SS(float A, float B, float X) { const float t = FMath::Clamp((X - A) / (B - A), 0.f, 1.f); return t * t * (3.f - 2.f * t); }
    FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A) { FLinearColor C = FLinearColor::FromSRGBColor(FColor(R, G, B, 255)); C.A = A; return C; }
    FVector2f Bez(const float P[4][2], float t)
    {
        const float a = (1 - t) * (1 - t) * (1 - t), b = 3 * (1 - t) * (1 - t) * t, c = 3 * (1 - t) * t * t, d = t * t * t;
        return FVector2f(a * P[0][0] + b * P[1][0] + c * P[2][0] + d * P[3][0], a * P[0][1] + b * P[1][1] + c * P[2][1] + d * P[3][1]);
    }
    // 科恩斯曲帶：回傳未映射的 (X,Y)（FORMULAS「A14波面公式」）
    FVector2f Coons(const UiFx::FMesh& M, float u, float v)
    {
        const FVector2f Tt = Bez(M.Top, u), Bb = Bez(M.Bottom, u), Ll = Bez(M.Left, v), Rr = Bez(M.Right, v);
        const FVector2f P00 = Bez(M.Top, 0.f), P10 = Bez(M.Top, 1.f), P01 = Bez(M.Bottom, 0.f), P11 = Bez(M.Bottom, 1.f);
        const FVector2f C = (1 - v) * Tt + v * Bb + (1 - u) * Ll + u * Rr
            - ((1 - u) * (1 - v) * P00 + u * (1 - v) * P10 + (1 - u) * v * P01 + u * v * P11);
        const float H = (1 - u) * (1 - v) * M.H[0] + u * (1 - v) * M.H[1] + (1 - u) * v * M.H[2] + u * v * M.H[3] + M.Bulge * FMath::Sin(PI * u) * FMath::Sin(PI * v);
        return FVector2f(C.X + 0.12f * (H - 0.5f), C.Y - 0.35f * (H - 0.5f));
    }
    FVector2f Rot(const FVector2f& P, const FVector2f& C, float Deg)
    {
        const float a = FMath::DegreesToRadians(Deg), c = FMath::Cos(a), s = FMath::Sin(a);
        const FVector2f d = P - C;
        return C + FVector2f(d.X * c - d.Y * s, d.X * s + d.Y * c);   // y 向下：正角＝順時針
    }
}

int32 UUiFxPageWidget::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull,
                                   FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    Layer = Super::NativePaint(Args, G, Cull, Out, Layer, Style, bParentEnabled);
    const FVector2f S = FVector2f(G.GetLocalSize());
    if (S.X < 8.f || S.Y < 8.f) { SC_EXIT(RuntimeExit, "UUiFxPageWidget::NativePaint", "S_X_8_f_S_Y_8_f"); return Layer; }
    ++Layer;
    const float Sx = S.X / float(Src.Z), Sy = S.Y / float(Src.W), Sc = FMath::Min(Sx, Sy);
    auto Map = [&](const FVector2f& P) { return FVector2f((P.X - float(Src.X)) * Sx, (P.Y - float(Src.Y)) * Sy); };

    // 畫折線：寬度以原圖 px 計；不足 1 螢幕 px 時加粗到 1 並依比例降 alpha，維持總亮度
    auto Poly = [&](const TArray<FVector2f>& SrcPts, FLinearColor C, float WSrc)
    {
        if (SrcPts.Num() < 2 || C.A <= 0.001f) { SC_EXIT(RuntimeExit, "UUiFxPageWidget::NativePaint", "SrcPts_Num_2_C_A_0_001f"); return; }
        TArray<FVector2f> Pts; Pts.Reserve(SrcPts.Num());
        for (const FVector2f& P : SrcPts) Pts.Add(Map(P));
        C.A = FMath::Min(1.f, C.A * kLineGain);
        const float W = WSrc * Sc;
        if (W < 1.f) C.A *= FMath::Max(W, 0.25f);
        FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, FMath::Max(1.f, W));
    };
    auto Dot = [&](const FVector2f& P, FLinearColor C, float RadiusSrc)
    {
        TArray<FVector2f> Pts; Pts.Add(Map(P) - FVector2f(0.4f, 0.f)); Pts.Add(Map(P) + FVector2f(0.4f, 0.f));
        FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Pts, ESlateDrawEffect::None, C, true, FMath::Max(1.2f, 2.f * RadiusSrc * Sc));
    };
    auto InRect = [&](const float R[4]) { return R[0] + R[2] > Src.X - 1 && R[0] < Src.X + Src.Z + 1 && R[1] + R[3] > Src.Y - 1 && R[1] < Src.Y + Src.W + 1; };

    // 固定挑出 24 個交點（FORMULAS：排除最外圈，雜湊鍵最小者；不隨幀重抽）
    auto PickInter = [](int32 NH, int32 NV, TArray<TPair<int32, int32>>& OutIdx)
    {
        TArray<TTuple<uint64, int32, int32>> All;
        int32 j = 0;
        for (int32 r = 0; r < NH; ++r) for (int32 c = 0; c < NV; ++c, ++j)
            if (r > 0 && r < NH - 1 && c > 0 && c < NV - 1) All.Add(MakeTuple((uint64(j) * 1103515245ull + 12345ull) % 2147483648ull, r, c));
        All.Sort([](const TTuple<uint64, int32, int32>& A, const TTuple<uint64, int32, int32>& B) { return A.Get<0>() < B.Get<0>(); });
        for (int32 i = 0; i < FMath::Min(24, All.Num()); ++i) OutIdx.Add(TPair<int32, int32>(All[i].Get<1>(), All[i].Get<2>()));
    };

    // ── 多面體線框 ──
    for (int32 pi = 0; pi < UiFx::GPolyCount; ++pi)
    {
        const UiFx::FPoly& P = UiFx::GPolys[pi];
        if (P.Page != Page) { SC_EXIT(RuntimeExit, "UUiFxPageWidget::NativePaint", "P_Page_Page"); continue; }
        const float Ang = FMath::DegreesToRadians(P.SpinDegS * T);
        const float ca = FMath::Cos(Ang), sa = FMath::Sin(Ang);
        const FVector2f RC(P.Rect[0] + P.Rect[2] * 0.5f, P.Rect[1] + P.Rect[3] * 0.5f);
        const float Roll = (P.RollPeriod > 0.f) ? P.RollAmpDeg * FMath::Sin(2.f * PI * T / P.RollPeriod) : 0.f;
        FVector2f Pt[8]; float Zs[8];
        for (int32 i = 0; i < P.NV; ++i)
        {
            const float dx = P.V[i][0] - 0.5f, dz = P.V[i][2] - 0.5f;
            const float X = 0.5f + dx * ca + dz * sa, Z = 0.5f - dx * sa + dz * ca;
            FVector2f Q(P.Rect[0] + X * P.Rect[2], P.Rect[1] + P.V[i][1] * P.Rect[3]);
            if (Roll != 0.f) Q = Rot(Q, RC, Roll);
            Pt[i] = Q; Zs[i] = Z;
        }
        for (int32 e = 0; e < P.NE; ++e)
        {
            const int32 a = P.E[e][0], b = P.E[e][1];
            const float q = SS(0.25f, 0.75f, 0.5f * (Zs[a] + Zs[b]));
            TArray<FVector2f> L; L.Add(Pt[a]); L.Add(Pt[b]);
            Poly(L, Srgb(P.R, P.G, P.B, FMath::Lerp(P.AMin, P.AMax, q)), P.Width);
        }
    }

    // ── 斜環與繞行光點（A14）──
    if (Page == 14)
    {
        const UiFx::FRing& R = UiFx::GRing;
        const FVector2f C(R.Rect[0] + R.Rect[2] * 0.5f, R.Rect[1] + R.Rect[3] * 0.5f);
        const float a = R.Major * 0.5f, b = a * R.Ratio;
        const float Roll = R.RollDeg + R.RollAmp * FMath::Sin(2.f * PI * T / R.RollPeriod);
        auto OnRing = [&](float Th) { return Rot(C + FVector2f(a * FMath::Cos(Th), b * FMath::Sin(Th)), C, Roll); };
        const int32 N = 96;
        for (int32 i = 0; i < N; ++i)
        {
            const float t0 = 2.f * PI * i / N, t1 = 2.f * PI * (i + 1) / N;
            const float front = FMath::Sin(0.5f * (t0 + t1)) >= 0.f ? R.AFront : R.ABack;
            TArray<FVector2f> L; L.Add(OnRing(t0)); L.Add(OnRing(t1));
            Poly(L, Srgb(R.R, R.G, R.B, front), R.Width);
        }
        const FVector2f Pp = OnRing(FMath::DegreesToRadians(R.OrbitDegS * T));
        Dot(Pp, Srgb(R.PR, R.PG, R.PB, R.PHalo), R.PHaloRad);
        Dot(Pp, Srgb(R.PR, R.PG, R.PB, R.PCore), R.PRad);
    }

    // ── 曲面網 ──
    for (int32 mi = 0; mi < UiFx::GMeshCount; ++mi)
    {
        const UiFx::FMesh& M = UiFx::GMeshes[mi];
        if (M.Page != Page) { SC_EXIT(RuntimeExit, "UUiFxPageWidget::NativePaint", "M_Page_Page"); continue; }
        const FVector2f RC(M.Rect[0] + M.Rect[2] * 0.5f, M.Rect[1] + M.Rect[3] * 0.5f);
        const float Roll = M.RollPeriod > 0.f ? M.RollAmp * FMath::Sin(2.f * PI * T / M.RollPeriod) : 0.f;
        float Xmin = 1e9f, Ymin = 1e9f, Xmax = -1e9f, Ymax = -1e9f;
        if (M.Kind == 0)
        {
            for (int32 i = 0; i <= 24; ++i) for (int32 j = 0; j <= 24; ++j)
            {
                const FVector2f Q = Coons(M, i / 24.f, j / 24.f);
                Xmin = FMath::Min(Xmin, Q.X); Xmax = FMath::Max(Xmax, Q.X); Ymin = FMath::Min(Ymin, Q.Y); Ymax = FMath::Max(Ymax, Q.Y);
            }
        }
        const float ThMax = FMath::DegreesToRadians(M.ThetaMaxDeg), PhMax = FMath::DegreesToRadians(M.PhiMaxDeg);
        // 回傳原圖座標；OutZ、OutMask 供透明度用
        auto Surf = [&](float u, float v, float& OutZ, float& OutMask) -> FVector2f
        {
            FVector2f Q; OutZ = 0.5f;
            if (M.Kind == 0)
            {
                const FVector2f C = Coons(M, u, v);
                float sx = M.Rect[0] + (C.X - Xmin) / (Xmax - Xmin) * M.Rect[2];
                float sy = M.Rect[1] + (C.Y - Ymin) / (Ymax - Ymin) * M.Rect[3];
                sy += M.WaveAmp * M.Rect[3] * FMath::Sin(2.f * PI * (T / M.WavePeriod - u + 0.35f * v) + M.WavePhase) * FMath::Sin(PI * u) * FMath::Sin(PI * v);
                Q = FVector2f(sx, sy);
                OutMask = SS(0.f, 0.10f, u) * (1.f - SS(0.88f, 1.f, u)) * SS(0.f, 0.08f, v) * (1.f - SS(0.86f, 1.f, v));
            }
            else
            {
                // u：經度方向 θ，v：緯度方向 φ
                const float th = FMath::Lerp(-ThMax, ThMax, u), ph = FMath::Lerp(-PhMax, PhMax, v);
                const float X = 0.5f + 0.49f * FMath::Sin(th) * FMath::Cos(ph), Y = 0.5f + 0.49f * FMath::Sin(ph);
                OutZ = FMath::Cos(th) * FMath::Cos(ph);
                float sy = M.Rect[1] + Y * M.Rect[3] + M.WaveAmp * M.Rect[3] * FMath::Sin(2.f * PI * T / M.WavePeriod - th) * FMath::Cos(ph);
                Q = FVector2f(M.Rect[0] + X * M.Rect[2], sy);
                OutMask = SS(0.f, 0.12f, u) * (1.f - SS(0.88f, 1.f, u));
            }
            return Roll != 0.f ? Rot(Q, RC, Roll) : Q;
        };
        const FLinearColor Col = Srgb(M.R, M.G, M.B, 1.f);
        const int32 NS = 128, Run = 16;
        auto DrawLine = [&](bool bHoriz, float k)
        {
            for (int32 s0 = 0; s0 < NS; s0 += Run)
            {
                TArray<FVector2f> L; float MidA = 0.f;
                for (int32 s = s0; s <= FMath::Min(NS, s0 + Run); ++s)
                {
                    const float t = float(s) / NS, u = bHoriz ? t : k, v = bHoriz ? k : t;
                    float Z, Mk; L.Add(Surf(u, v, Z, Mk));
                    if (s == s0 + Run / 2) MidA = (M.Kind == 0) ? M.AMax * Mk : M.AMax * (0.35f + 0.65f * (1.f - Z)) * Mk;
                }
                FLinearColor C = Col; C.A = MidA;
                Poly(L, C, M.Width);
            }
        };
        // Kind 0：橫線固定 v；Kind 1：緯線固定 φ（v）、經線固定 θ（u）。兩者線的走向一致
        for (int32 r = 0; r < M.HLines; ++r) DrawLine(true, float(r) / (M.HLines - 1));
        for (int32 c = 0; c < M.VLines; ++c) DrawLine(false, float(c) / (M.VLines - 1));
        TArray<TPair<int32, int32>> Pick; PickInter(M.HLines, M.VLines, Pick);
        for (const TPair<int32, int32>& rc : Pick)
        {
            float Z, Mk; const FVector2f Pp = Surf(float(rc.Value) / (M.VLines - 1), float(rc.Key) / (M.HLines - 1), Z, Mk);
            Dot(Pp, Srgb(M.R, M.G, M.B, M.AInter), 0.9f);
        }
    }

    // ── 遠景星點（每顆各自週期、相位；不位移）──
    const UiFx::FStar* Stars = Page == 14 ? UiFx::GStarsA14 : UiFx::GStarsA15;
    const int32 NStar = Page == 14 ? UiFx::GStarsA14Count : UiFx::GStarsA15Count;
    for (int32 i = 0; i < NStar; ++i)
    {
        const UiFx::FStar& St = Stars[i];
        if (St.X < Src.X || St.X > Src.X + Src.Z || St.Y < Src.Y || St.Y > Src.Y + Src.W) { SC_EXIT(RuntimeExit, "UUiFxPageWidget::NativePaint", "St_X_Src_X_St_X_Src_X_Src_Z_St_Y_Src_Y_St_Y_Src_Y_Src_W"); continue; }
        const float a = FMath::Lerp(UiFx::GStarAlphaMin, UiFx::GStarAlphaMax, 0.5f + 0.5f * FMath::Sin(2.f * PI * T / St.Period + St.Phase));
        Dot(FVector2f(St.X, St.Y), Srgb(St.R, St.G, St.B, a), St.Radius);
    }
    return Layer;
}
