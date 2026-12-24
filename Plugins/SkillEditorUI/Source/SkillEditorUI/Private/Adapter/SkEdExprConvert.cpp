#include "SkEdExprConvert.h"

#include "SkEdStrings.h"

namespace SkEd
{
	namespace
	{
		FName MapCmpOp(const std::string& Op)
		{
			if (Op == "＝" || Op == "=" || Op == "==") return FName(TEXT("=="));
			if (Op == "≠" || Op == "!=") return FName(TEXT("!="));
			if (Op == "<") return FName(TEXT("<"));
			if (Op == "≤" || Op == "<=") return FName(TEXT("<="));
			if (Op == ">") return FName(TEXT(">"));
			if (Op == "≥" || Op == ">=") return FName(TEXT(">="));
			return NAME_None;
		}
		FName MapMathOp(const std::string& Op)
		{
			if (Op == "＋" || Op == "+") return FName(TEXT("+"));
			if (Op == "－" || Op == "-") return FName(TEXT("-"));
			if (Op == "×" || Op == "*") return FName(TEXT("*"));
			if (Op == "÷" || Op == "/") return FName(TEXT("/"));
			return NAME_None;
		}
		std::string BackCmpOp(const FName& Op)
		{
			const FString S = Op.ToString();
			if (S == TEXT("==")) return "＝";
			if (S == TEXT("!=")) return "≠";
			if (S == TEXT("<=")) return "≤";
			if (S == TEXT(">=")) return "≥";
			return ToStd(S);
		}
		std::string BackMathOp(const FName& Op)
		{
			const FString S = Op.ToString();
			if (S == TEXT("+")) return "＋";
			if (S == TEXT("-")) return "－";
			if (S == TEXT("*")) return "×";
			if (S == TEXT("/")) return "÷";
			return ToStd(S);
		}

		// 編輯器的屬性名稱 ⇄ 引擎的屬性鍵
		FName SelfStatKey(const std::string& Attr)
		{
			if (Attr == "血量") return FName(TEXT("hp"));
			if (Attr == "魔力") return FName(TEXT("mp"));
			return NAME_None;
		}
		FName EntityPropKey(const std::string& Attr)
		{
			if (Attr == "血量") return FName(TEXT("hp"));
			if (Attr == "最大血量") return FName(TEXT("maxhp"));
			if (Attr == "魔力") return FName(TEXT("mp"));
			return NAME_None;
		}

		class FBuilder
		{
		public:
			FBuilder(FEngraveExpr& InOut, TArray<FString>& InErrors) : Out(InOut), Errors(InErrors) {}

			int32 Build(const Expr* X)
			{
				if (!X)
				{
					return INDEX_NONE;
				}
				const std::string& Kind = X->K;
				if (Kind == "cmp")
				{
					if (AsValueType(TypeOf(X->A.get())) == 'v' || AsValueType(TypeOf(X->B.get())) == 'v')
					{
						return Fail(TEXT("引擎的「比較」還不支援座標（只能比數值）"));
					}
					const FName Op = MapCmpOp(X->Op);
					if (Op.IsNone())
					{
						return Fail(FString::Printf(TEXT("比較符號「%s」引擎不認得"), *ToFString(X->Op)));
					}
					const int32 Inst = Out.Add(FName(TEXT("cmp")));
					Out.SetText(Inst, FName(TEXT("op")), Op);
					FillNumber(Inst, TEXT("left"), X->A);
					FillNumber(Inst, TEXT("right"), X->B);
					return Inst;
				}
				if (Kind == "and" || Kind == "or")
				{
					const int32 Inst = Out.Add(FName(Kind == "and" ? TEXT("and") : TEXT("or")));
					FillChild(Inst, TEXT("a"), X->A);
					FillChild(Inst, TEXT("b"), X->B);
					return Inst;
				}
				if (Kind == "not")
				{
					const int32 Inst = Out.Add(FName(TEXT("not")));
					FillChild(Inst, TEXT("a"), X->A);
					return Inst;
				}
				if (Kind == "hurt")
				{
					return Out.Add(FName(TEXT("took_damage")));
				}
				if (Kind == "var")
				{
					const int32 Inst = Out.Add(FName(TEXT("var")));
					Out.SetText(Inst, FName(TEXT("name")), ToFName(X->Name));
					return Inst;
				}
				if (Kind == "near")
				{
					if (X->What != "敵人")
					{
						return Fail(FString::Printf(TEXT("引擎只有「附近敵人數量」，沒有「附近%s數量」"), *ToFString(X->What)));
					}
					const int32 Inst = Out.Add(FName(TEXT("near_count")));
					Out.SetNumber(Inst, FName(TEXT("radius")), static_cast<float>(X->Radius));
					return Inst;
				}
				if (Kind == "nearest")
				{
					const int32 Inst = Out.Add(FName(TEXT("nearest_enemy")));
					Out.SetNumber(Inst, FName(TEXT("radius")), static_cast<float>(X->Radius));
					Out.SetNumber(Inst, FName(TEXT("index")), static_cast<float>(X->Index));
					return Inst;
				}
				if (Kind == "attr")
				{
					return BuildAttr(*X);
				}
				if (Kind == "epos")
				{
					if (X->E && X->E->K == "selfent")
					{
						return Fail(TEXT("引擎沒有「自己」這個實體刻印，不能取自己的位置"));
					}
					const int32 Inst = Out.Add(FName(TEXT("entity_pos")));
					FillChild(Inst, TEXT("entity"), X->E);
					return Inst;
				}
				if (Kind == "coord")
				{
					const int32 Inst = Out.Add(FName(TEXT("coord")));
					FillNumber(Inst, TEXT("x"), X->X);
					FillNumber(Inst, TEXT("y"), X->Y);
					FillNumber(Inst, TEXT("z"), X->Z);
					return Inst;
				}
				if (Kind == "vop")
				{
					return BuildVecOp(*X);
				}
				if (Kind == "bin")
				{
					const char Type = TypeOf(X);
					if (Type == 'n')
					{
						const FName Op = MapMathOp(X->Op);
						const int32 Inst = Out.Add(FName(TEXT("math")));
						Out.SetText(Inst, FName(TEXT("op")), Op);
						FillNumber(Inst, TEXT("a"), X->A);
						FillNumber(Inst, TEXT("b"), X->B);
						return Inst;
					}
					if (Type == 'v' && (X->Op == "＋" || X->Op == "－") && AsValueType(TypeOf(X->A.get())) == 'v' && AsValueType(TypeOf(X->B.get())) == 'v')
					{
						return BuildVecOp(*X);
					}
					return Fail(TEXT("引擎的四則運算只支援「數值 ○ 數值」與「座標 ＋／－ 座標」，座標的乘除還沒有"));
				}
				if (Kind == "selfent") return Fail(TEXT("引擎沒有「自己」這個實體刻印"));
				if (Kind == "xor") return Fail(TEXT("引擎還沒有「互斥或」"));
				if (Kind == "st") return Fail(TEXT("引擎還沒有「狀態剛施加／解除」條件"));
				if (Kind == "dist") return Fail(TEXT("引擎還沒有「距離」"));
				if (Kind == "comp") return Fail(TEXT("引擎還沒有「座標分量」"));
				return Fail(FString::Printf(TEXT("引擎不認得運算式種類「%s」"), *ToFString(Kind)));
			}

			bool HasFailed() const { return bFailed; }

			void FillNumber(int32 Inst, const TCHAR* Slot, const ExprPtr& Child)
			{
				if (!Child)
				{
					return;   // 空槽：留給引擎驗證器回報 EmptySlot
				}
				if (Child->K == "const")
				{
					Out.SetNumber(Inst, FName(Slot), static_cast<float>(Child->Value));
					return;
				}
				FillChild(Inst, Slot, Child);
			}

			void FillChild(int32 Inst, const TCHAR* Slot, const ExprPtr& Child)
			{
				if (!Child)
				{
					return;
				}
				const int32 ChildInst = Build(Child.get());
				if (ChildInst != INDEX_NONE)
				{
					Out.SetChild(Inst, FName(Slot), ChildInst);
				}
			}

		private:
			int32 Fail(const FString& Message)
			{
				bFailed = true;
				Errors.AddUnique(Message);
				return INDEX_NONE;
			}

			int32 BuildAttr(const Expr& X)
			{
				const std::string& Attr = X.Name;
				if (Attr == "位置")
				{
					if (X.E && X.E->K == "selfent")
					{
						return Fail(TEXT("引擎沒有「自己」這個實體刻印，不能取自己的位置"));
					}
					const int32 Inst = Out.Add(FName(TEXT("entity_pos")));
					FillChild(Inst, TEXT("entity"), X.E);
					return Inst;
				}
				if (X.E && X.E->K == "selfent")
				{
					const FName Key = SelfStatKey(Attr);
					if (Key.IsNone())
					{
						return Fail(FString::Printf(TEXT("引擎沒有玩家的「%s」屬性（只有血量與魔力）"), *ToFString(Attr)));
					}
					const int32 Inst = Out.Add(FName(TEXT("player_stat")));
					Out.SetText(Inst, FName(TEXT("stat")), Key);
					return Inst;
				}
				const FName Key = EntityPropKey(Attr);
				if (Key.IsNone())
				{
					return Fail(FString::Printf(TEXT("引擎沒有實體的「%s」屬性（只有血量、最大血量、魔力）"), *ToFString(Attr)));
				}
				const int32 Inst = Out.Add(FName(TEXT("entity_prop")));
				Out.SetText(Inst, FName(TEXT("prop")), Key);
				FillChild(Inst, TEXT("entity"), X.E);
				return Inst;
			}

			int32 BuildVecOp(const Expr& X)
			{
				const FName Op = MapMathOp(X.Op);
				if (Op != FName(TEXT("+")) && Op != FName(TEXT("-")))
				{
					return Fail(TEXT("座標只能加減座標"));
				}
				const int32 Inst = Out.Add(FName(TEXT("vec_op")));
				Out.SetText(Inst, FName(TEXT("op")), Op);
				FillChild(Inst, TEXT("a"), X.A);
				FillChild(Inst, TEXT("b"), X.B);
				return Inst;
			}

			FEngraveExpr& Out;
			TArray<FString>& Errors;
			bool bFailed = false;
		};

		class FReader
		{
		public:
			FReader(const FEngraveExpr& InSource, TArray<FString>& InErrors) : Source(InSource), Errors(InErrors) {}

			ExprPtr Read(int32 Index, int32 Depth = 0)
			{
				if (!Source.Nodes.IsValidIndex(Index) || Depth > FEngraveExpr::MaxDepth)
				{
					return nullptr;
				}
				const FEngraveInst& Inst = Source.Nodes[Index];
				const FString Def = Inst.DefId.ToString();
				if (Def == TEXT("cmp"))
				{
					ExprPtr P = MakeCmp(Operand(Inst, TEXT("left"), Depth), BackCmpOp(Text(Inst, TEXT("op"))), Operand(Inst, TEXT("right"), Depth));
					return P;
				}
				if (Def == TEXT("and") || Def == TEXT("or"))
				{
					ExprPtr P = MakeExpr(ToStd(Def));
					P->A = Operand(Inst, TEXT("a"), Depth);
					P->B = Operand(Inst, TEXT("b"), Depth);
					return P;
				}
				if (Def == TEXT("not"))
				{
					ExprPtr P = MakeExpr("not");
					P->A = Operand(Inst, TEXT("a"), Depth);
					return P;
				}
				if (Def == TEXT("took_damage")) return MakeExpr("hurt");
				if (Def == TEXT("var"))
				{
					ExprPtr P = MakeExpr("var");
					P->Name = ToStd(Text(Inst, TEXT("name")));
					return P;
				}
				if (Def == TEXT("player_stat"))
				{
					const FString Stat = Text(Inst, TEXT("stat")).ToString();
					if (Stat == TEXT("hp")) return MakeAttr(MakeSelfEntity(), "血量");
					if (Stat == TEXT("mp")) return MakeAttr(MakeSelfEntity(), "魔力");
					Errors.AddUnique(FString::Printf(TEXT("編輯器還不支援玩家屬性「%s」"), *Stat));
					return nullptr;
				}
				if (Def == TEXT("entity_prop"))
				{
					const FString Prop = Text(Inst, TEXT("prop")).ToString();
					const char* Name = Prop == TEXT("hp") ? "血量" : Prop == TEXT("maxhp") ? "最大血量" : Prop == TEXT("mp") ? "魔力" : nullptr;
					if (!Name)
					{
						Errors.AddUnique(FString::Printf(TEXT("編輯器還不支援實體屬性「%s」"), *Prop));
						return nullptr;
					}
					return MakeAttr(Operand(Inst, TEXT("entity"), Depth), Name);
				}
				if (Def == TEXT("math"))
				{
					return MakeBin(BackMathOp(Text(Inst, TEXT("op"))), Operand(Inst, TEXT("a"), Depth), Operand(Inst, TEXT("b"), Depth));
				}
				if (Def == TEXT("near_count"))
				{
					ExprPtr P = MakeNear("敵人", NumberOf(Inst, TEXT("radius"), 10.0));
					return P;
				}
				if (Def == TEXT("nearest_enemy"))
				{
					return MakeNearestEntity(static_cast<int>(NumberOf(Inst, TEXT("index"), 0.0)), NumberOf(Inst, TEXT("radius"), 10.0));
				}
				if (Def == TEXT("coord"))
				{
					return MakeCoord(Operand(Inst, TEXT("x"), Depth), Operand(Inst, TEXT("y"), Depth), Operand(Inst, TEXT("z"), Depth));
				}
				if (Def == TEXT("entity_pos"))
				{
					ExprPtr P = MakeExpr("epos");
					P->E = Operand(Inst, TEXT("entity"), Depth);
					return P;
				}
				if (Def == TEXT("vec_op"))
				{
					ExprPtr P = MakeExpr("vop");
					P->Op = BackMathOp(Text(Inst, TEXT("op")));
					P->A = Operand(Inst, TEXT("a"), Depth);
					P->B = Operand(Inst, TEXT("b"), Depth);
					return P;
				}
				Errors.AddUnique(FString::Printf(TEXT("編輯器不認得引擎刻印「%s」"), *Def));
				return nullptr;
			}

		private:
			FName Text(const FEngraveInst& Inst, const TCHAR* Slot) const
			{
				const FEngraveFill* Fill = Inst.Fills.Find(FName(Slot));
				return Fill ? Fill->Text : NAME_None;
			}
			double NumberOf(const FEngraveInst& Inst, const TCHAR* Slot, double Default) const
			{
				const FEngraveFill* Fill = Inst.Fills.Find(FName(Slot));
				return (Fill && Fill->bHasNumber) ? static_cast<double>(Fill->Number) : Default;
			}
			ExprPtr Operand(const FEngraveInst& Inst, const TCHAR* Slot, int32 Depth)
			{
				const FEngraveFill* Fill = Inst.Fills.Find(FName(Slot));
				if (!Fill)
				{
					return nullptr;
				}
				if (Fill->Child != INDEX_NONE)
				{
					return Read(Fill->Child, Depth + 1);
				}
				if (Fill->bHasNumber)
				{
					return MakeConst(static_cast<double>(Fill->Number));
				}
				return nullptr;
			}

			const FEngraveExpr& Source;
			TArray<FString>& Errors;
		};
	}

	bool ToEngraveExpr(const Expr* Source, ESlotType RootType, FEngraveExpr& Out, TArray<FString>& Errors)
	{
		Out = FEngraveExpr();
		if (!Source)
		{
			Errors.Add(TEXT("這個位置還沒有放刻印"));
			return false;
		}
		FBuilder Builder(Out, Errors);
		const int32 Root = Builder.Build(Source);
		if (Root == INDEX_NONE || Builder.HasFailed())
		{
			return false;
		}
		Out.Root = Root;
		bool bValid = true;
		for (const FEngraveIssue& Issue : FEngraveValidator::Validate(Out, RootType))
		{
			Errors.AddUnique(Issue.Message);
			bValid = false;
		}
		return bValid;
	}

	ExprPtr FromEngraveExpr(const FEngraveExpr& Source, TArray<FString>& Errors)
	{
		if (Source.Root == INDEX_NONE)
		{
			return nullptr;
		}
		FReader Reader(Source, Errors);
		return Reader.Read(Source.Root);
	}
}
