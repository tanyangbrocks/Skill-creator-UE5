#include "SkillChant.h"
#include "DiagLog.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SButton.h"
#include "UI/SSkEdNode.h"
#include "UI/SSkEdPathDraw.h"
#include "UI/SkEdMaterial.h"
#include "UI/SkEdUiBase.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Math/TransformCalculus2D.h"
#include "Widgets/Text/STextBlock.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "Model/SkEdAnim.h"
#include "Model/SkEdLayout.h"
#include "Model/SkEdOps.h"
#include "Model/SkEdStyle.h"
#include "UI/SSkEdIcon.h"
#include "UI/SSkEdIconSelect.h"
#include "UI/SSkEdSlot.h"
#include "UI/SkEdDocument.h"
#include "UI/SkEdDragDrop.h"
#include "UI/SkEdPaint.h"
#include "UI/SkEdSlotParts.h"
#include "UI/SkEdTip.h"
#include "UI/SkEdChrome.h"

using namespace SkEdUI;

namespace
{
	FString Str(const std::string& S) { return SkEd::ToFString(S); }

	// 原型 --g：節點的主題色
	uint32 BaseGlow(const SkEd::Node& N)
	{
		if (N.Kind == "Energy") { SC_EXIT(SkEdExit, "檔案", "N_Kind_Energy"); return 0x5AA8FF; }
		if (N.Kind == "Define") { SC_EXIT(SkEdExit, "檔案", "N_Kind_Define"); return 0xB07AFF; }
		const std::string& S = N.Structure;
		if (S == "If") { SC_EXIT(SkEdExit, "檔案", "S_If"); return 0x78BEFF; }
		if (S == "Repeat") { SC_EXIT(SkEdExit, "檔案", "S_Repeat"); return 0x6EE6A0; }
		if (S == "Branch") { SC_EXIT(SkEdExit, "檔案", "S_Branch"); return 0xFFA564; }
		if (S == "Execute") { SC_EXIT(SkEdExit, "檔案", "S_Execute"); return 0xFF6E50; }
		if (S == "Choice") { SC_EXIT(SkEdExit, "檔案", "S_Choice"); return 0xD796FF; }
		if (S == "Require") { SC_EXIT(SkEdExit, "檔案", "S_Require"); return 0xFFCD5A; }
		if (S == "Modify") { SC_EXIT(SkEdExit, "檔案", "S_Modify"); return 0xB78CFF; }
		return 0x96BEFF;
	}

	uint32 MixRgb(uint32 A, uint32 B, float T)
	{
		auto Ch = [&](int Shift) { return static_cast<uint32>(FMath::Clamp(FMath::RoundToInt(((A >> Shift) & 0xFF) * (1.f - T) + ((B >> Shift) & 0xFF) * T), 0, 255)); };
		return (Ch(16) << 16) | (Ch(8) << 8) | Ch(0);
	}

	const TCHAR* CatGlyph(const std::string& ModId)
	{
		if (ModId.rfind("white_", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "ModId_rfind_white__0_0"); return TEXT("⚔"); }
		if (ModId.rfind("orange_", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "ModId_rfind_orange__0_0"); return TEXT("⛓"); }
		if (ModId.rfind("blue_", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "ModId_rfind_blue__0_0"); return TEXT("⚙"); }
		if (ModId.rfind("attach_buff", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "ModId_rfind_attach_buff_0_0"); return TEXT("❦"); }
		if (ModId.rfind("red_", 0) == 0 || ModId.rfind("attach_", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "ModId_rfind_red__0_0_ModId_rfind_attach__0_0"); return TEXT("☠"); }
		if (ModId.rfind("green_", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "ModId_rfind_green__0_0"); return TEXT("❦"); }
		if (ModId.rfind("purple_", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "ModId_rfind_purple__0_0"); return TEXT("✦"); }
		return TEXT("⚠");
	}

	// 一排「甲 ＋ 乙」的簽章工具
	void SigMods(FString& Out, const std::vector<SkEd::Mod>& Mods)
	{
		for (const SkEd::Mod& M : Mods)
		{
			Out += FString::Printf(TEXT("[m %s|%s|%d|%d|%d|%s]"), *Str(M.Id), *Str(M.Option), M.Points, M.GridX, M.GridY, *Str(M.Text));
			for (const auto& KV : M.Params) Out += TEXT("{") + Str(KV.first) + TEXT("=") + Str(KV.second) + TEXT("}");   // 多參數刻印：參數變了要重畫（ShowWhen 會讓畫面長度變）
		}
	}

}

// ── 建構 ──────────────────────────────────────────────────────────

void SSkEdNode::Construct(const FArguments& InArgs)
{
	ForceVolatile(true);   // 外框的旋轉光、金屬高光掃過是依時間畫的：不設成每幀重繪，會只在被別的原因失效時才動（使用者回報約 1 秒才動一下）
	Doc = InArgs._Document;
	NodeId = InArgs._NodeId;
	const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	const bool bEnergy = N && N->Kind == "Energy";
	const FString Title = N ? Str(SkEd::NodeTitle(*N)) : FString();
	SetToolTip(MakeTip(Title));

	TSharedRef<SWidget> EmblemIcon = SNew(SSkEdIcon)
		.Key_Lambda([this]() -> FString
		{
			const SkEd::Node* Nn = Doc->Graph.FindNode(NodeId);
			if (!Nn) { SC_EXIT(SkEdExit, "SSkEdNode::Construct", "Nn"); return FString(); }
			if (Nn->Kind == "Energy") { SC_EXIT(SkEdExit, "SSkEdNode::Construct", "Nn_Kind_Energy"); return Nn->Mana.empty() ? FString(TEXT("emb:Energy")) : FString(TEXT("mana:")) + Str(Nn->Mana.front()); }
			return FString(TEXT("emb:")) + Str(Nn->Kind == "Define" ? std::string("Define") : Nn->Structure);
		})
		.Size(46.f).RingWidth(3.f).Outer(0x0B1640).bGlowHover(bEnergy)
		.Inner_Lambda([this]() -> uint32 { return MixRgb(GlowRgb(), 0x1B2F6E, 0.55f); })
		.Tip(FString());

	TSharedRef<SWidget> Emblem = EmblemIcon;
	if (bEnergy)
	{
		Emblem = SNew(SButton)
			.ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
			.ContentPadding(FMargin(0.f))
			.OnClicked_Lambda([this]()
			{
				if (ManaAnchor.IsValid())
				{
					ManaAnchor->SetIsOpen(!ManaAnchor->IsOpen(), true);
				}
				return FReply::Handled();
			})
			[EmblemIcon];
	}

	// 旋轉／心跳只套在內層圖標：Emblem 是 SComboButton 時，MP 選單是它的子內容，套在外層會讓整個選單一起轉。
	EmblemWidget = EmblemIcon;
	const float DetailRows = N ? static_cast<float>(SkEd::DetailPortsOf(*N).size()) : 0.f;
	const float MinHeight = DetailRows > 0.f ? SkEd::SocketTop + DetailRows * SkEd::SocketStep + 8.f : 0.f;

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBox).MinDesiredWidth(SkEd::NodeMinWidth).MaxDesiredWidth(SkEd::NodeMaxWidth).MinDesiredHeight(MinHeight)
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBorder")).Padding(3.f)
				[
					SNew(SVerticalBox)
					// 標題列：只有入口旗標（徽記壓在左上角）
					+ SVerticalBox::Slot().AutoHeight()
					[
						// 標題列背景（原型 .hd.st：左到右由光色 .42 淡到 .1；高度 14 起）
						SNew(SOverlay)
						+ SOverlay::Slot()
						[
							SNew(SSkEdGradFill).Angle(90.f).MidPos(0.5f).Radius(8.f).Grain(0.f).Bevel(0.f).AlphaA(0.42f).AlphaC(0.10f)
								.ColorFn([this]() { return GlowRgb(); })
						]
						+ SOverlay::Slot()
						[
						SNew(SBox).MinDesiredHeight(14.f).Padding(FMargin(40.f, 3.f, 10.f, 3.f))
						[
							SNew(SBox).HAlign(HAlign_Right).VAlign(VAlign_Center)
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("▶"))).Font(Font(12))
									.ColorAndOpacity(FSlateColor(Rgb(0xFFE38A)))
									.Visibility_Lambda([this]() { return Doc->Graph.Entry == NodeId ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
							]
						]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()[SAssignNew(BodyHolder, SBox)]
					+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(12.f)]
				]
			]
		]
		// 沒接上主線的結構圖騰：半透明降飽和（原型 .orphan）→ 蓋一層暗色
		+ SOverlay::Slot()
		[
			SNew(SBorder).BorderImage(RoundBrush(13.f)).BorderBackgroundColor(Rgb(0x07102A, 0.42f))
				.Visibility_Lambda([this]()
				{
					const SkEd::Node* Nn = Doc->Graph.FindNode(NodeId);
					return Nn && Nn->Kind == "Structure" && !SkEd::ParentOf(Doc->Graph, NodeId) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
				})
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(-15.f, -15.f, 0.f, 0.f))
		[
			Emblem
		]
		// MP 選單的定位點：節點右緣外 14px、上緣 −6px（原型 left＝n.x+wOf(n)+14、top＝n.y−6），選單開在它的右側
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(0.f, -6.f, -14.f, 0.f))
		[
			SAssignNew(ManaAnchor, SMenuAnchor)
				.Placement(MenuPlacement_MenuRight)
				.OnGetMenuContent(FOnGetContent::CreateSP(this, &SSkEdNode::BuildManaMenu))
				[
					SNew(SBox).WidthOverride(1.f).HeightOverride(1.f)
				]
		]
	];
	Rebuild();
}

uint32 SSkEdNode::GlowRgb() const
{
	const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	if (!N)
	{
		SC_EXIT(SkEdExit, "SSkEdNode::GlowRgb", "N");
		return 0x96BEFF;
	}
	if (Doc->BadCache.count(NodeId) > 0)
	{
		SC_EXIT(SkEdExit, "SSkEdNode::GlowRgb", "Doc_BadCache_count_NodeId_0");
		return 0xEF6A6A;   // 原型 .node.bad：--g 換成錯誤紅，光暈、標題列、編輯盒邊一起變紅
	}
	if (N->Kind == "Energy" && !N->Mana.empty())
	{
		SC_EXIT(SkEdExit, "SSkEdNode::GlowRgb", "N_Kind_N_Mana_empty");
		return SkEd::Style::ManaColor(N->Mana.front());
	}
	return BaseGlow(*N);
}

FLinearColor SSkEdNode::GlowBase() const
{
	return Rgb(GlowRgb());
}

FString SSkEdNode::Signature() const
{
	const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	if (!N)
	{
		SC_EXIT(SkEdExit, "SSkEdNode::Signature", "N");
		return FString();
	}
	FString S = FString::Printf(TEXT("%s|%s|%s|%s|%s|%d|%d|L%d|F%s|"), *Str(N->Kind), *Str(N->Structure), *Str(N->Name), *Str(N->Trigger), *Str(N->Mode), N->Count, N->Arms, Doc->PlayerLevel, *Str(Doc->Graph.Form));
	S += Str(N->BranchMode);
	for (const std::string& M : N->Mana) S += TEXT("|M") + Str(M);
	for (const std::string& D : SkEd::DefineNames(Doc->Graph)) S += TEXT("|D") + Str(D);
	for (const std::string& Cn : SkEd::CallNames(Doc->Graph)) S += TEXT("|C") + Str(Cn);   // 呼叫的名字變了，定義圖騰的選單也要重建
	const auto It = Doc->Graph.Contents.find(NodeId);
	if (It != Doc->Graph.Contents.end())
	{
		const SkEd::Content& C = It->second;
		S += TEXT("|C") + Str(SkEd::ExprText(C.Cond.get()));
		SigMods(S, C.Mods);
		for (const SkEd::Act& A : C.Actions)
		{
			S += FString::Printf(TEXT("[a %s|%s|%s|%s|%s|%s]"), *Str(A.Id), *Str(A.Option), *Str(A.Param),
				*Str(A.Dest ? SkEd::ExprText(A.Dest.get()) : std::string("-")), *Str(A.Value ? SkEd::ExprText(A.Value.get()) : std::string("-")), *Str(A.Entity ? SkEd::ExprText(A.Entity.get()) : std::string("-")));
			SigMods(S, A.Mods);
		}
	}
	return S;
}

void SSkEdNode::StartSpin()
{
	SpinStart = FSkEdDocument::Now();
}

void SSkEdNode::UpdateEffects(double Now)
{
	if (!EmblemWidget.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdNode::UpdateEffects", "EmblemWidget_IsValid");
		return;
	}
	if (const SkEd::Node* Cur = Doc->Graph.FindNode(NodeId))
	{
		if (Cur->Kind == "Energy")
		{
			FString Sig;
			for (const std::string& M : Cur->Mana)
			{
				Sig += Str(M) + TEXT(",");
			}
			if (bManaSigInit && Sig != LastManaSig)
			{
				StartSpin();
			}
			LastManaSig = Sig;
			bManaSigInit = true;
		}
	}
	const float T = static_cast<float>(Now - SpinStart);
	if (T >= 0.f && T < SkEd::SpinDuration)
	{
		float Rot = 0.f, Scale = 1.f;
		SkEd::SpinPose(T, Rot, Scale);
		EmblemWidget->SetRenderTransformPivot(FVector2D(0.5, 0.5));
		EmblemWidget->SetRenderTransform(FSlateRenderTransform(Concatenate(FScale2D(Scale), FQuat2D(FMath::DegreesToRadians(Rot)))));
	}
	else if (SpinStart > -50.0)
	{
		EmblemWidget->SetRenderTransform(TOptional<FSlateRenderTransform>());
		SpinStart = -100.0;
	}
	else
	{
		// 能量圖騰沒選 MP：徽記心跳（原型 heart 1.5s：0%→1、14%→1.16、28%→1、42%→1.1、56%→1，其後靜止）
		const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
		if (N && N->Kind == "Energy" && N->Mana.empty())
		{
			const float U = FMath::Fmod(static_cast<float>(Now), 1.5f) / 1.5f;
			float S = 1.f;
			if (U < 0.14f) S = FMath::Lerp(1.f, 1.16f, U / 0.14f);
			else if (U < 0.28f) S = FMath::Lerp(1.16f, 1.f, (U - 0.14f) / 0.14f);
			else if (U < 0.42f) S = FMath::Lerp(1.f, 1.1f, (U - 0.28f) / 0.14f);
			else if (U < 0.56f) S = FMath::Lerp(1.1f, 1.f, (U - 0.42f) / 0.14f);
			EmblemWidget->SetRenderTransformPivot(FVector2D(0.5, 0.5));
			EmblemWidget->SetRenderTransform(FSlateRenderTransform(FScale2D(S)));
			bHeartApplied = true;
		}
		else if (bHeartApplied)
		{
			EmblemWidget->SetRenderTransform(TOptional<FSlateRenderTransform>());
			bHeartApplied = false;
		}
	}
}

void SSkEdNode::Sync()
{
	const FString Sig = Signature();
	if (Sig != LastSignature)
	{
		Rebuild();
	}
}

void SSkEdNode::Rebuild()
{
	LastSignature = Signature();
	Rows.Reset();
	FlatTotal = 0;
	ExBox.Reset();
	if (BodyHolder.IsValid())
	{
		BodyHolder->SetContent(BuildBody());
	}
}

// ── 內容 ──────────────────────────────────────────────────────────

TSharedRef<SWidget> SSkEdNode::MakeBox(const TSharedRef<SWidget>& Inner) const
{
	// 原型 .edit：margin 6px 12px 0、深色半透明底、邊 rgba(g,.35)、圓角 8
	return SNew(SBox).Padding(FMargin(12.f, 6.f, 12.f, 0.f))
		[
			SNew(SBorder).BorderImage(RoundBrush(8.f)).BorderBackgroundColor_Lambda([this]() { return Rgb(GlowRgb(), 0.35f); }).Padding(1.f)
			[
				SNew(SBorder).BorderImage(RoundBrush(7.f)).BorderBackgroundColor(Rgb(0x050C22, 0.7f)).Padding(FMargin(6.f, 4.f))
				[Inner]
			]
		];
}

bool SSkEdNode::AcceptsEngraving(bool bAction) const
{
	const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	if (!N)
	{
		SC_EXIT(SkEdExit, "SSkEdNode::AcceptsEngraving", "N");
		return false;
	}
	// 修飾刻印大類別可放進所有圖騰（2026-12-28 使用者更正）；沒有動作可修飾的圖騰上會灰顯（不計點、不生效）。定義圖騰沒有刻印盒。
	const bool bHolds = N->Structure == "Execute" || N->Structure == "Repeat" || N->Structure == "Branch" || N->Structure == "Choice";
	return bAction ? bHolds : (N->Kind != "Define");
}

TSharedRef<SWidget> SSkEdNode::BuildBody()
{
	TSharedRef<SWidget> Core = BuildBodyCore();
	const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	// 條件、重複、分流、選擇、使用條件圖騰：本體下面多一個修飾刻印盒（能量／執行／改造已有自己的）。
	// 這些圖騰自己沒有動作，所以裡面的修飾刻印灰顯，滑過會說明要掛到動作後面才有效。
	if (N && (N->Structure == "Repeat" || N->Structure == "Branch" || N->Structure == "Choice"))
	{
		// 包了一層語句的執行：本體（模式、次數、支數）下面接著與執行圖騰相同的動作區；動作先執行，再依圖騰規則走下去
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Core]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[MakeExecuteBox()];
	}
	if (N && N->Kind != "Energy" && N->Kind != "Define" && N->Structure != "Execute" && N->Structure != "Modify")
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		const auto It = Doc->Graph.Contents.find(NodeId);
		int32 Fi = 0;
		if (It != Doc->Graph.Contents.end())
		{
			for (size_t I = 0; I < It->second.Mods.size(); ++I)
			{
				TSharedRef<SWidget> Chip = MakeModChip(-1, static_cast<int32>(I), true);
				FRowInfo Info; Info.Widget = Chip; Info.FlatIndex = Fi++;
				Rows.Add(Info);
				Box->AddSlot().AutoHeight().Padding(0.f, 1.f)[Chip];
			}
		}
		FlatTotal = Fi;
		TSharedRef<SWidget> Wrapped = SNew(SBox).MinDesiredHeight(22.f)[Box];
		ExBox = Wrapped;
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Core]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 0.f)[Wrapped];
	}
	return Core;
}

TSharedRef<SWidget> SSkEdNode::BuildBodyCore()
{
	const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	if (!N)
	{
		SC_EXIT(SkEdExit, "SSkEdNode::BuildBodyCore", "N");
		return SNullWidget::NullWidget;
	}
	TSharedPtr<FSkEdDocument> D = Doc;
	const int32 Id = NodeId;
	auto Mut = [D, Id](TFunction<void(SkEd::Node&)> Fn)
	{
		if (SkEd::Node* T = D->Graph.FindNode(Id)) { Fn(*T); D->Commit(); }
	};
	auto Slot = [D, Id](char Type) -> TSharedRef<SWidget>
	{
		FSkEdSlotRoot R; R.NodeId = Id; R.Field = 'c';
		return SNew(SSkEdSlot).Document(D).Root(R).SlotType(Type);
	};

	if (N->Kind == "Energy")
	{
		SC_EXIT(SkEdExit, "SSkEdNode::BuildBodyCore", "N_Kind");
		return MakeEnergyBody();
	}
	if (N->Kind == "Define")
	{
		// 名稱＋「段」（多段發動：第幾段，從 2 起算；空白或 0＝不是段）
		return MakeBox(SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				([&]() -> TSharedRef<SWidget>
				{
					// 2026-12-31：定義圖騰預設選單是空的；選項來自各處的「呼叫」（〔呼叫此容器〕與〔呼叫〕輸入的名字）。沒有任何呼叫就沒有作用
					const std::vector<std::string> Calls = SkEd::CallNames(D->Graph);
					if (Calls.empty() && N->Name.empty())
					{
						SC_EXIT(SkEdExit, "SSkEdNode::BuildBodyCore", "Calls_empty_N_Name_empty");
						return SNew(STextBlock).Text(FText::FromString(TEXT("尚無呼叫（先在動作上掛〔呼叫此容器〕，或放〔呼叫〕並輸入名字）"))).Font(Font(11)).ColorAndOpacity(FSlateColor(Rgb(0xB9C8EC)));
					}
					TArray<FSkEdPickItem> Items;
					FSkEdPickItem None; None.Value = TEXT(""); None.Label = TEXT("（未選）"); None.IconKey = TEXT("flow_call"); Items.Add(None);
					for (const std::string& Nm : Calls) { FSkEdPickItem P; P.Value = Str(Nm); P.Label = Str(Nm); P.IconKey = TEXT("flow_call"); Items.Add(P); }
					return SNew(SSkEdIconSelect).Items(Items).Current(Str(N->Name)).Size(26.f)
						.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Mut](const FString& V) { Mut([V](SkEd::Node& T) { T.Name = SkEd::ToStd(V); }); }));
				}())
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6.f, 0.f, 0.f, 0.f)
			[
				SNew(SSkEdNumBox).Value(N->Stage > 0 ? FString::FromInt(N->Stage) : FString()).Hint(TEXT("段（第幾段，從 2 起）")).Width(86.f)
					.OnCommit(SSkEdNumBox::FOnText::CreateLambda([Mut](const FString& V) { Mut([V](SkEd::Node& T) { T.Stage = FMath::Max(0, FCString::Atoi(*V)); }); }))
			]);
	}
	const std::string S = N->Structure;
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	if (S == "Execute")
	{
		SC_EXIT(SkEdExit, "SSkEdNode::BuildBodyCore", "S");
		return MakeExecuteBox();
	}
	if (S == "If")
	{
		TArray<FSkEdPickItem> Items;
		const TCHAR* Vals[] = { TEXT("WhileTrue"), TEXT("RisingEdge"), TEXT("FallingEdge"), TEXT("FirstTrue") };
		const TCHAR* Labs[] = { TEXT("條件成立時"), TEXT("條件剛成立"), TEXT("條件剛結束"), TEXT("條件首次成立") };
		for (int I = 0; I < 4; ++I)
		{
			FSkEdPickItem It; It.Value = Vals[I]; It.Label = Labs[I]; It.IconKey = FString(TEXT("tr:")) + Vals[I];
			if (I > 0 && D->Graph.Form != "Passive") { It.bLocked = true; It.Sub = TEXT("被動才能用"); }   // D11：邊緣觸發只有被動形態能用（網頁原型沒有這條）
			Items.Add(It);
		}
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SSkEdIconSelect).Items(Items).Current(Str(N->Trigger)).Size(26.f)
					.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Mut](const FString& Val) { Mut([Val](SkEd::Node& T) { T.Trigger = SkEd::ToStd(Val); }); }))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Slot('b')];
		SC_EXIT(SkEdExit, "SSkEdNode::BuildBodyCore", "S");
		return MakeBox(H);
	}
	if (S == "Repeat")
	{
		TArray<FSkEdPickItem> Items;
		const TCHAR* Vals[] = { TEXT("Count"), TEXT("While"), TEXT("Until"), TEXT("ForEachNearby") };
		const TCHAR* Labs[] = { TEXT("次數"), TEXT("條件成立時"), TEXT("直到條件"), TEXT("對每個附近敵人") };
		for (int I = 0; I < 4; ++I)
		{
			FSkEdPickItem It; It.Value = Vals[I]; It.Label = Labs[I]; It.IconKey = FString(TEXT("rp:")) + Vals[I]; Items.Add(It);
		}
		V->AddSlot().AutoHeight()
			[
				SNew(SSkEdIconSelect).Items(Items).Current(Str(N->Mode)).Size(26.f)
					.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([D, Id](const FString& Val)
					{
						if (SkEd::Node* T = D->Graph.FindNode(Id))
						{
							T->Mode = SkEd::ToStd(Val);
							D->Graph.Contents[Id].Cond = nullptr;   // 原型 ：換模式清掉條件
							D->Commit();
						}
					}))
			];
		if (N->Mode == "Count")
		{
			V->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[SNew(SSkEdIcon).Key(TEXT("count")).Size(26.f).Tip(TEXT("次數"))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SSkEdNumBox).Value(FString::FromInt(N->Count)).Hint(TEXT("次數")).Width(46.f)
							.OnCommit(SSkEdNumBox::FOnText::CreateLambda([Mut](const FString& Val) { const int32 C = FMath::Max(0, FCString::Atoi(*Val)); Mut([C](SkEd::Node& T) { T.Count = C; }); }))
					]
				];
		}
		else
		{
			const bool bNearby = N->Mode == "ForEachNearby";
			TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
			if (bNearby)
			{
				H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[SNew(SSkEdIcon).Key(TEXT("radius")).Size(26.f).Tip(TEXT("半徑"))];
			}
			H->AddSlot().FillWidth(1.f).VAlign(VAlign_Center)[Slot(bNearby ? 'n' : 'b')];
			V->AddSlot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)[H];
		}
		SC_EXIT(SkEdExit, "SSkEdNode::BuildBodyCore", "S");
		return MakeBox(V);
	}
	if (S == "Branch" || S == "Choice")
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		if (S == "Branch")
		{
			TArray<FSkEdPickItem> Items;
			const TCHAR* Vals[] = { TEXT("Random"), TEXT("Sequential"), TEXT("OddEven") };
			const TCHAR* Labs[] = { TEXT("隨機"), TEXT("依序輪流"), TEXT("奇偶輪流") };
			for (int I = 0; I < 3; ++I)
			{
				FSkEdPickItem It; It.Value = Vals[I]; It.Label = Labs[I]; It.IconKey = FString(TEXT("br:")) + Vals[I]; Items.Add(It);
			}
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
				[
					SNew(SSkEdIconSelect).Items(Items).Current(Str(N->BranchMode)).Size(26.f)
						.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Mut](const FString& Val) { Mut([Val](SkEd::Node& T) { T.BranchMode = SkEd::ToStd(Val); }); }))
				];
		}
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[SNew(SSkEdIcon).Key(TEXT("arms")).Size(26.f).Tip(TEXT("支數"))];
		H->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SSkEdNumBox).Value(FString::FromInt(N->Arms)).Hint(TEXT("支數")).Width(40.f)
					.OnCommit(SSkEdNumBox::FOnText::CreateLambda([D, Id](const FString& Val)
					{
						const SkEd::OpResult R = SkEd::SetArms(D->Graph, Id, FCString::Atoi(*Val));
						if (D->Report(R)) { D->Commit(); }
						else { ++D->Revision; D->Touch(); }   // 還原輸入框顯示
					}))
			];
		SC_EXIT(SkEdExit, "SSkEdNode::BuildBodyCore", "S_S");
		return MakeBox(H);
	}
	if (S == "Require")
	{
		SC_EXIT(SkEdExit, "SSkEdNode::BuildBodyCore", "S");
		return MakeBox(Slot('b'));
	}
	if (S == "Modify")
	{
		SC_EXIT(SkEdExit, "SSkEdNode::BuildBodyCore", "S");
		return MakeModifyBody();
	}
	return SNullWidget::NullWidget;
}

TSharedRef<SWidget> SSkEdNode::MakeModifyBody()
{
	// 改造圖騰：只放改造刻印（多段發動、可儲存式、不可打斷、快速取消）；刻印盒與能量圖騰的全域刻印盒同一套
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto It = Doc->Graph.Contents.find(NodeId);
	int32 Fi = 0;
	if (It != Doc->Graph.Contents.end())
	{
		for (size_t I = 0; I < It->second.Mods.size(); ++I)
		{
			TSharedRef<SWidget> Chip = MakeModChip(-1, static_cast<int32>(I), false);
			FRowInfo Info; Info.Widget = Chip; Info.FlatIndex = Fi++;
			Rows.Add(Info);
			Box->AddSlot().AutoHeight().Padding(0.f, 1.f)[Chip];
		}
	}
	FlatTotal = Fi;
	TSharedRef<SWidget> Wrapped = SNew(SBox).MinDesiredHeight(26.f)[Box];
	ExBox = Wrapped;
	return MakeBox(Wrapped);
}

TSharedRef<SWidget> SSkEdNode::MakeEnergyBody()
{
	const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	if (N && !N->Mana.empty())
	{
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		for (const std::string& Key : N->Mana)
		{
			Row->AddSlot().AutoWidth().Padding(5.f, 0.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[SNew(SSkEdIcon).Key(FString(TEXT("mana:")) + Str(Key)).Size(34.f).bGlowHover(false)]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(Str(Doc->Catalog.ManaName(Key)))).Font(Font(10)).ColorAndOpacity(FSlateColor(Rgb(0xFFE9B0)))
					]
				];
		}
		V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 2.f)[Row];
	}
	// 全域刻印盒
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto It = Doc->Graph.Contents.find(NodeId);
	int32 Fi = 0;
	if (It != Doc->Graph.Contents.end())
	{
		for (size_t I = 0; I < It->second.Mods.size(); ++I)
		{
			TSharedRef<SWidget> Chip = MakeModChip(-1, static_cast<int32>(I), false);
			FRowInfo Info; Info.Widget = Chip; Info.FlatIndex = Fi++;
			Rows.Add(Info);
			Box->AddSlot().AutoHeight().Padding(0.f, 1.f)[Chip];
		}
	}
	FlatTotal = Fi;
	TSharedRef<SWidget> Wrapped = SNew(SBox).MinDesiredHeight(26.f)[Box];
	ExBox = Wrapped;
	V->AddSlot().AutoHeight()[MakeBox(Wrapped)];
	return V;
}

TSharedRef<SWidget> SSkEdNode::MakeExecuteBox()
{
	const auto It = Doc->Graph.Contents.find(NodeId);
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	int32 Fi = 0;
	if (It != Doc->Graph.Contents.end())
	{
		// 最前面（沒有作用對象）的修飾：灰顯、不計點
		for (size_t I = 0; I < It->second.Mods.size(); ++I)
		{
			TSharedRef<SWidget> Chip = MakeModChip(-1, static_cast<int32>(I), true);
			FRowInfo Info; Info.Widget = Chip; Info.FlatIndex = Fi++;
			Rows.Add(Info);
			Box->AddSlot().AutoHeight().Padding(0.f, 1.f)[Chip];
		}
		for (size_t Ai = 0; Ai < It->second.Actions.size(); ++Ai)
		{
			Box->AddSlot().AutoHeight().Padding(0.f, 2.f)[MakeActionBlock(static_cast<int32>(Ai), Fi)];
		}
	}
	FlatTotal = Fi;
	TSharedRef<SWidget> Wrapped = SNew(SBox).MinDesiredHeight(26.f)[Box];
	ExBox = Wrapped;
	return MakeBox(Wrapped);
}

TSharedRef<SWidget> SSkEdNode::MakeModChip(int32 ActionIndex, int32 ModIndex, bool bInert)
{
	const auto It = Doc->Graph.Contents.find(NodeId);
	if (It == Doc->Graph.Contents.end())
	{
		SC_EXIT(SkEdExit, "SSkEdNode::MakeModChip", "It_Doc_Graph_Contents_end");
		return SNullWidget::NullWidget;
	}
	const SkEd::Content& C = It->second;
	const std::vector<SkEd::Mod>* List = nullptr;
	if (ActionIndex < 0) List = &C.Mods;
	else if (ActionIndex < static_cast<int32>(C.Actions.size())) List = &C.Actions[static_cast<size_t>(ActionIndex)].Mods;
	if (!List || ModIndex < 0 || ModIndex >= static_cast<int32>(List->size()))
	{
		SC_EXIT(SkEdExit, "SSkEdNode::MakeModChip", "List_ModIndex_0_ModIndex_static_cast_int32_List_size");
		return SNullWidget::NullWidget;
	}
	const SkEd::Mod& M = (*List)[static_cast<size_t>(ModIndex)];
	const SkEd::CatalogMod* Def = Doc->Catalog.FindMod(M.Id);
	const uint32 Col = SkEd::Style::ModColor(M.Id);
	const FString Name = Def ? Str(Def->Name) : Str(M.Id);
	TSharedPtr<FSkEdDocument> D = Doc;
	const int32 Id = NodeId;
	const std::string ModId = M.Id;

	TArray<FSkEdPickItem> Opts;
	if (Def)
	{
		for (const SkEd::CatalogOption& O : Def->Options)
		{
			FSkEdPickItem It2; It2.Value = Str(O.Value); It2.Label = Str(O.Name); It2.Sub = FString::Printf(TEXT("%d"), O.Ap);
			It2.IconKey = FString(TEXT("mod:")) + Str(M.Id) + TEXT(":") + Str(O.Value);
			Opts.Add(It2);
		}
	}
	auto Edit = [D, Id, ActionIndex, ModIndex](TFunction<void(SkEd::Mod&)> Fn)
	{
		const auto Found = D->Graph.Contents.find(Id);
		if (Found == D->Graph.Contents.end()) { SC_EXIT(SkEdExit, "SSkEdNode::MakeModChip", "Found_D_Graph_Contents_end"); return; }
		SkEd::Content& Cc = Found->second;
		std::vector<SkEd::Mod>* L = ActionIndex < 0 ? &Cc.Mods : (ActionIndex < static_cast<int32>(Cc.Actions.size()) ? &Cc.Actions[static_cast<size_t>(ActionIndex)].Mods : nullptr);
		if (L && ModIndex >= 0 && ModIndex < static_cast<int32>(L->size())) { Fn((*L)[static_cast<size_t>(ModIndex)]); D->Commit(); }
	};

	TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
	H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
		[
			SNew(SSkEdIcon).Key(FString(TEXT("mod:")) + Str(M.Id)).Glyph(CatGlyph(M.Id)).Size(24.f)
				.Ring(Col).Inner(MixRgb(Col, 0x25407F, 0.4f)).Outer(MixRgb(Col, 0x0B1640, 0.72f)).IconRgb(0xFFF8E0)
				.Tip(FString::Printf(TEXT("%s　%dpt\n%s"), *Name, SkEd::ModAp(M, Doc->Catalog), bInert ? TEXT("沒有作用對象（放在動作後面才有效）：不計點、不生效") : TEXT("")))
				.MakeDragOp([D, Id, ActionIndex, ModIndex, ModId, Name]() -> TSharedPtr<FDragDropOperation>
				{
					TSharedRef<FSkEdDragOp> Op = FSkEdDragOp::New(FSkEdDragOp::EType::PlacedMod, "", ModId, 0, Name);
					Op->NodeId = Id; Op->ActionIndex = ActionIndex; Op->ModIndex = ModIndex;
					Op->Begin(D);
					return Op;
				})
		];
	if (Opts.Num() > 0)
	{
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SSkEdIconSelect).Items(Opts).Current(Str(M.Option)).Size(22.f).Ring(Col)
					.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Edit](const FString& V2) { Edit([V2](SkEd::Mod& Mm)
					{
						Mm.Option = SkEd::ToStd(V2);
						if (Mm.Id == "yellow_chant" && !Mm.Text.empty())   // 換模式：已填的咒語依新模式重算點數
							Mm.Points = SkillChant::PointsFor(Mm.Option == "voice" ? SkillChant::EMode::Voice : SkillChant::EMode::Type, SkEd::ToFString(Mm.Text));
					}); }))
			];
	}
	if (M.Id == "yellow_chant")
	{
		// 詠唱：要先選模式（輸入／發聲）才能輸入咒語；點按鈕彈出輸入框，按確定儲存，點數依咒語長度當場算出（SkillChant）
		const bool bHasMode = !M.Option.empty();
		const SkillChant::EMode Mode = M.Option == "voice" ? SkillChant::EMode::Voice : SkillChant::EMode::Type;
		const FString Current = SkEd::ToFString(M.Text);
		const FString Summary = Current.IsEmpty() ? FString(TEXT("尚未填寫")) : (Current.Len() > 6 ? Current.Left(6) + TEXT("…") : Current);
		TSharedRef<FString> Pending = MakeShared<FString>(Current);
		TSharedRef<FString> ErrorText = MakeShared<FString>();
		const TSharedRef<TSharedPtr<SMenuAnchor>> AnchorHolder = MakeShared<TSharedPtr<SMenuAnchor>>();
		H->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[
				SAssignNew(*AnchorHolder, SMenuAnchor).Placement(MenuPlacement_BelowAnchor).Method(EPopupMethod::UseCurrentWindow)
					.OnGetMenuContent(FOnGetContent::CreateLambda([Pending, ErrorText, Mode, Edit, AnchorHolder]() -> TSharedRef<SWidget>
					{
						TWeakPtr<SMenuAnchor> WeakAnchor = *AnchorHolder;
						return SNew(SBorder).BorderImage(RoundBrush(8.f)).BorderBackgroundColor(Rgb(0x0B1230, 0.97f)).Padding(8.f)
							[
								SNew(SBox).WidthOverride(320.f)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight()
									[
										SNew(STextBlock).Text(FText::FromString(Mode == SkillChant::EMode::Voice ? TEXT("發聲詠唱：要唸出的咒語（各種語言都可以）") : TEXT("輸入詠唱：要輸入的咒語（各種語言都可以）")))
											.Font(Font(11)).ColorAndOpacity(FSlateColor(Rgb(0xFFE9B0)))
									]
									+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
									[
										SNew(SBox).MinDesiredHeight(70.f)
										[
											SNew(SMultiLineEditableTextBox).Font(Font(13)).AutoWrapText(true)
												.Text(FText::FromString(*Pending))
												.OnTextChanged_Lambda([Pending, ErrorText](const FText& T) { *Pending = T.ToString(); ErrorText->Reset(); })
										]
									]
									+ SVerticalBox::Slot().AutoHeight()
									[
										SNew(STextBlock).Text_Lambda([ErrorText]() { return FText::FromString(*ErrorText); })
											.Font(Font(11)).ColorAndOpacity(FSlateColor(Rgb(0xFF8A8A))).AutoWrapText(true)
									]
									+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f).HAlign(HAlign_Right)
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
										[
											SNew(SButton).Text(FText::FromString(TEXT("取消")))
												.OnClicked_Lambda([WeakAnchor]() { if (TSharedPtr<SMenuAnchor> A = WeakAnchor.Pin()) A->SetIsOpen(false); return FReply::Handled(); })
										]
										+ SHorizontalBox::Slot().AutoWidth()
										[
											SNew(SButton).Text(FText::FromString(TEXT("確定")))
												.OnClicked_Lambda([Pending, ErrorText, Mode, Edit, WeakAnchor]()
												{
													FString Reason;
													if (!SkillChant::Validate(Mode, *Pending, Reason)) { SC_EXIT(SkEdExit, "SSkEdNode::MakeModChip", "SkillChant_Validate_Mode_Pending_Reason"); *ErrorText = Reason; return FReply::Handled(); }
													const FString Text = Pending->TrimStartAndEnd();
													const int32 Pts = SkillChant::PointsFor(Mode, Text);
													Edit([Text, Pts](SkEd::Mod& Mm) { Mm.Text = SkEd::ToStd(Text); Mm.Points = Pts; });
													if (TSharedPtr<SMenuAnchor> A = WeakAnchor.Pin()) A->SetIsOpen(false);
													return FReply::Handled();
												})
										]
									]
								]
							];
					}))
					[
						SNew(SButton).IsEnabled(bHasMode)
							.ToolTipText(FText::FromString(bHasMode ? TEXT("點一下輸入咒語內容") : TEXT("先選模式（輸入詠唱或發聲詠唱）")))
							.OnClicked_Lambda([AnchorHolder]() { if (AnchorHolder->IsValid()) (*AnchorHolder)->SetIsOpen(true); return FReply::Handled(); })
							[
								SNew(STextBlock).Font(Font(11)).ColorAndOpacity(FSlateColor(Rgb(0xFFF8E0)))
									.Text(FText::FromString(bHasMode ? (Summary + FString::Printf(TEXT("　%dpt"), SkEd::ModAp(M, Doc->Catalog))) : FString(TEXT("先選模式"))))
							]
					]
			];
	}
	else if (Def && !Def->Params.empty())
	{
		// 多參數刻印（docs/plan-multi-param-engraving.md）：依目錄宣告的參數自動畫出選單與輸入框；ShowWhen 不成立的參數不畫
		for (const SkEd::CatalogParam& P : Def->Params)
		{
			if (!SkEd::ParamActive(*Def, M, P)) { SC_EXIT(SkEdExit, "SSkEdNode::MakeModChip", "SkEd_ParamActive_Def_M_P"); continue; }
			const std::string Key = P.Key;
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(2.f, 0.f, 2.f, 0.f)
				[SNew(STextBlock).Text(FText::FromString(Str(P.Label))).Font(Font(10)).ColorAndOpacity(FSlateColor(Rgb(0xB9C8EC)))];
			if (P.Kind == 0)
			{
				TArray<FSkEdPickItem> Items;
				for (const SkEd::CatalogOption& O : P.Options)
				{
					FSkEdPickItem It2; It2.Value = Str(O.Value); It2.Label = Str(O.Name); It2.Sub = O.Ap != 0 ? FString::Printf(TEXT("+%d"), O.Ap) : FString();
					It2.IconKey = FString(TEXT("mod:")) + Str(M.Id);
					Items.Add(It2);
				}
				H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SSkEdIconSelect).Items(Items).Current(Str(SkEd::ParamMenuValue(*Def, M, P))).Size(22.f).Ring(Col)
							.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Edit, Key](const FString& V2) { Edit([Key, V2](SkEd::Mod& Mm) { Mm.Params[Key] = SkEd::ToStd(V2); }); }))
					];
			}
			else if (P.Kind == 1)
			{
				const float Lo = P.Min, Hi = P.Max;
				const FString Cur = P.bIsPoints ? FString::FromInt(M.Points)
					: (M.Params.count(P.Key) ? Str(M.Params.at(P.Key)) : FString::SanitizeFloat(P.Default));
				H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
					[
						SNew(SSkEdNumBox).Value(Cur).Hint(Str(P.Label)).Width(44.f)
							.OnCommit(SSkEdNumBox::FOnText::CreateLambda([Edit, Key, Lo, Hi, bPts = P.bIsPoints](const FString& V2)
							{
								const float V = FMath::Clamp(FCString::Atof(*V2), Lo, Hi);
								Edit([Key, V, bPts](SkEd::Mod& Mm)
								{
									if (bPts) Mm.Points = FMath::RoundToInt(V);
									else Mm.Params[Key] = SkEd::ToStd(FString::SanitizeFloat(V));
								});
							}))
					];
			}
			else if (P.Kind == 3)
			{
				const std::vector<std::string> Defs = SkEd::DefineNames(Doc->Graph);
				TArray<FSkEdPickItem> Names;
				FSkEdPickItem None; None.Value = TEXT(""); None.Label = TEXT("（未選）"); None.IconKey = TEXT("flow_call"); Names.Add(None);
				for (const std::string& Nm : Defs) { FSkEdPickItem Pk; Pk.Value = Str(Nm); Pk.Label = Str(Nm); Pk.IconKey = TEXT("flow_call"); Names.Add(Pk); }
				H->AddSlot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SSkEdIconSelect).Items(Names).Current(M.Params.count(P.Key) ? Str(M.Params.at(P.Key)) : FString()).Size(22.f).Ring(Col)
							.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Edit, Key](const FString& V2) { Edit([Key, V2](SkEd::Mod& Mm) { Mm.Params[Key] = SkEd::ToStd(V2); }); }))
					];
			}
		}
		// 合併選單刻印（附加狀態）：選單之外還要有自己的點數欄（層數或機率）；多參數刻印的點數欄在參數裡
		bool bPointsParam = false;
		for (const SkEd::CatalogParam& P : Def->Params) bPointsParam = bPointsParam || P.bIsPoints;
		if (!bPointsParam && !Def->Options.empty())
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SSkEdNumBox).Value(FString::FromInt(M.Points)).Hint(TEXT("加點")).Width(38.f)
						.OnCommit(SSkEdNumBox::FOnText::CreateLambda([Edit](const FString& V2) { const int32 Pn = FMath::Max(0, FCString::Atoi(*V2)); Edit([Pn](SkEd::Mod& Mm) { Mm.Points = Pn; }); }))
				];
		}
	}
	else if (M.Id == "green_call_container")
	{
		// 呼叫此容器：玩家必須替容器命名；命名後定義圖騰的選單才會出現這個名字
		H->AddSlot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SSkEdNumBox).Value(Str(M.Text)).Hint(TEXT("容器名字")).Width(130.f)
					.OnCommit(SSkEdNumBox::FOnText::CreateLambda([Edit](const FString& V2) { Edit([V2](SkEd::Mod& Mm) { Mm.Text = SkEd::ToStd(V2); }); }))
			];
	}
	else if (M.Id == "green_mark")
	{
		// 附加標記：選同一技能內的定義圖騰（跟〔呼叫〕一樣，定義出來選單就會出現）；名稱存在 Text
		const std::vector<std::string> Defs = SkEd::DefineNames(Doc->Graph);
		if (Defs.empty())
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(TEXT("尚無定義圖騰"))).Font(Font(11)).ColorAndOpacity(FSlateColor(Rgb(0xB9C8EC)))];
		}
		else
		{
			TArray<FSkEdPickItem> Names;
			FSkEdPickItem None; None.Value = TEXT(""); None.Label = TEXT("（未選）"); None.IconKey = TEXT("flow_call"); Names.Add(None);
			for (const std::string& Nm : Defs) { FSkEdPickItem P; P.Value = Str(Nm); P.Label = Str(Nm); P.IconKey = TEXT("flow_call"); Names.Add(P); }
			H->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SSkEdIconSelect).Items(Names).Current(Str(M.Text)).Size(22.f).Ring(Col)
						.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Edit](const FString& V2) { Edit([V2](SkEd::Mod& Mm) { Mm.Text = SkEd::ToStd(V2); }); }))
				];
		}
	}
	else
	H->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SSkEdNumBox).Value(FString::FromInt(M.Points)).Hint(TEXT("加點")).Width(38.f)
				.OnCommit(SSkEdNumBox::FOnText::CreateLambda([Edit](const FString& V2) { const int32 P = FMath::Max(0, FCString::Atoi(*V2)); Edit([P](SkEd::Mod& Mm) { Mm.Points = P; }); }))
		];

	if (M.Id == "tech_custom_path" && (M.Params.count("mode") == 0 || M.Params.at("mode") == "preset"))
	{
		// 預先設置：直接在方塊裡畫路徑（上＝面向前方）；右鍵清除。臨時設置在施放當下畫（尚未做）
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(4.f, 2.f)
			[
				SNew(SSkEdPathDraw).Path(Str(M.Text)).Size(72.f)
					.OnChanged(FSkEdPathChanged::CreateLambda([Edit](const FString& V2) { Edit([V2](SkEd::Mod& Mm) { Mm.Text = SkEd::ToStd(V2); }); }))
			];
	}

	TSharedRef<SWidget> Chip = SNew(SBorder).BorderImage(RoundBrush(16.f)).BorderBackgroundColor(Rgb(Col, 0.6f)).Padding(1.f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SSkEdGradFill).A(MixRgb(Col, 0x0A1432, 0.55f)).B(MixRgb(Col, 0x0A1432, 0.7f)).C(MixRgb(Col, 0x0A1432, 0.85f)).Angle(135.f).MidPos(0.5f).Radius(15.f).Grain(0.05f).AlphaA(0.97f).AlphaC(0.97f)
			]
			+ SOverlay::Slot()
			[
			SNew(SBorder).BorderImage(RoundBrush(15.f)).BorderBackgroundColor(Rgb(0x000000, 0.f)).Padding(FMargin(4.f, 2.f, 2.f, 2.f))
			[
				SNew(SSkEdHoverRemove).Width(18.f).Radius(14.f)
					.OnRemove(FSimpleDelegate::CreateLambda([D, Id, ActionIndex, ModIndex]()
					{
						SkEd::RemoveModAt(D->Graph, Id, ActionIndex, ModIndex);
						D->Commit();
					}))
					[H]
			]
			]
		];
	if (bInert)
	{
		// 沒有作用對象的修飾：灰顯（原型 opacity .38＋灰階）→ 蓋一層暗色
		return SNew(SOverlay)
			+ SOverlay::Slot()[Chip]
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(RoundBrush(16.f)).BorderBackgroundColor(Rgb(0x0A1230, 0.6f)).Visibility(EVisibility::HitTestInvisible)];
	}
	return Chip;
}

TSharedRef<SWidget> SSkEdNode::MakeActionBlock(int32 Ai, int32& InOutFlat)
{
	const auto It = Doc->Graph.Contents.find(NodeId);
	if (It == Doc->Graph.Contents.end() || Ai < 0 || Ai >= static_cast<int32>(It->second.Actions.size()))
	{
		SC_EXIT(SkEdExit, "SSkEdNode::MakeActionBlock", "It_Doc_Graph_Contents_end_Ai_0_Ai_static_cast_int32_It_s");
		return SNullWidget::NullWidget;
	}
	const SkEd::Act& A = It->second.Actions[static_cast<size_t>(Ai)];
	const SkEd::CatalogAction* Def = Doc->Catalog.FindAction(A.Id);
	if (!Def)
	{
		SC_EXIT(SkEdExit, "SSkEdNode::MakeActionBlock", "Def");
		return SNullWidget::NullWidget;
	}
	TSharedPtr<FSkEdDocument> D = Doc;
	const int32 Id = NodeId;
	const bool bFlow = Def->bFlow;
	const std::string ActId = A.Id;
	const FString Name = Str(Def->Name);

	auto Edit = [D, Id, Ai](TFunction<void(SkEd::Act&)> Fn)
	{
		const auto Found = D->Graph.Contents.find(Id);
		if (Found != D->Graph.Contents.end() && Ai < static_cast<int32>(Found->second.Actions.size())) { Fn(Found->second.Actions[static_cast<size_t>(Ai)]); D->Commit(); }
	};
	auto SlotFor = [D, Id, Ai](char Field, char Type) -> TSharedRef<SWidget>
	{
		FSkEdSlotRoot R; R.NodeId = Id; R.ActionIndex = Ai; R.Field = Field;
		return SNew(SSkEdSlot).Document(D).Root(R).SlotType(Type);
	};

	TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
	const uint32 RingC = bFlow ? 0xD8B868 : 0xFFF4DC;
	const uint32 InnerC = bFlow ? 0x6FE0C8 : 0xFFB78A;
	const uint32 OuterC = bFlow ? 0x0F4A58 : 0x7D1620;
	H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(SSkEdIcon).Key(Str(A.Id)).Glyph(Name.Left(1)).Size(34.f).Ring(RingC).Inner(InnerC).Outer(OuterC).IconRgb(0xFFF6E6)
				.Tip(Name + (bFlow ? FString() : FString::Printf(TEXT("　%dpt"), SkEd::ActionAp(A, Doc->Catalog))))
				.MakeDragOp([D, Id, Ai, ActId, Name]() -> TSharedPtr<FDragDropOperation>
				{
					TSharedRef<FSkEdDragOp> Op = FSkEdDragOp::New(FSkEdDragOp::EType::PlacedAction, "", ActId, 0, Name);
					Op->NodeId = Id; Op->ActionIndex = Ai;
					Op->Begin(D);
					return Op;
				})
		];
	// 選項圖示選單
	if (!Def->Options.empty())
	{
		TArray<FSkEdPickItem> Opts;
		for (const SkEd::CatalogOption& O : Def->Options)
		{
			FSkEdPickItem P; P.Value = Str(O.Value);
			P.Label = Str(O.Name);
			if (!bFlow) { P.Sub = FString::Printf(TEXT("%d點%s"), O.Ap, O.Level > 1 ? *FString::Printf(TEXT("，LV%d"), O.Level) : TEXT("")); }
			P.IconKey = Str(A.Id) + TEXT(":") + Str(O.Value);
			P.bLocked = Doc->IsLocked(O.Level);
			Opts.Add(P);
		}
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SSkEdIconSelect).Items(Opts).Current(Str(A.Option)).Size(26.f).Ring(RingC).Inner(InnerC).Outer(OuterC)
					.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Edit](const FString& V2) { Edit([V2](SkEd::Act& Aa) { Aa.Option = SkEd::ToStd(V2); }); }))
			];
	}
	auto TextParam = [&](const TCHAR* Hint, float W)
	{
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SSkEdNumBox).Value(Str(A.Param)).Hint(Hint).Width(W)
					.OnCommit(SSkEdNumBox::FOnText::CreateLambda([Edit](const FString& V2) { Edit([V2](SkEd::Act& Aa) { Aa.Param = SkEd::ToStd(V2); }); }))
			];
	};
	auto IconThen = [&](const TCHAR* Key, const TCHAR* Tip, TSharedRef<SWidget> W)
	{
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 2.f, 0.f)[SNew(SSkEdIcon).Key(Key).Size(26.f).Tip(Tip)];
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)[W];
	};
	if (A.Id == "flow_setprop") IconThen(TEXT("calc:enemy"), TEXT("實體"), SlotFor('e', 'e'));
	if (A.Id == "flow_setvar") TextParam(TEXT("變數名稱"), 100.f);
	else if (A.Id == "flow_wait") TextParam(TEXT("秒數"), 60.f);
	else if (A.Id == "flow_proj_rotate") TextParam(TEXT("軸 度數（例 x 90）"), 110.f);
	else if (A.Id == "flow_proj_phase") TextParam(TEXT("躍遷距離（格）"), 110.f);
	else if (A.Id == "flow_proj_accel") TextParam(TEXT("加速百分比（%）"), 110.f);
	else if (A.Id == "flow_proj_split") TextParam(TEXT("分裂數量（2～12）"), 110.f);   // 投射物分裂：輸入數字（2026-12-31）
	else if (A.Id == "flow_broadcast") TextParam(TEXT("訊號名稱"), 100.f);
	else if (A.Id == "flow_anchor" || A.Id == "flow_rewind") TextParam(TEXT("錨點名稱"), 100.f);
	else if (A.Id == "flow_cast") TextParam(TEXT("技能名稱"), 100.f);
	else if (A.Id == "flow_call") TextParam(TEXT("呼叫的名字"), 130.f);   // 2026-12-31：〔呼叫〕有輸入欄，輸入要呼叫的內容的名字（名字會出現在定義圖騰的選單）
	if (A.Id == "flow_setvar" || A.Id == "flow_setprop") IconThen(TEXT("calc:const"), TEXT("設成的值"), SlotFor('v', 'n'));
	if (A.Id == "act_teleport") IconThen(TEXT("dest"), TEXT("目的地"), SlotFor('d', 'v'));

	TSharedRef<SWidget> RowW = SNew(SBorder).BorderImage(RoundBrush(8.f)).BorderBackgroundColor(Rgb(bFlow ? 0xD8B868 : 0xFFF4DC)).Padding(1.f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				bFlow ? SNew(SSkEdGradFill).A(0x1B7B83).B(0x13646C).C(0x0C4650).Angle(135.f).MidPos(0.5f).Radius(7.f).Grain(0.05f)
					: SNew(SSkEdGradFill).A(0x7D1620).B(0xC2432B).C(0xE08A2C).Angle(135.f).MidPos(0.5f).Radius(7.f).Grain(0.05f)
			]
			+ SOverlay::Slot()
			[
				SNew(SBorder).BorderImage(RoundBrush(7.f)).BorderBackgroundColor(Rgb(0x000000, 0.f)).Padding(FMargin(5.f, 3.f, 2.f, 3.f))
				[
					SNew(SSkEdHoverRemove).Width(20.f).Radius(7.f)
						.OnRemove(FSimpleDelegate::CreateLambda([D, Id, Ai]() { SkEd::RemoveActionAt(D->Graph, Id, Ai); D->Commit(); }))
						[H]
				]
			]
		];

	// 動作＋它的修飾格子（動作在 (0,0)；修飾在右邊／下面）
	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	Grid->AddSlot(0, 0).VAlign(VAlign_Center)[RowW];
	const std::vector<SkEd::ModCell> Cells = SkEd::LayoutMods(A.Mods);
	std::set<std::pair<int, int>> Used = { { 0, 0 } };
	int MaxX = 0, MaxY = 0;
	for (const SkEd::ModCell& Cell : Cells)
	{
		Used.insert({ Cell.X, Cell.Y });
		MaxX = FMath::Max(MaxX, Cell.X);
		MaxY = FMath::Max(MaxY, Cell.Y);
		Grid->AddSlot(Cell.X, Cell.Y).VAlign(VAlign_Center).Padding(4.f, 3.f, 0.f, 0.f)[MakeModChip(Ai, Cell.Index, false)];
	}
	if (!bFlow)
	{
		const int Cols = FMath::Min(SkEd::MaxModColumns + 1, FMath::Max(2, MaxX + 2));
		const int RowsN = FMath::Max(2, MaxY + 2);
		for (int Y = 0; Y < RowsN; ++Y)
		{
			for (int X = 0; X < Cols; ++X)
			{
				if (Used.count({ X, Y }) > 0)
				{
					SC_EXIT(SkEdExit, "SSkEdNode::MakeActionBlock", "Used_count_X_Y_0");
					continue;
				}
				const int Gx = X, Gy = Y;
				Grid->AddSlot(X, Y).Padding(4.f, 3.f, 0.f, 0.f)
					[
						SNew(SSkEdModCell)
							.Visibility_Lambda([D]() { return D->bDraggingMod ? EVisibility::Visible : EVisibility::Collapsed; })
							.OnDropMod(SSkEdModCell::FOnDropMod::CreateLambda([this, Ai, Gx, Gy](const FSkEdDragOp& Op) { DropModOnCell(Op, Ai, Gx, Gy); }))
					];
			}
		}
	}
	FRowInfo Info; Info.Widget = Grid; Info.FlatIndex = InOutFlat;
	Rows.Add(Info);
	InOutFlat += 1 + static_cast<int32>(A.Mods.size());
	return Grid;
}

void SSkEdNode::DropModOnCell(const FSkEdDragOp& Op, int32 ActionIndex, int32 Gx, int32 Gy)
{
	SkEd::Graph& G = Doc->Graph;
	SkEd::Mod Moved;
	// 來源
	if (Op.DragType == FSkEdDragOp::EType::Mod)
	{
		Moved = SkEd::MakeMod(Op.Structure, Doc->Catalog);
	}
	else if (Op.DragType == FSkEdDragOp::EType::Floating)
	{
		SkEd::Floating* F = SkEd::FindFloating(G, Op.FloatId);
		if (!F || F->Type != 'm') { SC_EXIT(SkEdExit, "SSkEdNode::DropModOnCell", "F_F_Type_m"); return; }
		Moved = F->Modifier;
		SkEd::RemoveFloating(G, Op.FloatId);
	}
	else if (Op.DragType == FSkEdDragOp::EType::PlacedMod)
	{
		const auto Src = G.Contents.find(Op.NodeId);
		if (Src == G.Contents.end()) { SC_EXIT(SkEdExit, "SSkEdNode::DropModOnCell", "Src_G_Contents_end"); return; }
		SkEd::Content& Sc = Src->second;
		std::vector<SkEd::Mod>* L = Op.ActionIndex < 0 ? &Sc.Mods : (Op.ActionIndex < static_cast<int32>(Sc.Actions.size()) ? &Sc.Actions[static_cast<size_t>(Op.ActionIndex)].Mods : nullptr);
		if (!L || Op.ModIndex < 0 || Op.ModIndex >= static_cast<int32>(L->size())) { SC_EXIT(SkEdExit, "SSkEdNode::DropModOnCell", "L_Op_ModIndex_0_Op_ModIndex_static_cast_int32_L_size"); return; }
		Moved = (*L)[static_cast<size_t>(Op.ModIndex)];
		SkEd::RemoveModAt(G, Op.NodeId, Op.ActionIndex, Op.ModIndex);
		// 同一個動作內搬移：移除後動作的索引沒變，格子重新判斷
	}
	else
	{
		SC_EXIT(SkEdExit, "SSkEdNode::DropModOnCell", "else");
		return;
	}
	const SkEd::OpResult R = SkEd::PlaceModInCell(G, NodeId, ActionIndex, Moved, Gx, Gy);
	if (Doc->Report(R)) { Doc->SelectedNode = NodeId; Doc->Commit(); }
	else { ++Doc->Revision; Doc->Touch(); }
}

// ── MP 選單（徽記） ──────────────────────────────────────────────

TSharedRef<SWidget> SSkEdNode::BuildManaMenu()
{
	TSharedPtr<FSkEdDocument> D = Doc;
	const int32 Id = NodeId;
	TSharedRef<SUniformGridPanel> Grid = SNew(SUniformGridPanel).SlotPadding(FMargin(3.f, 6.f)).MinDesiredSlotWidth(72.f);
	const std::vector<std::string> Ids = Doc->Catalog.ManaIds();
	for (size_t I = 0; I < Ids.size(); ++I)
	{
		const std::string Key = Ids[I];
		auto IsOn = [D, Id, Key]() -> bool
		{
			const SkEd::Node* Nn = D->Graph.FindNode(Id);
			return Nn && std::find(Nn->Mana.begin(), Nn->Mana.end(), Key) != Nn->Mana.end();
		};
		auto IsDim = [D, Id, Key, IsOn]() -> bool
		{
			const SkEd::Node* Nn = D->Graph.FindNode(Id);
			return Nn && !IsOn() && static_cast<int>(Nn->Mana.size()) >= SkEd::MaxManaPerEnergy;
		};
		Grid->AddSlot(static_cast<int32>(I % 3), static_cast<int32>(I / 3))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SSkEdIcon).Key(FString(TEXT("mana:")) + Str(Key)).Size(44.f).bGlowHover(false)
						.bOn_Lambda(IsOn).bDim_Lambda(IsDim)
						.OnClicked(FSimpleDelegate::CreateLambda([D, Id, Key]()
						{
							const SkEd::OpResult R = SkEd::ToggleManaType(D->Graph, Id, Key);
							if (D->Report(R))
							{
								D->QueueFx(FSkEdFx::EKind::Spark, Id, true);
								D->QueueFx(FSkEdFx::EKind::Spin, Id);
								D->Commit();
							}
							else
							{
								D->PushToast(FString::Printf(TEXT("一個能量圖騰最多 %d 種 MP"), SkEd::MaxManaPerEnergy));
							}
						}))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 3.f, 0.f, 0.f)
				[
					SNew(STextBlock).Text(FText::FromString(Str(Doc->Catalog.ManaName(Key)))).Font(Font(11)).ColorAndOpacity(FSlateColor(Rgb(0xE8EEFF)))
				]
			];
	}
	TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
	V->AddSlot().AutoHeight()[Grid];
	V->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f, 0.f, 0.f)
		[
			SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
				.Visibility_Lambda([D, Id]() { return D->Graph.Entry != Id ? EVisibility::Visible : EVisibility::Collapsed; })
				.OnClicked_Lambda([D, Id]()
				{
					D->Report(SkEd::SetEntry(D->Graph, Id));
					D->Commit();
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("▶ 設為入口"))).Font(Font(12)).ColorAndOpacity(FSlateColor(Rgb(0xFFE38A)))
				]
		];
	return SNew(SBorder).BorderImage(RoundBrush(18.f)).BorderBackgroundColor(Rgb(0xE08A52)).Padding(2.f)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SSkEdGradFill).A(0x22408F).B(0x16275F).C(0x0E1A45).Angle(160.f).MidPos(0.5f).Radius(16.f).Grain(0.04f).AlphaA(0.98f).AlphaC(0.98f)
			]
			+ SOverlay::Slot()
			[
				SNew(SBorder).BorderImage(RoundBrush(16.f)).BorderBackgroundColor(Rgb(0x000000, 0.f)).Padding(FMargin(12.f, 8.f))[V]
			]
		];
}

// ── 縫隙 ─────────────────────────────────────────────────────────

bool SSkEdNode::GapAt(const FVector2D& ScreenPos, bool bAction, int32& OutFlatIndex, FVector2D& OutLineStart, float& OutLineWidth) const
{
	if (!AcceptsEngraving(bAction) || !ExBox.IsValid())
	{
		SC_EXIT(SkEdExit, "SSkEdNode::GapAt", "AcceptsEngraving_bAction_ExBox_IsValid");
		return false;
	}
	const FGeometry BoxGeo = ExBox->GetCachedGeometry();
	const float Scale = BoxGeo.Scale;
	const FVector2D BoxPos = BoxGeo.GetAbsolutePosition();
	const FVector2D BoxSize = BoxGeo.GetAbsoluteSize();
	double BestDistance = 1e12;
	bool bFound = false;
	auto Consider = [&](double LineY, int32 Flat)
	{
		const double Dist = FMath::Abs(ScreenPos.Y - LineY);
		if (Dist < BestDistance)
		{
			BestDistance = Dist;
			OutFlatIndex = Flat;
			OutLineStart = FVector2D(BoxPos.X, LineY);
			OutLineWidth = static_cast<float>(BoxSize.X);
			bFound = true;
		}
	};
	if (Rows.Num() == 0)
	{
		Consider(BoxPos.Y + BoxSize.Y - 6.0 * Scale, FlatTotal);
		SC_EXIT(SkEdExit, "SSkEdNode::GapAt", "Rows_Num_0");
		return bFound;
	}
	double LastBottom = BoxPos.Y;
	for (const FRowInfo& Row : Rows)
	{
		const TSharedPtr<SWidget> W = Row.Widget.Pin();
		if (!W.IsValid())
		{
			SC_EXIT(SkEdExit, "SSkEdNode::GapAt", "W_IsValid");
			continue;
		}
		const FGeometry G = W->GetCachedGeometry();
		Consider(G.GetAbsolutePosition().Y - 2.0 * Scale, Row.FlatIndex);
		LastBottom = G.GetAbsolutePosition().Y + G.GetAbsoluteSize().Y;
	}
	Consider(LastBottom + 1.0 * Scale, FlatTotal);
	return bFound;
}

// ── 外框繪製（雙層金邊、角飾、頂冠、光暈、光環） ────────────────────

namespace SkEdAnimDiag { extern int32 NodePaints; }

int32 SSkEdNode::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	SkEdAnimDiag::NodePaints++;
	const SkEd::Node* N = Doc->Graph.FindNode(NodeId);
	if (!N)
	{
		SC_EXIT(SkEdExit, "SSkEdNode::OnPaint", "N");
		return LayerId;
	}
	const ESlateDrawEffect Effect = ShouldBeEnabled(bParentEnabled) ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
	FPainter P(AllottedGeometry, OutDrawElements, LayerId, Effect);
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const float T = static_cast<float>(FSkEdDocument::Now());
	const bool bSel = Doc->SelectedNode == NodeId;
	const bool bBad = Doc->BadCache.count(NodeId) > 0;
	const bool bLive = Doc->ActiveCache.count(NodeId) > 0 && (SkEd::ParentOf(Doc->Graph, NodeId) != nullptr || !N->Ports.empty());
	const auto Chain = Doc->ChainColor.find(NodeId);
	const bool bChain = Chain != Doc->ChainColor.end();
	const uint32 G0 = GlowRgb();

	// 光暈：沿鏈傳下來的 MP 顏色用大範圍；否則用節點主題色的呼吸光。有材質用圓角距離場外暈，沒有就退回疊層
	const float Pulse = 0.85f + 0.15f * std::sin(T * 6.2831853f / 4.5f);
	if (GlowMat.Init(TEXT("/Game/VFX/M_UI_RoundGlow.M_UI_RoundGlow")))
	{
		// 節點黑色落影（原型 0 8px 26px rgba(0,0,20,.55)）
		if (ShadowMat.Init(TEXT("/Game/VFX/M_UI_RoundGlow.M_UI_RoundGlow")))
		{
			const float Pad = 48.f;
			ShadowMat.Color(TEXT("GlowColor"), Rgb(0x000014));
			ShadowMat.Scalar(TEXT("Intensity"), 0.55f);
			ShadowMat.Scalar(TEXT("SizeX"), static_cast<float>(Size.X) + Pad * 2.f);
			ShadowMat.Scalar(TEXT("SizeY"), static_cast<float>(Size.Y) + Pad * 2.f);
			ShadowMat.Scalar(TEXT("Radius"), 14.f);
			ShadowMat.Scalar(TEXT("Inset"), Pad);
			ShadowMat.Scalar(TEXT("Blur"), 26.f);
			ShadowMat.Scalar(TEXT("InsideAlpha"), 0.f);
			P.Image(FVector2D(-Pad, -Pad + 8.f), Size + FVector2D(Pad * 2.f, Pad * 2.f), ShadowMat.Get(), FLinearColor::White);
			P.Next();
		}
		if (bChain)
		{
			// 原型 .gl：三層靜態外暈 0 0 22px 4px(.85)、0 0 60px 22px(.6)、0 0 130px 50px(.38)；換 MP 時 1.3 秒閃光放大
			const float SinceSpin = static_cast<float>(FSkEdDocument::Now() - SpinStart);
			const float Burst = (SinceSpin >= 0.f && SinceSpin < 1.3f) ? std::sin(SinceSpin / 1.3f * 3.14159265f) : 0.f;
			struct FLayer { SkEdUI::FSkEdMatBrush* Mat; float Spread, Blur, Alpha; };
			const FLayer Layers[3] = { { &GlowMat3, 50.f, 130.f, 0.38f }, { &GlowMat2, 22.f, 60.f, 0.6f }, { &GlowMat, 4.f, 22.f, 0.85f } };
			for (const FLayer& L : Layers)
			{
				L.Mat->Init(TEXT("/Game/VFX/M_UI_RoundGlow.M_UI_RoundGlow"));
				const float Spread = L.Spread * (1.f + 0.35f * Burst);
				const float Pad = Spread + L.Blur * 0.9f;
				L.Mat->Color(TEXT("GlowColor"), Rgb(Chain->second));
				L.Mat->Scalar(TEXT("Intensity"), FMath::Min(1.f, L.Alpha * (1.f + 0.6f * Burst)));
				L.Mat->Scalar(TEXT("SizeX"), static_cast<float>(Size.X) + Pad * 2.f);
				L.Mat->Scalar(TEXT("SizeY"), static_cast<float>(Size.Y) + Pad * 2.f);
				L.Mat->Scalar(TEXT("Radius"), 14.f + Spread);
				L.Mat->Scalar(TEXT("Inset"), Pad - Spread);
				L.Mat->Scalar(TEXT("Blur"), L.Blur * 0.5f);
				L.Mat->Scalar(TEXT("InsideAlpha"), 0.f);
				P.Image(FVector2D(-Pad, -Pad), Size + FVector2D(Pad * 2.f, Pad * 2.f), L.Mat->Get(), FLinearColor::White);
				P.Next();
			}
		}
		else
		{
			const float Pad = 32.f;
			const float Breath = 0.5f + 0.5f * std::sin(T * 6.2831853f / 4.5f);   // 原型 glow 4.5s：22px/.38 ↔ 34px/.6
			GlowMat.Color(TEXT("GlowColor"), Rgb(G0));
			GlowMat.Scalar(TEXT("Intensity"), FMath::Lerp(0.38f, 0.6f, Breath));
			GlowMat.Scalar(TEXT("SizeX"), static_cast<float>(Size.X) + Pad * 2.f);
			GlowMat.Scalar(TEXT("SizeY"), static_cast<float>(Size.Y) + Pad * 2.f);
			GlowMat.Scalar(TEXT("Radius"), 14.f);
			GlowMat.Scalar(TEXT("Inset"), Pad);
			GlowMat.Scalar(TEXT("Blur"), FMath::Lerp(11.f, 17.f, Breath));
			GlowMat.Scalar(TEXT("InsideAlpha"), 0.f);
			P.Image(FVector2D(-Pad, -Pad), Size + FVector2D(Pad * 2.f, Pad * 2.f), GlowMat.Get(), FLinearColor::White);
		}
	}
	else if (bChain)
	{
		const uint32 C = Chain->second;
		for (int L = 3; L >= 1; --L)
		{
			const float Grow = L == 3 ? 44.f : L == 2 ? 20.f : 6.f;
			P.Round(FVector2D(-Grow, -Grow), Size + FVector2D(Grow * 2.f, Grow * 2.f), 14.f + Grow, Rgb(C, (L == 3 ? 0.10f : L == 2 ? 0.16f : 0.30f) * Pulse));
		}
	}
	else
	{
		P.Round(FVector2D(-10.f, -10.f), Size + FVector2D(20.f, 20.f), 24.f, Rgb(G0, 0.10f * Pulse));
		P.Round(FVector2D(-4.f, -4.f), Size + FVector2D(8.f, 8.f), 18.f, Rgb(G0, 0.18f * Pulse));
	}
	// 連上後的旋轉光環（原型 .halo：inset -7px、環寬 3px、3.6s 一圈）
	if (bLive && HaloMat.Init(TEXT("/Game/VFX/M_UI_Halo.M_UI_Halo")))
	{
		const float Pad = 7.f;
		HaloMat.Color(TEXT("GlowColor"), Rgb(G0));
		HaloMat.Scalar(TEXT("Angle"), FMath::Fmod(T / 3.6f, 1.f));
		HaloMat.Scalar(TEXT("SizeX"), static_cast<float>(Size.X) + Pad * 2.f);
		HaloMat.Scalar(TEXT("SizeY"), static_cast<float>(Size.Y) + Pad * 2.f);
		HaloMat.Scalar(TEXT("Radius"), 21.f);
		HaloMat.Scalar(TEXT("Width"), 3.f);
		P.Image(FVector2D(-Pad, -Pad), Size + FVector2D(Pad * 2.f, Pad * 2.f), HaloMat.Get(), FLinearColor::White);
	}
	if (Doc->HotNode == NodeId)
	{
		P.Outline(FVector2D(-2.f, -2.f), Size + FVector2D(4.f, 4.f), 16.f, Rgb(0xE8C24C), 2.f);   // 原型 .hot：outline 2px var(--warn)
	}
	if (bSel)
	{
		P.Round(FVector2D(-5.f, -5.f), Size + FVector2D(10.f, 10.f), 19.f, Rgb(0xFFD66E, 0.45f));
		P.Round(FVector2D(-14.f, -14.f), Size + FVector2D(28.f, 28.f), 28.f, Rgb(0xFFD66E, 0.12f));
	}
	P.Next();

	// MP 鏈節點：金邊外 2px 彩色細環（原型 0 0 0 2px rgba(mc,.5)）
	if (bChain)
	{
		P.Round(FVector2D(-2.f, -2.f), Size + FVector2D(4.f, 4.f), 16.f, Rgb(Chain->second, 0.5f));
	}
	// 金邊（三層疊出金屬感）＋底
	const FLinearColor Edge0 = bBad ? Rgb(0xEF6A6A) : Rgb(0x7A5C24);
	const FLinearColor Edge1 = bBad ? Rgb(0xFF9A9A) : Rgb(0xE9CF86);
	const FLinearColor Edge2 = bBad ? Rgb(0xEF6A6A) : Rgb(0xA8812F);
	// 外殼底圖（原型 .node 截圖：金框、角飾、深色底；外擴 6）。選取或連上時再疊金屬高光掃過。壞節點仍走紅框備援。
	// Style A 膠囊外框（A_rep_node_short_v1＝GPT 的 A06_node_short：粉紫橘發光環、右端收尖）。左右端帽固定比例、中段拉伸。壞節點仍走紅框備援。
	const FSlateBrush* Cap = bBad ? nullptr : SkEdUI::StylePart(TEXT("A_rep_node_short_v1"), FMargin(0.16f, 0.45f, 0.16f, 0.45f));
	const FSlateBrush* Shell = (bBad || Cap) ? nullptr : SkEdUI::UiBase(TEXT("UIB_Node"));
	if (Cap)
	{
		const float CapScale = FMath::Min(0.2f, static_cast<float>(Size.Y) / 500.f);
		P.Round(FVector2D(-8.f, -2.f), Size + FVector2D(16.f, 18.f), 30.f, FLinearColor(0.f, 0.f, 0.08f, 0.10f));
		P.Next();
		const float FillR = FMath::Min(static_cast<float>(Size.Y) * 0.5f - 4.f, 42.f);
		P.Round(FVector2D(5.f, 5.f), Size - FVector2D(10.f, 10.f), FillR, Rgb(0x1B1446, 0.93f));   // 深靛底（環中間是透明的）
		P.Round(FVector2D(5.f, 5.f), FVector2D(Size.X - 10.0, Size.Y * 0.5 - 5.0), FillR, Rgb(0x3A2A7A, 0.22f));   // 上半略亮
		P.Next();
		P.ImageScaled(FVector2D(-8.f, -8.f), Size + FVector2D(16.f, 16.f), CapScale, Cap, FLinearColor::White);
		if (bSel || bLive)
		{
			P.ImageScaled(FVector2D(-8.f, -8.f), Size + FVector2D(16.f, 16.f), CapScale, Cap, FLinearColor(1.f, 0.85f, 0.6f, 0.75f));   // 再疊一層＝更亮
		}
		P.Next();
		// 右上如意收筆（A_rep_ruyi_corner_v1；示意圖每個節點右上都有一小撇橘色捲頭）
		if (const FSlateBrush* Ruyi = SkEdUI::StylePart(TEXT("A_rep_ruyi_corner_v1")))
		{
			const float RW = FMath::Clamp(static_cast<float>(Size.X) * 0.24f, 46.f, 74.f);
			const float RH = RW / FMath::Max(0.1f, SkEdUI::BrushAspect(Ruyi));
			P.Image(FVector2D(Size.X - RW - 2.f, -RH * 0.55f), FVector2D(RW, RH), Ruyi, FLinearColor::White);
			P.Next();
		}
	}
	else if (Shell)
	{
		// 落影用程式疊（底圖不含大範圍柔影：整張大圖的透明外圈在引擎裡被畫成一個灰方塊）
		P.Round(FVector2D(-10.f, -2.f), Size + FVector2D(20.f, 20.f), 24.f, FLinearColor(0.f, 0.f, 0.08f, 0.10f));
		P.Round(FVector2D(-5.f, 1.f), Size + FVector2D(10.f, 12.f), 19.f, FLinearColor(0.f, 0.f, 0.08f, 0.14f));
		P.Next();
		P.ImageHalf(FVector2D(-6.f, -6.f), Size + FVector2D(12.f, 12.f), Shell, FLinearColor::White);
		P.Next();
		if ((bSel || bLive) && GoldMat.Init(TEXT("/Game/VFX/M_UI_GoldFrame.M_UI_GoldFrame")))
		{
			GoldMat.Scalar(TEXT("SizeX"), static_cast<float>(Size.X));
			GoldMat.Scalar(TEXT("SizeY"), static_cast<float>(Size.Y));
			GoldMat.Scalar(TEXT("Radius"), 14.f);
			GoldMat.Scalar(TEXT("Width"), 3.f);
			GoldMat.Scalar(TEXT("Sheen"), std::fmod(T / 5.f, 2.2f) - 0.6f);
			GoldMat.Scalar(TEXT("SheenStrength"), 0.6f);
			GoldMat.Scalar(TEXT("Brightness"), 1.f);
			GoldMat.Scalar(TEXT("Alpha"), 1.f);
			P.Image(FVector2D(0.f, 0.f), Size, GoldMat.Get(), FLinearColor(1.f, 0.74f, 0.55f, 1.f));
		}
	}
	else
	{
	if (!bBad && GoldMat.Init(TEXT("/Game/VFX/M_UI_GoldFrame.M_UI_GoldFrame")))
	{
		// 原型 --gold：135 度五色金屬漸層 3px 邊；選取或已連上的節點每 5 秒有一道高光掃過
		const float Sweep = std::fmod(T / 5.f, 2.2f) - 0.6f;
		GoldMat.Scalar(TEXT("SizeX"), static_cast<float>(Size.X));
		GoldMat.Scalar(TEXT("SizeY"), static_cast<float>(Size.Y));
		GoldMat.Scalar(TEXT("Radius"), 14.f);
		GoldMat.Scalar(TEXT("Width"), 3.f);
		GoldMat.Scalar(TEXT("Sheen"), (bSel || bLive) ? Sweep : -1.f);
		GoldMat.Scalar(TEXT("SheenStrength"), 0.6f);
		GoldMat.Scalar(TEXT("Brightness"), 1.f);
		GoldMat.Scalar(TEXT("Alpha"), 1.f);
		P.Image(FVector2D(0.f, 0.f), Size, GoldMat.Get(), FLinearColor(1.f, 0.74f, 0.55f, 1.f));
	}
	else
	{
		P.Round(FVector2D(0.f, 0.f), Size, 14.f, Edge0);
		P.Round(FVector2D(0.8f, 0.8f), Size - FVector2D(1.6f, 1.6f), 13.f, Edge1);
		P.Round(FVector2D(1.8f, 1.8f), Size - FVector2D(3.6f, 3.6f), 12.f, Edge2);
	}
	P.Round(FVector2D(3.f, 3.f), Size - FVector2D(6.f, 6.f), 11.f, Rgb(0x102048, 0.92f));
	}
	P.Next();

	const float W = static_cast<float>(Size.X), H = static_cast<float>(Size.Y);
	if (!Shell && !Cap)
	{
	// 角飾（四角各兩條短線）
	const FLinearColor Orn = Rgb(0xF0D78D);
	const float In = 4.f, Arm = 10.f, Th = 2.f;
	P.Rect(FVector2D(In, In), FVector2D(Arm, Th), Orn); P.Rect(FVector2D(In, In), FVector2D(Th, Arm), Orn);
	P.Rect(FVector2D(W - In - Arm, In), FVector2D(Arm, Th), Orn); P.Rect(FVector2D(W - In - Th, In), FVector2D(Th, Arm), Orn);
	P.Rect(FVector2D(In, H - In - Th), FVector2D(Arm, Th), Orn); P.Rect(FVector2D(In, H - In - Arm), FVector2D(Th, Arm), Orn);
	P.Rect(FVector2D(W - In - Arm, H - In - Th), FVector2D(Arm, Th), Orn); P.Rect(FVector2D(W - In - Th, H - In - Arm), FVector2D(Th, Arm), Orn);

	// 頂冠（原型是金色皇冠形的多邊形；這裡用三段階梯近似）
	const FLinearColor Gold = Rgb(0xE9CF86);
	P.Rect(FVector2D(W * 0.5f - 17.f, -4.f), FVector2D(34.f, 4.f), Gold);
	P.Rect(FVector2D(W * 0.5f - 11.f, -8.f), FVector2D(22.f, 4.f), Gold);
	P.Rect(FVector2D(W * 0.5f - 3.f, -11.f), FVector2D(6.f, 3.f), Gold);
	}
	else if (!Cap)
	{
		P.Image(FVector2D(W * 0.5f - 24.f, -18.f), FVector2D(48.f, 24.f), SkEdUI::UiBase(TEXT("UIB_NodeCrown")), FLinearColor::White);
	}

	// 連上後的光環：金色亮點沿外緣繞行，拖著淡尾（原型 .halo，3.6 秒一圈）
	if (bLive && !HaloMat.Ok())   // 材質光環載入失敗時才用點列備援，避免兩套光環同時出現
	{
		const float Per = 2.f * (W + H);
		const float Head = std::fmod(T / 3.6f, 1.f) * Per;
		for (int I = 0; I < 14; ++I)
		{
			float D = Head - static_cast<float>(I) * 10.f;
			D = std::fmod(D + Per * 4.f, Per);
			FVector2D Pt;
			if (D < W) Pt = FVector2D(D, 0.f);
			else if (D < W + H) Pt = FVector2D(W, D - W);
			else if (D < 2.f * W + H) Pt = FVector2D(W - (D - W - H), H);
			else Pt = FVector2D(0.f, H - (D - 2.f * W - H));
			P.Disc(Pt, 4.2f - static_cast<float>(I) * 0.22f, Rgb(0xFFF4CD, 0.9f * (1.f - static_cast<float>(I) / 14.f)));
		}
		P.Next();
	}

	// 沒選 MP 的能量圖騰：徽記外有兩圈漣漪
	if (N->Kind == "Energy" && N->Mana.empty())
	{
		for (int K = 0; K < 2; ++K)
		{
			const float Ph = std::fmod(T / 2.4f + static_cast<float>(K) * 0.5f, 1.f);
			P.Disc(FVector2D(8.f, 8.f), 23.f + Ph * 35.f, Rgb(0xFFFFFF, 0.28f * (1.f - Ph)));
		}
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, P.Layer + 1, InWidgetStyle, bParentEnabled);
}
