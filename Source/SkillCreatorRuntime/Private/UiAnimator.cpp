#include "UiAnimator.h"
#include "Components/Widget.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Containers/Ticker.h"

float FUiAnimator::Duration(EUiAnimKind Kind)
{
    switch (Kind)
    {
    case EUiAnimKind::Slide: return 0.25f;
    case EUiAnimKind::Pop:   return 0.18f;
    default:                 return 0.12f;
    }
}

void FUiAnimator::Play(UWidget* W, UWidget* OwnerW, bool bShow, EUiAnimKind Kind, FVector2D SlideOffset)
{
    if (!W) return;
    if (!OwnerW) OwnerW = W;
    FItem It;
    It.W = W; It.Owner = OwnerW; It.Kind = Kind; It.bShow = bShow; It.Dur = Duration(Kind);
    // 取消同一個 widget 正在跑的動畫（從目前狀態接著走）
    Items.RemoveAll([OwnerW](const FItem& I) { return I.Owner.Get() == OwnerW; });

    const FWidgetTransform Cur = W->GetRenderTransform();
    const bool bWasVisible = OwnerW->GetVisibility() != ESlateVisibility::Collapsed && OwnerW->GetVisibility() != ESlateVisibility::Hidden;
    It.FromTrans = Cur.Translation; It.FromScale = Cur.Scale.X; It.FromOpacity = W->GetRenderOpacity();

    if (bShow)
    {
        if (!bWasVisible)   // 從收起狀態開始：先放到起點
        {
            It.FromTrans   = (Kind == EUiAnimKind::Slide) ? SlideOffset : FVector2D::ZeroVector;
            It.FromScale   = (Kind == EUiAnimKind::Pop) ? 0.8f : 1.f;
            It.FromOpacity = (Kind == EUiAnimKind::Slide) ? 1.f : 0.f;
        }
        It.ToTrans = FVector2D::ZeroVector; It.ToScale = 1.f; It.ToOpacity = 1.f;
        W->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
        W->SetRenderTranslation(It.FromTrans);
        W->SetRenderScale(FVector2D(It.FromScale, It.FromScale));
        W->SetRenderOpacity(It.FromOpacity);
        OwnerW->SetVisibility(ESlateVisibility::Visible);
    }
    else
    {
        if (!bWasVisible) return;
        It.ToTrans   = (Kind == EUiAnimKind::Slide) ? SlideOffset : FVector2D::ZeroVector;
        It.ToScale   = (Kind == EUiAnimKind::Pop) ? 0.8f : 1.f;
        It.ToOpacity = (Kind == EUiAnimKind::Slide) ? 1.f : 0.f;
    }
    Items.Add(It);
}

void FUiAnimator::Tick(float Dt)
{
    for (int32 i = Items.Num() - 1; i >= 0; --i)
    {
        FItem& It = Items[i];
        UWidget* W = It.W.Get();
        if (!W) { Items.RemoveAt(i); continue; }
        It.T += Dt;
        const float A = EaseOut(It.T / FMath::Max(0.01f, It.Dur));
        const float Lin = FMath::Clamp(It.T / FMath::Max(0.01f, It.Dur), 0.f, 1.f);
        const float K = (It.Kind == EUiAnimKind::Fade) ? Lin : A;   // 淡入淡出用線性，其餘先快後慢
        W->SetRenderTranslation(FMath::Lerp(It.FromTrans, It.ToTrans, K));
        const float Sc = FMath::Lerp(It.FromScale, It.ToScale, K);
        W->SetRenderScale(FVector2D(Sc, Sc));
        W->SetRenderOpacity(FMath::Lerp(It.FromOpacity, It.ToOpacity, K));
        if (It.T >= It.Dur)
        {
            if (!It.bShow)
            {
                if (UWidget* O = It.Owner.Get()) O->SetVisibility(ESlateVisibility::Collapsed);
                W->SetRenderTranslation(FVector2D::ZeroVector); W->SetRenderScale(FVector2D(1.f, 1.f)); W->SetRenderOpacity(1.f);
            }
            Items.RemoveAt(i);
        }
    }
}

bool FUiAnimator::IsClosing(const UWidget* W) const
{
    for (const FItem& I : Items) if (I.Owner.Get() == W && !I.bShow) return true;
    return false;
}

bool FUiAnimator::IsOpen(const UWidget* W) const
{
    if (!W) return false;
    const ESlateVisibility V = W->GetVisibility();
    return (V == ESlateVisibility::Visible || V == ESlateVisibility::SelfHitTestInvisible || V == ESlateVisibility::HitTestInvisible) && !IsClosing(W);
}


namespace UiPop
{
    static UWidget* MainPanelOf(UUserWidget* W)
    {
        if (!W || !W->WidgetTree) return nullptr;
        UCanvasPanel* Root = Cast<UCanvasPanel>(W->WidgetTree->RootWidget);
        if (Root && Root->GetChildrenCount() > 0) return Root->GetChildAt(0);
        return W->WidgetTree->RootWidget;   // 沒有 canvas 就補間整個根
    }

    static TSet<TWeakObjectPtr<UUserWidget>>& ClosingSet()
    {
        static TSet<TWeakObjectPtr<UUserWidget>> S;
        return S;
    }

    static void Run(UUserWidget* W, bool bShow)
    {
        TWeakObjectPtr<UUserWidget> Weak(W);
        UWidget* P = MainPanelOf(W);
        if (!P) { if (!bShow) W->RemoveFromParent(); return; }
        P->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
        const float From = bShow ? 0.f : 1.f, To = bShow ? 1.f : 0.f;
        float T = 0.f;
        const float Dur = FUiAnimator::Duration(EUiAnimKind::Pop);
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak, bShow, From, To, T, Dur](float Dt) mutable
        {
            UUserWidget* Wi = Weak.Get();
            if (!Wi) { ClosingSet().Remove(Weak); return false; }
            UWidget* Pn = MainPanelOf(Wi);
            T += Dt;
            const float K = FMath::Lerp(From, To, FUiAnimator::EaseOut(T / Dur));
            if (Pn)
            {
                const float Sc = FMath::Lerp(0.8f, 1.f, K);
                Pn->SetRenderScale(FVector2D(Sc, Sc));
                Pn->SetRenderOpacity(K);
            }
            if (T >= Dur)
            {
                if (!bShow)
                {
                    ClosingSet().Remove(Weak);
                    if (Pn) { Pn->SetRenderScale(FVector2D(1.f, 1.f)); Pn->SetRenderOpacity(1.f); }
                    if (Wi->IsInViewport()) Wi->RemoveFromParent();
                }
                return false;
            }
            return true;
        }));
    }

    void Open(UUserWidget* W)
    {
        if (!W) return;
        ClosingSet().Remove(W);
        if (UWidget* P = MainPanelOf(W)) { P->SetRenderScale(FVector2D(0.8f, 0.8f)); P->SetRenderOpacity(0.f); }
        Run(W, true);
    }

    void Close(UUserWidget* W)
    {
        if (!W || !W->IsInViewport() || ClosingSet().Contains(W)) return;
        ClosingSet().Add(W);
        Run(W, false);
    }
}
