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
#include "InputCoreTypes.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/SOverlay.h"
#include "Misc/DateTime.h"

#include "SkEdHostApi.h"
#include "UI/SSkEdCanvas.h"
#include "UI/SkEdDocument.h"
#include "UI/SkEdDragDrop.h"

namespace
{
	FString PanelText(const std::string& S) { return SkEd::ToFString(S); }
	FText PanelFText(const FString& S) { return FText::FromString(S); }
	const FLinearColor ColGold(0.85f, 0.72f, 0.41f, 1.f);
	const FLinearColor ColWarn(1.f, 0.78f, 0.35f, 1.f);
	const FLinearColor ColError(1.f, 0.45f, 0.45f, 1.f);
	const FLinearColor ColDim(0.7f, 0.76f, 0.9f, 1.f);

	// 一個動作／修飾需要的玩家等級：有選項的取最低的選項等級，沒有選項取本身等級（修飾本身沒有等級欄位，視為 1）
	int ActionNeedLevel(const SkEd::CatalogAction* Def)
	{
		if (!Def) return 1;
		if (Def->Options.empty()) return Def->Level;
		int Lowest = Def->Options.front().Level;
		for (const SkEd::CatalogOption& O : Def->Options) Lowest = std::min(Lowest, O.Level);
		return Lowest;
	}
	int ModNeedLevel(const SkEd::CatalogMod* Def)
	{
		if (!Def || Def->Options.empty()) return 1;
		int Lowest = Def->Options.front().Level;
		for (const SkEd::CatalogOption& O : Def->Options) Lowest = std::min(Lowest, O.Level);
		return Lowest;
	}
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

TSharedRef<SWidget> SSkEdPanel::MakeChoice(const FString& Current, const TArray<TPair<FString, FString>>& Options, TFunction<void(const FString&)> OnPick, const TSet<FString>& DisabledKeys)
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
		.OnGetMenuContent_Lambda([Options, OnPick, DisabledKeys]()
		{
			FMenuBuilder Menu(true, nullptr);
			for (const TPair<FString, FString>& O : Options)
			{
				const FString Key = O.Key;
				const bool bDisabled = DisabledKeys.Contains(Key);
				Menu.AddMenuEntry(PanelFText(O.Value), FText::GetEmpty(), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([OnPick, Key]() { OnPick(Key); }),
						FCanExecuteAction::CreateLambda([bDisabled]() { return !bDisabled; })));
			}
			return Menu.MakeWidget();
		});
}

TSharedRef<SWidget> SSkEdPanel::MakeMenuButton(const FString& Title, const TArray<TPair<FString, FString>>& Options, TFunction<void(const FString&)> OnPick, const TSet<FString>& DisabledKeys)
{
	return SNew(SComboButton)
		.ContentPadding(FMargin(6.f, 2.f))
		.ButtonContent()
		[
			SNew(STextBlock).Text(PanelFText(Title)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
		]
		.OnGetMenuContent_Lambda([Options, OnPick, DisabledKeys]()
		{
			FMenuBuilder Menu(true, nullptr);
			for (const TPair<FString, FString>& O : Options)
			{
				const FString Key = O.Key;
				const bool bDisabled = DisabledKeys.Contains(Key);
				Menu.AddMenuEntry(PanelFText(O.Value), FText::GetEmpty(), FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([OnPick, Key]() { OnPick(Key); }),
						FCanExecuteAction::CreateLambda([bDisabled]() { return !bDisabled; })));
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
	// MP 消耗：基礎 MP（可改）與各 MP 類型的分攤
	{
		TSharedPtr<FSkEdDocument> D = Doc;
		Box.AddSlot().AutoHeight()[MakeSectionTitle(TEXT("MP 消耗"))];
		Box.AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[MakeLabel(TEXT("基礎 MP"), 12, ColDim)]
				+ SHorizontalBox::Slot().AutoWidth()[MakeTextField(FString::FromInt(D->Graph.BaseMp), TEXT("0～9999"), [D](const FString& NewText)
				{
					D->Graph.BaseMp = FMath::Clamp(FCString::Atoi(*NewText), 0, 9999);
					D->Commit();
				}, 70.f)]
			];
		const std::vector<SkEd::MpEntry> Mp = SkEd::MpList(D->Graph, D->Catalog);
		if (Mp.empty())
		{
			Box.AddSlot().AutoHeight()[MakeLabel(TEXT("還沒有指定 MP 類型"), 11, ColDim)];
		}
		for (const SkEd::MpEntry& E : Mp)
		{
			Box.AddSlot().AutoHeight().Padding(0.f, 1.f)[MakeLabel(FString::Printf(TEXT("%s　%s"), *PanelText(E.Name), *FString::SanitizeFloat(E.Value)), 11, ColDim)];
		}
		const TCHAR* FormNote = D->Graph.Form == "Passive" ? TEXT("被動：MP ×1.5") : D->Graph.Form == "Declare" ? TEXT("宣告：MP ×1.0") : TEXT("瞬發：MP ×0.8");
		Box.AddSlot().AutoHeight()[MakeLabel(FormNote, 11, ColDim)];
	}
	const std::vector<SkEd::Issue> Issues = SkEd::ValidateGraph(Doc->Graph, Doc->Catalog, Doc->ManaTypeLimit);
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
		if (N->Structure == "Execute")
		{
			AddLeadingModsSection(Box, Id);
		}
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
			},
			bPassive ? TSet<FString>() : TSet<FString>{ TEXT("RisingEdge"), TEXT("FallingEdge"), TEXT("FirstTrue") }));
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
		if (Def && !Def->bFlow)
		{
			Header->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)[MakeLabel(FString::Printf(TEXT("%dpt"), SkEd::ActionAp(A, D->Catalog)), 11, ColDim)];
		}
		if (Def && !Def->Options.empty())
		{
			TArray<TPair<FString, FString>> Options;
			TSet<FString> Locked;
			for (const SkEd::CatalogOption& O : Def->Options)
			{
				FString Label = PanelText(O.Name) + (Def->bFlow ? FString() : FString::Printf(TEXT("（%d 點）"), O.Ap));
				if (D->IsLocked(O.Level))
				{
					Label += FString::Printf(TEXT("　需要 LV %d"), O.Level);
					Locked.Add(PanelText(O.Value));
				}
				Options.Emplace(PanelText(O.Value), Label);
			}
			Header->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeChoice(PanelText(A.Option), Options, [D, NodeId, AI](const FString& Picked)
			{
				SkEd::Content& C = D->Graph.Contents[NodeId];
				if (AI < static_cast<int>(C.Actions.size())) { C.Actions[AI].Option = SkEd::ToStd(Picked); D->Commit(); }
			}, Locked)];
		}
		Header->AddSlot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("＋修飾"), [D, NodeId, AI]()
		{
			// 第一個可用修飾放進動作旁第一個空格；之後可在摘要看到，修飾種類用下方選單換
			std::vector<std::string> ModIds;
			for (const std::string& Id : D->Catalog.ModIds())
			{
				if (!D->IsLocked(ModNeedLevel(D->Catalog.FindMod(Id)))) { ModIds.push_back(Id); }
			}
			if (ModIds.empty()) { D->Message = TEXT("沒有可用的修飾（等級不足）"); D->Touch(); return; }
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
			TSet<FString> LockedModChoices;
			for (const std::string& Id : D->Catalog.ModIds())
			{
				const SkEd::CatalogMod* Other = D->Catalog.FindMod(Id);
				FString Label = PanelText(Other ? Other->Name : Id);
				if (D->IsLocked(ModNeedLevel(Other)))
				{
					Label += FString::Printf(TEXT("　需要 LV %d"), ModNeedLevel(Other));
					LockedModChoices.Add(PanelText(Id));
				}
				ModChoices.Emplace(PanelText(Id), Label);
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
			}, LockedModChoices)];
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
		else if (A.Id == "flow_call")
		{
			TArray<TPair<FString, FString>> Names;
			for (const std::string& Name : SkEd::DefineNames(D->Graph))
			{
				Names.Emplace(PanelText(Name), PanelText(Name));
			}
			TSharedRef<SWidget> Picker = MakeLabel(TEXT("尚無定義圖騰（先在畫布新增並命名）"), 11, ColDim);
			if (Names.Num() > 0)
			{
				Picker = SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[MakeLabel(TEXT("定義名稱"), 11, ColDim)]
					+ SHorizontalBox::Slot().AutoWidth()[MakeChoice(PanelText(A.Param), Names, [D, NodeId, AI](const FString& Picked)
					{
						SkEd::Content& C = D->Graph.Contents[NodeId];
						if (AI < static_cast<int>(C.Actions.size())) { C.Actions[AI].Param = SkEd::ToStd(Picked); D->Commit(); }
					})];
			}
			Block->AddSlot().AutoHeight().Padding(FMargin(16.f, 2.f, 0.f, 0.f))[Picker];
		}
		else if (A.Id == "flow_cast") AddParamField(TEXT("技能名稱"));

		Box.AddSlot().AutoHeight().Padding(0.f, 4.f)
			[
				SNew(SBorder).Padding(FMargin(6.f))
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.08f, 0.12f, 0.3f, 1.f))
					[Block]
			];
	}

	// 新增動作：從目錄選（等級不足的灰掉並標示）
	TArray<TPair<FString, FString>> AllActions;
	TSet<FString> LockedActions;
	for (const std::string& Id : D->Catalog.ActionIds())
	{
		const SkEd::CatalogAction* Def = D->Catalog.FindAction(Id);
		const int Need = ActionNeedLevel(Def);
		FString Label = PanelText(Def ? Def->Name : Id);
		if (D->IsLocked(Need))
		{
			Label += FString::Printf(TEXT("　需要 LV %d"), Need);
			LockedActions.Add(PanelText(Id));
		}
		AllActions.Emplace(PanelText(Id), Label);
	}
	Box.AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			MakeMenuButton(TEXT("＋ 新增動作"), AllActions, [D, NodeId](const FString& Key)
			{
				D->Report(SkEd::InsertAction(D->Graph, NodeId, SkEd::MakeAction(SkEd::ToStd(Key), D->Catalog), -1, D->Catalog));
				D->Commit();
			}, LockedActions)
		];
}

void SSkEdPanel::AddLeadingModsSection(SVerticalBox& Box, int NodeId)
{
	// 執行節點最前面的修飾（放在所有動作之前）：沒有作用對象，不生效、不計點、不計判定（D6），所以灰顯
	TSharedPtr<FSkEdDocument> D = Doc;
	SkEd::Content& Content = D->Graph.Contents[NodeId];
	Box.AddSlot().AutoHeight()[MakeSectionTitle(TEXT("最前面的修飾（沒有作用對象，不生效、不計點）"))];
	for (size_t ModIndex = 0; ModIndex < Content.Mods.size(); ++ModIndex)
	{
		const SkEd::Mod& M = Content.Mods[ModIndex];
		const SkEd::CatalogMod* Def = D->Catalog.FindMod(M.Id);
		const int MI = static_cast<int>(ModIndex);
		Box.AddSlot().AutoHeight().Padding(0.f, 2.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[MakeLabel(PanelText(Def ? Def->Name : M.Id) + (M.Option.empty() ? FString() : TEXT("・") + PanelText(M.Option)), 12, FLinearColor(0.5f, 0.5f, 0.55f, 1.f))]
				+ SHorizontalBox::Slot().AutoWidth()[MakeButton(TEXT("✕"), [D, NodeId, MI]() { SkEd::RemoveModAt(D->Graph, NodeId, -1, MI); D->Commit(); })]
			];
	}
	TArray<TPair<FString, FString>> AllMods;
	TSet<FString> LockedMods;
	for (const std::string& Id : D->Catalog.ModIds())
	{
		const SkEd::CatalogMod* Def = D->Catalog.FindMod(Id);
		const int Need = ModNeedLevel(Def);
		FString Label = PanelText(Def ? Def->Name : Id);
		if (D->IsLocked(Need))
		{
			Label += FString::Printf(TEXT("　需要 LV %d"), Need);
			LockedMods.Add(PanelText(Id));
		}
		AllMods.Emplace(PanelText(Id), Label);
	}
	Box.AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			MakeMenuButton(TEXT("＋ 加在最前面"), AllMods, [D, NodeId](const FString& Key)
			{
				// 放在最前面：攤平位置 0
				D->Report(SkEd::InsertMod(D->Graph, NodeId, SkEd::MakeMod(SkEd::ToStd(Key), D->Catalog), 0, D->Catalog));
				D->Commit();
			}, LockedMods)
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
	TSet<FString> LockedMods;
	for (const std::string& Id : D->Catalog.ModIds())
	{
		const SkEd::CatalogMod* Def = D->Catalog.FindMod(Id);
		const int Need = ModNeedLevel(Def);
		FString Label = PanelText(Def ? Def->Name : Id);
		if (D->IsLocked(Need))
		{
			Label += FString::Printf(TEXT("　需要 LV %d"), Need);
			LockedMods.Add(PanelText(Id));
		}
		AllMods.Emplace(PanelText(Id), Label);
	}
	Box.AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			MakeMenuButton(TEXT("＋ 新增全域修飾"), AllMods, [D, NodeId](const FString& Key)
			{
				D->Report(SkEd::InsertMod(D->Graph, NodeId, SkEd::MakeMod(SkEd::ToStd(Key), D->Catalog), -1, D->Catalog));
				D->Commit();
			}, LockedMods)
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



// ── 對話框、彈出訊息、計時器 ──────────────────────────────────────

void SSkEdPanel::ShowDialogWidget(const FString& Title, TSharedRef<SWidget> Body, const TArray<FDialogButton>& Buttons)
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	for (const FDialogButton& B : Buttons)
	{
		TFunction<void()> Callback = B.Value;
		Row->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				MakeButton(B.Key, [this, Callback]()
				{
					CloseDialog();
					if (Callback)
					{
						Callback();
					}
				})
			];
	}
	// 內容先放著，由計時器換上去（不在按鈕處理函式裡直接換掉正在處理的按鈕）
	PendingModal = SNew(SBox).WidthOverride(440.f)
		[
			SNew(SBorder).Padding(FMargin(16.f))
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.07f, 0.1f, 0.26f, 1.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
					[
						SNew(STextBlock).Text(PanelFText(Title)).Font(FCoreStyle::GetDefaultFontStyle("Bold", 15)).ColorAndOpacity(FSlateColor(ColGold))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)[Body]
					+ SVerticalBox::Slot().AutoHeight()[Row]
				]
		];
	bModalOpen = true;
}

void SSkEdPanel::ShowDialog(const FString& Title, const TArray<FString>& Lines, const TArray<FDialogButton>& Buttons)
{
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox);
	for (const FString& Line : Lines)
	{
		Body->AddSlot().AutoHeight().Padding(0.f, 1.f)[MakeLabel(Line, 12)];
	}
	ShowDialogWidget(Title, Body, Buttons);
}

void SSkEdPanel::CloseDialog()
{
	bModalOpen = false;
	bModalClearPending = true;
	PendingModal.Reset();
}

void SSkEdPanel::DeferClose()
{
	// 面板被關掉時整個 Slate 樹會被釋放，所以不在按鈕處理函式裡直接關，延到下一個畫面更新
	FSimpleDelegate Close = OnCloseDelegate;
	RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateLambda([Close](double, float)
	{
		Close.ExecuteIfBound();
		return EActiveTimerReturnType::Stop;
	}));
}

void SSkEdPanel::RequestClose()
{
	if (!Doc->bDirty)
	{
		DeferClose();
		return;
	}
	ShowDialog(TEXT("離開編輯器"), { TEXT("有未儲存的變更。") },
		{
			FDialogButton(TEXT("儲存並離開"), [this]() { DoSave([this]() { DeferClose(); }); }),
			FDialogButton(TEXT("捨棄變更"), [this]() { DeferClose(); }),
			FDialogButton(TEXT("取消"), nullptr),
		});
}

void SSkEdPanel::DoSave(TFunction<void()> OnSuccess)
{
	const TArray<FString> Errors = Doc->TrySave();
	if (Errors.Num() == 0)
	{
		if (OnSuccess)
		{
			OnSuccess();
		}
		return;
	}
	TArray<FString> Lines;
	for (const FString& E : Errors)
	{
		Lines.Add(FString(TEXT("• ")) + E);
	}
	ShowDialog(TEXT("⚠ 儲存失敗"), Lines, { FDialogButton(TEXT("關閉"), nullptr) });
}

void SSkEdPanel::ShowNameDice()
{
	const uint32 Seed = static_cast<uint32>(FDateTime::UtcNow().GetTicks() & 0xFFFFFFFF) + static_cast<uint32>(DiceSeed++);
	const std::vector<std::string> Names = SkEd::SuggestNames(Seed, 5);
	TArray<FDialogButton> Buttons;
	for (const std::string& Name : Names)
	{
		const FString Picked = PanelText(Name);
		Buttons.Add(FDialogButton(Picked, [this, Picked]()
		{
			Doc->SkillName = Picked;
			Doc->bDirty = true;
			Doc->Touch();
		}));
	}
	Buttons.Add(FDialogButton(TEXT("再抽一次"), [this]() { ShowNameDice(); }));
	Buttons.Add(FDialogButton(TEXT("取消"), nullptr));
	ShowDialog(TEXT("隨機名字"), { TEXT("點一個名字採用，也可以再抽一次，或自己填寫。") }, Buttons);
}

void SSkEdPanel::ShowSettings()
{
	TSharedPtr<FSkEdDocument> D = Doc;
	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(SCheckBox)
				.IsChecked_Lambda([D]() { return D->bShowGrid ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([D](ECheckBoxState State) { D->bShowGrid = State == ECheckBoxState::Checked; D->Touch(); })
				[
					SNew(STextBlock).Text(PanelFText(TEXT("顯示格線"))).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
				]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)[MakeLabel(FString::Printf(TEXT("玩家等級：%d（由遊戲提供，這裡不能改）"), D->PlayerLevel), 12, ColDim)]
		+ SVerticalBox::Slot().AutoHeight()[MakeLabel(FString::Printf(TEXT("整個技能的 MP 種類上限：%d"), D->ManaTypeLimit), 12, ColDim)];
	ShowDialogWidget(TEXT("編輯器設定"), Body, { FDialogButton(TEXT("關閉"), nullptr) });
}

void SSkEdPanel::RebuildToasts()
{
	if (!ToastBox.IsValid())
	{
		return;
	}
	int32 Signature = Doc->Toasts.Num();
	for (const FSkEdToast& T : Doc->Toasts)
	{
		Signature = HashCombine(Signature, GetTypeHash(T.Text));
	}
	if (Signature == ToastSignature)
	{
		return;
	}
	ToastSignature = Signature;
	ToastBox->ClearChildren();
	for (const FSkEdToast& T : Doc->Toasts)
	{
		ToastBox->AddSlot().AutoHeight().Padding(0.f, 3.f)
			[
				SNew(SBorder).Padding(FMargin(14.f, 6.f))
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(T.bError ? FLinearColor(0.35f, 0.08f, 0.08f, 0.95f) : FLinearColor(0.06f, 0.08f, 0.2f, 0.95f))
					[
						SNew(STextBlock).Text(PanelFText(T.Text)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
							.ColorAndOpacity(FSlateColor(T.bError ? FLinearColor(1.f, 0.7f, 0.7f, 1.f) : ColGold))
					]
			];
	}
}

EActiveTimerReturnType SSkEdPanel::PanelTimer(double, float)
{
	const double Now = FSkEdDocument::Now();
	Doc->Toasts.RemoveAll([Now](const FSkEdToast& T) { return T.Expire <= Now; });
	RebuildToasts();
	if (PendingModal.IsValid() && ModalHolder.IsValid())
	{
		ModalHolder->SetContent(PendingModal.ToSharedRef());
		PendingModal.Reset();
		bModalClearPending = false;
	}
	else if (bModalClearPending && !bModalOpen && ModalHolder.IsValid())
	{
		ModalHolder->SetContent(SNullWidget::NullWidget);
		bModalClearPending = false;
	}
	if (bPaletteDirty && PaletteHolder.IsValid())
	{
		bPaletteDirty = false;
		PaletteHolder->SetContent(BuildPaletteContent());
	}
	return EActiveTimerReturnType::Continue;
}

void SSkEdPanel::MarkPaletteDirty()
{
	bPaletteDirty = true;
}

// ── 左側清單 ──────────────────────────────────────────────────────

void SSkEdPanel::ClickAddEngraving(bool bAction, const std::string& Id)
{
	SkEd::Node* N = Doc->Selected();
	if (!N)
	{
		Doc->PushToast(TEXT("請先點選要放進去的節點"));
		return;
	}
	const SkEd::OpResult Result = bAction
		? SkEd::InsertAction(Doc->Graph, N->Id, SkEd::MakeAction(Id, Doc->Catalog), -1, Doc->Catalog)
		: SkEd::InsertMod(Doc->Graph, N->Id, SkEd::MakeMod(Id, Doc->Catalog), -1, Doc->Catalog);
	if (Doc->Report(Result))
	{
		Doc->Commit();
	}
	else
	{
		Doc->Touch();
	}
}

TSharedRef<SWidget> SSkEdPanel::BuildPaletteContent()
{
	TSharedPtr<FSkEdDocument> D = Doc;
	TSharedPtr<SSkEdCanvas> C = Canvas;
	auto Tint = [](uint32 Rgb) { return FLinearColor::FromSRGBColor(FColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF, 255)); };
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

	Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("圖騰"), [this]() { PaletteTab = 0; MarkPaletteDirty(); }, true, PaletteTab == 0)]
			+ SHorizontalBox::Slot().AutoWidth()[MakeButton(TEXT("刻印"), [this]() { PaletteTab = 1; MarkPaletteDirty(); }, true, PaletteTab == 1)]
		];

	if (PaletteTab == 0)
	{
		struct FEntry { const TCHAR* Label; const char* Kind; const char* Structure; uint32 Rgb; };
		static const FEntry Entries[] = {
			{ TEXT("能量"), "Energy", "", 0xFFD84A }, { TEXT("定義"), "Define", "", 0xB48CFF },
			{ TEXT("如果"), "Structure", "If", 0x66D9FF }, { TEXT("重複"), "Structure", "Repeat", 0xC9FF7A }, { TEXT("分流"), "Structure", "Branch", 0xFF9A3C },
			{ TEXT("執行"), "Structure", "Execute", 0xFF7AB8 }, { TEXT("選擇"), "Structure", "Choice", 0x5FCF8F }, { TEXT("使用條件"), "Structure", "Require", 0x8DB0FF },
		};
		for (const FEntry& E : Entries)
		{
			const std::string Kind = E.Kind;
			const std::string Structure = E.Structure;
			const FString Label = E.Label;
			Box->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SSkEdPaletteItem)
						.Label(Label)
						.Tip(Label + TEXT("：點一下新增在畫面中央，或拖到畫布上"))
						.Tint(Tint(E.Rgb))
						.OnClick(SSkEdPaletteItem::FOnClick::CreateLambda([C, Kind, Structure]() { C->AddNodeNearCenter(Kind, Structure); }))
						.MakeDragOp(SSkEdPaletteItem::FMakeDragOp::CreateLambda([Kind, Structure, Label]() -> TSharedPtr<FSkEdDragOp>
						{
							return FSkEdDragOp::New(FSkEdDragOp::EType::Totem, Kind, Structure, 0, Label);
						}))
				];
		}
		return Box;
	}

	// 刻印：行動／流程／修飾
	Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("行動"), [this]() { EngraveSub = 0; MarkPaletteDirty(); }, true, EngraveSub == 0)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("流程"), [this]() { EngraveSub = 1; MarkPaletteDirty(); }, true, EngraveSub == 1)]
			+ SHorizontalBox::Slot().AutoWidth()[MakeButton(TEXT("修飾"), [this]() { EngraveSub = 2; MarkPaletteDirty(); }, true, EngraveSub == 2)]
		];
	Box->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)[MakeLabel(TEXT("點一下加到選取的節點；拖到節點上放進去，拖到空白處會變成懸空刻印。"), 11, ColDim)];

	if (EngraveSub <= 1)
	{
		for (const std::string& Id : D->Catalog.ActionIds())
		{
			const SkEd::CatalogAction* Def = D->Catalog.FindAction(Id);
			if (!Def || Def->bFlow != (EngraveSub == 1))
			{
				continue;
			}
			const int Need = ActionNeedLevel(Def);
			const bool bLocked = D->IsLocked(Need);
			FString Tip = PanelText(Def->Name);
			if (!Def->bFlow)
			{
				Tip += Def->Options.empty() ? FString::Printf(TEXT("\n能力點 %d"), Def->Ap) : FString(TEXT("\n（選項不同能力點不同）"));
			}
			Tip += FString::Printf(TEXT("\n需要等級 %d"), Need);
			if (bLocked)
			{
				Tip += TEXT("\n玩家等級不足");
			}
			const FString Label = PanelText(Def->Name) + (bLocked ? FString::Printf(TEXT("　LV %d"), Need) : FString());
			const std::string ItemId = Id;
			Box->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SSkEdPaletteItem)
						.Label(Label)
						.Tip(Tip)
						.Tint(Tint(Def->bFlow ? 0x2A9A8C : 0xE58A30))
						.bLocked(bLocked)
						.OnClick(SSkEdPaletteItem::FOnClick::CreateLambda([this, ItemId]() { ClickAddEngraving(true, ItemId); }))
						.MakeDragOp(SSkEdPaletteItem::FMakeDragOp::CreateLambda([ItemId, Label]() -> TSharedPtr<FSkEdDragOp>
						{
							return FSkEdDragOp::New(FSkEdDragOp::EType::Action, "", ItemId, 0, Label);
						}))
				];
		}
	}
	else
	{
		for (const std::string& Id : D->Catalog.ModIds())
		{
			const SkEd::CatalogMod* Def = D->Catalog.FindMod(Id);
			if (!Def)
			{
				continue;
			}
			const int Need = ModNeedLevel(Def);
			const bool bLocked = D->IsLocked(Need);
			FString Tip = PanelText(Def->Name) + FString::Printf(TEXT("\n能力點 %d"), Def->Ap) + FString::Printf(TEXT("\n需要等級 %d"), Need);
			if (bLocked)
			{
				Tip += TEXT("\n玩家等級不足");
			}
			const FString Label = PanelText(Def->Name) + (bLocked ? FString::Printf(TEXT("　LV %d"), Need) : FString());
			const std::string ItemId = Id;
			Box->AddSlot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SSkEdPaletteItem)
						.Label(Label)
						.Tip(Tip)
						.Tint(Tint(SkEd::Style::ModColor(Id)))
						.bLocked(bLocked)
						.OnClick(SSkEdPaletteItem::FOnClick::CreateLambda([this, ItemId]() { ClickAddEngraving(false, ItemId); }))
						.MakeDragOp(SSkEdPaletteItem::FMakeDragOp::CreateLambda([ItemId, Label]() -> TSharedPtr<FSkEdDragOp>
						{
							return FSkEdDragOp::New(FSkEdDragOp::EType::Mod, "", ItemId, 0, Label);
						}))
				];
		}
	}
	return Box;
}

TSharedRef<SWidget> SSkEdPanel::BuildLeftPanel()
{
	PaletteHolder = SNew(SBox)[BuildPaletteContent()];
	return SNew(SBox)
		.WidthOverride_Lambda([this]() { return bLeftCollapsed ? 40.f : 210.f; })
		[
			SNew(SBorder).Padding(FMargin(8.f))
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.06f, 0.09f, 0.22f, 1.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
					[
						MakeButton(TEXT("收合／展開"), [this]() { bLeftCollapsed = !bLeftCollapsed; })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
					[
						SNew(SBox).Visibility_Lambda([this]() { return bLeftCollapsed ? EVisibility::Collapsed : EVisibility::Visible; })
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("重置視角"), [this]() { Canvas->ResetView(); })]
							+ SHorizontalBox::Slot().AutoWidth()[MakeButton(TEXT("整理排版"), [this]() { Doc->Relayout(); Doc->Commit(); })]
						]
					]
					+ SVerticalBox::Slot().FillHeight(1.f)
					[
						SNew(SBox)
							.Visibility_Lambda([this]() { return bLeftCollapsed ? EVisibility::Collapsed : EVisibility::Visible; })
							[
								SNew(SScrollBox) + SScrollBox::Slot()[PaletteHolder.ToSharedRef()]
							]
					]
				]
		];
}

// ── 頂列 ──────────────────────────────────────────────────────────

TSharedRef<SWidget> SSkEdPanel::BuildTopBar()
{
	TSharedPtr<FSkEdDocument> D = Doc;
	static const TCHAR* FormLabels[] = { TEXT("瞬發（MP ×0.8）"), TEXT("宣告（MP ×1.0）"), TEXT("被動（MP ×1.5）") };
	static const char* FormKeys[] = { "Instant", "Declare", "Passive" };
	return SNew(SBorder).Padding(FMargin(8.f, 6.f))
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.05f, 0.08f, 0.2f, 1.f))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[MakeButton(TEXT("返回"), [this]() { RequestClose(); })]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SBox).MinDesiredWidth(200.f)
				[
					SNew(SEditableTextBox)
						.Text_Lambda([D]() { return PanelFText(D->SkillName); })
						.HintText(PanelFText(TEXT("輸入技能整構名稱（必填）")))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
						.OnTextChanged_Lambda([D](const FText& NewText)
						{
							if (D->SkillName != NewText.ToString())
							{
								D->SkillName = NewText.ToString();
								D->bDirty = true;
							}
						})
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)[MakeButton(TEXT("抽名"), [this]() { ShowNameDice(); })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SComboButton)
					.ContentPadding(FMargin(6.f, 2.f))
					.ButtonContent()
					[
						SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
							.Text_Lambda([D]()
							{
								for (int I = 0; I < 3; ++I) { if (D->Graph.Form == FormKeys[I]) { return PanelFText(FormLabels[I]); } }
								return PanelFText(FormLabels[0]);
							})
					]
					.OnGetMenuContent_Lambda([D]()
					{
						FMenuBuilder Menu(true, nullptr);
						for (int I = 0; I < 3; ++I)
						{
							const char* Key = FormKeys[I];
							Menu.AddMenuEntry(PanelFText(FormLabels[I]), FText::GetEmpty(), FSlateIcon(),
								FUIAction(FExecuteAction::CreateLambda([D, Key]() { D->Graph.Form = Key; D->Commit(); })));
						}
						return Menu.MakeWidget();
					})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("復原"), [D]() { D->Undo(); }, TAttribute<bool>::CreateLambda([D]() { return D->History.CanUndo(); }))]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 12.f, 0.f)[MakeButton(TEXT("重做"), [D]() { D->Redo(); }, TAttribute<bool>::CreateLambda([D]() { return D->History.CanRedo(); }))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
					.ColorAndOpacity(FSlateColor(ColDim))
					.Text_Lambda([D]()
					{
						const FString Name = D->SkillName.IsEmpty() ? FString(TEXT("（未命名）")) : D->SkillName;
						const FString Status = D->bDirty ? FString(TEXT("● 未儲存")) : (D->bEverSaved ? FString(TEXT("✓ 已存")) : FString());
						return PanelFText(Name + TEXT(" › 主圖　") + Status);
					})
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)[SNullWidget::NullWidget]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)
			[
				SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(FSlateColor(ColGold))
					.Text_Lambda([D]()
					{
						return PanelFText(FString::Printf(TEXT("能力點 %d　最高解鎖 LV%d"), SkEd::TotalAp(D->Graph, D->Catalog), SkEd::MaxRequiredLevel(D->Graph, D->Catalog)));
					})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)[MakeButton(TEXT("設定"), [this]() { ShowSettings(); })]
			+ SHorizontalBox::Slot().AutoWidth()[MakeButton(TEXT("儲存技能整構"), [this]() { DoSave(nullptr); }, true, true)]
		];
}

FReply SSkEdPanel::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.IsControlDown() && InKeyEvent.GetKey() == EKeys::Z && !InKeyEvent.IsShiftDown())
	{
		Doc->Undo();
		return FReply::Handled();
	}
	if (InKeyEvent.IsControlDown() && (InKeyEvent.GetKey() == EKeys::Y || (InKeyEvent.GetKey() == EKeys::Z && InKeyEvent.IsShiftDown())))
	{
		Doc->Redo();
		return FReply::Handled();
	}
	if (InKeyEvent.GetKey() == EKeys::Escape && !bModalOpen)
	{
		RequestClose();
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

void SSkEdPanel::Construct(const FArguments& InArgs)
{
	OnCloseDelegate = InArgs._OnClose;
	Doc = MakeShared<FSkEdDocument>();
	{
		// 遊戲端若在開面板前載入了既有技能，這裡接手
		FSkEdHost::FPendingLoad& Pending = FSkEdHost::Pending();
		if (Pending.bValid)
		{
			Doc->LoadFromEngine(Pending.Graph, Pending.Contents, Pending.Name, Pending.LayoutJson);
			Pending = FSkEdHost::FPendingLoad();
		}
	}
	Canvas = SNew(SSkEdCanvas).Document(Doc);
	Inspector = SNew(SVerticalBox);
	ToastBox = SNew(SVerticalBox);
	ModalHolder = SNew(SBox);
	Doc->OnChanged.AddSP(this, &SSkEdPanel::MarkInspectorDirty);
	Doc->OnRequestClearAll = [this]()
	{
		ShowDialog(TEXT("清空全部"), { TEXT("要清空整張圖嗎？（可以用復原找回）") },
			{ FDialogButton(TEXT("清空"), [this]() { Doc->ClearAll(); }), FDialogButton(TEXT("取消"), nullptr) });
	};

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[BuildTopBar()]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[BuildLeftPanel()]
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
		]
		// 彈出訊息
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 70.f, 0.f, 0.f)
		[
			SNew(SBox).Visibility(EVisibility::HitTestInvisible)[ToastBox.ToSharedRef()]
		]
		// 對話框（有開才顯示，擋住底下的操作）
		+ SOverlay::Slot()
		[
			SNew(SBorder)
				.Visibility_Lambda([this]() { return bModalOpen ? EVisibility::Visible : EVisibility::Collapsed; })
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.55f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					ModalHolder.ToSharedRef()
				]
		]
	];
	RegisterActiveTimer(0.05f, FWidgetActiveTimerDelegate::CreateSP(this, &SSkEdPanel::PanelTimer));
	RebuildInspector();
}
