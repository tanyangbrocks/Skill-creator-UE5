#include "UI/SSkEdSlot.h"
#include "DiagLog.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include "Model/SkEdExprEdit.h"
#include "UI/SSkEdIcon.h"
#include "UI/SSkEdIconSelect.h"
#include "UI/SkEdDocument.h"
#include "UI/SkEdChrome.h"
#include "UI/SkEdDragDrop.h"
#include "UI/SkEdPaint.h"
#include "UI/SkEdTip.h"
#include "UI/SkEdSlotParts.h"

using namespace SkEdUI;

namespace
{
	FString SlotStr(const std::string& S) { return SkEd::ToFString(S); }

	// 型別代號 → 外框顏色（原型 .xs.b／n／v／e／m）
	uint32 BorderRgb(char T)
	{
		switch (T)
		{
		case 'b': return 0x4DFFA0;
		case 'n': return 0xFFE14D;
		case 'v': return 0xB58CFF;
		case 'e': return 0xFF7AC8;
		default: return 0xFFB86A;
		}
	}

	// ExprChoice.Key → 圖示 key（見原型 CALC 與 ICON 表）
	FString CalcIconKey(const std::string& Key)
	{
		if (Key.rfind("rune:", 0) == 0) { SC_EXIT(SkEdExit, "檔案", "Key_rfind_rune_0_0"); return SlotStr(Key); }
		if (Key == "self") { SC_EXIT(SkEdExit, "檔案", "Key_self"); return TEXT("calc:selfent"); }
		if (Key == "nearest") { SC_EXIT(SkEdExit, "檔案", "Key_nearest"); return TEXT("calc:nearest"); }
		if (Key == "logic") { SC_EXIT(SkEdExit, "檔案", "Key_logic"); return TEXT("calc:logic"); }
		return FString(TEXT("calc:")) + SlotStr(Key);
	}

	FString OptionIconKey(const SkEd::Expr& X, const std::string& Value)
	{
		const std::string& K = X.K;
		if (K == "cmp") { SC_EXIT(SkEdExit, "檔案", "K_cmp"); return FString(TEXT("cmp:")) + (Value == "＝" ? FString(TEXT("=")) : SlotStr(Value)); }
		if (K == "bin" || K == "vop") { SC_EXIT(SkEdExit, "檔案", "K_bin_K_vop"); return FString(TEXT("op:")) + SlotStr(Value); }
		if (K == "and" || K == "or" || K == "xor" || K == "not") { SC_EXIT(SkEdExit, "檔案", "K_and_K_or_K_xor_K_not"); return FString(TEXT("calc:")) + SlotStr(Value); }
		if (K == "comp") { SC_EXIT(SkEdExit, "檔案", "K_comp"); return FString(TEXT("comp:")) + SlotStr(Value); }
		if (K == "attr") { SC_EXIT(SkEdExit, "檔案", "K_attr"); return FString(TEXT("attr:")) + SlotStr(Value); }
		if (K == "st") { SC_EXIT(SkEdExit, "檔案", "K_st"); return FString(TEXT("st:")) + SlotStr(Value); }
		return FString();   // 符文的選項暫時沒有專屬圖示（選單用名稱）
	}
}

SkEd::ExprPtr* SSkEdSlot::Resolve(FSkEdDocument& Doc, const FSkEdSlotRoot& Root, const std::vector<int>& Path)
{
	auto ContentIt = Doc.Graph.Contents.find(Root.NodeId);
	if (ContentIt == Doc.Graph.Contents.end())
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::Resolve", "ContentIt_Doc_Graph_Contents_end");
		return nullptr;
	}
	SkEd::Content& C = ContentIt->second;
	SkEd::ExprPtr* Cur = nullptr;
	if (Root.Field == 'c')
	{
		Cur = &C.Cond;
	}
	else
	{
		if (Root.ActionIndex < 0 || Root.ActionIndex >= static_cast<int32>(C.Actions.size()))
		{
			SC_EXIT(SkEdExit, "SSkEdSlot::Resolve", "Root_ActionIndex_0_Root_ActionIndex_static_cast_int32_C_");
			return nullptr;
		}
		SkEd::Act& A = C.Actions[static_cast<size_t>(Root.ActionIndex)];
		Cur = Root.Field == 'd' ? &A.Dest : Root.Field == 'v' ? &A.Value : &A.Entity;
	}
	for (int Index : Path)
	{
		if (!Cur || !Cur->get())
		{
			SC_EXIT(SkEdExit, "SSkEdSlot::Resolve", "Cur_Cur_get");
			return nullptr;
		}
		const std::vector<SkEd::SlotRef> Slots = SkEd::SlotsOf(Cur->get());
		if (Index < 0 || Index >= static_cast<int>(Slots.size()))
		{
			SC_EXIT(SkEdExit, "SSkEdSlot::Resolve", "Index_0_Index_static_cast_int_Slots_size");
			return nullptr;
		}
		Cur = &(Cur->get()->*(Slots[static_cast<size_t>(Index)].Member));
	}
	return Cur;
}

void SSkEdSlot::Construct(const FArguments& InArgs)
{
	Doc = InArgs._Document;
	Root = InArgs._Root;
	Path = InArgs._Path;
	SlotType = InArgs._SlotType;
	Rebuild();
}

void SSkEdSlot::Commit()
{
	if (Doc.IsValid())
	{
		Doc->Commit();
	}
}

TSharedRef<SWidget> SSkEdSlot::Sub(int32 SlotIndex, char SubType)
{
	std::vector<int> Child = Path;
	Child.push_back(SlotIndex);
	return SNew(SSkEdSlot).Document(Doc).Root(Root).Path(Child).SlotType(SubType);
}

void SSkEdSlot::Rebuild()
{
	SkEd::ExprPtr* Slot = Resolve(*Doc, Root, Path);
	SkEd::Expr* X = Slot ? Slot->get() : nullptr;
	char Shown = SlotType;
	if (SlotType == 'm' && X)
	{
		const char Rt = SkEd::AsValueType(SkEd::TypeOf(X));
		if (Rt == 'n' || Rt == 'v')
		{
			Shown = Rt;
		}
	}
	const uint32 Edge = BorderRgb(Shown);
	TSharedRef<SWidget> Inner = BuildInner(X);
	if (X)
	{
		Inner = SNew(SSkEdHoverRemove).Width(18.f).OnRemove(FSimpleDelegate::CreateLambda([this]()
		{
			if (SkEd::ExprPtr* S = Resolve(*Doc, Root, Path))
			{
				S->reset();
				Commit();
			}
		}))[Inner];
	}
	// 外框：斜切角在 Slate 裡做不到，用小圓角替代（原型是 clip-path 斜切角，⚠️ 外觀差異）
	ChildSlot
	[
		SNew(SBorder).BorderImage(RoundBrush(5.f))
			.BorderBackgroundColor_Lambda([this, Edge, X]() { return bHot ? FLinearColor::White : Rgb(Edge, X ? 0.8f : 0.5f); })
			.Padding(1.f)
			[
				SNew(SBorder).BorderImage(RoundBrush(4.f))
					.BorderBackgroundColor_Lambda([this, Edge]() { return bHot ? Rgb(0xFFFFFF, 0.3f) : Rgb(Edge, 0.1f).CopyWithNewOpacity(0.1f); })
					.Padding(FMargin(4.f, 1.f))
					[
						SNew(SOverlay)
						+ SOverlay::Slot()[SNew(SSkEdInsetFx).Radius(4.f).Depth(4.f)]
						+ SOverlay::Slot()[Inner]
					]
			]
	];
}

TSharedRef<SWidget> SSkEdSlot::BuildInner(SkEd::Expr* X)
{
	TSharedPtr<FSkEdDocument> D = Doc;
	FSkEdSlotRoot R = Root;
	std::vector<int> P = Path;

	// ── 空槽 ──
	if (!X)
	{
		if (SlotType == 'n' || SlotType == 'm')
		{
			return SNew(SSkEdNumBox).Value(FString()).Hint(TEXT("數字")).Width(52.f).OnCommit(SSkEdNumBox::FOnText::CreateLambda([D, R, P](const FString& V)
			{
				if (V.IsEmpty())
				{
					SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "V_IsEmpty");
					return;
				}
				if (SkEd::ExprPtr* S = SSkEdSlot::Resolve(*D, R, P))
				{
					*S = SkEd::MakeConst(FCString::Atod(*V));
					D->Commit();
				}
			})).ToolTip(SkEdUI::MakeTip(TEXT("直接填數字，或把運算刻印拖進來")));
		}
		TArray<FSkEdPickItem> Items;
		for (const SkEd::ExprChoice& C : SkEd::ChoicesFor(SlotType))
		{
			FSkEdPickItem It;
			It.Value = SlotStr(C.Key);
			It.Label = SlotStr(C.Label);
			if (It.Label.Contains(TEXT("（")))
			{
				It.Label = It.Label.Left(It.Label.Find(TEXT("（")));
			}
			It.Sub = C.bConvert ? TEXT("自動轉換") : TEXT("");
			It.IconKey = CalcIconKey(C.Key);
			Items.Add(It);
		}
		return SNew(SSkEdIconSelect).Items(Items).Current(TEXT("")).Size(22.f).Tip(FString(TEXT("＋ ")) + SlotStr(SkEd::TypeName(SlotType)) + TEXT("…"))
			.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([D, R, P](const FString& Key)
			{
				if (SkEd::ExprPtr* S = SSkEdSlot::Resolve(*D, R, P))
				{
					*S = SkEd::MakeExprByKey(SkEd::ToStd(Key));
					D->Commit();
				}
			}));
	}

	// ── 已填 ──
	const std::string K = X->K;
	const std::vector<SkEd::ExprField> Fields = SkEd::FieldsOf(*X);
	auto Icon = [](const FString& Key, const FString& Tip, float Size = 22.f) -> TSharedRef<SWidget>
	{
		return SNew(SSkEdIcon).Key(Key).Size(Size).Tip(Tip);
	};
	auto Fld = [D, R, P, X, &Fields](size_t I) -> TSharedRef<SWidget>
	{
		const SkEd::ExprField& F = Fields[I];
		auto Apply = [D, R, P, I](const FString& V)
		{
			if (SkEd::ExprPtr* S = SSkEdSlot::Resolve(*D, R, P))
			{
				if (S->get() && SkEd::SetField(*S->get(), I, SkEd::ToStd(V)))
				{
					D->Commit();
				}
				else
				{
					D->Touch();
				}
			}
		};
		if (F.Kind == SkEd::ExprField::EKind::Option)
		{
			TArray<FSkEdPickItem> Items;
			for (const auto& O : F.Options)
			{
				FSkEdPickItem It;
				It.Value = SlotStr(O.first);
				It.Label = SlotStr(O.second);
				It.IconKey = OptionIconKey(*X, O.first);
				Items.Add(It);
			}
			return SNew(SSkEdIconSelect).Items(Items).Current(SlotStr(F.Value)).Size(22.f)
				.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([Apply](const FString& V) { Apply(V); }));
		}
		if (F.Kind == SkEd::ExprField::EKind::Number)
		{
			SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "F_Kind_SkEd_ExprField_EKind_Number");
			return SNew(SSkEdNumBox).Value(SlotStr(F.Value)).Hint(SlotStr(F.Label)).Width(52.f).OnCommit(SSkEdNumBox::FOnText::CreateLambda(Apply));
		}
		return SNew(SSkEdNumBox).Value(SlotStr(F.Value)).Hint(SlotStr(F.Label)).Width(72.f).OnCommit(SSkEdNumBox::FOnText::CreateLambda(Apply));
	};
	auto Row = [](std::initializer_list<TSharedRef<SWidget>> Items) -> TSharedRef<SWidget>
	{
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		for (const TSharedRef<SWidget>& W : Items)
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(1.f, 0.f)[W];
		}
		return H;
	};
	auto Col = [](std::initializer_list<TSharedRef<SWidget>> Items) -> TSharedRef<SWidget>
	{
		TSharedRef<SVerticalBox> V = SNew(SVerticalBox);
		for (const TSharedRef<SWidget>& W : Items)
		{
			V->AddSlot().AutoHeight().Padding(0.f, 1.f)[W];
		}
		return V;
	};
	const std::vector<SkEd::SlotRef> Slots = SkEd::SlotsOf(X);
	auto SubAt = [this, &Slots](int32 I) -> TSharedRef<SWidget> { return Sub(I, Slots[static_cast<size_t>(I)].SlotType); };

	if (K == "cmp" || K == "bin" || K == "vop")
	{
		TSharedRef<SWidget> Op = Fields.empty() ? Icon(OptionIconKey(*X, X->Op), SlotStr(X->Op)) : Fld(0);
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K_K_K");
		return Row({ SubAt(0), Op, SubAt(1) });
	}
	if (K == "and" || K == "or" || K == "xor")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K_K_K");
		return Col({ SubAt(0), Fld(0), SubAt(1) });
	}
	if (K == "not")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Row({ Fld(0), SubAt(0) });
	}
	if (K == "hurt")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Icon(TEXT("calc:hurt"), TEXT("本幀受到傷害"));
	}
	if (K == "st")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Row({ Icon(TEXT("calc:st"), TEXT("狀態剛施加／解除")), Fld(0), Fld(1) });
	}
	if (K == "const")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Fld(0);
	}
	if (K == "attr")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Row({ SubAt(0), Fld(0) });
	}
	if (K == "var")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Row({ Icon(TEXT("calc:var"), TEXT("變數")), Fld(0) });
	}
	if (K == "near")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Row({ Icon(X->What == "敵人" ? TEXT("calc:nen") : TEXT("calc:npr"), FString(TEXT("附近")) + SlotStr(X->What) + TEXT("數量")), Icon(TEXT("radius"), TEXT("半徑")), Fld(0) });
	}
	if (K == "coord")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Col({ Icon(TEXT("calc:coord"), TEXT("座標（x、y、z）")), SubAt(0), SubAt(1), SubAt(2) });
	}
	if (K == "epos")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Row({ Icon(TEXT("calc:epos"), TEXT("實體位置")), SubAt(0) });
	}
	if (K == "dist")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Row({ SubAt(0), Icon(TEXT("calc:dist"), TEXT("距離")), SubAt(1) });
	}
	if (K == "comp")
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return Row({ Icon(TEXT("calc:comp"), TEXT("座標分量")), Fld(0), SubAt(0) });
	}
	if (K == "rune")
	{
		// 符文：圖示（或名稱第一個字）＋它的參數欄位（選單、文字、數字）依序排開；符文沒有子刻印槽
		TSharedRef<SHorizontalBox> H = SNew(SHorizontalBox);
		// 六角形徽記，顏色＝這個符文算出的型別色（與槽框色一致）
		const uint32 RuneRgb = BorderRgb(SkEd::TypeOf(X));
		H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(1.f, 0.f)
		[
			SNew(SSkEdIcon).Key(FString(TEXT("rune:")) + SlotStr(X->Name)).Glyph(SlotStr(SkEd::KindLabel(*X)).Left(1)).Size(24.f)
				.Ring(RuneRgb).Inner(RuneRgb).Outer(0x0B1640).IconRgb(0xFFF8E0).bGlowHover(false).bHex(true).Tip(SlotStr(SkEd::ExprText(X)))
		];
		for (size_t I = 0; I < Fields.size(); ++I)
		{
			H->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(1.f, 0.f)[Fld(I)];
		}
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
		return H;
	}
	if (K == "selfent" || K == "nearest")
	{
		TArray<FSkEdPickItem> Items;
		FSkEdPickItem A; A.Value = TEXT("self"); A.Label = TEXT("自己"); A.IconKey = TEXT("calc:selfent"); Items.Add(A);
		FSkEdPickItem B; B.Value = TEXT("nearest"); B.Label = TEXT("最近敵人"); B.Sub = TEXT("第幾近、半徑"); B.IconKey = TEXT("calc:nearest"); Items.Add(B);
		TSharedRef<SWidget> Kind = SNew(SSkEdIconSelect).Items(Items).Current(K == "selfent" ? TEXT("self") : TEXT("nearest")).Size(22.f)
			.OnPick(SSkEdIconSelect::FOnPick::CreateLambda([D, R, P](const FString& V)
			{
				if (SkEd::ExprPtr* S = SSkEdSlot::Resolve(*D, R, P))
				{
					*S = SkEd::MakeExprByKey(SkEd::ToStd(V));
					D->Commit();
				}
			}));
		if (K == "selfent")
		{
			SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K");
			return Kind;
		}
		// 原型顯示「第 i+1 近」；Fields[0] 是 0 起算的序號，這裡改成 1 起算
		TSharedRef<SWidget> Nth = SNew(SSkEdNumBox).Value(FString::FromInt(X->Index + 1)).Hint(TEXT("第幾近")).Width(40.f)
			.OnCommit(SSkEdNumBox::FOnText::CreateLambda([D, R, P](const FString& V)
			{
				if (SkEd::ExprPtr* S = SSkEdSlot::Resolve(*D, R, P))
				{
					if (S->get())
					{
						S->get()->Index = FMath::Max(0, FCString::Atoi(*V) - 1);
						D->Commit();
					}
				}
			}));
		SC_EXIT(SkEdExit, "SSkEdSlot::BuildInner", "K_K");
		return Row({ Kind, Nth, Icon(TEXT("radius"), TEXT("半徑")), Fld(1) });
	}
	// 其他（txt 等舊資料）：只顯示文字
	return SNew(STextBlock).Text(FText::FromString(SlotStr(SkEd::ExprText(X)))).Font(Font(12)).ColorAndOpacity(FSlateColor(FLinearColor::White));
}

FReply SSkEdSlot::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FSkEdDragOp> Op = DragDropEvent.GetOperationAs<FSkEdDragOp>();
	if (!Op.IsValid() || Op->DragType != FSkEdDragOp::EType::Calc)
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::OnDragOver", "Op_IsValid_Op_DragType_FSkEdDragOp_EType_Calc");
		return FReply::Unhandled();
	}
	const SkEd::ExprPtr Probe = SkEd::MakeExprByKey(Op->Structure);
	bHot = Probe && SkEd::Accepts(SlotType, SkEd::TypeOf(Probe.get()));
	return bHot ? FReply::Handled() : FReply::Unhandled();
}

void SSkEdSlot::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	bHot = false;
}

FReply SSkEdSlot::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	const TSharedPtr<FSkEdDragOp> Op = DragDropEvent.GetOperationAs<FSkEdDragOp>();
	bHot = false;
	if (!Op.IsValid() || Op->DragType != FSkEdDragOp::EType::Calc)
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::OnDrop", "Op_IsValid_Op_DragType_FSkEdDragOp_EType_Calc");
		return FReply::Unhandled();
	}
	const SkEd::ExprPtr Made = SkEd::MakeExprByKey(Op->Structure);
	if (!Made)
	{
		SC_EXIT(SkEdExit, "SSkEdSlot::OnDrop", "Made");
		return FReply::Unhandled();
	}
	if (!SkEd::Accepts(SlotType, SkEd::TypeOf(Made.get())))
	{
		Doc->PushToast(FString::Printf(TEXT("型別不符：這個插槽要放「%s」"), *SlotStr(SkEd::TypeName(SlotType))), false);
		SC_EXIT(SkEdExit, "SSkEdSlot::OnDrop", "SkEd_Accepts_SlotType_SkEd_TypeOf_Made_get");
		return FReply::Handled();
	}
	if (SkEd::ExprPtr* S = Resolve(*Doc, Root, Path))
	{
		*S = Made;
		Doc->Commit();
	}
	return FReply::Handled();
}
