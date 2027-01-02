#include "UStyleASkillTransitionWidget.h"
#include "UiStyleAssets.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/AppStyle.h"
#include "HAL/IConsoleManager.h"
#include "DiagLog.h"

static TAutoConsoleVariable<int32> CVarSkillTransEnabled(TEXT("ui.SkillTransition.Enabled"), 1, TEXT("技能面板進出場動畫總開關（0＝只做 150ms 透明度切換）"));

namespace
{
    constexpr float StDW = 1586.f, StDH = 992.f;                 // 設計座標基準
    constexpr float StEnterMs = 700.f, StExitMs = 550.f, StFadeOnlyMs = 150.f;
    constexpr int32 StGridU = 32, StGridV = 16, StRidgeSamples = 64;
    const FVector2f StDefaultOrigin(0.15f * StDW, 0.50f * StDH);

    float StCl(float V) { return FMath::Clamp(V, 0.f, 1.f); }
    float StSm(float X) { X = StCl(X); return X * X * (3.f - 2.f * X); }
    float StSeg(float T, float A, float B) { return StSm((T - A) / (B - A)); }
    FColor StCol(uint8 R, uint8 G, uint8 B, float A) { return FColor(R, G, B, (uint8)FMath::Clamp(FMath::RoundToInt(A * 255.f), 0, 255)); }
}

void UStyleASkillTransitionWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::Visible);
    TexMembrane = UiStyle::Tex(FName("A_skill_SK01_membrane"));
    TexRidge    = UiStyle::Tex(FName("A_skill_SK02_ridge"));
    TexInk      = UiStyle::Tex(FName("A_skill_SK03_ink_finish"));
    TexRing     = UiStyle::Tex(FName("A_skill_SK04_orb_ring"));
    TexInterior = UiStyle::Tex(FName("A_skill_SK05_orb_interior"));
    auto Init = [](FSlateBrush& B, UTexture2D* T, FVector2D Sz) { B.DrawAs = ESlateBrushDrawType::Image; B.ImageSize = Sz; if (T) B.SetResourceObject(T); };
    Init(BrMembrane, TexMembrane, FVector2D(1536, 1024)); Init(BrRidge, TexRidge, FVector2D(1536, 512));
    Init(BrInk, TexInk, FVector2D(1024, 342)); Init(BrRing, TexRing, FVector2D(600, 600)); Init(BrInterior, TexInterior, FVector2D(600, 600));
    bAssetsOk = TexMembrane && TexRidge && TexInk && TexRing && TexInterior;
    SC_DIAG(SkillTransDiag, Info, TEXT("初始化：膜=%d 亮脊=%d 收筆=%d 環=%d 內球=%d → 可播完整動畫=%d"),
        TexMembrane ? 1 : 0, TexRidge ? 1 : 0, TexInk ? 1 : 0, TexRing ? 1 : 0, TexInterior ? 1 : 0, bAssetsOk ? 1 : 0);
}

UStyleASkillTransitionWidget::FState UStyleASkillTransitionWidget::StateAt(EMode M, float T) const
{
    FState S; T = FMath::Max(0.f, T);
    if (M == EMode::Enter)
    {
        S.P = StSeg(T, 120, 500); S.Fold = 0.f; S.Mem = StSeg(T, 80, 170) * (1.f - StSeg(T, 440, 700));
        S.Dest = StSeg(T, 300, 540); S.Orb = 1.f - StSeg(T, 160, 450); S.Flow = 0.f; S.Finish = 0.f;
    }
    else
    {
        S.P = 1.f - StSeg(T, 180, 430); S.Fold = StSeg(T, 180, 430); S.Mem = StSeg(T, 100, 200) * (1.f - StSeg(T, 410, 500));
        S.Dest = 1.f - StSeg(T, 100, 400); S.Orb = StSeg(T, 350, 500); S.Flow = StSeg(T, 70, 250); S.Finish = StSeg(T, 430, 480) * (1.f - StSeg(T, 480, 550));
    }
    return S;
}

// DESIGN.md 曲面公式；自訂原點泛化：L=(W−Ox)·p、Hc=0.88·min(Oy,H−Oy)·p^0.72（預設原點時與固定公式相同）
FVector2f UStyleASkillTransitionWidget::Pt(float U, float V, const FState& S) const
{
    const float L = (StDW - Origin.X) * S.P;
    const float Hc = 0.88f * FMath::Min(Origin.Y, StDH - Origin.Y) * FMath::Pow(S.P, 0.72f);
    const float Sn = FMath::Pow(FMath::Max(0.f, FMath::Sin(PI * U)), 0.72f);
    return FVector2f(Origin.X + U * L,
        Origin.Y + (2.f * V - 1.f) * Hc * Sn * (1.f - 0.75f * S.Fold) + FMath::Sin(U * 6.f * PI) * FMath::Sin(V * PI) * Hc * 0.1f * S.Fold);
}

void UStyleASkillTransitionWidget::Play(EMode Mode, UWidget* Dest, UWidget* Old, FVector2D OriginAbs, bool bHasOrigin, TFunction<void()> OnFinished)
{
    FinishNow();
    DestW = Dest; OldW = Old; Finished = MoveTemp(OnFinished);
    CurMode = Mode;
    bFadeOnly = !bAssetsOk || CVarSkillTransEnabled.GetValueOnGameThread() == 0;
    bPendingOrigin = (Mode == EMode::Enter) && bHasOrigin;
    PendingOriginAbs = OriginAbs;
    if (Mode == EMode::Enter && !bHasOrigin) Origin = StDefaultOrigin;
    bReady = false; bLoggedFirst = false; TimeMs = 0.f; bPlaying = true;
    // 進入：新面板先全透明，舊頁維持不透明；退出：舊頁從全透明開始（呼叫端要先把它設成可見）
    if (Dest) Dest->SetRenderOpacity(Mode == EMode::Enter ? 0.f : 1.f);
    if (Old) Old->SetRenderOpacity(Mode == EMode::Enter ? 1.f : 0.f);
    if (!IsInViewport())
    {
        AddToViewport(19000);
        SetAnchorsInViewport(FAnchors(0.f, 0.f, 1.f, 1.f));
    }
    SetVisibility(ESlateVisibility::Visible);
    SC_DIAG(SkillTransDiag, Info, TEXT("開始：%s 降級純淡入淡出=%d 有圓球座標=%d 舊頁=%d 新面板=%d 資源齊=%d 總開關=%d"),
        Mode == EMode::Enter ? TEXT("進入") : TEXT("退出"), bFadeOnly ? 1 : 0, bHasOrigin ? 1 : 0, Old ? 1 : 0, Dest ? 1 : 0, bAssetsOk ? 1 : 0, CVarSkillTransEnabled.GetValueOnGameThread());
}

void UStyleASkillTransitionWidget::FinishNow()
{
    if (!bPlaying) { SC_EXIT(RuntimeExit, "UStyleASkillTransitionWidget::FinishNow", "bPlaying"); return; }
    bPlaying = false;
    // 終態：進入＝面板全顯、舊頁還原不透明（呼叫端自己決定要不要收起來）；退出＝面板透明，舊頁全顯
    if (UWidget* D = DestW.Get()) D->SetRenderOpacity(CurMode == EMode::Enter ? 1.f : 0.f);
    if (UWidget* O = OldW.Get()) O->SetRenderOpacity(1.f);
    RemoveFromParent();
    SC_DIAG(SkillTransDiag, Info, TEXT("結束：%s 已播 %.0fms"), CurMode == EMode::Enter ? TEXT("進入") : TEXT("退出"), TimeMs);
    DestW.Reset(); OldW.Reset();
    TFunction<void()> Cb = MoveTemp(Finished);
    Finished = nullptr;
    if (Cb) Cb();
}

void UStyleASkillTransitionWidget::NativeTick(const FGeometry& G, float Dt)
{
    Super::NativeTick(G, Dt);
    if (!bPlaying) { SC_EXIT(RuntimeExit, "UStyleASkillTransitionWidget::NativeTick", "bPlaying"); return; }
    const FVector2f Sz = G.GetLocalSize();
    if (Sz.X < 8.f || Sz.Y < 8.f) { SC_EXIT(RuntimeExit, "UStyleASkillTransitionWidget::NativeTick", "Sz_X_8_f_Sz_Y_8_f"); return; }
    LocScale = FMath::Min(Sz.X / StDW, Sz.Y / StDH);
    LocOff = FVector2f((Sz.X - StDW * LocScale) * 0.5f, (Sz.Y - StDH * LocScale) * 0.5f);
    if (!bReady)
    {
        bReady = true;
        StartSec = FPlatformTime::Seconds();
        if (bPendingOrigin)
        {
            bPendingOrigin = false;
            const FVector2f Loc = G.AbsoluteToLocal(FVector2f(PendingOriginAbs));
            FVector2f D = (Loc - LocOff) / LocScale;
            const bool bInBand = D.X >= 0.08f * StDW && D.X <= 0.35f * StDW && D.Y >= 0.25f * StDH && D.Y <= 0.75f * StDH;
            SC_DIAG(SkillTransDiag, Info, TEXT("圓球座標：螢幕絕對=(%.0f,%.0f) 設計=(%.0f,%.0f) 安全帶內=%d → %s"),
                PendingOriginAbs.X, PendingOriginAbs.Y, D.X, D.Y, bInBand ? 1 : 0, bInBand ? TEXT("用圓球位置") : TEXT("超出安全帶，改用固定入口（80ms 引導光絲未做）"));
            Origin = bInBand ? D : StDefaultOrigin;
        }
    }
    TimeMs = (float)((FPlatformTime::Seconds() - StartSec) * 1000.0);
    const float Total = bFadeOnly ? StFadeOnlyMs : (CurMode == EMode::Enter ? StEnterMs : StExitMs);
    if (TimeMs >= Total) { SC_EXIT(RuntimeExit, "UStyleASkillTransitionWidget::NativeTick", "TimeMs_Total"); FinishNow(); return; }

    float Dest, Mem = 0.f;
    if (bFadeOnly) { const float F = StSm(TimeMs / StFadeOnlyMs); Dest = CurMode == EMode::Enter ? F : 1.f - F; }
    else { const FState S = StateAt(CurMode, TimeMs); Dest = S.Dest; Mem = S.Mem; }
    if (UWidget* D = DestW.Get()) D->SetRenderOpacity(Dest);
    if (UWidget* O = OldW.Get()) O->SetRenderOpacity((1.f - Dest) * (1.f - 0.2f * Mem));
    if (!bLoggedFirst)
    {
        bLoggedFirst = true;
        SC_DIAG(SkillTransDiag, Info, TEXT("首幀：視窗=(%.0f,%.0f) 縮放=%.3f 偏移=(%.0f,%.0f) 入口=(%.0f,%.0f) 節點回流資料=%d條%s"),
            Sz.X, Sz.Y, LocScale, LocOff.X, LocOff.Y, Origin.X, Origin.Y, FlowPathsDesign.Num(), FlowPathsDesign.Num() == 0 ? TEXT("（用 fallback 弧線）") : TEXT(""));
    }
}

int32 UStyleASkillTransitionWidget::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull,
    FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
    const int32 Base = Super::NativePaint(Args, G, Cull, Out, LayerId, Style, bParentEnabled);
    if (!bPlaying || !bReady || bFadeOnly) { SC_EXIT(RuntimeExit, "UStyleASkillTransitionWidget::NativePaint", "bPlaying_bReady_bFadeOnly"); return Base; }

    const FState S = StateAt(CurMode, TimeMs);
    const float Sc = LocScale;
    const float TM = TimeMs;
    const bool bExit = CurMode == EMode::Exit;
    int32 Layer = Base;
    const FSlateRenderTransform RT = G.GetAccumulatedRenderTransform();
    FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
    const FSlateBrush* WhiteBr = FAppStyle::Get().GetBrush("WhiteBrush");

    Out.PushClip(FSlateClippingZone(G));

    auto Verts = [&](const FSlateBrush& Br, const TArray<FVector2f>& Pos, const TArray<FVector2f>& UV, const TArray<FColor>& Cols, const TArray<SlateIndex>& Idx)
    {
        if (!Renderer || Pos.Num() < 3 || Idx.Num() < 3) { SC_EXIT(RuntimeExit, "UStyleASkillTransitionWidget::NativePaint", "Renderer_Pos_Num_3_Idx_Num_3"); return; }
        TArray<FSlateVertex> V; V.Reserve(Pos.Num());
        for (int32 i = 0; i < Pos.Num(); ++i) V.Add(FSlateVertex::Make(RT, Pos[i], UV[i], Cols[i]));
        FSlateDrawElement::MakeCustomVerts(Out, Layer, Renderer->GetResourceHandle(Br), V, Idx, nullptr, 0, 0);
    };

    const bool bSurface = S.P >= 0.002f && S.Mem >= 0.001f;
    if (bSurface)
    {
        // ── 紫膜：33×17 頂點網格，UV＝(u,v) ─────────────────────────
        {
            TArray<FVector2f> P, UV; TArray<FColor> C; TArray<SlateIndex> I;
            const FColor Cw = StCol(255, 255, 255, S.Mem * 0.9f);
            for (int32 j = 0; j <= StGridV; ++j)
                for (int32 i = 0; i <= StGridU; ++i)
                {
                    const float U = (float)i / StGridU, V = (float)j / StGridV;
                    P.Add(ToLocal(Pt(U, V, S))); UV.Add(FVector2f(U, V)); C.Add(Cw);
                }
            for (int32 j = 0; j < StGridV; ++j)
                for (int32 i = 0; i < StGridU; ++i)
                {
                    const SlateIndex a = j * (StGridU + 1) + i, b = a + 1, c = a + (StGridU + 1), d = c + 1;
                    I.Add(a); I.Add(b); I.Add(d);  I.Add(a); I.Add(d); I.Add(c);   // (00,10,11)、(00,11,01)；兩個面向都畫，不依賴剔除
                    I.Add(a); I.Add(d); I.Add(b);  I.Add(a); I.Add(c); I.Add(d);
                }
            Verts(BrMembrane, P, UV, C, I);
            ++Layer;
        }
        // ── 經緯線：15 條 v 線、16 條 u 線，線寬 0.9、#ad84f2、alpha 0.45·mem ───────────
        {
            const FLinearColor Gc = FLinearColor::FromSRGBColor(StCol(0xad, 0x84, 0xf2, S.Mem * 0.45f));
            const float Th = FMath::Max(1.f, 0.9f * Sc);
            for (int32 a = 1; a < 16; ++a)
            {
                TArray<FVector2f> L; for (int32 b = 0; b <= 64; ++b) L.Add(ToLocal(Pt(b / 64.f, a / 16.f, S)));
                FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), L, ESlateDrawEffect::None, Gc, true, Th);
            }
            for (int32 a = 1; a < 32; a += 2)
            {
                TArray<FVector2f> L; for (int32 b = 0; b <= 32; ++b) L.Add(ToLocal(Pt(a / 32.f, b / 32.f, S)));
                FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), L, ESlateDrawEffect::None, Gc, true, Th);
            }
            ++Layer;
        }
        // ── 前緣亮脊：v=0、v=1 兩條邊，65 樣本，U 依累計弧長，取 SK02 的 y160..340，帶寬 40 ────────
        for (int32 Edge = 0; Edge < 2; ++Edge)
        {
            TArray<FVector2f> Pts; for (int32 i = 0; i <= StRidgeSamples; ++i) Pts.Add(ToLocal(Pt((float)i / StRidgeSamples, (float)Edge, S)));
            TArray<float> Len; Len.Add(0.f);
            for (int32 i = 1; i < Pts.Num(); ++i) Len.Add(Len.Last() + FVector2f::Distance(Pts[i], Pts[i - 1]));
            const float Total = FMath::Max(Len.Last(), 1.f);
            TArray<FVector2f> P, UV; TArray<FColor> C; TArray<SlateIndex> I;
            const float Half = 20.f * Sc, V0 = 160.f / 512.f, V1 = 340.f / 512.f;
            const FColor Cw = StCol(255, 255, 255, S.Mem * 0.9f);
            for (int32 i = 0; i < Pts.Num(); ++i)
            {
                const FVector2f Tg = (Pts[FMath::Min(i + 1, Pts.Num() - 1)] - Pts[FMath::Max(i - 1, 0)]).GetSafeNormal();
                const FVector2f Nm(-Tg.Y, Tg.X);
                const float U = Len[i] / Total;
                P.Add(Pts[i] - Nm * Half); UV.Add(FVector2f(U, V0)); C.Add(Cw);
                P.Add(Pts[i] + Nm * Half); UV.Add(FVector2f(U, V1)); C.Add(Cw);
            }
            for (int32 i = 0; i + 1 < Pts.Num(); ++i)
            {
                const SlateIndex a = i * 2, b = a + 1, c = a + 2, d = a + 3;
                I.Add(a); I.Add(b); I.Add(d);  I.Add(a); I.Add(d); I.Add(c);
                I.Add(a); I.Add(d); I.Add(b);  I.Add(a); I.Add(c); I.Add(d);
            }
            Verts(BrRidge, P, UV, C, I);
        }
        ++Layer;
        // ── 幾何碎片 6 片（細線輪廓；偶數四邊橘、奇數三角紫）───────────────────────────
        for (int32 k = 0; k < 6; ++k)
        {
            const FVector2f C = ToLocal(Pt(0.19f + k * 0.125f, (k % 2) ? 0.06f : 0.94f, S));
            const float R = (7.f + (k % 3) * 3.f) * Sc;
            const float Ang = (k * 0.7f + TM * 0.0008f) * (bExit ? -1.f : 1.f);
            const int32 N = (k % 2) ? 3 : 4;
            TArray<FVector2f> L;
            for (int32 j = 0; j <= N; ++j) { const float A = Ang + (j % N) * 2.f * PI / N; L.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R); }
            const FLinearColor Cc = (k % 2) ? FLinearColor::FromSRGBColor(StCol(0xc4, 0xa5, 0xff, S.Mem * 0.65f)) : FLinearColor::FromSRGBColor(StCol(0xff, 0xc6, 0x9b, S.Mem * 0.65f));
            FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), L, ESlateDrawEffect::None, Cc, true, FMath::Max(1.f, 1.2f * Sc));
        }
        ++Layer;
    }

    // 扇形光暈（中心到外緣的頂點色漸層，貼白色筆刷）
    auto Fan = [&](const FVector2f& C, float R0, const FColor& Cin, float R1, const FColor& Cmid, const FColor& Cout)
    {
        if (!WhiteBr) { SC_EXIT(RuntimeExit, "UStyleASkillTransitionWidget::NativePaint", "WhiteBr"); return; }
        const int32 Ns = 24;
        TArray<FVector2f> P, UV; TArray<FColor> Cs; TArray<SlateIndex> I;
        P.Add(C); UV.Add(FVector2f(0.5f, 0.5f)); Cs.Add(Cin);
        for (int32 s = 0; s < Ns; ++s) { const float A = s * 2.f * PI / Ns; P.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R0); UV.Add(FVector2f(0.5f, 0.5f)); Cs.Add(Cmid); }
        for (int32 s = 0; s < Ns; ++s) { const float A = s * 2.f * PI / Ns; P.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R1); UV.Add(FVector2f(0.5f, 0.5f)); Cs.Add(Cout); }
        for (int32 s = 0; s < Ns; ++s)
        {
            const int32 n = (s + 1) % Ns;
            I.Add(0); I.Add(1 + s); I.Add(1 + n);
            I.Add(1 + s); I.Add(1 + Ns + s); I.Add(1 + Ns + n);  I.Add(1 + s); I.Add(1 + Ns + n); I.Add(1 + n);
        }
        Verts(*WhiteBr, P, UV, Cs, I);
    };

    // ── 回流亮點（退出 70–300ms）：沒有真實連線資料時用 fallback 弧線 ───────────────────
    if (bExit && TM >= 70.f && TM <= 300.f)
    {
        const float A = 1.f - StSeg(TM, 230, 300);
        TArray<TArray<FVector2f>> Paths = FlowPathsDesign;
        if (Paths.Num() == 0)
        {
            static const FVector2f Src[3] = { FVector2f(.45f * StDW, .31f * StDH), FVector2f(.51f * StDW, .66f * StDH), FVector2f(.35f * StDW, .52f * StDH) };
            for (const FVector2f& Sx : Src)
            {
                const FVector2f Mid = (Sx + Origin) * 0.5f, Dir = (Origin - Sx), Nm = FVector2f(-Dir.Y, Dir.X).GetSafeNormal() * Dir.Size() * 0.18f;
                TArray<FVector2f> Pa; for (int32 i = 0; i <= 16; ++i) { const float t = i / 16.f, u = 1.f - t; Pa.Add(u * u * Sx + 2.f * u * t * (Mid + Nm) + t * t * Origin); }
                Paths.Add(Pa);
            }
        }
        for (const TArray<FVector2f>& Pa : Paths)
        {
            if (Pa.Num() < 2) { SC_EXIT(RuntimeExit, "UStyleASkillTransitionWidget::NativePaint", "Pa_Num_2"); continue; }
            float Tot = 0.f; for (int32 i = 1; i < Pa.Num(); ++i) Tot += FVector2f::Distance(Pa[i], Pa[i - 1]);
            float Want = Tot * S.Flow, Acc = 0.f; FVector2f Pos = Pa.Last();
            for (int32 i = 1; i < Pa.Num(); ++i)
            {
                const float Sl = FVector2f::Distance(Pa[i], Pa[i - 1]);
                if (Acc + Sl >= Want) { SC_EXIT(RuntimeExit, "UStyleASkillTransitionWidget::NativePaint", "Acc_Sl_Want"); Pos = Pa[i - 1] + (Pa[i] - Pa[i - 1]) * ((Want - Acc) / FMath::Max(Sl, 0.001f)); break; }
                Acc += Sl;
            }
            const FVector2f Lp = ToLocal(Pos);
            Fan(Lp, 3.f * Sc, StCol(0xff, 0xe6, 0xb9, A), 9.f * Sc, StCol(0xff, 0xe6, 0xb9, A * 0.55f), StCol(0xff, 0x99, 0x8e, 0.f));
        }
        ++Layer;
    }

    // ── 圓球：內球 136、環 170（=2.5r）、核心光；進入時 r 由 68 縮到 0.88 ───────────────────
    if (S.Orb > 0.f)
    {
        const float R = 68.f * (bExit ? 1.f : 1.f - 0.12f * StSeg(TM, 0, 100));
        const FVector2f O = ToLocal(Origin);
        const FLinearColor Wc(1.f, 1.f, 1.f, S.Orb);
        FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(R * 2.f * Sc, R * 2.f * Sc), FSlateLayoutTransform(O - FVector2f(R, R) * Sc)), &BrInterior, ESlateDrawEffect::None, Wc);
        FSlateDrawElement::MakeBox(Out, Layer + 1, G.ToPaintGeometry(FVector2f(R * 2.5f * Sc, R * 2.5f * Sc), FSlateLayoutTransform(O - FVector2f(R * 1.25f, R * 1.25f) * Sc)), &BrRing, ESlateDrawEffect::None, Wc);
        Layer += 2;
        Fan(O, 4.f * Sc, StCol(0xff, 0xf8, 0xe4, S.Orb), 20.f * Sc, StCol(0xe1, 0xbe, 0xff, S.Orb), StCol(0xc5, 0x76, 0xff, 0.f));
        ++Layer;
    }
    // ── 收筆墨絲：O+(55,−22)，200×67，只在退出 430–550ms ────────────────────────────────
    if (S.Finish > 0.f)
    {
        const FVector2f P0 = ToLocal(Origin + FVector2f(55.f, -22.f));
        FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(200.f * Sc, 67.f * Sc), FSlateLayoutTransform(P0)), &BrInk, ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, S.Finish));
        ++Layer;
    }
    Out.PopClip();
    return Layer;
}
