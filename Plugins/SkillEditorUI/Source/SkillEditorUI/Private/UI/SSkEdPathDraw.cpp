#include "SSkEdPathDraw.h"
#include "DiagLog.h"
#include "PathStroke.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

void SSkEdPathDraw::Construct(const FArguments& InArgs)
{
	Size = InArgs._Size;
	OnChanged = InArgs._OnChanged;
	Pts = PathStroke::Parse(InArgs._Path);
}

FVector2D SSkEdPathDraw::ToNorm(const FGeometry& G, const FPointerEvent& E) const
{
	const FVector2D L = G.AbsoluteToLocal(E.GetScreenSpacePosition());
	const FVector2D S = G.GetLocalSize();
	const float Fwd  = 1.f - FMath::Clamp(L.Y / FMath::Max(1.f, S.Y), 0.f, 1.f);   // 方塊越上面＝越前面
	const float Side = FMath::Clamp(L.X / FMath::Max(1.f, S.X), 0.f, 1.f) * 2.f - 1.f;
	return FVector2D(Fwd, Side);
}

FReply SSkEdPathDraw::OnMouseButtonDown(const FGeometry& G, const FPointerEvent& E)
{
	if (E.GetEffectingButton() == EKeys::RightMouseButton)
	{
		Pts.Reset();
		OnChanged.ExecuteIfBound(FString());
		SC_EXIT(SkEdExit, "SSkEdPathDraw::OnMouseButtonDown", "E_GetEffectingButton_EKeys_RightMouseButton");
		return FReply::Handled();
	}
	if (E.GetEffectingButton() != EKeys::LeftMouseButton) { SC_EXIT(SkEdExit, "SSkEdPathDraw::OnMouseButtonDown", "E_GetEffectingButton_EKeys_LeftMouseButton"); return FReply::Unhandled(); }
	Pts.Reset();
	Pts.Add(ToNorm(G, E));
	bDrawing = true;
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SSkEdPathDraw::OnMouseMove(const FGeometry& G, const FPointerEvent& E)
{
	if (!bDrawing) { SC_EXIT(SkEdExit, "SSkEdPathDraw::OnMouseMove", "bDrawing"); return FReply::Unhandled(); }
	const FVector2D P = ToNorm(G, E);
	if (Pts.Num() == 0 || FVector2D::Distance(Pts.Last(), P) > 0.02f) Pts.Add(P);   // 太近的點略過，避免點數爆量
	return FReply::Handled();
}

FReply SSkEdPathDraw::OnMouseButtonUp(const FGeometry& G, const FPointerEvent& E)
{
	if (!bDrawing || E.GetEffectingButton() != EKeys::LeftMouseButton) { SC_EXIT(SkEdExit, "SSkEdPathDraw::OnMouseButtonUp", "bDrawing_E_GetEffectingButton_EKeys_LeftMouseButton"); return FReply::Unhandled(); }
	bDrawing = false;
	Pts = PathStroke::Resample(Pts);   // 最多 16 點；太短（少於 2 點）＝清除
	OnChanged.ExecuteIfBound(PathStroke::Serialize(Pts));
	return FReply::Handled().ReleaseMouseCapture();
}

int32 SSkEdPathDraw::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const FVector2D S = G.GetLocalSize();
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(), White, ESlateDrawEffect::None, FLinearColor(0.04f, 0.08f, 0.2f, 0.85f));
	// 邊框與中線（面向前方在上）
	TArray<FVector2D> Border = { FVector2D(0, 0), FVector2D(S.X, 0), FVector2D(S.X, S.Y), FVector2D(0, S.Y), FVector2D(0, 0) };
	FSlateDrawElement::MakeLines(Out, Layer + 1, G.ToPaintGeometry(), Border, ESlateDrawEffect::None, FLinearColor(0.79f, 0.64f, 0.29f, 0.9f), true, 1.5f);
	TArray<FVector2D> Mid = { FVector2D(S.X * 0.5f, 0), FVector2D(S.X * 0.5f, S.Y) };
	FSlateDrawElement::MakeLines(Out, Layer + 1, G.ToPaintGeometry(), Mid, ESlateDrawEffect::None, FLinearColor(1, 1, 1, 0.15f), true, 1.f);
	if (Pts.Num() >= 2)
	{
		TArray<FVector2D> Line;
		for (const FVector2D& P : Pts) Line.Add(FVector2D((P.Y * 0.5f + 0.5f) * S.X, (1.f - P.X) * S.Y));
		FSlateDrawElement::MakeLines(Out, Layer + 2, G.ToPaintGeometry(), Line, ESlateDrawEffect::None, FLinearColor(0.98f, 0.91f, 0.69f, 1.f), true, 2.f);
		const FVector2D A = Line[0];   // 起點：小方塊標記
		FSlateDrawElement::MakeBox(Out, Layer + 3, G.ToPaintGeometry(FVector2D(5, 5), FSlateLayoutTransform(A - FVector2D(2.5f, 2.5f))), White, ESlateDrawEffect::None, FLinearColor(0.4f, 0.9f, 0.5f, 1.f));
	}
	return Layer + 4;
}
