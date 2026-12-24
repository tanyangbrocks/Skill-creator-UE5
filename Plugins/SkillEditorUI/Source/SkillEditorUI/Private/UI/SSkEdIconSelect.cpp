#include "UI/SSkEdIconSelect.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "UI/SSkEdIcon.h"
#include "UI/SkEdPaint.h"
#include "UI/SkEdTip.h"

void SSkEdIconSelect::Construct(const FArguments& InArgs)
{
	Items = InArgs._Items;
	Current = InArgs._Current;
	Ring = InArgs._Ring;
	Inner = InArgs._Inner;
	Outer = InArgs._Outer;
	OnPickDelegate = InArgs._OnPick;

	TipText = InArgs._Tip;
	bNoSub = InArgs._NoSub;
	const TAttribute<FString> DynTip = InArgs._DynTip;
	const bool bGlassStyle = InArgs._bGlass;
	const float IconSize = InArgs._Size;
	ChildSlot
	[
		SAssignNew(Combo, SComboButton)
			.HasDownArrow(false)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.MenuPlacement(MenuPlacement_MenuRight)
			.OnGetMenuContent(this, &SSkEdIconSelect::BuildMenu)
			.ButtonContent()
			[
				SNew(SSkEdIcon)
					.Key_Lambda([this]() -> FString { const FSkEdPickItem* S = ShownItem(); return S ? S->IconKey : FString(); })
					.Glyph(Items.Num() > 0 ? (Items[0].Glyph.IsEmpty() ? Items[0].Label.Left(1) : Items[0].Glyph) : FString())
					.Size(IconSize).bGlass(bGlassStyle).Ring_Lambda([this]() -> uint32 { return Ring; }).Inner(Inner).Outer(Outer)
			]
	];
	if (DynTip.IsSet())
	{
		SetToolTip(SkEdUI::MakeTipDynamic([DynTip]() { return DynTip.Get(); }));
	}
	else if (TipText.IsEmpty())
	{
		// 目前值的名稱當提示（沒指定提示時）
		SetToolTip(SkEdUI::MakeTipDynamic([this]() { const FSkEdPickItem* S = ShownItem(); return S ? S->Label : FString(); }));
	}
	else
	{
		SetToolTip(SkEdUI::MakeTip(TipText));
	}
}

const FSkEdPickItem* SSkEdIconSelect::ShownItem() const
{
	const FString Cur = Current.Get(FString());
	for (const FSkEdPickItem& It : Items)
	{
		if (It.Value == Cur)
		{
			return &It;
		}
	}
	return Items.Num() > 0 ? &Items[0] : nullptr;
}

TSharedRef<SWidget> SSkEdIconSelect::BuildMenu()
{
	using namespace SkEdUI;
	const int32 N = Items.Num();
	const int32 Cols = N <= 3 ? FMath::Max(1, N) : (N == 4 ? 4 : 3);
	TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(3.f, 6.f)).MinDesiredSlotWidth(72.f);
	for (int32 I = 0; I < N; ++I)
	{
		const FSkEdPickItem Item = Items[I];
		const bool bOn = Item.Value == Current.Get(FString());
		TSharedRef<SVerticalBox> Cell = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(SSkEdIcon).Key(Item.IconKey).Glyph(Item.Glyph.IsEmpty() ? Item.Label.Left(1) : Item.Glyph).Size(44.f)
					.Ring(bOn ? 0xFFE38A : 0xC9A24A).Inner(Inner).Outer(Outer).bGlowHover(false)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 3.f, 0.f, 0.f)
			[
				SNew(STextBlock).Text(FText::FromString(Item.Label)).Font(Font(11))
					.ColorAndOpacity(FSlateColor(Rgb(bOn ? 0xFFE38A : 0xE8EEFF)))
					.Justification(ETextJustify::Center)
			];
		if (!bNoSub && !Item.Sub.IsEmpty())
		{
			Cell->AddSlot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(Item.Sub)).Font(Font(10)).ColorAndOpacity(FSlateColor(Rgb(0xFFD27A)))
				];
		}
		TSharedRef<SWidget> Button = SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.IsEnabled(!Item.bLocked)
			.OnClicked_Lambda([this, Item]()
			{
				if (Combo.IsValid())
				{
					Combo->SetIsOpen(false);
				}
				OnPickDelegate.ExecuteIfBound(Item.Value);
				return FReply::Handled();
			})
			[Cell];
		Grid->AddSlot(I % Cols, I / Cols)[Button];
	}
	// 外框：金邊深藍圓角（疊兩層圓角筆刷）
	return SNew(SBorder).BorderImage(RoundBrush(18.f)).BorderBackgroundColor(Rgb(0xC9A24A)).Padding(2.f)
		[
			SNew(SBorder).BorderImage(RoundBrush(16.f)).BorderBackgroundColor(Rgb(0x16275F, 0.98f)).Padding(FMargin(12.f, 8.f))
				[Grid]
		];
}
