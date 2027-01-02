#include "UStyleAGrandTransitionWidget.h"
#include "UiStyleAssets.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/AppStyle.h"
#include "DiagLog.h"

// 公式與常數：包內 runtime.js／renderer.js／config.json／ANIMATION.md
namespace
{
    float GrSat(float X) { return FMath::Clamp(X, 0.f, 1.f); }
    float GrSm(float A, float B, float X) { const float Q = GrSat((X - A) / (B - A)); return Q * Q * (3.f - 2.f * Q); }
    float GrOut(float X) { return 1.f - FMath::Pow(1.f - GrSat(X), 3.f); }
    float GrLerp(float A, float B, float Q) { return A + (B - A) * Q; }
    FColor GrCol(uint8 R, uint8 G, uint8 B, float A) { return FColor(R, G, B, (uint8)FMath::Clamp(FMath::RoundToInt(A * 255.f), 0, 255)); }

    struct FGrVariant { float SeamMs, HandMs, PullMs, TailMs; bool bHands; };
    // 兩種版本揭幕階段都是 1350ms，加上遮蓋 350＋停留 180＋最短 120＝650，全程最短 2000ms（使用者 2027-01-01 改要求一律 2 秒，延長的 500ms 全放在揭幕階段）
    const FGrVariant GrVars[2] = { { 300.f, 0.f, 700.f, 350.f, false }, { 300.f, 250.f, 500.f, 300.f, true } };
    constexpr float GrCloseMs = 350.f, GrSettleMs = 180.f, GrMinHoldMs = 120.f, GrReducedMs = 120.f;

    // 開口半寬（揭幕口形狀）：config.opening
    float GrHalfWidth(float Pull, float YNorm, float W)
    {
        float Profile = 0.22f + (1.f - 0.22f) * FMath::Pow(FMath::Max(0.f, FMath::Sin(PI * YNorm)), 0.35f);
        Profile = GrLerp(Profile, 1.f, GrSm(0.65f, 1.f, Pull));
        return W * 0.56f * FMath::Pow(GrOut(Pull), 1.7f) * Profile;   // 指數 1.7：拉開中段開口約半個畫面（對照使用者給的三格示意圖），到尾端仍撐滿
    }

    struct FGrTexDef { const TCHAR* Key; float W, H; };
    const FGrTexDef GrTex[19] = {
        { TEXT("A_grand_T01_cloud_left"), 1024, 1024 }, { TEXT("A_grand_T02_cloud_right"), 1024, 1024 }, { TEXT("A_grand_T03_film"), 1536, 864 },
        { TEXT("A_grand_T04_hand_screen_left"), 1024, 512 }, { TEXT("A_grand_T05_hand_screen_right"), 1024, 512 },
        { TEXT("A_grand_T06_seam_core"), 128, 1024 }, { TEXT("A_grand_T07_seam_glow"), 256, 1024 },
        { TEXT("A_grand_T08_diamond"), 128, 128 }, { TEXT("A_grand_T09_triangle"), 128, 128 }, { TEXT("A_grand_T10_orbit"), 256, 128 },
        { TEXT("A_grand_T11_star"), 64, 64 }, { TEXT("A_grand_T12_mesh"), 1536, 864 },
        { TEXT("A_grand_T13_ruyi_left"), 372, 207 }, { TEXT("A_grand_T14_ruyi_right"), 452, 342 },
        { TEXT("A_grand_R4_rim_calm"), 2048, 256 }, { TEXT("A_grand_R4_rim_bright"), 2048, 256 }, { TEXT("A_grand_R4_rim_fringe"), 2048, 256 },
        { TEXT("A_grand_R4_tip_top"), 256, 256 }, { TEXT("A_grand_R4_tip_bottom"), 256, 256 } };
    enum { GT01, GT02, GT03, GT04, GT05, GT06, GT07, GT08, GT09, GT10, GT11, GT12, GT13, GT14, GR_CALM, GR_BRIGHT, GR_FRINGE, GR_TIPTOP, GR_TIPBOT };

    // R4 膜帶亮脊高度表（layout.json core_y_lut 每 16 欄取 1，除以 256＝該欄亮脊的貼圖 V）；包內估計值，見 SPEC.md
    const float GrCoreCalm[128] = {0.219f,0.211f,0.184f,0.141f,0.137f,0.164f,0.184f,0.184f,0.164f,0.195f,0.242f,0.258f,0.238f,0.188f,0.145f,0.172f,0.211f,0.219f,0.199f,0.160f,0.121f,0.094f,0.102f,0.137f,0.168f,0.176f,0.156f,0.156f,0.203f,0.227f,0.219f,0.242f,0.270f,0.277f,0.254f,0.203f,0.160f,0.156f,0.176f,0.184f,0.203f,0.199f,0.176f,0.184f,0.215f,0.211f,0.199f,0.234f,0.250f,0.238f,0.199f,0.148f,0.156f,0.191f,0.211f,0.238f,0.242f,0.215f,0.172f,0.133f,0.133f,0.172f,0.207f,0.219f,0.219f,0.219f,0.207f,0.168f,0.133f,0.129f,0.172f,0.219f,0.242f,0.234f,0.211f,0.188f,0.156f,0.148f,0.203f,0.242f,0.250f,0.234f,0.199f,0.215f,0.211f,0.184f,0.176f,0.195f,0.203f,0.188f,0.176f,0.156f,0.164f,0.207f,0.258f,0.277f,0.270f,0.238f,0.219f,0.227f,0.203f,0.156f,0.160f,0.176f,0.164f,0.133f,0.102f,0.094f,0.121f,0.160f,0.199f,0.219f,0.207f,0.172f,0.145f,0.191f,0.242f,0.258f,0.242f,0.195f,0.164f,0.184f,0.184f,0.160f,0.137f,0.145f,0.184f,0.215f};
    const float GrCoreBright[128] = {0.227f,0.219f,0.191f,0.160f,0.156f,0.168f,0.188f,0.184f,0.172f,0.203f,0.250f,0.266f,0.246f,0.195f,0.160f,0.180f,0.215f,0.227f,0.211f,0.184f,0.145f,0.129f,0.117f,0.297f,0.281f,0.180f,0.172f,0.172f,0.219f,0.234f,0.227f,0.246f,0.277f,0.281f,0.258f,0.219f,0.184f,0.176f,0.184f,0.215f,0.242f,0.207f,0.188f,0.188f,0.219f,0.215f,0.215f,0.250f,0.258f,0.246f,0.203f,0.168f,0.180f,0.199f,0.219f,0.242f,0.250f,0.230f,0.191f,0.207f,0.164f,0.176f,0.211f,0.223f,0.227f,0.223f,0.211f,0.172f,0.160f,0.160f,0.195f,0.238f,0.250f,0.238f,0.219f,0.195f,0.180f,0.172f,0.207f,0.246f,0.258f,0.246f,0.215f,0.219f,0.215f,0.188f,0.199f,0.219f,0.246f,0.219f,0.180f,0.172f,0.312f,0.223f,0.262f,0.285f,0.273f,0.246f,0.230f,0.234f,0.215f,0.168f,0.176f,0.180f,0.281f,0.297f,0.133f,0.117f,0.148f,0.184f,0.211f,0.227f,0.215f,0.176f,0.160f,0.203f,0.246f,0.266f,0.246f,0.203f,0.172f,0.184f,0.188f,0.164f,0.152f,0.164f,0.191f,0.219f};
    struct FGrGeo { int32 Tex; float X, Y, Size, Angle, Period; };
    const FGrGeo GrGeos[6] = { { GT08, .12f, .18f, 72, 23, 19000 }, { GT09, .80f, .17f, 52, -18, 23000 }, { GT08, .85f, .62f, 64, 37, 21000 },
                               { GT09, .16f, .70f, 60, 12, 25000 }, { GT10, .73f, .77f, 110, -24, 31000 }, { GT08, .32f, .87f, 40, 44, 27000 } };
    struct FGrOrn { int32 Tex; float X, Y, WidthH; };
    const FGrOrn GrOrns[3] = { { GT13, .075f, .46f, .28f }, { GT14, .92f, .80f, .30f }, { GT14, .88f, .13f, .18f } };
}

void UStyleAGrandTransitionWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::Visible);   // 轉場期間擋住滑鼠；沒在播時不在視窗上
    Tex.SetNum(NumTex);
    int32 Got = 0;
    for (int32 i = 0; i < NumTex; ++i)
    {
        Tex[i] = UiStyle::Tex(FName(GrTex[i].Key));
        Br[i].DrawAs = ESlateBrushDrawType::Image;
        Br[i].ImageSize = FVector2D(GrTex[i].W, GrTex[i].H);
        if (Tex[i]) { Br[i].SetResourceObject(Tex[i]); ++Got; }
    }
    bAssetsOk = true;
    for (int32 i = 0; i < 14; ++i) if (!Tex[i]) bAssetsOk = false;
    bRimOk = Tex[GR_CALM] && Tex[GR_BRIGHT] && Tex[GR_FRINGE];
    SC_DIAG(GrandTransDiag, Info, TEXT("初始化：貼圖 %d/%d → 可播完整動畫=%d｜R4 邊帶素材=%d 尖端=%d"), Got, NumTex, bAssetsOk ? 1 : 0, bRimOk ? 1 : 0, (Tex[GR_TIPTOP] && Tex[GR_TIPBOT]) ? 1 : 0);
}

UStyleAGrandTransitionWidget::FSample UStyleAGrandTransitionWidget::Sample(double Now) const
{
    FSample S;
    const FGrVariant& V = GrVars[(int32)Var];
    const float T = (float)(Now - StartMs);
    const float Close = bReduced ? GrReducedMs : GrCloseMs;
    const float MinMs = bReduced ? GrReducedMs : GrCloseMs + GrSettleMs + GrMinHoldMs;
    const bool bCan = bCommit && bReady;
    const double Rs = bCan ? FMath::Max3(StartMs + MinMs, ReadyMs, CommitMs) : 1e18;
    const float Local = bCan ? (float)(Now - Rs) : -1e9f;
    const float Ps = V.SeamMs + V.HandMs;
    S.T = T; S.bCovered = T >= Close; S.bReveal = bCan && Local >= 0.f;
    S.Closed = GrSm(0.f, Close, T);
    S.Pull = bReduced ? 0.f : GrSm(Ps, Ps + V.PullMs, Local);
    S.Tail = bReduced ? 0.f : GrSm(Ps + V.PullMs, Ps + V.PullMs + V.TailMs, Local);
    S.FilmMix = GrSm(350.f, 530.f, T);
    S.CloudResidue = GrLerp(1.f, 0.16f, GrSm(350.f, 650.f, T));
    S.CloudShift = GrSm(350.f, 650.f, T);
    S.Mesh = GrSm(410.f, 650.f, T) * (0.94f + 0.06f * FMath::Sin(T / 2100.f));
    S.Seam = bReduced ? 0.f : GrSm(0.f, 150.f, Local) * (1.f - GrSm(Ps, Ps + 100.f, Local));
    S.Hand = (bReduced || !V.bHands) ? 0.f : 0.80f * GrSm(V.SeamMs, Ps, Local) * (1.f - GrSm(Ps + V.PullMs - 70.f, Ps + V.PullMs + V.TailMs, Local));
    S.Overlay = bReduced ? S.Closed * (1.f - GrSm(0.f, GrReducedMs, Local)) : (1.f - S.Tail);
    S.Geo = bReduced ? 0.f : 0.54f * GrSm(120.f, 650.f, T) * (1.f - S.Tail);
    S.Bloom = bReduced ? 0.f : 0.65f * GrSm(230.f, 350.f, T) * (1.f - GrSm(350.f, 530.f, T));
    return S;
}

bool UStyleAGrandTransitionWidget::Begin(EGrandVariant Variant, bool bInReduced, TFunction<void()> OnCovered, TFunction<bool()> IsReady, TFunction<void()> OnFinished)
{
    if (bActive) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::Begin", "bActive"); return false; }
    Var = Variant; bReduced = bInReduced;
    CoveredCb = MoveTemp(OnCovered); ReadyFn = MoveTemp(IsReady); FinishedCb = MoveTemp(OnFinished);
    StartMs = FPlatformTime::Seconds() * 1000.0;
    VClockMs = StartMs;
    bCoverSent = bCommit = bReady = false; FramesSinceCommit = 0; bLoggedReveal = bLoggedFirst = false;
    Cur = FSample();
    bActive = true;
    if (!IsInViewport())
    {
        AddToViewport(21000);
        SetAnchorsInViewport(FAnchors(0.f, 0.f, 1.f, 1.f));
    }
    SetVisibility(ESlateVisibility::Visible);
    SC_DIAG(GrandTransDiag, Info, TEXT("開始：%s 低動態=%d"), Var == EGrandVariant::Creator ? TEXT("創世神版") : TEXT("標準版"), bReduced ? 1 : 0);
    return true;
}

void UStyleAGrandTransitionWidget::Finish()
{
    bActive = false;
    RemoveFromParent();
    SC_DIAG(GrandTransDiag, Info, TEXT("結束：總長 %.0fms（遮滿回呼=%d commit=%d ready=%d）"), Cur.T, bCoverSent ? 1 : 0, bCommit ? 1 : 0, bReady ? 1 : 0);
    CoveredCb = nullptr; ReadyFn = nullptr;
    TFunction<void()> Cb = MoveTemp(FinishedCb);
    FinishedCb = nullptr;
    if (Cb) Cb();
}

void UStyleAGrandTransitionWidget::NativeTick(const FGeometry& G, float Dt)
{
    Super::NativeTick(G, Dt);
    if (!bActive) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativeTick", "bActive"); return; }
    // 虛擬時鐘：每幀最多前進 66ms。進世界載入時遊戲只有 3～5 fps（單幀 235ms），用牆鐘的話揭幕 940ms 只畫得到 4 幀，
    // 看起來只剩兩條細線（2027-01-01 log：創世神版揭幕 4 幀）。限制每幀步進後，慢的時候動畫變長，但每個階段都畫得出來。
    VClockMs += FMath::Min((double)Dt * 1000.0, 66.0);
    const double Now = VClockMs;
    const float T = (float)(Now - StartMs);
    const float Close = bReduced ? GrReducedMs : GrCloseMs;
    if (!bCoverSent && T >= Close)
    {
        bCoverSent = true;
        SC_DIAG(GrandTransDiag, Info, TEXT("遮滿 t=%.0fms：呼叫換畫面回呼"), T);
        if (CoveredCb) { TFunction<void()> Cb = MoveTemp(CoveredCb); CoveredCb = nullptr; Cb(); }
        bCommit = true; CommitMs = Now; FramesSinceCommit = 0;
    }
    if (bCommit && !bReady)
    {
        ++FramesSinceCommit;
        const bool bOk = ReadyFn ? ReadyFn() : FramesSinceCommit >= 3;
        if (bOk) { bReady = true; ReadyMs = Now; SC_DIAG(GrandTransDiag, Info, TEXT("ready t=%.0fms（commit 後 %d 幀）"), T, FramesSinceCommit); }
    }
    Cur = Sample(Now);
    if (Cur.bReveal && !bLoggedReveal) { bLoggedReveal = true; SC_DIAG(GrandTransDiag, Info, TEXT("開始揭幕 t=%.0fms 視窗=(%.0f,%.0f)"), T, G.GetLocalSize().X, G.GetLocalSize().Y); }
    if (Cur.bReveal) SC_DIAG(GrandTransDiag, Info, TEXT("揭幕幀 t=%.0fms Pull=%.3f Tail=%.3f Seam=%.2f Hand=%.2f Overlay=%.2f 開口半寬(中段)=%.0fpx dt=%.0fms"),
        T, Cur.Pull, Cur.Tail, Cur.Seam, Cur.Hand, Cur.Overlay, GrHalfWidth(Cur.Pull, 0.5f, G.GetLocalSize().X), Dt * 1000.f);
    const FGrVariant& V = GrVars[(int32)Var];
    if (bCommit && bReady)
    {
        const float Ps = V.SeamMs + V.HandMs;
        const float Total = bReduced ? GrReducedMs : Ps + V.PullMs + V.TailMs;
        const float MinMs = bReduced ? GrReducedMs : GrCloseMs + GrSettleMs + GrMinHoldMs;
        const double Rs = FMath::Max3(StartMs + MinMs, ReadyMs, CommitMs);
        if (Now >= Rs + Total) Finish();
    }
}

int32 UStyleAGrandTransitionWidget::NativePaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull,
    FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
    const int32 Base = Super::NativePaint(Args, G, Cull, Out, LayerId, Style, bParentEnabled);
    if (!bActive) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativePaint", "bActive"); return Base; }
    const FVector2f Sz = G.GetLocalSize();
    const float W = Sz.X, H = Sz.Y;
    if (W < 8.f || H < 8.f) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativePaint", "W_8_f_H_8_f"); return Base; }

    const FSample& S = Cur;
    const float Ov = S.Overlay;
    int32 Layer = Base;
    FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
    const FSlateBrush* White = FAppStyle::Get().GetBrush("WhiteBrush");
    const FSlateRenderTransform RT = G.GetAccumulatedRenderTransform();
    Out.PushClip(FSlateClippingZone(G));

    // 低動態：只有深靛淡入淡出
    if (bReduced)
    {
        if (White && Renderer && Ov > 0.001f)
        {
            TArray<FVector2f> P = { FVector2f(0, 0), FVector2f(W, 0), FVector2f(W, H), FVector2f(0, H) };
            TArray<FVector2f> UV = { FVector2f(0, 0), FVector2f(1, 0), FVector2f(1, 1), FVector2f(0, 1) };
            const FColor C = GrCol(0x10, 0x0D, 0x35, Ov);
            TArray<FSlateVertex> Vt; for (int32 i = 0; i < 4; ++i) Vt.Add(FSlateVertex::Make(RT, P[i], UV[i], C));
            TArray<SlateIndex> I = { 0, 1, 2, 0, 2, 3 };
            FSlateDrawElement::MakeCustomVerts(Out, Layer, Renderer->GetResourceHandle(*White), Vt, I, nullptr, 0, 0);
        }
        Out.PopClip();
        SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativePaint", "bReduced");
        return Layer + 1;
    }
    if (!Renderer || !White) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativePaint", "Renderer_White"); Out.PopClip(); return Base; }

    const float Pull = S.Pull;
    // 每行左半幅 [0,W/2]→[0,xl]、右半幅 [W/2,W]→[xr,W] 的連續壓縮（renderer.js 的逐行條帶，這裡用頂點代替）
    // ForceSide：-1 強制當左半、+1 強制當右半、0 依座標。中線頂點浮點誤差可能落到另一側，
    // 會讓中線旁的四邊形橫跨整個開口（把揭幕口整片蓋住，只剩邊緣兩條線），所以 Grid 對中線頂點明確指定側別。
    auto Warp = [&](FVector2f P, int32 ForceSide = 0) -> FVector2f
    {
        if (Pull <= 0.f) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativePaint", "Pull_0_f"); return P; }
        const float V = GrSat(P.Y / H);
        const float Hw = GrHalfWidth(Pull, V, W);
        const float Xl = FMath::Max(0.f, W * 0.5f - Hw), Xr = FMath::Min(W, W * 0.5f + Hw);
        const bool bLeft = ForceSide != 0 ? ForceSide < 0 : P.X <= W * 0.5f;
        if (bLeft) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativePaint", "bLeft"); return FVector2f(FMath::Min(P.X, W * 0.5f) * Xl / (W * 0.5f), P.Y); }
        return FVector2f(Xr + (FMath::Max(P.X, W * 0.5f) - W * 0.5f) * (W - Xr) / (W * 0.5f), P.Y);
    };

    // 軸向矩形網格（跟著 Warp 變形）；Tint 的 alpha 已含 overlay；FadeX／FadeY＞0 時邊緣線性淡出（中央雲橋）
    auto Grid = [&](const FSlateBrush& Brush, float X0, float Y0, float X1, float Y1, float U0, float V0, float U1, float V1, FColor Tint, int32 Nx, int32 Ny, float FadeX, float FadeY)
    {
        if (Tint.A == 0) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativePaint", "Tint_A_0"); return; }
        TArray<float> Xs, Ys;
        for (int32 i = 0; i <= Nx; ++i) Xs.Add((float)i / Nx);
        for (int32 j = 0; j <= Ny; ++j) Ys.Add((float)j / Ny);
        const float Cn = (W * 0.5f - X0) / (X1 - X0);
        const bool bSplit = Cn > 0.f && Cn < 1.f;
        if (bSplit) { Xs.Add(Cn); Xs.Add(Cn); }                    // 中線必須是格線（兩份：左半的右緣、右半的左緣），否則兩側會被拉成一片
        if (FadeX > 0.f) { Xs.Add(FadeX); Xs.Add(1.f - FadeX); }
        if (FadeY > 0.f) { Ys.Add(FadeY); Ys.Add(1.f - FadeY); }
        Xs.Sort(); Ys.Sort();
        // 排序後 Cn 的兩份相鄰：第一份屬左半、第二份屬右半
        int32 CnFirst = -1;
        if (bSplit) for (int32 i = 0; i + 1 < Xs.Num(); ++i) if (Xs[i] == Cn && Xs[i + 1] == Cn) { CnFirst = i; break; }
        TArray<FSlateVertex> Vt; TArray<SlateIndex> Idx;
        for (float Yn : Ys)
            for (int32 xi = 0; xi < Xs.Num(); ++xi)
            {
                const float Xn = Xs[xi];
                float A = 1.f;
                if (FadeX > 0.f) A *= FMath::Min(1.f, FMath::Min(Xn, 1.f - Xn) / FadeX);
                if (FadeY > 0.f) A *= FMath::Min(1.f, FMath::Min(Yn, 1.f - Yn) / FadeY);
                const int32 Side = (CnFirst < 0) ? 0 : (xi <= CnFirst ? -1 : +1);
                const FVector2f P = Warp(FVector2f(GrLerp(X0, X1, Xn), GrLerp(Y0, Y1, Yn)), Side);
                FColor C = Tint; C.A = (uint8)FMath::RoundToInt(Tint.A * A);
                Vt.Add(FSlateVertex::Make(RT, P, FVector2f(GrLerp(U0, U1, Xn), GrLerp(V0, V1, Yn)), C));
            }
        const int32 Cols = Xs.Num();
        for (int32 j = 0; j + 1 < Ys.Num(); ++j)
            for (int32 i = 0; i + 1 < Xs.Num(); ++i)
            {
                if (i == CnFirst) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativePaint", "i_CnFirst"); continue; }
                const SlateIndex a = j * Cols + i, b = a + 1, c = a + Cols, d = c + 1;
                Idx.Add(a); Idx.Add(b); Idx.Add(d); Idx.Add(a); Idx.Add(d); Idx.Add(c);
                Idx.Add(a); Idx.Add(d); Idx.Add(b); Idx.Add(a); Idx.Add(c); Idx.Add(d);   // 兩面都畫，不依賴剔除方向
            }
        FSlateDrawElement::MakeCustomVerts(Out, Layer, Renderer->GetResourceHandle(Brush), Vt, Idx, nullptr, 0, 0);
        ++Layer;
    };
    auto Tint = [&](uint8 R, uint8 G2, uint8 B, float A) { return GrCol(R, G2, B, A * Ov); };
    auto Full = [&](int32 Ti, float A, int32 N) { Grid(Br[Ti], 0, 0, W, H, 0, 0, 1, 1, Tint(255, 255, 255, A), N, N, 0, 0); };

    // 圓盤／光暈（頂點色漸層，貼白色筆刷）
    auto Fan = [&](const FVector2f& C, float R0, const FColor& Cin, float R1, const FColor& Cmid, const FColor& Cout)
    {
        const int32 Ns = 20;
        TArray<FSlateVertex> Vt; TArray<SlateIndex> I;
        Vt.Add(FSlateVertex::Make(RT, C, FVector2f(.5f, .5f), Cin));
        for (int32 s = 0; s < Ns; ++s) { const float A = s * 2.f * PI / Ns; Vt.Add(FSlateVertex::Make(RT, C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R0, FVector2f(.5f, .5f), Cmid)); }
        for (int32 s = 0; s < Ns; ++s) { const float A = s * 2.f * PI / Ns; Vt.Add(FSlateVertex::Make(RT, C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R1, FVector2f(.5f, .5f), Cout)); }
        for (int32 s = 0; s < Ns; ++s)
        {
            const int32 n = (s + 1) % Ns;
            I.Add(0); I.Add(1 + s); I.Add(1 + n);
            I.Add(1 + s); I.Add(1 + Ns + s); I.Add(1 + Ns + n);  I.Add(1 + s); I.Add(1 + Ns + n); I.Add(1 + n);
        }
        FSlateDrawElement::MakeCustomVerts(Out, Layer, Renderer->GetResourceHandle(*White), Vt, I, nullptr, 0, 0);
        ++Layer;
    };

    const float T = S.T;
    const float BaseAlpha = GrSm(260.f, 350.f, T);
    // 1) 底色 #100D35 + GT03（Cover，保比例）；260ms 前中央舊內容仍可見
    {
        Grid(*White, 0, 0, W, H, 0, 0, 1, 1, Tint(0x10, 0x0D, 0x35, BaseAlpha), 1, 1, 0, 0);
        const float Q = FMath::Max(W / 1536.f, H / 864.f), Dw = 1536.f * Q, Dh = 864.f * Q;
        const float Fu = W / Dw, Fv = H / Dh;
        Grid(Br[GT03], 0, 0, W, H, (1.f - Fu) * .5f, (1.f - Fv) * .5f, (1.f + Fu) * .5f, (1.f + Fv) * .5f, Tint(255, 255, 255, BaseAlpha), 12, 8, 0, 0);
    }
    // 2) 淡紫覆色（月白碰合隨 filmMix 沉入同一塊底膜）
    Grid(*White, 0, 0, W, H, 0, 0, 1, 1, Tint(0xBA, 0xA5, 0xD6, BaseAlpha * (1.f - S.FilmMix) * 0.80f), 1, 1, 0, 0);
    const float Cs = FMath::Max(H * 1.3f, W * 0.75f), Cy = (H - Cs) * 0.5f;
    const float Inside = -0.12f * Cs, Residual = -0.62f * Cs;
    const float XL = GrLerp(-Cs, Inside, S.Closed), XR = GrLerp(W, W - Inside - Cs, S.Closed);
    const float ResX = GrLerp(XL, Residual, S.CloudShift), ResR = GrLerp(XR, W - Residual - Cs, S.CloudShift);
    const float Dy = FMath::Sin(T / 3100.f) * H * 0.006f;
    // 3) 中央雲橋：GT01 內部 (200,130,500,420)，等比寬 .60W，邊緣淡出
    {
        const float A = 0.95f * GrSm(240.f, 350.f, T) * (1.f - GrSm(350.f, 550.f, T));
        const float Bw = 0.60f * W, Bh = Bw * 420.f / 500.f;
        Grid(Br[GT01], (W - Bw) * .5f, (H - Bh) * .5f, (W + Bw) * .5f, (H + Bh) * .5f, 200.f / 1024.f, 130.f / 1024.f, 700.f / 1024.f, 550.f / 1024.f, Tint(255, 255, 255, A), 4, 4, 0.10f, 0.12f);
    }
    // 4) 兩側主雲＋兩縷殘雲
    Grid(Br[GT01], ResX, Cy + Dy, ResX + Cs, Cy + Dy + Cs, 0, 0, 1, 1, Tint(255, 255, 255, S.CloudResidue), 10, 10, 0, 0);
    Grid(Br[GT02], ResR, Cy - Dy, ResR + Cs, Cy - Dy + Cs, 0, 0, 1, 1, Tint(255, 255, 255, S.CloudResidue), 10, 10, 0, 0);
    if (S.FilmMix > 0.f)
    {
        Grid(Br[GT01], -0.48f * Cs, -0.30f * Cs, 0.52f * Cs, 0.70f * Cs, 0, 0, 1, 1, Tint(255, 255, 255, 0.11f * S.FilmMix), 8, 8, 0, 0);
        Grid(Br[GT02], W - 0.52f * Cs, H - 0.72f * Cs, W + 0.48f * Cs, H + 0.28f * Cs, 0, 0, 1, 1, Tint(255, 255, 255, 0.11f * S.FilmMix), 8, 8, 0, 0);
    }
    // 5) 中央月白柔亮（徑向漸層 #FFF1DD→透明，半徑 .28W）
    if (S.Bloom > 0.f)
        Fan(FVector2f(W * .5f, H * .5f), W * 0.14f, GrCol(0xFF, 0xF1, 0xDD, S.Bloom * Ov), W * 0.28f, GrCol(0xFF, 0xF1, 0xDD, S.Bloom * Ov * 0.45f), GrCol(0xFF, 0xF1, 0xDD, 0.f));
    // 6) 如意收筆 3 實例（固定在膜上）
    for (const FGrOrn& O : GrOrns)
    {
        const float Ww = H * O.WidthH, Hh = Ww * GrTex[O.Tex].H / GrTex[O.Tex].W;
        Grid(Br[O.Tex], O.X * W - Ww * .5f, O.Y * H - Hh * .5f, O.X * W + Ww * .5f, O.Y * H + Hh * .5f, 0, 0, 1, 1, Tint(255, 255, 255, 0.95f * S.FilmMix), 6, 6, 0, 0);
    }
    // 7) 網格 GT12（全頁 UV，跟膜一起變形）
    Full(GT12, 0.50f * S.Mesh, 16);
    // 8) 幾何 6 片（外框細線）＋星點 24 候選；位置跟著膜被牽引，形狀本身不變形
    if (S.Geo > 0.001f)
    {
        const float Z = H / 1080.f;
        for (int32 j = 0; j < 6; ++j)
        {
            const FGrGeo& Gd = GrGeos[j];
            const float Dx = FMath::Sin(T / 1700.f + j) * H * 0.006f, Dy2 = FMath::Cos(T / 2100.f + j) * H * 0.008f;
            const FVector2f C = Warp(FVector2f(Gd.X * W + Dx, Gd.Y * H + Dy2));
            const float Ww = Gd.Size * Z, Hh = Ww * GrTex[Gd.Tex].H / GrTex[Gd.Tex].W;
            const float Ang = FMath::DegreesToRadians(Gd.Angle + 360.f * T / Gd.Period);
            const FLinearColor Lc(1.f, 1.f, 1.f, S.Geo * ((j % 2) ? 0.7f : 1.f) * Ov);
            FSlateDrawElement::MakeRotatedBox(Out, Layer, G.ToPaintGeometry(FVector2f(Ww, Hh), FSlateLayoutTransform(C - FVector2f(Ww, Hh) * .5f)), &Br[Gd.Tex],
                ESlateDrawEffect::None, Ang, TOptional<FVector2f>(FVector2f(Ww, Hh) * .5f), FSlateDrawElement::RelativeToElement, Lc);
            ++Layer;
        }
        uint32 Seed = 197u;
        for (int32 j = 0; j < 24; ++j)
        {
            Seed = 1664525u * Seed + 1013904223u; const float X = (float)((double)Seed / 4294967296.0);
            Seed = 1664525u * Seed + 1013904223u; const float Y = (float)((double)Seed / 4294967296.0);
            if (X > 0.42f && X < 0.58f) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativePaint", "X_0_42f_X_0_58f"); continue; }
            const float R = (float)((j % 3) + 1) * H / 1080.f;
            const float A = S.Geo * (0.22f + 0.10f * FMath::Sin(T / 1500.f + j)) * Ov;
            const FColor C = (j % 3) ? GrCol(0xD2, 0xBB, 0xE6, A) : GrCol(0xFF, 0xDD, 0xAD, A);
            Fan(Warp(FVector2f(X * W, Y * H)), R, C, R, C, C);
        }
    }
    // 9) 邊緣亮線（外 #D27BBE 寬 6H/1080 α.18r；內 #FFD0AA 寬 1.8H/1080 α.8r）
    if (Pull > 0.f && Pull < 0.995f && bRimOk)
    {
        // R4 厚膜邊帶（GPT 包 GrandTransition_R4_Rift_v1，未驗收）：沿左右開口輪廓以弧長展開。
        // 基準 1920×1080、k＝H/1080：帶寬 90k、外霧 130k、紋理週期 480k（SPEC.md「可執行配置」，屬工程起點）。
        // 亮脊高度 t 由 core_y_lut 查表，V＝t＋d/(90k)·(1−t)（d＝沿外法線離輪廓的距離）；U 用弧長，每個四邊形的 U 都限制在 [0,1]（不靠 Repeat）。
        const float Rim = (1.f - S.Tail) * GrSm(0.f, 0.06f, Pull) * (1.f - GrSm(0.8f, 1.f, Pull));
        const float K = H / 1080.f, BandW = 90.f * K, FringeW = 130.f * K, Period = 480.f * K, InGlow = 3.f * K;
        const float PullElapsed = T - (GrVars[(int32)Var].SeamMs + GrVars[(int32)Var].HandMs);
        const float WBright = 1.f - GrSm(0.f, 300.f, PullElapsed);   // 剛拉開提亮，300ms 內回到平靜版
        auto Lut = [](const float* A, float U) { const float X = FMath::Frac(U) * 128.f; const int32 I0 = (int32)X & 127; return FMath::Lerp(A[I0], A[(I0 + 1) & 127], X - FMath::FloorToFloat(X)); };
        for (int32 Side = -1; Side <= 1; Side += 2)
        {
            constexpr int32 N = 160;
            TArray<FVector2f> Pt; TArray<float> Sarc;
            float Acc = 0.f;
            for (int32 j = 0; j <= N; ++j)
            {
                const float V = (float)j / N;
                Pt.Add(FVector2f(W * .5f + Side * GrHalfWidth(Pull, V, W), H * V));
                if (j > 0) Acc += FVector2f::Distance(Pt[j], Pt[j - 1]);
                Sarc.Add(Acc);
            }
            auto Normal = [&](int32 j)
            {
                const FVector2f T2 = (Pt[FMath::Min(j + 1, N)] - Pt[FMath::Max(j - 1, 0)]).GetSafeNormal();
                FVector2f Nn(T2.Y, -T2.X);
                if (Nn.X * Side < 0.f) Nn = -Nn;     // 指向仍被膜遮住的外側
                return Nn;
            };
            // Tex：貼圖索引；Out0／Out1：沿法線的起訖距離；Kind：0＝帶（V 由亮脊表決定）、1＝外霧（V 0→1）
            auto Strip = [&](int32 Ti, const float* Core, float Alpha, float D0, float D1, int32 Kind)
            {
                if (Alpha <= 0.002f) { SC_EXIT(RuntimeExit, "UStyleAGrandTransitionWidget::NativePaint", "Alpha_0_002f"); return; }
                TArray<FSlateVertex> Vt; TArray<SlateIndex> Ix;
                const FColor C = GrCol(255, 255, 255, Alpha * Ov);
                for (int32 j = 0; j < N; ++j)
                {
                    const float S0 = Sarc[j], S1 = Sarc[j + 1];
                    const float Base0 = FMath::FloorToFloat(0.5f * (S0 + S1) / Period) * Period;
                    const float U0 = (S0 - Base0) / Period, U1 = (S1 - Base0) / Period;
                    // 四邊形內若跨過週期邊界，U 會超出 [0,1]：把它夾住（每段弧長遠小於週期，最多造成一小段重複取樣）
                    const float Uc0 = GrSat(U0), Uc1 = GrSat(U1);
                    for (int32 e = 0; e < 2; ++e)
                    {
                        const int32 jj = j + e; const float Uu = e ? Uc1 : Uc0;
                        const FVector2f Nn = Normal(jj);
                        const float T0 = Core ? Lut(Core, Uu) : 0.f;
                        for (int32 r = 0; r < 2; ++r)
                        {
                            const float D = r ? D1 : D0;
                            float Vv = Kind == 0 ? T0 + D / BandW * (1.f - T0) : GrSat((D - D0) / (D1 - D0));
                            Vv = GrSat(Vv);
                            Vt.Add(FSlateVertex::Make(RT, Pt[jj] + Nn * D, FVector2f(Uu, Vv), C));
                        }
                    }
                    const SlateIndex a = j * 4, b = a + 1, c = a + 2, d = a + 3;   // a=(j,內) b=(j,外) c=(j+1,內) d=(j+1,外)
                    Ix.Add(a); Ix.Add(b); Ix.Add(d); Ix.Add(a); Ix.Add(d); Ix.Add(c);
                    Ix.Add(a); Ix.Add(d); Ix.Add(b); Ix.Add(a); Ix.Add(c); Ix.Add(d);
                }
                FSlateDrawElement::MakeCustomVerts(Out, Layer, Renderer->GetResourceHandle(Br[Ti]), Vt, Ix, nullptr, 0, 0);
                ++Layer;
            };
            Strip(GR_FRINGE, nullptr, Rim, BandW * 0.55f, BandW * 0.55f + FringeW, 1);      // 外霧：根部與膜褶重疊
            Strip(GR_CALM, GrCoreCalm, Rim * (1.f - WBright), -InGlow, BandW, 0);
            Strip(GR_BRIGHT, GrCoreBright, Rim * WBright, -InGlow, BandW, 0);
        }
    }
    else if (Pull > 0.f && Pull < 0.995f)
    {
        const float Rim = (1.f - S.Tail) * GrSm(0.f, 0.06f, Pull) * (1.f - GrSm(0.8f, 1.f, Pull));
        for (int32 Side = -1; Side <= 1; Side += 2)
        {
            TArray<FVector2f> L;
            for (int32 j = 0; j <= 100; ++j) { const float V = j / 100.f; L.Add(FVector2f(W * .5f + Side * GrHalfWidth(Pull, V, W), H * V)); }
            // 發光邊：由外到內 4 層加寬的線疊成粗發光帶（對照示意圖第 3 格：粗的橘粉紫邊＋外溢柔光），最內是亮核心線
            struct FRimL { float Wd; uint8 R, G, B; float A; };
            const FRimL Ls[5] = { { 46.f, 0xB0, 0x6A, 0xE0, 0.10f }, { 28.f, 0xD2, 0x7B, 0xBE, 0.16f }, { 15.f, 0xE8, 0x8F, 0xB0, 0.30f }, { 7.f, 0xFF, 0xB0, 0x90, 0.55f }, { 2.4f, 0xFF, 0xE6, 0xCC, 0.95f } };
            for (int32 k = 0; k < 5; ++k)
                FSlateDrawElement::MakeLines(Out, Layer + k, G.ToPaintGeometry(), L, ESlateDrawEffect::None, FLinearColor::FromSRGBColor(GrCol(Ls[k].R, Ls[k].G, Ls[k].B, Ls[k].A * Rim)), true, Ls[k].Wd * H / 1080.f);
        }
        Layer += 5;
    }
    // 10) 光縫：GT07 暈 + GT06 核（高 .94H，暈寬 .28H、核寬 .075H）
    if (S.Seam > 0.001f)
    {
        const float Hh = H * 0.94f, Yy = (H - Hh) * .5f, Gw = H * 0.28f, Cw = H * 0.075f;
        // 紡錘形：寬度隨高度 sin^0.8 變化（中間粗、兩端尖），用頂點條帶畫，貼圖橫向全幅
        auto Spindle = [&](int32 Ti, float Wd)
        {
            const int32 N = 24;
            TArray<FSlateVertex> Vt; TArray<SlateIndex> I;
            const FColor C = GrCol(255, 255, 255, S.Seam * Ov);
            for (int32 q = 0; q <= N; ++q)
            {
                const float V = (float)q / N, Pw = Wd * 0.5f * FMath::Pow(FMath::Max(0.f, FMath::Sin(PI * V)), 0.8f);
                const float Y = Yy + Hh * V;
                Vt.Add(FSlateVertex::Make(RT, FVector2f(W * .5f - Pw, Y), FVector2f(0.f, V), C));
                Vt.Add(FSlateVertex::Make(RT, FVector2f(W * .5f + Pw, Y), FVector2f(1.f, V), C));
            }
            for (int32 q = 0; q < N; ++q)
            {
                const SlateIndex a = q * 2, b = a + 1, c = a + 2, d = a + 3;
                I.Add(a); I.Add(b); I.Add(d); I.Add(a); I.Add(d); I.Add(c);
                I.Add(a); I.Add(d); I.Add(b); I.Add(a); I.Add(c); I.Add(d);
            }
            FSlateDrawElement::MakeCustomVerts(Out, Layer, Renderer->GetResourceHandle(Br[Ti]), Vt, I, nullptr, 0, 0);
            ++Layer;
        };
        Spindle(GT07, Gw * 1.15f);
        Spindle(GT06, Cw);
    }
    // 10b) R4 初始狹縫上下尖端（亮尖對準光縫兩端；pull 0.08→0.25 退去，由邊帶接管）
    if (Tex.Num() >= NumTex && Tex[GR_TIPTOP] && Tex[GR_TIPBOT])
    {
        const float A = (Pull > 0.f ? 1.f - GrSm(0.08f, 0.25f, Pull) : S.Seam) * Ov;
        if (A > 0.002f)
        {
            const float Hh = H * 0.94f, Yy = (H - Hh) * .5f, TipSz = H * 0.22f;
            const FLinearColor Lc(1.f, 1.f, 1.f, A);
            // 亮尖位置（量自 PNG：上尖 (131,41)/256、下尖 (131,214)/256）對準光縫上下端
            FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(TipSz, TipSz), FSlateLayoutTransform(FVector2f(W * .5f - TipSz * 0.512f, Yy - TipSz * 0.160f))), &Br[GR_TIPTOP], ESlateDrawEffect::None, Lc);
            FSlateDrawElement::MakeBox(Out, Layer + 1, G.ToPaintGeometry(FVector2f(TipSz, TipSz), FSlateLayoutTransform(FVector2f(W * .5f - TipSz * 0.512f, Yy + Hh - TipSz * 0.836f))), &Br[GR_TIPBOT], ESlateDrawEffect::None, Lc);
            Layer += 2;
        }
    }
    // 11) 神手（創世神版）：接點與膜口共用同一個半寬函數
    if (S.Hand > 0.001f)
    {
        const float Ww = FMath::Max(H * 0.80f, W * 0.44f), Hh = Ww * 0.5f;   // 手縮小（示意圖的手貼在開口邊，不是撐出畫面）
        const float Yy = H * 0.52f - Hh * 0.51f;
        const float Half = FMath::Max(GrHalfWidth(Pull, 0.52f, W), W * 0.007f);
        const float Left = W * .5f - Half, Right = W * .5f + Half;
        const FLinearColor Lc(1.f, 1.f, 1.f, S.Hand);
        FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(FVector2f(Ww, Hh), FSlateLayoutTransform(FVector2f(Left - Ww * 0.965f, Yy))), &Br[GT04], ESlateDrawEffect::None, Lc);
        FSlateDrawElement::MakeBox(Out, Layer + 1, G.ToPaintGeometry(FVector2f(Ww, Hh), FSlateLayoutTransform(FVector2f(Right - Ww * 0.035f, Yy))), &Br[GT05], ESlateDrawEffect::None, Lc);
        const float R = H * 0.022f;
        const FLinearColor Sc(1.f, 1.f, 1.f, S.Hand * 0.65f);
        for (float X : { Left, Right })
            FSlateDrawElement::MakeBox(Out, Layer + 2, G.ToPaintGeometry(FVector2f(R, R), FSlateLayoutTransform(FVector2f(X - R * .5f, H * 0.52f - R * .5f))), &Br[GT11], ESlateDrawEffect::None, Sc);
        Layer += 3;
    }
    if (!bLoggedFirst)
    {
        const_cast<UStyleAGrandTransitionWidget*>(this)->bLoggedFirst = true;
        SC_DIAG(GrandTransDiag, Info, TEXT("首幀繪製：視窗=(%.0f,%.0f) 雲尺寸=%.0f"), W, H, Cs);
    }
    Out.PopClip();
    return Layer + 1;
}
