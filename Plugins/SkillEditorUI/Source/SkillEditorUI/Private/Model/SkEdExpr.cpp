#include "SkEdExpr.h"
#include "DiagLog.h"
#include "SkEdRunes.h"

#include <cstdio>
#include <cstring>

namespace SkEd
{
	ExprPtr MakeExpr(const std::string& Kind)
	{
		ExprPtr P = std::make_shared<Expr>();
		P->K = Kind;
		return P;
	}

	ExprPtr MakeConst(double Value)
	{
		ExprPtr P = MakeExpr("const");
		P->Value = Value;
		return P;
	}

	ExprPtr MakeSelfEntity() { return MakeExpr("selfent"); }

	ExprPtr MakeNearestEntity(int Index, double Radius)
	{
		ExprPtr P = MakeExpr("nearest");
		P->Index = Index;
		P->Radius = Radius;
		return P;
	}

	ExprPtr MakeAttr(const ExprPtr& Entity, const std::string& AttrName)
	{
		ExprPtr P = MakeExpr("attr");
		P->E = Entity;
		P->Name = AttrName;
		return P;
	}

	ExprPtr MakeBin(const std::string& Op, const ExprPtr& A, const ExprPtr& B)
	{
		ExprPtr P = MakeExpr("bin");
		P->Op = Op;
		P->A = A;
		P->B = B;
		return P;
	}

	ExprPtr MakeCmp(const ExprPtr& A, const std::string& Op, const ExprPtr& B)
	{
		ExprPtr P = MakeExpr("cmp");
		P->Op = Op;
		P->A = A;
		P->B = B;
		return P;
	}

	ExprPtr MakeDist(const ExprPtr& A, const ExprPtr& B)
	{
		ExprPtr P = MakeExpr("dist");
		P->A = A;
		P->B = B;
		return P;
	}

	ExprPtr MakeCoord(const ExprPtr& X, const ExprPtr& Y, const ExprPtr& Z)
	{
		ExprPtr P = MakeExpr("coord");
		P->X = X;
		P->Y = Y;
		P->Z = Z;
		return P;
	}

	ExprPtr MakeNear(const std::string& What, double Radius)
	{
		ExprPtr P = MakeExpr("near");
		P->What = What;
		P->Radius = Radius;
		return P;
	}

	ExprPtr CloneExpr(const ExprPtr& Source)
	{
		if (!Source)
		{
			SC_EXIT(SkEdExit, "檔案", "Source");
			return nullptr;
		}
		ExprPtr P = std::make_shared<Expr>(*Source);
		P->A = CloneExpr(Source->A);
		P->B = CloneExpr(Source->B);
		P->E = CloneExpr(Source->E);
		P->S = CloneExpr(Source->S);
		P->X = CloneExpr(Source->X);
		P->Y = CloneExpr(Source->Y);
		P->Z = CloneExpr(Source->Z);
		return P;
	}

	char AsValueType(char T)
	{
		if (T == 'b')
		{
			SC_EXIT(SkEdExit, "檔案", "T");
			return 'n';
		}
		if (T == 'e')
		{
			SC_EXIT(SkEdExit, "檔案", "T");
			return 'v';
		}
		return T;
	}

	char TypeOf(const Expr* X)
	{
		if (!X)
		{
			SC_EXIT(SkEdExit, "檔案", "X");
			return 0;
		}
		const std::string& Kind = X->K;
		if (Kind == "cmp" || Kind == "and" || Kind == "or" || Kind == "xor" || Kind == "not" || Kind == "hurt" || Kind == "st" || Kind == "txt")
		{
			SC_EXIT(SkEdExit, "檔案", "Kind_Kind_Kind_Kind_Kind_Kind_Kind_Kind");
			return 'b';
		}
		if (Kind == "rune")
		{
			SC_EXIT(SkEdExit, "檔案", "Kind");
			return RuneType(X);
		}
		if (Kind == "attr")
		{
			SC_EXIT(SkEdExit, "檔案", "Kind");
			return (X->Name == "位置" || X->Name == "面向") ? 'v' : 'n';
		}
		if (Kind == "const" || Kind == "var" || Kind == "near" || Kind == "dist" || Kind == "comp")
		{
			SC_EXIT(SkEdExit, "檔案", "Kind_Kind_Kind_Kind_Kind");
			return 'n';
		}
		if (Kind == "coord" || Kind == "epos" || Kind == "vop")
		{
			SC_EXIT(SkEdExit, "檔案", "Kind_Kind_Kind");
			return 'v';
		}
		if (Kind == "selfent" || Kind == "nearest")
		{
			SC_EXIT(SkEdExit, "檔案", "Kind_Kind");
			return 'e';
		}
		if (Kind == "bin")
		{
			const char Left = AsValueType(TypeOf(X->A.get()));
			const char Right = AsValueType(TypeOf(X->B.get()));
			const std::string& Op = X->Op;
			const bool bPlusMinus = (Op == "＋" || Op == "－");
			if (Left && Right)
			{
				if (Left == 'n' && Right == 'n')
				{
					SC_EXIT(SkEdExit, "檔案", "Left_Right");
					return 'n';
				}
				if (Left == 'v' && Right == 'v')
				{
					SC_EXIT(SkEdExit, "檔案", "Left_Right");
					return bPlusMinus ? 'v' : 'x';
				}
				if (Left == 'v' && Right == 'n')
				{
					SC_EXIT(SkEdExit, "檔案", "Left_Right");
					return (Op == "×" || Op == "÷") ? 'v' : 'x';
				}
				if (Left == 'n' && Right == 'v')
				{
					SC_EXIT(SkEdExit, "檔案", "Left_Right");
					return Op == "×" ? 'v' : 'x';
				}
			}
			if (Left == 'v' || Right == 'v')
			{
				if ((Left == 'v' && !Right && bPlusMinus) || (Right == 'v' && !Left && bPlusMinus))
				{
					SC_EXIT(SkEdExit, "檔案", "Left_Right_bPlusMinus_Right_Left_bPlusMinus");
					return 'v';
				}
				SC_EXIT(SkEdExit, "檔案", "Left_Right");
				return (Op == "×" && (Left == 'v' || Right == 'v')) ? 'v' : 0;
			}
			if (Left == 'n' && !Right)
			{
				SC_EXIT(SkEdExit, "檔案", "Left_Right");
				return bPlusMinus ? 'n' : 0;
			}
			if (Right == 'n' && !Left)
			{
				SC_EXIT(SkEdExit, "檔案", "Right_Left");
				return bPlusMinus ? 'n' : 0;
			}
			SC_EXIT(SkEdExit, "檔案", "Kind");
			return 0;
		}
		return 0;
	}

	bool Accepts(char SlotType, char T)
	{
		if (!T)
		{
			SC_EXIT(SkEdExit, "檔案", "T");
			return true;
		}
		const char* Allowed = "";
		switch (SlotType)
		{
		case 'b': Allowed = "bnm"; break;
		case 'n': Allowed = "nbm"; break;
		case 'v': Allowed = "vem"; break;
		case 'e': Allowed = "e"; break;
		case 'm': Allowed = "nbvem"; break;
		default: break;
		}
		return std::strchr(Allowed, T) != nullptr;
	}

	const char* TypeName(char T)
	{
		switch (T)
		{
		case 'b': return "條件";
		case 'n': return "數值";
		case 'v': return "座標";
		case 'e': return "實體";
		default: return "數值／座標";
		}
	}

	static std::string FormatNumber(double Value)
	{
		char Buffer[32];
		std::snprintf(Buffer, sizeof(Buffer), "%g", Value);
		return std::string(Buffer);
	}

	std::string ExprText(const Expr* X)
	{
		if (!X)
		{
			SC_EXIT(SkEdExit, "檔案", "X");
			return "？";
		}
		const std::string& Kind = X->K;
		auto Sub = [](const ExprPtr& P) { return ExprText(P.get()); };
		if (Kind == "cmp") { SC_EXIT(SkEdExit, "檔案", "Kind_cmp"); return Sub(X->A) + " " + X->Op + " " + Sub(X->B); }
		if (Kind == "and") { SC_EXIT(SkEdExit, "檔案", "Kind_and"); return "（" + Sub(X->A) + " 且 " + Sub(X->B) + "）"; }
		if (Kind == "or") { SC_EXIT(SkEdExit, "檔案", "Kind_or"); return "（" + Sub(X->A) + " 或 " + Sub(X->B) + "）"; }
		if (Kind == "xor") { SC_EXIT(SkEdExit, "檔案", "Kind_xor"); return "（" + Sub(X->A) + " 互斥或 " + Sub(X->B) + "）"; }
		if (Kind == "not") { SC_EXIT(SkEdExit, "檔案", "Kind_not"); return "非（" + Sub(X->A) + "）"; }
		if (Kind == "hurt") { SC_EXIT(SkEdExit, "檔案", "Kind_hurt"); return "本幀受到傷害"; }
		if (Kind == "st") { SC_EXIT(SkEdExit, "檔案", "Kind_st"); return "狀態「" + (X->Name.empty() ? std::string("？") : X->Name) + "」剛" + X->Op; }
		if (Kind == "const") { SC_EXIT(SkEdExit, "檔案", "Kind_const"); return FormatNumber(X->Value); }
		if (Kind == "var") { SC_EXIT(SkEdExit, "檔案", "Kind_var"); return X->Name == "__generation" ? std::string("目前世代") : "變數「" + (X->Name.empty() ? std::string("？") : X->Name) + "」"; }
		if (Kind == "attr") { SC_EXIT(SkEdExit, "檔案", "Kind_attr"); return Sub(X->E) + "的" + X->Name; }
		if (Kind == "selfent") { SC_EXIT(SkEdExit, "檔案", "Kind_selfent"); return "自己"; }
		if (Kind == "nearest") { SC_EXIT(SkEdExit, "檔案", "Kind_nearest"); return "第 " + std::to_string(X->Index + 1) + " 近的敵人（半徑 " + FormatNumber(X->Radius) + "）"; }
		if (Kind == "bin") { SC_EXIT(SkEdExit, "檔案", "Kind_bin"); return "（" + Sub(X->A) + " " + X->Op + " " + Sub(X->B) + "）"; }
		if (Kind == "dist") { SC_EXIT(SkEdExit, "檔案", "Kind_dist"); return "距離（" + Sub(X->A) + ", " + Sub(X->B) + "）"; }
		if (Kind == "comp") { SC_EXIT(SkEdExit, "檔案", "Kind_comp"); return Sub(X->S) + " 的 " + X->Comp + " 分量"; }
		if (Kind == "near") { SC_EXIT(SkEdExit, "檔案", "Kind_near"); return "附近" + X->What + "數量（半徑 " + FormatNumber(X->Radius) + "）"; }
		if (Kind == "coord") { SC_EXIT(SkEdExit, "檔案", "Kind_coord"); return "座標（" + Sub(X->X) + ", " + Sub(X->Y) + ", " + Sub(X->Z) + "）"; }
		if (Kind == "epos") { SC_EXIT(SkEdExit, "檔案", "Kind_epos"); return Sub(X->E) + "的位置"; }
		if (Kind == "rune") { SC_EXIT(SkEdExit, "檔案", "Kind_rune"); return RuneText(X); }
		return Kind;
	}

	std::vector<SlotRef> SlotsOf(const Expr* X)
	{
		std::vector<SlotRef> Result;
		const std::string& Kind = X->K;
		if (Kind == "cmp" || Kind == "bin")
		{
			Result.push_back({ &Expr::A, 'm' });
			Result.push_back({ &Expr::B, 'm' });
		}
		else if (Kind == "and" || Kind == "or" || Kind == "xor")
		{
			Result.push_back({ &Expr::A, 'b' });
			Result.push_back({ &Expr::B, 'b' });
		}
		else if (Kind == "not")
		{
			Result.push_back({ &Expr::A, 'b' });
		}
		else if (Kind == "coord")
		{
			Result.push_back({ &Expr::X, 'n' });
			Result.push_back({ &Expr::Y, 'n' });
			Result.push_back({ &Expr::Z, 'n' });
		}
		else if (Kind == "dist" || Kind == "vop")
		{
			Result.push_back({ &Expr::A, 'v' });
			Result.push_back({ &Expr::B, 'v' });
		}
		else if (Kind == "comp")
		{
			Result.push_back({ &Expr::S, 'v' });
		}
		else if (Kind == "attr" || Kind == "epos")
		{
			Result.push_back({ &Expr::E, 'e' });
		}
		return Result;
	}

	void CollectTypeProblems(const Expr* X, char SlotType, std::vector<std::string>& Out)
	{
		if (!X)
		{
			SC_EXIT(SkEdExit, "檔案", "X");
			return;
		}
		const char T = TypeOf(X);
		if (T == 'x')
		{
			Out.push_back("四則運算 " + ExprText(X) + " 的組合不合理（座標只能加減座標、乘除數值）");
		}
		else if (T && !Accepts(SlotType, T))
		{
			Out.push_back("「" + ExprText(X) + "」算出的是" + TypeName(T) + "，這格要放" + TypeName(SlotType));
		}
		if (X->K == "cmp")
		{
			const char Left = AsValueType(TypeOf(X->A.get()));
			const char Right = AsValueType(TypeOf(X->B.get()));
			if (Left && Right && Left != Right)
			{
				Out.push_back("比較的兩邊型別不同：" + ExprText(X));
			}
			else if (Left == 'v' && X->Op != "＝" && X->Op != "=" && X->Op != "≠")
			{
				Out.push_back("座標只能比「＝」「≠」：" + ExprText(X));
			}
		}
		for (const SlotRef& Slot : SlotsOf(X))
		{
			CollectTypeProblems((X->*(Slot.Member)).get(), Slot.SlotType, Out);
		}
	}

	bool HasHole(const Expr* X)
	{
		if (!X)
		{
			SC_EXIT(SkEdExit, "檔案", "X");
			return true;
		}
		if (RuneMissingRequired(X))
		{
			SC_EXIT(SkEdExit, "檔案", "RuneMissingRequired_X");
			return true;   // 符文的必填文字參數（例如狀態名稱）還沒填
		}
		for (const SlotRef& Slot : SlotsOf(X))
		{
			if (HasHole((X->*(Slot.Member)).get()))
			{
				SC_EXIT(SkEdExit, "檔案", "HasHole_X_Slot_Member_get");
				return true;
			}
		}
		return false;
	}
}
