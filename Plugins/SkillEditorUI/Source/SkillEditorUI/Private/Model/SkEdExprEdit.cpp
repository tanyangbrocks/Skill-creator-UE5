#include "SkEdExprEdit.h"
#include "DiagLog.h"
#include "SkEdRunes.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>

namespace SkEd
{
	namespace
	{
		struct CalcEntry
		{
			const char* Key;
			const char* Label;
			char OutType;
		};
		// 與網頁原型的 CALC 相同順序（外加「數字」）。2026-01-01：自己／最近敵人的屬性、附近數量、狀態事件、實體對象改由「符文」提供，
		// 不再列在選單裡（舊鍵 st／eattr／nen／npr／self／nearest 仍可由 MakeExprByKey 建立，讀舊檔用）；符文在 ChoicesFor 裡動態加入。
		const CalcEntry Calc[] = {
			{ "cmp", "比較", 'b' }, { "logic", "邏輯運算", 'b' }, { "hurt", "本幀受到傷害", 'b' },
			{ "const", "數字", 'n' },
			{ "bin", "四則運算", 'm' }, { "dist", "距離", 'n' }, { "comp", "座標分量", 'n' }, { "var", "取變數", 'n' },
			{ "gen", "目前世代", 'n' },
			{ "coord", "座標", 'v' }, { "epos", "實體位置", 'v' },
		};

		std::string FormatNumber(double Value)
		{
			char Buffer[32];
			std::snprintf(Buffer, sizeof(Buffer), "%g", Value);
			return std::string(Buffer);
		}

		using OptionList = std::vector<std::pair<std::string, std::string>>;
		OptionList Same(const std::vector<std::string>& Values)
		{
			OptionList Out;
			for (const std::string& V : Values) Out.emplace_back(V, V);
			return Out;
		}
	}

	std::vector<ExprChoice> ChoicesFor(char SlotType)
	{
		std::vector<ExprChoice> Exact;
		std::vector<ExprChoice> Converted;
		for (const CalcEntry& E : Calc)
		{
			if (!Accepts(SlotType, E.OutType) || (SlotType == 'm' && E.OutType == 'b'))
			{
				SC_EXIT(SkEdExit, "檔案", "Accepts_SlotType_E_OutType_SlotType_E_OutType");
				continue;
			}
			ExprChoice C;
			C.Key = E.Key;
			C.Label = E.Label;
			C.OutType = E.OutType;
			const bool bExact = E.OutType == SlotType || E.OutType == 'm';
			C.bConvert = !bExact;
			(bExact ? Exact : Converted).push_back(C);
		}
		// 符文（key＝"rune:<Id>"）
		for (const RuneInfo& R : AllRunes())
		{
			if (!Accepts(SlotType, R.Type) || (SlotType == 'm' && R.Type == 'b'))
			{
				SC_EXIT(SkEdExit, "檔案", "Accepts_SlotType_R_Type_SlotType_R_Type");
				continue;
			}
			ExprChoice C;
			C.Key = std::string("rune:") + R.Id;
			C.Label = R.Name;
			C.OutType = R.Type;
			C.bConvert = R.Type != SlotType && !(SlotType == 'm');
			(C.bConvert ? Converted : Exact).push_back(C);
		}
		Exact.insert(Exact.end(), Converted.begin(), Converted.end());
		return Exact;
	}

	ExprPtr MakeExprByKey(const std::string& Key)
	{
		if (Key == "cmp") { SC_EXIT(SkEdExit, "檔案", "Key_cmp"); return MakeCmp(nullptr, "<", nullptr); }
		if (Key == "logic") { SC_EXIT(SkEdExit, "檔案", "Key_logic"); return MakeExpr("and"); }
		if (Key == "hurt") { SC_EXIT(SkEdExit, "檔案", "Key_hurt"); return MakeExpr("hurt"); }
		if (Key == "st") { SC_EXIT(SkEdExit, "檔案", "Key_st"); ExprPtr P = MakeExpr("st"); P->Op = "施加"; return P; }
		if (Key == "const") { SC_EXIT(SkEdExit, "檔案", "Key_const"); return MakeConst(0.0); }
		if (Key == "eattr") { SC_EXIT(SkEdExit, "檔案", "Key_eattr"); return MakeAttr(MakeSelfEntity(), "血量"); }
		if (Key == "bin") { SC_EXIT(SkEdExit, "檔案", "Key_bin"); return MakeBin("＋", nullptr, nullptr); }
		if (Key == "dist") { SC_EXIT(SkEdExit, "檔案", "Key_dist"); return MakeDist(nullptr, nullptr); }
		if (Key == "comp") { SC_EXIT(SkEdExit, "檔案", "Key_comp"); ExprPtr P = MakeExpr("comp"); P->Comp = "x"; return P; }
		if (Key == "var") { SC_EXIT(SkEdExit, "檔案", "Key_var"); return MakeExpr("var"); }
		if (Key == "gen") { SC_EXIT(SkEdExit, "檔案", "Key_gen"); ExprPtr P = MakeExpr("var"); P->Name = "__generation"; return P; }
		if (Key == "nen") { SC_EXIT(SkEdExit, "檔案", "Key_nen"); return MakeNear("敵人", 5.0); }
		if (Key == "npr") { SC_EXIT(SkEdExit, "檔案", "Key_npr"); return MakeNear("投射物", 5.0); }
		if (Key == "coord") { SC_EXIT(SkEdExit, "檔案", "Key_coord"); return MakeCoord(nullptr, nullptr, nullptr); }
		if (Key == "epos") { SC_EXIT(SkEdExit, "檔案", "Key_epos"); return MakeExpr("epos"); }
		if (Key == "self") { SC_EXIT(SkEdExit, "檔案", "Key_self"); return MakeSelfEntity(); }
		if (Key == "nearest") { SC_EXIT(SkEdExit, "檔案", "Key_nearest"); return MakeNearestEntity(0, 10.0); }
		if (Key.rfind("rune:", 0) == 0)
		{
			const std::string Id = Key.substr(5);
			SC_EXIT(SkEdExit, "檔案", "Key_rfind_0_0");
			return FindRune(Id) ? MakeRune(Id, RuneDefaults(Id)) : nullptr;
		}
		return nullptr;
	}

	std::string KindLabel(const Expr& X)
	{
		const std::string& K = X.K;
		if (K == "cmp") { SC_EXIT(SkEdExit, "檔案", "K_cmp"); return "比較"; }
		if (K == "and" || K == "or" || K == "xor" || K == "not") { SC_EXIT(SkEdExit, "檔案", "K_and_K_or_K_xor_K_not"); return "邏輯"; }
		if (K == "hurt") { SC_EXIT(SkEdExit, "檔案", "K_hurt"); return "本幀受到傷害"; }
		if (K == "st") { SC_EXIT(SkEdExit, "檔案", "K_st"); return "狀態事件"; }
		if (K == "const") { SC_EXIT(SkEdExit, "檔案", "K_const"); return "數字"; }
		if (K == "var") { SC_EXIT(SkEdExit, "檔案", "K_var"); return X.Name == "__generation" ? "目前世代" : "取變數"; }
		if (K == "attr") { SC_EXIT(SkEdExit, "檔案", "K_attr"); return "實體屬性"; }
		if (K == "selfent") { SC_EXIT(SkEdExit, "檔案", "K_selfent"); return "自己"; }
		if (K == "nearest") { SC_EXIT(SkEdExit, "檔案", "K_nearest"); return "第 N 近的敵人"; }
		if (K == "bin") { SC_EXIT(SkEdExit, "檔案", "K_bin"); return "四則運算"; }
		if (K == "dist") { SC_EXIT(SkEdExit, "檔案", "K_dist"); return "距離"; }
		if (K == "comp") { SC_EXIT(SkEdExit, "檔案", "K_comp"); return "座標分量"; }
		if (K == "near") { SC_EXIT(SkEdExit, "檔案", "K_near"); return "附近數量"; }
		if (K == "coord") { SC_EXIT(SkEdExit, "檔案", "K_coord"); return "座標"; }
		if (K == "epos") { SC_EXIT(SkEdExit, "檔案", "K_epos"); return "實體位置"; }
		if (K == "rune") { SC_EXIT(SkEdExit, "檔案", "K_rune"); const RuneInfo* R = FindRune(X.Name); return R ? R->Name : X.Name; }
		return K;
	}

	std::string SlotLabel(const Expr& X, size_t SlotIndex)
	{
		const std::string& K = X.K;
		if (K == "cmp" || K == "bin") { SC_EXIT(SkEdExit, "檔案", "K_cmp_K_bin"); return SlotIndex == 0 ? "左" : "右"; }
		if (K == "and" || K == "or" || K == "xor" || K == "not") { SC_EXIT(SkEdExit, "檔案", "K_and_K_or_K_xor_K_not"); return SlotIndex == 0 ? "甲" : "乙"; }
		if (K == "dist" || K == "vop") { SC_EXIT(SkEdExit, "檔案", "K_dist_K_vop"); return SlotIndex == 0 ? "點 A" : "點 B"; }
		if (K == "coord") { SC_EXIT(SkEdExit, "檔案", "K_coord"); return SlotIndex == 0 ? "X" : SlotIndex == 1 ? "Y" : "Z"; }
		if (K == "comp") { SC_EXIT(SkEdExit, "檔案", "K_comp"); return "座標"; }
		return "實體";
	}

	std::vector<ExprField> FieldsOf(const Expr& X)
	{
		std::vector<ExprField> Out;
		auto Number = [&Out](const char* Label, double V) { ExprField F; F.Kind = ExprField::EKind::Number; F.Label = Label; F.Value = FormatNumber(V); Out.push_back(F); };
		auto Text = [&Out](const char* Label, const std::string& V) { ExprField F; F.Kind = ExprField::EKind::Text; F.Label = Label; F.Value = V; Out.push_back(F); };
		auto Option = [&Out](const char* Label, const std::string& V, const OptionList& Opts) { ExprField F; F.Kind = ExprField::EKind::Option; F.Label = Label; F.Value = V; F.Options = Opts; Out.push_back(F); };
		const std::string& K = X.K;
		if (K == "rune")
		{
			for (const RuneParam& P : RuneParams(X))
			{
				ExprField F;
				F.Kind = P.Kind == RuneParamKind::Number ? ExprField::EKind::Number : P.Kind == RuneParamKind::Option ? ExprField::EKind::Option : ExprField::EKind::Text;
				F.Label = P.Label; F.Value = P.Value; F.Options = P.Options;
				Out.push_back(F);
			}
			SC_EXIT(SkEdExit, "檔案", "K");
			return Out;
		}
		if (K == "const") Number("數值", X.Value);
		else if (K == "var") Text("變數名稱", X.Name);
		else if (K == "cmp") Option("比較", X.Op, Same({ "<", "≤", "＝", "≥", ">", "≠" }));
		else if (K == "and" || K == "or" || K == "xor" || K == "not") Option("邏輯", K, { { "and", "且" }, { "or", "或" }, { "xor", "互斥或" }, { "not", "非" } });
		else if (K == "bin") Option("運算", X.Op, Same({ "＋", "－", "×", "÷" }));
		else if (K == "comp") Option("分量", X.Comp, Same({ "x", "y", "z" }));
		else if (K == "near") { Number("半徑", X.Radius); Option("對象", X.What, Same({ "敵人", "投射物" })); }
		else if (K == "nearest") { Number("第幾近（0 最近）", static_cast<double>(X.Index)); Number("半徑", X.Radius); }
		else if (K == "attr") Option("屬性", X.Name, Same({ "血量", "最大血量", "魔力", "攻擊力", "防禦力", "移動速度", "位置", "面向" }));
		else if (K == "st") { Text("狀態", X.Name); Option("事件", X.Op, Same({ "施加", "解除" })); }
		return Out;
	}

	bool SetField(Expr& X, size_t Index, const std::string& Value)
	{
		const std::vector<ExprField> Fields = FieldsOf(X);
		if (Index >= Fields.size())
		{
			SC_EXIT(SkEdExit, "檔案", "Index_Fields_size");
			return false;
		}
		const ExprField& F = Fields[Index];
		double Parsed = 0.0;
		if (F.Kind == ExprField::EKind::Number)
		{
			char* End = nullptr;
			Parsed = std::strtod(Value.c_str(), &End);
			if (Value.empty() || End == Value.c_str() || *End != '\0')
			{
				SC_EXIT(SkEdExit, "檔案", "Value_empty_End_Value_c_str_End");
				return false;
			}
		}
		else if (F.Kind == ExprField::EKind::Option)
		{
			const bool bFound = std::any_of(F.Options.begin(), F.Options.end(), [&Value](const std::pair<std::string, std::string>& O) { return O.first == Value; });
			if (!bFound)
			{
				SC_EXIT(SkEdExit, "檔案", "bFound");
				return false;
			}
		}
		const std::string& K = X.K;
		if (K == "rune")
		{
			const std::vector<RuneParam> Ps = RuneParams(X);
			SC_EXIT(SkEdExit, "檔案", "K");
			return Index < Ps.size() && SetRuneParam(X, Ps[Index].Key, Value);
		}
		if (K == "const") X.Value = Parsed;
		else if (K == "var") X.Name = Value;
		else if (K == "cmp" || K == "bin") X.Op = Value;
		else if (K == "and" || K == "or" || K == "xor" || K == "not")
		{
			X.K = Value;
			if (Value == "not")
			{
				X.B = nullptr;   // 「非」只有一個運算元
			}
		}
		else if (K == "comp") X.Comp = Value;
		else if (K == "near") { if (Index == 0) X.Radius = Parsed; else X.What = Value; }
		else if (K == "nearest") { if (Index == 0) X.Index = static_cast<int>(Parsed); else X.Radius = Parsed; }
		else if (K == "attr") X.Name = Value;
		else if (K == "st") { if (Index == 0) X.Name = Value; else X.Op = Value; }
		else return false;
		return true;
	}
}
