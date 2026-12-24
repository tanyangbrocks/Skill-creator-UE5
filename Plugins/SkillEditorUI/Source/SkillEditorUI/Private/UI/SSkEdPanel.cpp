#include "UI/SSkEdPanel.h"

#include <algorithm>

#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include "Model/SkEdExprEdit.h"
#include "Model/SkEdStyle.h"
#include "Model/SkEdValidate.h"
#include "UI/SSkEdCanvas.h"
#include "UI/SkEdDocument.h"

namespace
{
	FString PanelText(const std::string& S) { return SkEd::ToFString(S); }
	FText PanelFText(const FString& S) { return FText::FromString(S); }
	const FLinearColor ColGold(0.85f, 0.72f, 0.41f, 1.f);
	const FLinearColor ColWarn(1.f, 0.78f, 0.35f, 1.f);
	const FLinearColor ColError(1.f, 0.45f, 0.45f, 1.f);
	const FLinearColor ColDim(0.7f, 0.76f, 0.9f, 1.f);
}

// ── 小元件 ────────────────────────────────────────────────────────

TSharedRef<SWidget> SSkEdPanel::MakeLabel(const FString& Text, int32 Size, FLinearColor Color)
{
	return SNew(STextBlock)
		.Text(PanelFText(Text))
		.Font(FCoreStyle::GetDefaultFontStyle("Regular", Size))
		.ColorAndOpacity(FSlateColor(Color))
		.AutoWrapText(true);
}

TSharedRef<SWidget> SSkEdPanel::MakeSectionTitle(const FString& Text)
{
	return SNew(SBox).Padding(FMargin(0.f, 10.f, 0.f, 4.f))
		[
			SNew(STextBlock)
				.Text(PanelFText(Text))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
				.ColorAndOpacity(FSlateColor(ColGold))
		];
}

TSharedRef<SWidget> SSkEdPanel::MakeButton(const FString& Label, TFunction<void()> OnClick, TAttribute<bool> bEnabled, bool bHighlight)
{
	return SNew(SButton)
		.IsEnabled(bEnabled)
		.ButtonColorAndOpacity(bHighlight ? FLinearColor(0.9f, 0.55f, 0.2f, 1.f) : FLinearColor(0.25f, 0.3f, 0.55f, 1.f))
		.ContentPadding(FMargin(8.f, 3.f))
		.OnClicked_Lambda([OnClick]()
		{
			OnClick();
			return FReply::Handled();
		})
		[
			SNew(STextBlock).Text(PanelFText(Label)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
		];
}

TSharedRef<SWidget> SSkEdPanel::MakeTextField(const FString& Value, const FString& Hint, TFunction<void(const FString&)> OnCommit, float Width)
{
	return SNew(SBox).MinDesiredWidth(Width)
		[
			SNew(SEditableTextBox)
				.Text(PanelFText(Value))
				.HintText(PanelFText(Hint))
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
				.OnTextCommitted_Lambda([OnCommit](const FText& NewText, ETextCommit::Type CommitType)
				{
					if (CommitType == ETextCommit::OnEnter || CommitType == ETextCommit::OnUserMovedFocus)
					{
						OnCommit(NewText.ToString());
					}
				})
		];
}

TSharedRef<SWidget> SSkEdPanel::MakeChoice(const FString& Current, const TArray<TPair<FString, FString>>& Options, TFunction<void(const FString&)> OnPick)
{
	FString Shown = Current;
	for (const TPair<FString, FString>& O : Options)
	{
		if (O.Key == Current)
		{
			Shown = O.Value;
		}
	}
	return SNew(SComboButton)
		.ContentPadding(FMargin(6.f, 2.f))
		.ButtonContent()
		[
			SNew(STextBlock).Text(PanelFText(Shown.IsEmpty() ? FString(TEXT("（選擇）")) : Shown)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
		]
		.OnGetMenuContent_Lambda([Options, OnPick]()
		{
			FMenuBuilder Menu(true, nullptr);
			for (const TPair<FString, FString>& O : Options)
			{
				const FString Key = O.Key;
				Menu.AddMenuEntry(PanelFText(O.Value), FText::GetEmpty(), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([OnPick, Key]() { OnPick(Key); })));
			}
			return Menu.MakeWidget();
		});
}

// ── 運算式編輯樹 ──────────────────────────────────────────────────

TSharedRef<SWidget> SSkEdPanel::MakeExprEditor(SkEd::ExprPtr* Slot, char SlotType, int Depth)
{
	TSharedPtr<FSkEdDocument> D = Doc;
	if (!Slot->get())
	{
		// 空槽：一個「＋」選單，列出這種槽能放的刻印
		TArray<TPair<FString, FString>> Options;
		for (const SkEd::ExprChoice& C : SkEd::ChoicesFor(SlotType))
		{
			Options.Emplace(PanelText(C.Key), PanelText(C.Label) + (C.bConvert ? TEXT("（自動轉換）") : TEXT("")));
		}
		const FString Hint = FString(TEXT("＋ ")) + PanelText(SkEd::TypeName(SlotType));
		return SNew(SComboButton)
			.ContentPadding(FMargin(6.f, 2.f))
			.ButtonContent()
			[
				SNew(STextBlock).Text(PanelFText(Hint)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12)).ColorAndOpacity(FSlateColor(ColDim))
			]
			.OnGetMenuContent_Lambda([Options, Slot, D]()
			{
				FMenuBuilder Menu(true, nullptr);
				for (const TPair<FString, FString>& O : Options)
				{
					const FString Key = O.Key;
					Menu.AddMenuEntry(PanelFText(O.Value), FText::GetEmpty(), FSlateIcon(),
						FUIAction(FExecuteAction::CreateLambda([Slot, D, Key]()
						{
							*Slot = SkEd::MakeExprByKey(SkEd::ToStd(Key));
							D->Commit();
						})));
				}
				return Menu.MakeWidget();
			});
	}

	SkEd::Expr* X = Slot->get();
	TSharedRef<SVerticalBox> Tree = SNew(SVerticalBox);
	TSharedRef<SHorizontalBox> Header = SNew(SHorizontalBox);
	Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
		[
			MakeLabel(PanelText(SkEd::KindLabel(*X)), 12, ColGold)
		];
	const std::vector<SkEd::ExprField> Fields = SkEd::FieldsOf(*X);
	for (size_t I = 0; I < Fields.size(); ++I)
	{
		const SkEd::ExprField& F = Fields[I];
		TSharedRef<SWidget> Editor = SNullWidget::NullWidget;
		if (F.Kind == SkEd::ExprField::EKind::Option)
		{
			TArray<TPair<FString, FString>> Options;
			for (const auto& O : F.Options)
			{
				Options.Emplace(PanelText(O.first), PanelText(O.second));
			}
			Editor = MakeChoice(PanelText(F.Value), Options, [Slot, D, I](const FString& Picked)
			{
				if (Slot->get() && SkEd::SetField(*Slot->get(), I, SkEd::ToStd(Picked)))
				{
					D->Commit();
				}
			});
		}
		else
		{
			Editor = MakeTextField(PanelText(F.Value), PanelText(F.Label), [Slot, D, I](const FString& NewText)
			{
				if (Slot->get() && SkEd::SetField(*Slot->get(), I, SkEd::ToStd(NewText)))
				{
					D->Commit();
				}
				else
				{
					D->Touch();   // 壞輸入：還原顯示
				}
			}, F.Kind == SkEd::ExprField::EKind::Number ? 70.f : 110.f);
		}
		Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 3.f, 0.f)[MakeLabel(PanelText(F.Label), 11, ColDim)]
				+ SHorizontalBox::Slot().AutoWidth()[Editor]
			];
	}
	Header->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			MakeButton(TEXT("✕"), [Slot, D]() { Slot->reset(); D->Commit(); })
		];
	Tree->AddSlot().AutoHeight()[Header];

	const std::vector<SkEd::SlotRef> Children = SkEd::SlotsOf(X);
	for (size_t I = 0; I < Children.size(); ++I)
	{
		const SkEd::SlotRef& Ref = Children[I];
		SkEd::ExprPtr* ChildExprSlot = &(X->*(Ref.Member));
		Tree->AddSlot().AutoHeight().Padding(FMargin(14.f, 3.f, 0.f, 0.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 4.f, 6.f, 0.f)[MakeLabel(PanelText(SkEd::SlotLabel(*X, I)), 11, ColDim)]
				+ SHorizontalBox::Slot().FillWidth(1.f)[MakeExprEditor(ChildExprSlot, Ref.SlotType, Depth + 1)]
			];
	}
	return Tree;
}

// ── 檢查器 ────────────────────────────────────────────────────────

void SSkEdPanel::AddStatusSection(SVerticalBox& Box)
{
	if (!Doc->Message.IsEmpty())
	{
		Box.AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[MakeLabel(Doc->Message, 12, ColError)];
	}
	const std::vector<SkEd::Issue> Issues = SkEd::ValidateGraph(Doc->Graph, Doc->Catalog);
	Box.AddSlot().AutoHeight()[MakeSectionTitle(FString::Printf(TEXT("檢查（%d 項）"), static_cast<int32>(Issues.size())))];
	if (Issues.empty())
	{
		Box.AddSlot().AutoHeight()[MakeLabel(TEXT("沒有問題"), 12, FLinearColor(0.5f, 0.95f, 0.65f, 1.f))];
	}
	for (const SkEd::Issue& I : Issues)
	{
		Box.AddSlot().AutoHeight().Padding(0.f, 1.f)[MakeLabel(PanelText(I.Message), 11, I.Severity == 'e' ? ColError : ColWarn)];
	}
	Box.AddSlot().AutoHeight()[MakeSectionTitle(TEXT("摘要"))];
	for (const auto& Line : SkEd::DescribeGraph(Doc->Graph, Doc->Catalog))
	{
		Box.AddSlot().AutoHeight().Padding(FMargin(static_cast<float>(Line.first) * 12.f, 1.f, 0.f, 1.f))[MakeLabel(PanelText(Line.second), 11, ColDim)];
	}
}

void SSkEdPanel::AddNodeSection(SVerticalBox& Box)
{
	SkEd::Node* N = Doc->Selected();
	if (!N)
	{
		Box.AddSlot().AutoHeight()[MakeSectionTitle(TEXT("所選節點"))];
		Box.AddSlot().AutoHeight()[MakeLabel(TEXT("在畫布上點一個節點，這裡會出現它的設定。"), 11, ColDim)];
		return;
	}
	const int Id = N->Id;
	Box.AddSlot().AutoHeight()[MakeSectionTitle(FString::Printf(TEXT("所選節點：%s #%d"), *PanelText(SkEd::NodeTitle(*N)), Id))];
	TSharedPtr<FSkEdDocument> D = Doc;
	Box.AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("從上游拆下"), [D, Id]()
			{
				if (SkEd::DisconnectChild(D->Graph, Id)) { D->Relayout(); D->Commit(); }
			})]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("刪除這個"), [D, Id]()
			{
				SkEd::RemoveNodes(D->Graph, { Id });
				D->SelectedNode = 0;
				D->Commit();
			})]
			+ SHorizontalBox::Slot().AutoWidth()[MakeButton(TEXT("刪除整串"), [D, Id]()
			{
				SkEd::RemoveWithChain(D->Graph, Id);
				D->SelectedNode = 0;
				D->Commit();
			})]
		];
	if (N->Kind == "Energy")
	{
		AddEnergySection(Box, Id);
	}
	else if (N->Kind == "Define")
	{
		Box.AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[MakeLabel(TEXT("名稱"), 12, ColDim)]
				+ SHorizontalBox::Slot().AutoWidth()[MakeTextField(PanelText(N->Name), TEXT("定義名稱"), [D, Id](const FString& NewText)
				{
					if (SkEd::Node* Target = D->Graph.FindNode(Id)) { Target->Name = SkEd::ToStd(NewText); D->Commit(); }
				}, 140.f)]
			];
	}
	else
	{
		AddStructureParams(Box, Id);
		AddConditionSection(Box, Id);
		AddActionsSection(Box, Id);
	}
}

void SSkEdPanel::AddEnergySection(SVerticalBox& Box, int NodeId)
{
	TSharedPtr<FSkEdDocument> D = Doc;
	const SkEd::Node* N = D->Graph.FindNode(NodeId);
	Box.AddSlot().AutoHeight().Padding(0.f, 2.f)
		[
			MakeButton(D->Graph.Entry == NodeId ? TEXT("已是入口") : TEXT("設為入口"), [D, NodeId]()
			{
				D->Report(SkEd::SetEntry(D->Graph, NodeId));
				D->Commit();
			}, D->Graph.Entry != NodeId)
		];
	Box.AddSlot().AutoHeight()[MakeLabel(FString::Printf(TEXT("MP 類型（每個能量圖騰最多 %d 種）"), SkEd::MaxManaPerEnergy), 11, ColDim)];
	TSharedRef<SVerticalBox> Grid = SNew(SVerticalBox);
	TSharedPtr<SHorizontalBox> Row;
	int Count = 0;
	for (const std::string& Key : Doc->Catalog.ManaIds())
	{
		if (!Row.IsValid() || Count % 3 == 0)
		{
			Row = SNew(SHorizontalBox);
			Grid->AddSlot().AutoHeight().Padding(0.f, 2.f)[Row.ToSharedRef()];
		}
		const bool bOn = N && std::find(N->Mana.begin(), N->Mana.end(), Key) != N->Mana.end();
		Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
			[
				MakeButton(PanelText(D->Catalog.ManaName(Key)), [D, NodeId, Key]()
				{
					D->Report(SkEd::ToggleManaType(D->Graph, NodeId, Key));
					D->Commit();
				}, true, bOn)
			];
		++Count;
	}
	Box.AddSlot().AutoHeight()[Grid];
	AddGlobalModsSection(Box, NodeId);
}

void SSkEdPanel::AddStructureParams(SVerticalBox& Box, int NodeId)
{
	TSharedPtr<FSkEdDocument> D = Doc;
	const SkEd::Node* N = D->Graph.FindNode(NodeId);
	if (!N)
	{
		return;
	}
	auto Row = [this, &Box](const FString& Label, TSharedRef<SWidget> Editor)
	{
		Box.AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[MakeLabel(Label, 12, ColDim)]
				+ SHorizontalBox::Slot().AutoWidth()[Editor]
			];
	};
	auto SetNode = [D, NodeId](TFunction<void(SkEd::Node&)> Fn)
	{
		if (SkEd::Node* Target = D->Graph.FindNode(NodeId)) { Fn(*Target); D->Commit(); }
	};
	if (N->Structure == "If")
	{
		const bool bPassive = D->Graph.Form == "Passive";
		Row(TEXT("觸發"), MakeChoice(PanelText(N->Trigger),
			{ { TEXT("WhileTrue"), TEXT("成立時") }, { TEXT("RisingEdge"), TEXT("剛成立（被動）") }, { TEXT("FallingEdge"), TEXT("剛不成立（被動）") }, { TEXT("FirstTrue"), TEXT("第一次成立（被動）") } },
			[SetNode, D](const FString& Picked)
			{
				if (Picked != TEXT("WhileTrue") && D->Graph.Form != "Passive")
				{
					D->Message = TEXT("邊緣觸發只有被動形態能用");
					D->Touch();
					return;
				}
				SetNode([&Picked](SkEd::Node& Target) { Target.Trigger = SkEd::ToStd(Picked); });
			}));
		if (!bPassive)
		{
			Box.AddSlot().AutoHeight()[MakeLabel(TEXT("邊緣觸發要先把形態改成被動"), 11, ColDim)];
		}
	}
	else if (N->Structure == "Repeat")
	{
		Row(TEXT("模式"), MakeChoice(PanelText(N->Mode),
			{ { TEXT("Count"), TEXT("固定次數") }, { TEXT("ForEachNearby"), TEXT("對每個附近敵人") }, { TEXT("While"), TEXT("條件成立時") }, { TEXT("Until"), TEXT("直到條件") } },
			[SetNode](const FString& Picked) { SetNode([&Picked](SkEd::Node& Target) { Target.Mode = SkEd::ToStd(Picked); }); }));
		if (N->Mode == "Count")
		{
			Row(TEXT("次數"), MakeTextField(FString::FromInt(N->Count), TEXT("1"), [SetNode](const FString& NewText)
			{
				const int32 Value = FCString::Atoi(*NewText);
				SetNode([Value](SkEd::Node& Target) { Target.Count = FMath::Max(1, Value); });
			}, 60.f));
		}
	}
	else if (N->Structure == "Branch" || N->Structure == "Choice")
	{
		Row(TEXT("支數"), SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("－"), [D, NodeId]() { if (const SkEd::Node* T = D->Graph.FindNode(NodeId)) { D->Report(SkEd::SetArms(D->Graph, NodeId, T->Arms - 1)); D->Commit(); } })]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[MakeLabel(FString::FromInt(N->Arms), 12)]
			+ SHorizontalBox::Slot().AutoWidth()[MakeButton(TEXT("＋"), [D, NodeId]() { if (const SkEd::Node* T = D->Graph.FindNode(NodeId)) { D->Report(SkEd::SetArms(D->Graph, NodeId, T->Arms + 1)); D->Commit(); } })]);
		if (N->Structure == "Branch")
		{
			Row(TEXT("分流方式"), MakeChoice(PanelText(N->BranchMode),
				{ { TEXT("Random"), TEXT("隨機") }, { TEXT("Sequential"), TEXT("依序") }, { TEXT("OddEven"), TEXT("單雙交替") } },
				[SetNode](const FString& Picked) { SetNode([&Picked](SkEd::Node& Target) { Target.BranchMode = SkEd::ToStd(Picked); }); }));
		}
	}
}

void SSkEdPanel::AddConditionSection(SVerticalBox& Box, int NodeId)
{
	const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	if (!N)
	{
		return;
	}
	const bool bCond = N->Structure == "If" || N->Structure == "Require" || (N->Structure == "Repeat" && N->Mode != "Count");
	if (!bCond)
	{
		return;
	}
	Box.AddSlot().AutoHeight()[MakeSectionTitle(TEXT("條件"))];
	SkEd::ExprPtr* Slot = &Doc->Graph.Contents[NodeId].Cond;
	Box.AddSlot().AutoHeight()[MakeExprEditor(Slot, N->Structure == "Repeat" && N->Mode == "ForEachNearby" ? 'n' : 'b', 0)];
}

void SSkEdPanel::AddActionsSection(SVerticalBox& Box, int NodeId)
{
	TSharedPtr<FSkEdDocument> D = Doc;
	const SkEd::Node* N = D->Graph.FindNode(NodeId);
	if (!N || N->Structure != "Execute")
	{
		return;
	}
	Box.AddSlot().AutoHeight()[MakeSectionTitle(TEXT("動作與修飾"))];
	SkEd::Content& Content = D->Graph.Contents[NodeId];
	for (size_t ActionIndex = 0; ActionIndex < Content.Actions.size(); ++ActionIndex)
	{
		SkEd::Act& A = Content.Actions[ActionIndex];
		const SkEd::CatalogAction* Def = D->Catalog.FindAction(A.Id);
		const int AI = static_cast<int>(ActionIndex);
		TSharedRef<SVerticalBox> Block = SNew(SVerticalBox);
		TSharedRef<SHorizontalBox> Header = SNew(SHorizontalBox);
		Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[MakeLabel(PanelText(Def ? Def->Name : A.Id), 12, ColGold)];
		if (Def && !Def->Options.empty())
		{
			TArray<TPair<FString, FString>> Options;
			for (const SkEd::CatalogOption& O : Def->Options)
			{
				Options.Emplace(PanelText(O.Value), PanelText(O.Name) + (Def->bFlow ? FString() : FString::Printf(TEXT("（%d 點）"), O.Ap)));
			}
			Header->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeChoice(PanelText(A.Option), Options, [D, NodeId, AI](const FString& Picked)
			{
				SkEd::Content& C = D->Graph.Contents[NodeId];
				if (AI < static_cast<int>(C.Actions.size())) { C.Actions[AI].Option = SkEd::ToStd(Picked); D->Commit(); }
			})];
		}
		Header->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("＋修飾"), [D, NodeId, AI]()
		{
			// 第一個可用修飾放進動作旁第一個空格；之後可在摘要看到，修飾種類用下方選單換
			const std::vector<std::string> ModIds = D->Catalog.ModIds();
			if (ModIds.empty()) { return; }
			SkEd::Content& C = D->Graph.Contents[NodeId];
			if (AI >= static_cast<int>(C.Actions.size())) { return; }
			for (int Gy = 0; Gy < 4; ++Gy)
			{
				for (int Gx = 0; Gx < 4; ++Gx)
				{
					if ((Gx || Gy) && SkEd::IsCellFree(C.Actions[AI], Gx, Gy))
					{
						D->Report(SkEd::PlaceModInCell(D->Graph, NodeId, AI, SkEd::MakeMod(ModIds.front(), D->Catalog), Gx, Gy));
						D->Commit();
						return;
					}
				}
			}
			D->Message = TEXT("這個動作旁邊的格子都滿了");
			D->Touch();
		}, !(Def && Def->bFlow))];
		Header->AddSlot().AutoWidth()[MakeButton(TEXT("✕"), [D, NodeId, AI]() { SkEd::RemoveActionAt(D->Graph, NodeId, AI); D->Commit(); })];
		Block->AddSlot().AutoHeight()[Header];

		// 修飾：種類、選項、點數、移除
		for (size_t ModIndex = 0; ModIndex < A.Mods.size(); ++ModIndex)
		{
			SkEd::Mod& M = A.Mods[ModIndex];
			const SkEd::CatalogMod* ModDef = D->Catalog.FindMod(M.Id);
			const int MI = static_cast<int>(ModIndex);
			TArray<TPair<FString, FString>> ModChoices;
			for (const std::string& Id : D->Catalog.ModIds())
			{
				const SkEd::CatalogMod* Other = D->Catalog.FindMod(Id);
				ModChoices.Emplace(PanelText(Id), PanelText(Other ? Other->Name : Id));
			}
			TSharedRef<SHorizontalBox> ModRow = SNew(SHorizontalBox);
			ModRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeChoice(PanelText(M.Id), ModChoices, [D, NodeId, AI, MI](const FString& Picked)
			{
				SkEd::Content& C = D->Graph.Contents[NodeId];
				if (AI < static_cast<int>(C.Actions.size()) && MI < static_cast<int>(C.Actions[AI].Mods.size()))
				{
					SkEd::Mod Fresh = SkEd::MakeMod(SkEd::ToStd(Picked), D->Catalog);
					SkEd::Mod& Old = C.Actions[AI].Mods[MI];
					Fresh.GridX = Old.GridX; Fresh.GridY = Old.GridY;
					Old = Fresh;
					D->Commit();
				}
			})];
			if (ModDef && !ModDef->Options.empty())
			{
				TArray<TPair<FString, FString>> Options;
				for (const SkEd::CatalogOption& O : ModDef->Options)
				{
					Options.Emplace(PanelText(O.Value), PanelText(O.Name));
				}
				ModRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeChoice(PanelText(M.Option), Options, [D, NodeId, AI, MI](const FString& Picked)
				{
					SkEd::Content& C = D->Graph.Contents[NodeId];
					if (AI < static_cast<int>(C.Actions.size()) && MI < static_cast<int>(C.Actions[AI].Mods.size())) { C.Actions[AI].Mods[MI].Option = SkEd::ToStd(Picked); D->Commit(); }
				})];
			}
			ModRow->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeTextField(FString::FromInt(M.Points), TEXT("點數"), [D, NodeId, AI, MI](const FString& NewText)
			{
				SkEd::Content& C = D->Graph.Contents[NodeId];
				if (AI < static_cast<int>(C.Actions.size()) && MI < static_cast<int>(C.Actions[AI].Mods.size())) { C.Actions[AI].Mods[MI].Points = FMath::Max(0, FCString::Atoi(*NewText)); D->Commit(); }
			}, 44.f)];
			ModRow->AddSlot().AutoWidth()[MakeButton(TEXT("✕"), [D, NodeId, AI, MI]() { SkEd::RemoveModAt(D->Graph, NodeId, AI, MI); D->Commit(); })];
			Block->AddSlot().AutoHeight().Padding(FMargin(16.f, 2.f, 0.f, 0.f))[ModRow];
		}

		// 這個動作自己的參數與運算式欄位
		auto AddParamField = [&](const TCHAR* Label)
		{
			Block->AddSlot().AutoHeight().Padding(FMargin(16.f, 2.f, 0.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[MakeLabel(Label, 11, ColDim)]
					+ SHorizontalBox::Slot().AutoWidth()[MakeTextField(PanelText(A.Param), Label, [D, NodeId, AI](const FString& NewText)
					{
						SkEd::Content& C = D->Graph.Contents[NodeId];
						if (AI < static_cast<int>(C.Actions.size())) { C.Actions[AI].Param = SkEd::ToStd(NewText); D->Commit(); }
					}, 130.f)]
				];
		};
		auto AddExprField = [&](const TCHAR* Label, SkEd::ExprPtr* ExprSlot, char Type)
		{
			Block->AddSlot().AutoHeight().Padding(FMargin(16.f, 2.f, 0.f, 0.f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0.f, 4.f, 4.f, 0.f)[MakeLabel(Label, 11, ColDim)]
					+ SHorizontalBox::Slot().FillWidth(1.f)[MakeExprEditor(ExprSlot, Type, 0)]
				];
		};
		if (A.Id == "act_teleport") AddExprField(TEXT("目的地"), &A.Dest, 'v');
		else if (A.Id == "flow_setvar") { AddParamField(TEXT("變數名稱")); AddExprField(TEXT("設成"), &A.Value, 'n'); }
		else if (A.Id == "flow_setprop") { AddExprField(TEXT("實體"), &A.Entity, 'e'); AddExprField(TEXT("設成"), &A.Value, 'n'); }
		else if (A.Id == "flow_wait") AddParamField(TEXT("秒數"));
		else if (A.Id == "flow_broadcast") AddParamField(TEXT("訊號名稱"));
		else if (A.Id == "flow_anchor" || A.Id == "flow_rewind") AddParamField(TEXT("半徑"));
		else if (A.Id == "flow_call") AddParamField(TEXT("定義名稱"));
		else if (A.Id == "flow_cast") AddParamField(TEXT("技能名稱"));

		Box.AddSlot().AutoHeight().Padding(0.f, 4.f)
			[
				SNew(SBorder).Padding(FMargin(6.f))
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.08f, 0.12f, 0.3f, 1.f))
					[Block]
			];
	}

	// 新增動作：從目錄選
	TArray<TPair<FString, FString>> AllActions;
	for (const std::string& Id : D->Catalog.ActionIds())
	{
		const SkEd::CatalogAction* Def = D->Catalog.FindAction(Id);
		AllActions.Emplace(PanelText(Id), PanelText(Def ? Def->Name : Id));
	}
	Box.AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SComboButton)
				.ContentPadding(FMargin(6.f, 2.f))
				.ButtonContent()[SNew(STextBlock).Text(PanelFText(TEXT("＋ 新增動作"))).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))]
				.OnGetMenuContent_Lambda([AllActions, D, NodeId]()
				{
					FMenuBuilder Menu(true, nullptr);
					for (const TPair<FString, FString>& O : AllActions)
					{
						const FString Key = O.Key;
						Menu.AddMenuEntry(PanelFText(O.Value), FText::GetEmpty(), FSlateIcon(),
							FUIAction(FExecuteAction::CreateLambda([D, NodeId, Key]()
							{
								D->Report(SkEd::InsertAction(D->Graph, NodeId, SkEd::MakeAction(SkEd::ToStd(Key), D->Catalog), -1, D->Catalog));
								D->Commit();
							})));
					}
					return Menu.MakeWidget();
				})
		];
}

void SSkEdPanel::AddGlobalModsSection(SVerticalBox& Box, int NodeId)
{
	TSharedPtr<FSkEdDocument> D = Doc;
	Box.AddSlot().AutoHeight()[MakeSectionTitle(TEXT("全域修飾（整個技能）"))];
	SkEd::Content& Content = D->Graph.Contents[NodeId];
	for (size_t ModIndex = 0; ModIndex < Content.Mods.size(); ++ModIndex)
	{
		const SkEd::Mod& M = Content.Mods[ModIndex];
		const SkEd::CatalogMod* Def = D->Catalog.FindMod(M.Id);
		const int MI = static_cast<int>(ModIndex);
		Box.AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[MakeLabel(PanelText(Def ? Def->Name : M.Id) + (M.Option.empty() ? FString() : TEXT("・") + PanelText(M.Option)) + FString::Printf(TEXT("（%d 點）"), M.Points), 12)]
				+ SHorizontalBox::Slot().AutoWidth()[MakeButton(TEXT("✕"), [D, NodeId, MI]() { SkEd::RemoveModAt(D->Graph, NodeId, -1, MI); D->Commit(); })]
			];
	}
	TArray<TPair<FString, FString>> AllMods;
	for (const std::string& Id : D->Catalog.ModIds())
	{
		const SkEd::CatalogMod* Def = D->Catalog.FindMod(Id);
		AllMods.Emplace(PanelText(Id), PanelText(Def ? Def->Name : Id));
	}
	Box.AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SComboButton)
				.ContentPadding(FMargin(6.f, 2.f))
				.ButtonContent()[SNew(STextBlock).Text(PanelFText(TEXT("＋ 新增全域修飾"))).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))]
				.OnGetMenuContent_Lambda([AllMods, D, NodeId]()
				{
					FMenuBuilder Menu(true, nullptr);
					for (const TPair<FString, FString>& O : AllMods)
					{
						const FString Key = O.Key;
						Menu.AddMenuEntry(PanelFText(O.Value), FText::GetEmpty(), FSlateIcon(),
							FUIAction(FExecuteAction::CreateLambda([D, NodeId, Key]()
							{
								D->Report(SkEd::InsertMod(D->Graph, NodeId, SkEd::MakeMod(SkEd::ToStd(Key), D->Catalog), -1, D->Catalog));
								D->Commit();
							})));
					}
					return Menu.MakeWidget();
				})
		];
}

void SSkEdPanel::RebuildInspector()
{
	if (!Inspector.IsValid() || !Doc.IsValid())
	{
		return;
	}
	Inspector->ClearChildren();
	AddNodeSection(*Inspector);
	AddStatusSection(*Inspector);
}

EActiveTimerReturnType SSkEdPanel::RebuildInspectorTimer(double, float)
{
	bInspectorTimerPending = false;
	RebuildInspector();
	return EActiveTimerReturnType::Stop;
}

void SSkEdPanel::MarkInspectorDirty()
{
	// 不在按鈕處理函式裡直接重建（會把正在處理的按鈕銷毀），延到下一個畫面更新
	if (!bInspectorTimerPending)
	{
		bInspectorTimerPending = true;
		RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SSkEdPanel::RebuildInspectorTimer));
	}
}

// ── 頂列與左側 ────────────────────────────────────────────────────

TSharedRef<SWidget> SSkEdPanel::BuildTopBar()
{
	TSharedPtr<FSkEdDocument> D = Doc;
	auto FormButton = [this, D](const TCHAR* Label, const char* Form)
	{
		return MakeButton(Label, [D, Form]() { D->Graph.Form = Form; D->Commit(); }, true, D->Graph.Form == Form);
	};
	FSimpleDelegate Close = OnCloseDelegate;
	return SNew(SBorder).Padding(FMargin(8.f, 6.f))
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.05f, 0.08f, 0.2f, 1.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)[MakeButton(TEXT("關閉"), [Close]() { Close.ExecuteIfBound(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("復原"), [D]() { D->Undo(); }, TAttribute<bool>::CreateLambda([D]() { return D->History.CanUndo(); }))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)[MakeButton(TEXT("重做"), [D]() { D->Redo(); }, TAttribute<bool>::CreateLambda([D]() { return D->History.CanRedo(); }))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[MakeLabel(TEXT("形態"), 12, ColDim)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[FormButton(TEXT("瞬發"), "Instant")]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[FormButton(TEXT("宣告"), "Declare")]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)[FormButton(TEXT("被動"), "Passive")]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNullWidget::NullWidget
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
					.ColorAndOpacity(FSlateColor(ColGold))
					.Text_Lambda([D]()
					{
						return PanelFText(FString::Printf(TEXT("能力點 %d　需要等級 %d"), SkEd::TotalAp(D->Graph, D->Catalog), SkEd::MaxRequiredLevel(D->Graph, D->Catalog)));
					})
			]
		];
}

TSharedRef<SWidget> SSkEdPanel::BuildPalette()
{
	TSharedPtr<SSkEdCanvas> C = Canvas;
	TSharedPtr<FSkEdDocument> D = Doc;
	struct FEntry { const TCHAR* Label; const char* Kind; const char* Structure; };
	static const FEntry Entries[] = {
		{ TEXT("能量"), "Energy", "" }, { TEXT("定義"), "Define", "" },
		{ TEXT("如果"), "Structure", "If" }, { TEXT("重複"), "Structure", "Repeat" }, { TEXT("分流"), "Structure", "Branch" },
		{ TEXT("執行"), "Structure", "Execute" }, { TEXT("選擇"), "Structure", "Choice" }, { TEXT("使用條件"), "Structure", "Require" },
	};
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[MakeSectionTitle(TEXT("新增圖騰"))];
	for (const FEntry& E : Entries)
	{
		const std::string Kind = E.Kind;
		const std::string Structure = E.Structure;
		Box->AddSlot().AutoHeight().Padding(0.f, 2.f)[MakeButton(E.Label, [C, Kind, Structure]() { C->AddNodeAtCenter(Kind, Structure); })];
	}
	Box->AddSlot().AutoHeight()[MakeSectionTitle(TEXT("畫面"))];
	Box->AddSlot().AutoHeight().Padding(0.f, 2.f)[MakeButton(TEXT("整理排版"), [D]() { D->Relayout(); D->Commit(); })];
	Box->AddSlot().AutoHeight().Padding(0.f, 2.f)[MakeButton(TEXT("重置視角"), [C]() { C->ResetView(); })];
	Box->AddSlot().AutoHeight().Padding(0.f, 8.f)[MakeLabel(TEXT("拖空白處平移、滾輪縮放；拖節點靠近別的節點會自動連上。"), 11, ColDim)];
	return SNew(SScrollBox) + SScrollBox::Slot()[Box];
}

void SSkEdPanel::Construct(const FArguments& InArgs)
{
	OnCloseDelegate = InArgs._OnClose;
	Doc = MakeShared<FSkEdDocument>();
	Canvas = SNew(SSkEdCanvas).Document(Doc);
	Inspector = SNew(SVerticalBox);
	Doc->OnChanged.AddSP(this, &SSkEdPanel::MarkInspectorDirty);

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[BuildTopBar()]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(SkEd::Style::LeftPanelWidth * 0.5f)
				[
					SNew(SBorder).Padding(FMargin(8.f))
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.06f, 0.09f, 0.22f, 1.f))
						[BuildPalette()]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)[Canvas.ToSharedRef()]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(SkEd::Style::RightPanelWidth + 40.f)
				[
					SNew(SBorder).Padding(FMargin(10.f))
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.06f, 0.09f, 0.22f, 1.f))
						[
							SNew(SScrollBox) + SScrollBox::Slot()[Inspector.ToSharedRef()]
						]
				]
			]
		]
	];
	RebuildInspector();
}
