#include "UPathDrawWidget.h"
#include "DiagLog.h"
#include "Blueprint/WidgetTree.h"
#include "UiAnimator.h"
#include "PathStroke.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

UPathDrawWidget* UPathDrawWidget::Open(APlayerController* PC, TFunction<void(const TArray<FVector2D>&)> OnDone)
{
    if (!PC) { SC_EXIT(RuntimeExit, "UPathDrawWidget::Open", "PC"); return nullptr; }
    UPathDrawWidget* W = CreateWidget<UPathDrawWidget>(PC, UPathDrawWidget::StaticClass());
    if (!W) { SC_EXIT(RuntimeExit, "UPathDrawWidget::Open", "W"); return nullptr; }
    W->OnDone = MoveTemp(OnDone);
    W->OwnerPC = PC;
    W->bPrevCursor = PC->bShowMouseCursor;
    W->AddToViewport(300);
    UiPop::Open(W);
    PC->bShowMouseCursor = true;   // 要用滑鼠畫：暫時顯示游標（遊戲不暫停）
    FInputModeGameAndUI Mode;
    Mode.SetHideCursorDuringCapture(false);
    PC->SetInputMode(Mode);
    return W;
}

void UPathDrawWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
    WidgetTree->RootWidget = Root;
    UBorder* Dim = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Dim"));   // 全螢幕半透明底：可點到，讓滑鼠事件進來
    Dim->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.35f));
    Root->AddChild(Dim);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Dim->Slot)) { S->SetAnchors(FAnchors(0, 0, 1, 1)); S->SetOffsets(FMargin(0)); }
    Hint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Hint"));
    Hint->SetText(FText::FromString(TEXT("畫出攻擊路徑：上＝面向前方。按住左鍵畫一筆，放開即發動；右鍵取消（MP 不退還）")));
    { FSlateFontInfo F = Hint->GetFont(); F.Size = 16; Hint->SetFont(F); }
    Hint->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.9f, 0.55f)));
    Hint->SetVisibility(ESlateVisibility::HitTestInvisible);
    Root->AddChild(Hint);
    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Hint->Slot))
    {
        S->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
        S->SetAlignment(FVector2D(0.5, 1.0));
        S->SetPosition(FVector2D(0.0, -BoardSize * 0.5f - 12.f));
        S->SetAutoSize(true);
    }
}

FVector2D UPathDrawWidget::BoardOrigin(const FGeometry& Geo) const
{
    return Geo.GetLocalSize() * 0.5f - FVector2D(BoardSize, BoardSize) * 0.5f;
}

FVector2D UPathDrawWidget::ToNorm(const FGeometry& Geo, const FPointerEvent& E) const
{
    const FVector2D L = Geo.AbsoluteToLocal(E.GetScreenSpacePosition()) - BoardOrigin(Geo);
    const float Fwd  = 1.f - FMath::Clamp(L.Y / BoardSize, 0.f, 1.f);
    const float Side = FMath::Clamp(L.X / BoardSize, 0.f, 1.f) * 2.f - 1.f;
    return FVector2D(Fwd, Side);
}

int32 UPathDrawWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Cull, FSlateWindowElementList& Out,
                                   int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    Layer = Super::NativePaint(Args, Geo, Cull, Out, Layer, Style, bParentEnabled);
    const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
    const FVector2D O = BoardOrigin(Geo), S(BoardSize, BoardSize);
    FSlateDrawElement::MakeBox(Out, Layer + 1, Geo.ToPaintGeometry(S, FSlateLayoutTransform(O)), White, ESlateDrawEffect::None, FLinearColor(0.04f, 0.08f, 0.2f, 0.9f));
    TArray<FVector2D> Border = { O, O + FVector2D(S.X, 0), O + S, O + FVector2D(0, S.Y), O };
    FSlateDrawElement::MakeLines(Out, Layer + 2, Geo.ToPaintGeometry(), Border, ESlateDrawEffect::None, FLinearColor(0.79f, 0.64f, 0.29f, 0.95f), true, 2.f);
    TArray<FVector2D> Mid = { O + FVector2D(S.X * 0.5f, 0), O + FVector2D(S.X * 0.5f, S.Y) };   // 中線：左右對稱參考
    FSlateDrawElement::MakeLines(Out, Layer + 2, Geo.ToPaintGeometry(), Mid, ESlateDrawEffect::None, FLinearColor(1, 1, 1, 0.15f), true, 1.f);
    // 角色位置標記（方塊下緣中央）
    FSlateDrawElement::MakeBox(Out, Layer + 3, Geo.ToPaintGeometry(FVector2D(10, 10), FSlateLayoutTransform(O + FVector2D(S.X * 0.5f - 5.f, S.Y - 5.f))), White, ESlateDrawEffect::None, FLinearColor(0.4f, 0.9f, 0.5f, 1.f));
    if (Pts.Num() >= 2)
    {
        TArray<FVector2D> Line;
        for (const FVector2D& P : Pts) Line.Add(O + FVector2D((P.Y * 0.5f + 0.5f) * S.X, (1.f - P.X) * S.Y));
        FSlateDrawElement::MakeLines(Out, Layer + 4, Geo.ToPaintGeometry(), Line, ESlateDrawEffect::None, FLinearColor(0.98f, 0.91f, 0.69f, 1.f), true, 3.f);
    }
    return Layer + 5;
}

FReply UPathDrawWidget::NativeOnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
{
    if (bFinished) { SC_EXIT(RuntimeExit, "UPathDrawWidget::NativeOnMouseButtonDown", "bFinished"); return FReply::Handled(); }
    if (E.GetEffectingButton() == EKeys::RightMouseButton) { SC_EXIT(RuntimeExit, "UPathDrawWidget::NativeOnMouseButtonDown", "E_GetEffectingButton_EKeys_RightMouseButton"); Finish(false, TEXT("自訂路徑取消了，技能沒有發動（MP 不退還）")); return FReply::Handled(); }
    if (E.GetEffectingButton() != EKeys::LeftMouseButton) { SC_EXIT(RuntimeExit, "UPathDrawWidget::NativeOnMouseButtonDown", "E_GetEffectingButton_EKeys_LeftMouseButton"); return FReply::Handled(); }
    Pts.Reset();
    Pts.Add(ToNorm(Geo, E));
    bDrawing = true;
    return FReply::Handled().CaptureMouse(TakeWidget());
}

FReply UPathDrawWidget::NativeOnMouseMove(const FGeometry& Geo, const FPointerEvent& E)
{
    if (!bDrawing || bFinished) { SC_EXIT(RuntimeExit, "UPathDrawWidget::NativeOnMouseMove", "bDrawing_bFinished"); return FReply::Unhandled(); }
    const FVector2D P = ToNorm(Geo, E);
    if (Pts.Num() == 0 || FVector2D::Distance(Pts.Last(), P) > 0.01f) Pts.Add(P);
    return FReply::Handled();
}

FReply UPathDrawWidget::NativeOnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E)
{
    if (!bDrawing || bFinished || E.GetEffectingButton() != EKeys::LeftMouseButton) { SC_EXIT(RuntimeExit, "UPathDrawWidget::NativeOnMouseButtonUp", "bDrawing_bFinished_E_GetEffectingButton_EKeys_LeftMouseB"); return FReply::Handled(); }
    bDrawing = false;
    const TArray<FVector2D> R = PathStroke::Resample(Pts);
    if (R.Num() < 2)
    {
        Pts.Reset();   // 太短：重畫
        Hint->SetText(FText::FromString(TEXT("線太短，請再畫一次（右鍵取消）")));
        SC_EXIT(RuntimeExit, "UPathDrawWidget::NativeOnMouseButtonUp", "R_Num_2");
        return FReply::Handled().ReleaseMouseCapture();
    }
    Pts = R;
    Finish(true, FString());
    return FReply::Handled().ReleaseMouseCapture();
}

void UPathDrawWidget::NativeTick(const FGeometry& Geo, float Delta)
{
    Super::NativeTick(Geo, Delta);
    if (CloseTimer > 0.f) { CloseTimer -= Delta; if (CloseTimer <= 0.f) UiPop::Close(this); }
}

void UPathDrawWidget::CancelBy(const FString& Why)
{
    if (bFinished) { SC_EXIT(RuntimeExit, "UPathDrawWidget::CancelBy", "bFinished"); return; }
    Finish(false, Why);
}

void UPathDrawWidget::RestoreInput()
{
    if (APlayerController* PC = OwnerPC.Get())
    {
        PC->bShowMouseCursor = bPrevCursor;
        PC->SetInputMode(FInputModeGameOnly());
    }
}

void UPathDrawWidget::Finish(bool bOk, const FString& Text)
{
    if (bFinished) { SC_EXIT(RuntimeExit, "UPathDrawWidget::Finish", "bFinished"); return; }
    bFinished = true;
    RestoreInput();
    TFunction<void(const TArray<FVector2D>&)> Done = MoveTemp(OnDone);
    if (bOk) { SC_EXIT(RuntimeExit, "UPathDrawWidget::Finish", "bOk"); if (Done) Done(Pts); UiPop::Close(this); return; }
    if (Done) Done(TArray<FVector2D>());
    Hint->SetText(FText::FromString(Text.IsEmpty() ? TEXT("自訂路徑取消了") : Text));
    Pts.Reset();
    CloseTimer = 1.5f;
}
