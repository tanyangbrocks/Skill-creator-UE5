#include "UStyleAMinorTransitionWidget.h"
#include "MinorTransitionConfig.h"
#include "UiStyleAssets.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/RetainerBox.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderTransform.h"
#include "HAL/IConsoleManager.h"
#include "DiagLog.h"

// 總開關：0＝不播動畫，直接換內容（降級路徑，等同包規格的「資源失敗／降低動態」但不做 120ms 淡換）
static TAutoConsoleVariable<int32> CVarMinorEnabled(TEXT("ui.MinorTransition.Enabled"), 1, TEXT("小轉場總開關（0 關 1 開）"));

namespace
{
    using namespace MinorTransition;
    float Cl(float V) { return FMath::Clamp(V, 0.f, 1.f); }
    float Sm(float T) { T = Cl(T); return T * T * (3.f - 2.f * T); }
    float Mix(float A, float B, float T) { return A + (B - A) * T; }

    void FillSlot(UOverlay* Stack, UWidget* W)
    {
        if (UOverlaySlot* S = Stack->AddChildToOverlay(W))
        {
            S->SetHorizontalAlignment(HAlign_Fill);
            S->SetVerticalAlignment(VAlign_Fill);
        }
    }
    const FProfile& ProfileOf(UStyleAMinorTransitionWidget::EMode M) { return M == UStyleAMinorTransitionWidget::EMode::Full ? Full : ContentProfile; }
}

void UStyleAMinorTransitionWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetVisibility(ESlateVisibility::Visible);          // 播放期間擋住輸入（包規格：動畫中鎖住互動）；Play 前後不在樹上
    const int32 N = UE_ARRAY_COUNT(Layers);
    LayerTex.SetNum(N); LayerBrush.SetNum(N);
    bAssetsOk = true;
    for (int32 i = 0; i < N; ++i)
    {
        LayerTex[i] = UiStyle::Tex(FName(Layers[i].Key));
        if (!LayerTex[i]) { SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::NativeOnInitialized", "LayerTex_i"); bAssetsOk = false; continue; }
        LayerBrush[i].DrawAs = ESlateBrushDrawType::Image;
        LayerBrush[i].ImageSize = FVector2D(Layers[i].CanvasW, Layers[i].CanvasH);
        LayerBrush[i].SetResourceObject(LayerTex[i]);
    }
    AtlasTex = UiStyle::Tex(FName(AtlasKey));
    AtlasBrush.SetNum(4);
    if (!AtlasTex) bAssetsOk = false;
    for (int32 c = 0; c < 4; ++c)
    {
        AtlasBrush[c].DrawAs = ESlateBrushDrawType::Image;
        AtlasBrush[c].ImageSize = FVector2D(256, 256);
        if (AtlasTex) AtlasBrush[c].SetResourceObject(AtlasTex);
        const float U0 = (c % 2) * 0.5f, V0 = (c / 2) * 0.5f;
        AtlasBrush[c].SetUVRegion(FBox2f(FVector2f(U0, V0), FVector2f(U0 + 0.5f, V0 + 0.5f)));
    }
    WipeMat = UiStyle::Mat(FName("M_UI_MinorWipe"));
    if (!WipeMat) bAssetsOk = false;
    SC_DIAG(MinorTransDiag, Info, TEXT("初始化：圖層貼圖=%d/%d 圖集=%d 遮罩材質=%d → 可播=%d"),
        [&]{ int32 C = 0; for (auto& T : LayerTex) C += T ? 1 : 0; return C; }(), N, AtlasTex ? 1 : 0, WipeMat ? 1 : 0, bAssetsOk ? 1 : 0);
}

void UStyleAMinorTransitionWidget::Instant(UOverlay* Stack, UWidget* OldView, UWidget* NewView, TFunction<void()>& OnFinished)
{
    if (Stack && NewView && NewView->GetParent() != Stack)
    {
        if (NewView->GetParent()) NewView->RemoveFromParent();
        FillSlot(Stack, NewView);
    }
    if (OnFinished) { TFunction<void()> Cb = MoveTemp(OnFinished); OnFinished = nullptr; Cb(); }
}

void UStyleAMinorTransitionWidget::Play(UOverlay* Stack, UOverlay* EffectHost, UWidget* OldView, UWidget* NewView, EMode Mode, int32 Direction, TFunction<void()> OnFinished)
{
    FinishNow();
    if (!Stack || !NewView) { SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::Play", "Stack_NewView"); if (OnFinished) OnFinished(); return; }

    const FVector2f StackSize = Stack->GetCachedGeometry().GetLocalSize();
    const bool bGeoOk = StackSize.X > 8.f && StackSize.Y > 8.f && Stack->IsVisible();
    if (CVarMinorEnabled.GetValueOnGameThread() == 0 || !bAssetsOk || !OldView || !EffectHost || !bGeoOk)
    {
        SC_DIAG(MinorTransDiag, Info, TEXT("降級直接換：啟用=%d 資源=%d 有舊畫面=%d 有特效層=%d 版面=%dx%.0f"),
            CVarMinorEnabled.GetValueOnGameThread(), bAssetsOk ? 1 : 0, OldView ? 1 : 0, EffectHost ? 1 : 0, (int32)StackSize.X, StackSize.Y);
        Instant(Stack, OldView, NewView, OnFinished);
        SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::Play", "CVarMinorEnabled_GetValueOnGameThread_0_bAssetsOk_OldVie");
        return;
    }

    StackW = Stack; HostW = EffectHost; OldW = OldView; NewW = NewView;
    Finished = MoveTemp(OnFinished);
    CurMode = Mode; Dir = Direction >= 0 ? 1 : -1;

    UWidgetTree* Tree = Cast<UWidgetTree>(Stack->GetOuter());
    Retainer = Tree ? Tree->ConstructWidget<URetainerBox>() : NewObject<URetainerBox>(Stack);
    Retainer->SetTextureParameter(FName("Texture"));
    Retainer->SetEffectMaterial(WipeMat);
    Retainer->SetRetainRendering(true);
    if (NewView->GetParent()) NewView->RemoveFromParent();
    Retainer->SetContent(NewView);
    Retainer->SetRenderOpacity(0.f);   // 從透明開始，NativeTick 依時間淡入
    FillSlot(Stack, Retainer);

    if (GetParent()) RemoveFromParent();
    FillSlot(EffectHost, this);
    SetVisibility(ESlateVisibility::Visible);

    StartMs = FPlatformTime::Seconds() * 1000.0;
    TimeMs = 0.f;
    bPlaying = true;
    bLoggedFirstTick = false;
    SC_DIAG(MinorTransDiag, Info, TEXT("開始：模式=%s 方向=%d 區域=(%.0f,%.0f)"), Mode == EMode::Full ? TEXT("整頁") : TEXT("內容"), Dir, StackSize.X, StackSize.Y);
}

void UStyleAMinorTransitionWidget::FinishNow()
{
    if (!bPlaying) { SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::FinishNow", "bPlaying"); return; }
    bPlaying = false;
    if (NewW && Retainer && NewW->GetParent() == Retainer) NewW->RemoveFromParent();
    if (Retainer) { Retainer->RemoveFromParent(); Retainer = nullptr; }
    if (StackW && NewW) FillSlot(StackW, NewW);
    RemoveFromParent();
    SC_DIAG(MinorTransDiag, Info, TEXT("結束（已播 %.0fms）"), TimeMs);
    OldW = nullptr; NewW = nullptr;
    TFunction<void()> Cb = MoveTemp(Finished);
    Finished = nullptr;
    if (Cb) Cb();
}

UStyleAMinorTransitionWidget::FMetrics UStyleAMinorTransitionWidget::ComputeMetrics(const FGeometry& G) const
{
    const FProfile& P = ProfileOf(CurMode);
    FMetrics M;
    const FVector2f Sz = G.GetLocalSize();
    M.W = Sz.X; M.H = Sz.Y; M.CX = Sz.X * 0.5f; M.CY = Sz.Y * 0.5f;
    const float Span = FMath::Abs(TangentX) * M.W + FMath::Abs(TangentY) * M.H;
    M.K = P.Overscan * Span / 1536.f;
    const float HalfQ = (FMath::Abs(NormalX) * M.W + FMath::Abs(NormalY) * M.H) * 0.5f;
    M.Start = -HalfQ - 210.f * M.K - 24.f;
    M.End = HalfQ + 300.f * M.K + 24.f;
    M.Feather = P.Softness * FMath::Min(M.W, M.H);
    M.ScreenW = M.W / FMath::Max(0.01f, P.ClipFrac[2]);     // 包內粒子大小以「整個畫面寬」為基準；內容版區域只佔其中一部分
    return M;
}

float UStyleAMinorTransitionWidget::Distance(float T01, const FMetrics& M) const
{
    return Mix(M.Start, M.End, Sm((T01 - 0.035f) / 0.93f));
}

void UStyleAMinorTransitionWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (!bPlaying) { SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::NativeTick", "bPlaying"); return; }
    const FProfile& P = ProfileOf(CurMode);
    TimeMs = (float)(FPlatformTime::Seconds() * 1000.0 - StartMs);
    if (TimeMs >= P.DurationMs) { SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::NativeTick", "TimeMs_P_DurationMs"); FinishNow(); return; }

    const FMetrics M = ComputeMetrics(MyGeometry);
    const float T = Cl(TimeMs / P.DurationMs);
    if (UMaterialInstanceDynamic* MID = Retainer ? Retainer->GetEffectMaterial() : nullptr)
    {
        FVector2f Off(0.f, 0.f), Sz(M.W, M.H);
        const FGeometry RG = Retainer->GetCachedGeometry();
        if (RG.GetLocalSize().X > 1.f)
        {
            Off = MyGeometry.AbsoluteToLocal(RG.GetAbsolutePosition());
            Sz = RG.GetLocalSize();
        }
        MID->SetScalarParameterValue(TEXT("Nx"), NormalX * Dir);
        MID->SetScalarParameterValue(TEXT("Ny"), NormalY * Dir);
        // 2027-01-01 使用者要求：新內容在轉場觸發的瞬間就淡入，不要等整段墨煙掃完才露出。
        // 遮罩一開始就全開（D＝End），改用不透明度在前 40% 時間淡入；墨煙等特效層照原樣播在上面。
        MID->SetScalarParameterValue(TEXT("D"), M.End);
        Retainer->SetRenderOpacity(Sm(T / 0.40f));
        MID->SetScalarParameterValue(TEXT("Feather"), M.Feather);
        MID->SetScalarParameterValue(TEXT("SizeX"), Sz.X); MID->SetScalarParameterValue(TEXT("SizeY"), Sz.Y);
        MID->SetScalarParameterValue(TEXT("OffX"), Off.X); MID->SetScalarParameterValue(TEXT("OffY"), Off.Y);
        MID->SetScalarParameterValue(TEXT("PageW"), M.W); MID->SetScalarParameterValue(TEXT("PageH"), M.H);
        MID->SetScalarParameterValue(TEXT("Fade"), 1.f);
        if (!bLoggedFirstTick)
        {
            bLoggedFirstTick = true;
            SC_DIAG(MinorTransDiag, Info, TEXT("首幀：特效區=(%.0f,%.0f) retainer=(%.0f,%.0f)@(%.0f,%.0f) k=%.3f 距離範圍=[%.0f,%.0f] feather=%.1f"),
                M.W, M.H, Sz.X, Sz.Y, Off.X, Off.Y, M.K, M.Start, M.End, M.Feather);
        }
    }
    else if (!bLoggedFirstTick && TimeMs > 100.f)
    {
        bLoggedFirstTick = true;
        SC_DIAG(MinorTransDiag, Warn, TEXT("拿不到 retainer 的遮罩材質（新內容可能一直被遮住）"));
    }
}

int32 UStyleAMinorTransitionWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
    FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
    const int32 Base = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
    if (!bPlaying || LayerBrush.Num() == 0) { SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::NativePaint", "bPlaying_LayerBrush_Num_0"); return Base; }

    const FProfile& P = ProfileOf(CurMode);
    const FMetrics M = ComputeMetrics(AllottedGeometry);
    const float T = Cl(TimeMs / P.DurationMs);
    const FVector2f BaseN(NormalX, NormalY), Tan(TangentX, TangentY);
    const FVector2f N = BaseN * (float)Dir;
    const float GlobalFade = Sm(T / 0.09f) * (1.f - Sm((T - 0.86f) / 0.14f));

    OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry));

    // 鏡像矩陣 J：正向 I；返回 I−2NNᵀ（對稱，所以不受矩陣乘法慣例影響）
    const float J00 = Dir > 0 ? 1.f : 1.f - 2.f * BaseN.X * BaseN.X;
    const float J01 = Dir > 0 ? 0.f : -2.f * BaseN.X * BaseN.Y;
    const float J11 = Dir > 0 ? 1.f : 1.f - 2.f * BaseN.Y * BaseN.Y;
    const FMatrix2x2f Mat(M.K * J00, M.K * J01, M.K * J01, M.K * J11);

    for (int32 i = 0; i < UE_ARRAY_COUNT(Layers); ++i)
    {
        const FLayerDef& L = Layers[i];
        if (!LayerBrush.IsValidIndex(i) || !LayerBrush[i].GetResourceObject()) { SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::NativePaint", "LayerBrush_IsValidIndex_i_LayerBrush_i_GetResourceObject"); continue; }
        float Lag = 0.f, Opacity = P.ArtOpacity;
        if (L.Id == ELayer::Black) { Lag = P.LagBlackMs; Opacity = P.InkOpacity; }
        else if (L.Id == ELayer::White) { Lag = P.LagWhiteMs; Opacity = P.WhiteOpacity; }
        else if (L.Id == ELayer::Ridge) { Opacity = P.RidgeOpacity; }
        const float Dd = Distance(Cl((TimeMs - Lag) / P.DurationMs), M);
        float Alpha = GlobalFade * Opacity;
        if (L.Id == ELayer::Ridge) Alpha *= 0.90f + 0.10f * FMath::Sin(T * PI);
        if (Alpha <= 0.001f) { SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::NativePaint", "Alpha_0_001f"); continue; }
        // 螢幕點 = 中心 + N·dd + M·(貼圖點 + offset − pivot)
        const FVector2f Rel(L.OffX - PivotX, L.OffY - PivotY);
        const FVector2f T0 = FVector2f(M.CX, M.CY) + N * Dd + FVector2f(M.K * (J00 * Rel.X + J01 * Rel.Y), M.K * (J01 * Rel.X + J11 * Rel.Y));
        const FPaintGeometry PG = AllottedGeometry.ToPaintGeometry(FVector2f(L.CanvasW, L.CanvasH), FSlateLayoutTransform(), FSlateRenderTransform(Mat, T0), FVector2f(0.f, 0.f));
        FSlateDrawElement::MakeBox(OutDrawElements, Base, PG, &LayerBrush[i], ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, Alpha));
    }

    // 幾何粒子（固定種子 LCG；抽取順序同 renderer.js）
    uint32 Seed = MinorTransition::RandSeed;
    auto Rand = [&Seed]() { Seed = 1664525u * Seed + 1013904223u; return (float)((double)Seed / 4294967296.0); };
    for (int32 i = 0; i < P.ParticleCount; ++i)
    {
        const float B = .16f + Rand() * .33f;
        const float Lf = .25f + Rand() * .22f;
        const float U = Rand() - .5f;
        const float Sgn = Rand() < .5f ? -1.f : 1.f;
        const float Vel = 28.f + Rand() * 48.f;
        const float Size = Mix(P.ParticleCellPx[0], P.ParticleCellPx[1], Rand()) * M.ScreenW / 1000.f;
        const float Spin = Sgn * (.45f + Rand() * .8f);
        const float Phase = Rand() * 2.f * PI;
        const float Age = (T - B) / Lf;
        if (Age < 0.f || Age > 1.f) { SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::NativePaint", "Age_0_f_Age_1_f"); continue; }
        const float SpawnD = Distance(B, M);
        const float Along = U * (FMath::Abs(TangentX) * M.W + FMath::Abs(TangentY) * M.H) * .9f;
        const float Drift = Sgn * Vel * Age * M.ScreenW / 1000.f;
        const FVector2f C(M.CX + Tan.X * Along + N.X * (SpawnD - 18.f) + Tan.X * Drift - N.X * Age * 26.f,
                          M.CY + Tan.Y * Along + N.Y * (SpawnD - 18.f) + Tan.Y * Drift - N.Y * Age * 26.f);
        const float Alpha = .7f * Sm(Age / .13f) * (1.f - Sm((Age - .35f) / .65f));
        const int32 Cell = i % 4;
        if (Alpha <= 0.001f || !AtlasBrush.IsValidIndex(Cell) || !AtlasBrush[Cell].GetResourceObject()) { SC_EXIT(RuntimeExit, "UStyleAMinorTransitionWidget::NativePaint", "Alpha_0_001f_AtlasBrush_IsValidIndex_Cell_AtlasBrush_Cel"); continue; }
        FSlateDrawElement::MakeRotatedBox(OutDrawElements, Base, AllottedGeometry.ToPaintGeometry(FVector2f(Size, Size), FSlateLayoutTransform(C - FVector2f(Size * .5f, Size * .5f))),
            &AtlasBrush[Cell], ESlateDrawEffect::None, Phase + Spin * Age, TOptional<FVector2f>(FVector2f(Size * .5f, Size * .5f)), FSlateDrawElement::RelativeToElement, FLinearColor(1.f, 1.f, 1.f, Alpha));
    }
    OutDrawElements.PopClip();
    return Base + 1;
}
