#include "SkEdExprEdit.h"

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
		// 與網頁原型的 CALC 相同順序（外加「數字」與「自己／第 N 近的敵人」）
		const CalcEntry Calc[] = {
			{ "cmp", "比較", 'b' }, { "logic", "邏輯運算", 'b' }, { "hurt", "本幀受到傷害", 'b' }, { "st", "狀態剛施加／解除", 'b' },
			{ "const", "數字", 'n' },
			{ "eattr", "實體屬性", 'n' }, { "bin", "四則運算", 'm' }, { "dist", "距離", 'n' }, { "comp", "座標分量", 'n' }, { "var", "取變數", 'n' },
			{ "nen", "附近敵人數量", 'n' }, { "npr", "附近投射物數量", 'n' }, { "gen", "目前世代", 'n' },
			{ "coord", "座標", 'v' }, { "epos", "實體位置", 'v' },
			{ "self", "自己", 'e' }, { "nearest", "第 N 近的敵人", 'e' },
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
		Exact.insert(Exact.end(), Converted.begin(), Converted.end());
		return Exact;
	}

	ExprPtr MakeExprByKey(const std::string& Key)
	{
		if (Key == "cmp") return MakeCmp(nullptr, "<", nullptr);
		if (Key == "logic") return MakeExpr("and");
		if (Key == "hurt") return MakeExpr("hurt");
		if (Key == "st") { ExprPtr P = MakeExpr("st"); P->Op = "施加"; return P; }
		if (Key == "const") return MakeConst(0.0);
		if (Key == "eattr") return MakeAttr(MakeSelfEntity(), "血量");
		if (Key == "bin") return MakeBin("＋", nullptr, nullptr);
		if (Key == "dist") return MakeDist(nullptr, nullptr);
		if (Key == "comp") { ExprPtr P = MakeExpr("comp"); P->Comp = "x"; return P; }
		if (Key == "var") return MakeExpr("var");
		if (Key == "gen") { ExprPtr P = MakeExpr("var"); P->Name = "__generation"; return P; }   // 目前世代：預設的變數（執行端在投射物的定義圖騰開始時寫入）
		if (Key == "nen") return MakeNear("敵人", 5.0);
		if (Key == "npr") return MakeNear("投射物", 5.0);
		if (Key == "coord") return MakeCoord(nullptr, nullptr, nullptr);
		if (Key == "epos") return MakeExpr("epos");
		if (Key == "self") return MakeSelfEntity();
		if (Key == "nearest") return MakeNearestEntity(0, 10.0);
		return nullptr;
	}

	std::string KindLabel(const Expr& X)
	{
		const std::string& K = X.K;
		if (K == "cmp") return "比較";
		if (K == "and" || K == "or" || K == "xor" || K == "not") return "邏輯";
		if (K == "hurt") return "本幀受到傷害";
		if (K == "st") return "狀態事件";
		if (K == "const") return "數字";
		if (K == "var") return X.Name == "__generation" ? "目前世代" : "取變數";
		if (K == "attr") return "實體屬性";
		if (K == "selfent") return "自己";
		if (K == "nearest") return "第 N 近的敵人";
		if (K == "bin") return "四則運算";
		if (K == "dist") return "距離";
		if (K == "comp") return "座標分量";
		if (K == "near") return "附近數量";
		if (K == "coord") return "座標";
		if (K == "epos") return "實體位置";
		return K;
	}

	std::string SlotLabel(const Expr& X, size_t SlotIndex)
	{
		const std::string& K = X.K;
		if (K == "cmp" || K == "bin") return SlotIndex == 0 ? "左" : "右";
		if (K == "and" || K == "or" || K == "xor" || K == "not") return SlotIndex == 0 ? "甲" : "乙";
		if (K == "dist" || K == "vop") return SlotIndex == 0 ? "點 A" : "點 B";
		if (K == "coord") return SlotIndex == 0 ? "X" : SlotIndex == 1 ? "Y" : "Z";
		if (K == "comp") return "座標";
		return "實體";
	}

	std::vector<ExprField> FieldsOf(const Expr& X)
	{
		std::vector<ExprField> Out;
		auto Number = [&Out](const char* Label, double V) { ExprField F; F.Kind = ExprField::EKind::Number; F.Label = Label; F.Value = FormatNumber(V); Out.push_back(F); };
		auto Text = [&Out](const char* Label, const std::string& V) { ExprField F; F.Kind = ExprField::EKind::Text; F.Label = Label; F.Value = V; Out.push_back(F); };
		auto Option = [&Out](const char* Label, const std::string& V, const OptionList& Opts) { ExprField F; F.Kind = ExprField::EKind::Option; F.Label = Label; F.Value = V; F.Options = Opts; Out.push_back(F); };
		const std::string& K = X.K;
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
				return false;
			}
		}
		else if (F.Kind == ExprField::EKind::Option)
		{
			const bool bFound = std::any_of(F.Options.begin(), F.Options.end(), [&Value](const std::pair<std::string, std::string>& O) { return O.first == Value; });
			if (!bFound)
			{
				return false;
			}
		}
		const std::string& K = X.K;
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
