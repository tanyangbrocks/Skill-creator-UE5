#include "UI/SSkEdFloat.h"
#include "DiagLog.h"

#include "Math/TransformCalculus2D.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "Model/SkEdOps.h"
#include "Model/SkEdStyle.h"
#include "UI/SSkEdIcon.h"
#include "UI/SSkEdIconSelect.h"
#include "UI/SkEdDocument.h"
#include "UI/SkEdPaint.h"
#include "UI/SkEdSlotParts.h"

using namespace SkEdUI;

namespace
{
	FString FStr(const std::string& S) { return SkEd::ToFString(S); }
}

void SSkEdFloat::Construct(const FArguments& InArgs)
{
	Doc = InArgs._Document;
	FloatId = InArgs._FloatId;
	Born = FSkEdDocument::Now();
	SetRenderTransformPivot(FVector2D(0.5, 0.5));
	Build();
}

void SSkEdFloat::Sync()
{
	Build();
}

void SSkEdFloat::UpdateAnim(double Now)
{
	const float T = static_cast<float>((Now - Born) / 0.3);
	if (T >= 1.f)
	{
		if (GetRenderOpacity() < 1.f || GetRenderTransform().IsSet())
		{
			SetRenderOpacity(1.f);
			SetRenderTransform(TOptional<FSlateRenderTransform>());
		}
		SC_EXIT(SkEdExit, "SSkEdFloat::UpdateAnim", "T_1_f");
		return;
	}
	const float E = 1.f - FMath::Square(1.f - FMath::Clamp(T, 0.f, 1.f));
	SetRenderOpacity(E);
	SetRenderTransform(FSlateRenderTransform(FScale2D(0.7f + 0.3f * E)));
}

void SSkEdFloat::Build()
{
	TSharedPtr<FSkEdDocument> D = Doc;
	const int32 Fid = FloatId;
	SkEd::Floating* F = D.IsValid() ? SkEd::FindFloating(D->Graph, Fid) : nullptr;
	if (!F)
	{
		ChildSlot[SNullWidget::NullWidget];
		SC_EXIT(SkEdExit, "SSkEdFloat::Build", "F");
		return;
	}
	auto Edit = [D, Fid](TFunction<void(SkEd::Floating&)> Fn)
	{
		if (SkEd::Floating* Ff = SkEd::FindFloating(D->Graph, Fid)) { Fn(*Ff); D->Commit(); }
	};
	TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);

	if (F->Type == 'a')
	{
		const SkEd::Act& A = F->Action;
		const SkEd::CatalogAction* Def = D->Catalog.FindAction(A.Id);
		const bool bFlow = Def && Def->bFlow;
		const FString Name = FStr(Def ? Def->Name : A.Id);
		const uint32 RingC = bFlow ? 0xD8B868 : 0xFFF4DC, InnerC = bFlow ? 0x6FE0C8 : 0xFFB78A, OuterC = bFlow ? 0x0F4A58 : 0x7D1620;
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SSkEdIcon).Key(FStr(A.Id)).Glyph(Name.Left(1)).Size(34.f).Ring(RingC).Inner(InnerC).Outer(OuterC).IconRgb(0xFFF6E6)
					.Tip(Name)
			];
		if (Def && !Def->Options.empty())
		{
			TArray<FSkEdPickItem> Opts;
			for (const SkEd::CatalogOption& O : Def->Options)
			{
				FSkEdPickItem P; P.Value = FStr(O.Value); P.Label = FStr(O.Name);
				if (!bFlow) { P.Sub = FString::Printf(TEXT("%d點%s"), O.Ap, O.Level > 1 ? *FString::Printf(TEXT("，LV%d"), O.Level) : TEXT("")); }
				P.IconKey = FStr(A.Id) + TEXT(":") + FStr(O.Value);
				P.bLocked = D->IsLocked(O.Level);
				Opts.Add(P);
			}
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SSkEdIconSelect).Items(Opts).Current(FStr(A.Option)).Size(26.f).Ring(RingC).Inner(InnerC).Outer(OuterC)
						.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Edit](const FString& V) { Edit([V](SkEd::Floating& Ff) { Ff.Action.Option = SkEd::ToStd(V); }); }))
				];
		}
		auto TextParam = [&](const TCHAR* Hint, float W)
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SSkEdNumBox).Value(FStr(A.Param)).Hint(Hint).Width(W)
						.OnCommit(SSkEdNumBox::FOnText::CreateLambda([Edit](const FString& V) { Edit([V](SkEd::Floating& Ff) { Ff.Action.Param = SkEd::ToStd(V); }); }))
				];
		};
		if (A.Id == "flow_setvar") TextParam(TEXT("變數名稱"), 100.f);
		else if (A.Id == "flow_wait") TextParam(TEXT("秒數"), 60.f);
		else if (A.Id == "flow_broadcast") TextParam(TEXT("訊號名稱"), 100.f);
		else if (A.Id == "flow_anchor" || A.Id == "flow_rewind") TextParam(TEXT("錨點名稱"), 100.f);
		else if (A.Id == "flow_cast") TextParam(TEXT("技能名稱"), 100.f);
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xFFF6E6)))
			];
	}
	else
	{
		const SkEd::Mod& M = F->Modifier;
		const SkEd::CatalogMod* Def = D->Catalog.FindMod(M.Id);
		const FString Name = FStr(Def ? Def->Name : M.Id);
		const uint32 Col = SkEd::Style::ModColor(M.Id);
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SSkEdIcon).Key(FString(TEXT("mod:")) + FStr(M.Id)).Glyph(Name.Left(1)).Size(24.f).Ring(Col).Inner(0x25407F).Outer(0x0B1640).IconRgb(0xFFF8E0)
					.Tip(Name)
			];
		if (Def && !Def->Options.empty())
		{
			TArray<FSkEdPickItem> Opts;
			for (const SkEd::CatalogOption& O : Def->Options)
			{
				FSkEdPickItem P; P.Value = FStr(O.Value); P.Label = FStr(O.Name); P.Sub = FString::Printf(TEXT("%d"), O.Ap);
				P.IconKey = FString(TEXT("mod:")) + FStr(M.Id) + TEXT(":") + FStr(O.Value);
				Opts.Add(P);
			}
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
				[
					SNew(SSkEdIconSelect).Items(Opts).Current(FStr(M.Option)).Size(22.f).Ring(Col)
						.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Edit](const FString& V) { Edit([V](SkEd::Floating& Ff) { Ff.Modifier.Option = SkEd::ToStd(V); }); }))
				];
		}
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock).Text(FText::FromString(Name)).Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xE8EEFF)))
			];
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SSkEdNumBox).Value(FString::FromInt(M.Points)).Hint(TEXT("加點")).Width(38.f)
					.OnCommit(SSkEdNumBox::FOnText::CreateLambda([Edit](const FString& V) { const int32 P = FMath::Max(0, FCString::Atoi(*V)); Edit([P](SkEd::Floating& Ff) { Ff.Modifier.Points = P; }); }))
			];
	}
	// ✕：刪除這個懸空刻印
	H->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder")).ContentPadding(FMargin(4.f, 2.f)).ToolTip(nullptr)
				.OnClicked_Lambda([D, Fid]() { SkEd::RemoveFloating(D->Graph, Fid); D->Commit(); return FReply::Handled(); })
				[SNew(STextBlock).Text(FText::FromString(TEXT("✕"))).Font(Font(13, true)).ColorAndOpacity(FSlateColor(Rgb(0xFFD0D0)))]
		];

	ChildSlot[SNew(SBox).MinDesiredHeight(F->Type == 'a' ? 46.f : 36.f).Padding(FMargin(8.f, 4.f, 8.f, 4.f)).VAlign(VAlign_Center)[H]];
}

int32 SSkEdFloat::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// 原型 .float：外暈 0 0 14px rgba(150,190,255,.35)、底 rgba(16,30,72,.45)、1px 虛線 rgba(255,235,170,.5)、圓角 14
	FPainter P(AllottedGeometry, OutDrawElements, LayerId);
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	P.Round(FVector2D(-5.0, -5.0), Size + FVector2D(10.0, 10.0), 20.f, Rgb(0x96BEFF, 0.14f));
	P.Round(FVector2D(0.0, 0.0), Size, 14.f, Rgb(0x102048, 0.62f));
	const float Dash = 6.f, Gap = 4.f, R = 10.f;
	const FLinearColor Dc = Rgb(0xFFEBAA, 0.55f);
	auto DashLine = [&](FVector2D A, FVector2D B)
	{
		const FVector2D Dir = B - A; const float Len = static_cast<float>(Dir.Size());
		if (Len < 1.f) { SC_EXIT(SkEdExit, "SSkEdFloat::OnPaint", "Len_1_f"); return; }
		const FVector2D U = Dir / Len;
		for (float Dd = 0.f; Dd < Len; Dd += Dash + Gap)
		{
			const float E = FMath::Min(Len, Dd + Dash);
			TArray<FVector2f> Seg = { FVector2f(A + U * Dd), FVector2f(A + U * E) };
			P.Lines(Seg, Dc, 1.5f);
		}
	};
	DashLine(FVector2D(R, 0), FVector2D(Size.X - R, 0));
	DashLine(FVector2D(R, Size.Y), FVector2D(Size.X - R, Size.Y));
	DashLine(FVector2D(0, R), FVector2D(0, Size.Y - R));
	DashLine(FVector2D(Size.X, R), FVector2D(Size.X, Size.Y - R));
	P.Next();
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, P.Layer + 1, InWidgetStyle, bParentEnabled);
}
