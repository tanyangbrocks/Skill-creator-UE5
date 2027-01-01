#include "SkEdRunes.h"

#include <cstdio>
#include <cstdlib>

namespace SkEd
{
	namespace
	{
		std::vector<std::string> Split(const std::string& S)
		{
			std::vector<std::string> Out;
			std::string Cur;
			for (const char C : S)
			{
				if (C == ',')
				{
					if (!Cur.empty())
					{
						Out.push_back(Cur);
					}
					Cur.clear();
				}
				else
				{
					Cur.push_back(C);
				}
			}
			if (!Cur.empty())
			{
				Out.push_back(Cur);
			}
			return Out;
		}

		const char* SubjectName(const std::string& S)
		{
			if (S == "self") return "自己";
			if (S == "nearest") return "最近敵人";
			if (S == "eye_enemy") return "眼前敵人";
			if (S == "locked") return "當前鎖定目標";
			if (S == "attacker") return "攻擊者";
			if (S == "ally") return "友方";
			if (S == "enemy") return "敵方";
			if (S == "any") return "任意";
			return nullptr;
		}
		const char* AttrName(const std::string& S)
		{
			if (S == "hp") return "血量";
			if (S == "maxhp") return "最大血量";
			if (S == "mp") return "魔力";
			if (S == "maxmp") return "最大魔力";
			if (S == "attack") return "攻擊力";
			if (S == "defense") return "防禦力";
			if (S == "speed") return "移動速度";
			if (S == "pos") return "位置";
			if (S == "facing") return "面向";
			return nullptr;
		}
		const char* EmotionName(const std::string& S)
		{
			if (S == "joy") return "喜";
			if (S == "disgust") return "厭";
			if (S == "pleasure") return "樂";
			if (S == "sorrow") return "哀";
			if (S == "excitement") return "興";
			if (S == "fear") return "懼";
			if (S == "anger") return "怒";
			if (S == "apathy") return "漠";
			return nullptr;
		}
		std::string Param(const Expr* X, const char* Key)
		{
			const auto It = X->Params.find(Key);
			return It == X->Params.end() ? std::string() : It->second;
		}
		std::string Num(double V)
		{
			char Buf[32];
			std::snprintf(Buf, sizeof(Buf), "%g", V);
			return std::string(Buf);
		}
	}

	const std::vector<RuneInfo>& AllRunes()
	{
		static const std::vector<RuneInfo> L = {
			// 實體
			{ "rune_entity", "實體對象", 'e', "subject,nth,radius", "" },
			{ "rune_eye_enemy", "眼前敵人", 'e', "max_dist", "" },
			{ "rune_locked", "當前鎖定目標", 'e', "", "" },
			{ "rune_attacker", "攻擊者", 'e', "", "" },
			{ "rune_any", "任意", 'e', "filter", "" },
			// 數值
			{ "rune_attr", "實體屬性", 'n', "subject,nth,radius,attr", "" },
			{ "rune_near_count", "附近敵人數量", 'n', "radius", "" },
			{ "rune_near_projectile_count", "附近投射物數量", 'n', "radius", "" },
			{ "rune_emotion", "情緒值", 'n', "emotion", "" },
			{ "rune_energy", "能量剩餘", 'n', "energy_class", "energy_class" },
			{ "rune_combo", "連擊數", 'n', "", "" },
			{ "rune_loop_index", "迴圈第幾輪", 'n', "", "" },
			{ "rune_cast_time", "技能已執行秒數", 'n', "", "" },
			{ "rune_game_time", "遊戲時間", 'n', "kind", "" },
			{ "rune_status_stacks", "狀態層數", 'n', "subject,nth,radius,status", "status" },
			{ "rune_height", "離地高度", 'n', "subject,nth,radius", "" },
			{ "rune_hurt_amount", "本幀受傷量", 'n', "", "" },
			{ "rune_random", "隨機數", 'n', "min,max", "" },
			// 座標
			{ "rune_aim_point", "準心命中點", 'v', "max_dist", "" },
			{ "rune_anchor", "錨點", 'v', "name", "name" },
			// 條件
			{ "rune_flag", "狀態旗標", 'b', "subject,nth,radius,flag", "" },
			{ "rune_status", "實體狀態", 'b', "subject,nth,radius,status,mode", "status" },
			{ "rune_weapon", "持有武器類別", 'b', "subject,nth,radius,weapon_class", "weapon_class" },
			{ "rune_element", "身上附著元素", 'b', "subject,nth,radius,element", "element" },
			{ "rune_material", "腳下材質", 'b', "subject,nth,radius,material", "material" },
			{ "rune_skill_energy", "本技能能量類別", 'b', "energy_class", "energy_class" },
			{ "rune_item", "持有物品", 'b', "subject,nth,radius,item,where", "item" },
			{ "rune_kind", "實體種類", 'b', "subject,nth,radius,kind", "kind" },
			{ "rune_same", "比對相同", 'b', "subject,subject_b,item", "" },
			{ "rune_action", "實體行為", 'b', "subject,nth,radius,action", "action" },
			{ "rune_mark", "實體標記", 'b', "subject,nth,radius,mark", "mark" },
		};
		return L;
	}

	const RuneInfo* FindRune(const std::string& Id)
	{
		for (const RuneInfo& R : AllRunes())
		{
			if (Id == R.Id)
			{
				return &R;
			}
		}
		return nullptr;
	}

	ExprPtr MakeRune(const std::string& Id, const std::map<std::string, std::string>& Params)
	{
		ExprPtr P = MakeExpr("rune");
		P->Name = Id;
		P->Params = Params;
		return P;
	}

	char RuneType(const Expr* X)
	{
		if (!X || X->K != "rune")
		{
			return 0;
		}
		const RuneInfo* R = FindRune(X->Name);
		if (!R)
		{
			return 0;
		}
		if (X->Name == "rune_attr")
		{
			const std::string Attr = Param(X, "attr");
			return (Attr == "pos" || Attr == "facing") ? 'v' : 'n';
		}
		return R->Type;
	}

	bool RuneMissingRequired(const Expr* X)
	{
		const RuneInfo* R = (X && X->K == "rune") ? FindRune(X->Name) : nullptr;
		if (!R)
		{
			return false;
		}
		for (const std::string& Key : Split(R->Required))
		{
			if (Param(X, Key.c_str()).empty())
			{
				return true;
			}
		}
		return false;
	}

	bool IsMultiSubject(const std::string& Subject)
	{
		return Subject == "ally" || Subject == "enemy" || Subject == "any";
	}

	bool RuneUsesMultiSubject(const Expr* X)
	{
		if (!X || X->K != "rune")
		{
			return false;
		}
		return X->Name == "rune_any" || IsMultiSubject(Param(X, "subject")) || IsMultiSubject(Param(X, "subject_b"));
	}

	std::string RuneText(const Expr* X)
	{
		const RuneInfo* R = (X && X->K == "rune") ? FindRune(X->Name) : nullptr;
		if (!R)
		{
			return X ? X->Name : std::string("？");
		}
		const std::string Subject = Param(X, "subject").empty() && std::string(R->ParamOrder).rfind("subject", 0) == 0 ? std::string("self") : Param(X, "subject");
		std::string SubjectText;
		if (const char* S = SubjectName(Subject))
		{
			SubjectText = S;
			if (Subject == "nearest")
			{
				SubjectText = "第 " + std::to_string(std::atoi(Param(X, "nth").c_str()) + 1) + " 近的敵人";
			}
		}
		if (X->Name == "rune_attr")
		{
			const char* A = AttrName(Param(X, "attr").empty() ? std::string("hp") : Param(X, "attr"));
			return SubjectText + "的" + (A ? A : "？");
		}
		if (X->Name == "rune_emotion")
		{
			const char* E = EmotionName(Param(X, "emotion").empty() ? std::string("joy") : Param(X, "emotion"));
			return std::string("情緒值（") + (E ? E : "？") + "）";
		}
		if (X->Name == "rune_any")
		{
			const std::string F = Param(X, "filter");
			return std::string("任意") + (F == "ally" ? "友方" : F == "enemy" ? "敵方" : "實體");
		}
		std::string Out = R->Name;
		std::string Detail;
		for (const std::string& Key : Split(R->ParamOrder))
		{
			if (Key == "subject")
			{
				Detail += SubjectText + "、";
				continue;
			}
			if (Key == "subject_b")
			{
				const char* B = SubjectName(Param(X, "subject_b").empty() ? std::string("self") : Param(X, "subject_b"));
				Detail += std::string(B ? B : "？") + "、";
				continue;
			}
			if (Key == "nth" || Key == "radius")
			{
				if (!std::string(R->ParamOrder).empty() && std::string(R->ParamOrder).rfind("subject", 0) == 0)
				{
					continue;   // 有對象的符文：第幾近、半徑屬於「最近敵人」，已寫進對象文字
				}
			}
			const std::string V = Param(X, Key.c_str());
			if (!V.empty())
			{
				Detail += V + "、";
			}
		}
		if (!Detail.empty())
		{
			Detail.erase(Detail.size() - std::string("、").size());
			Out += "（" + Detail + "）";
		}
		return Out;
	}

	namespace
	{
		const char* AttrKeyOf(const std::string& Name)
		{
			if (Name == "血量") return "hp";
			if (Name == "最大血量") return "maxhp";
			if (Name == "魔力") return "mp";
			if (Name == "攻擊力") return "attack";
			if (Name == "防禦力") return "defense";
			if (Name == "移動速度") return "speed";
			if (Name == "位置") return "pos";
			if (Name == "面向") return "facing";
			return nullptr;
		}

		// 把「實體」舊種類轉成符文對象參數；轉不了回 false
		bool SubjectParams(const Expr* E, std::map<std::string, std::string>& Out)
		{
			if (!E)
			{
				return false;
			}
			if (E->K == "selfent")
			{
				Out["subject"] = "self";
				return true;
			}
			if (E->K == "nearest")
			{
				Out["subject"] = "nearest";
				Out["nth"] = Num(E->Index);
				Out["radius"] = Num(E->Radius);
				return true;
			}
			return false;
		}

		ExprPtr Migrate(const ExprPtr& X)
		{
			if (!X)
			{
				return nullptr;
			}
			if (X->K == "attr")
			{
				const char* Key = AttrKeyOf(X->Name);
				std::map<std::string, std::string> P;
				if (Key && SubjectParams(X->E.get(), P))
				{
					P["attr"] = Key;
					return MakeRune("rune_attr", P);
				}
			}
			else if (X->K == "selfent" || X->K == "nearest")
			{
				std::map<std::string, std::string> P;
				if (SubjectParams(X.get(), P))
				{
					return MakeRune("rune_entity", P);
				}
			}
			else if (X->K == "near")
			{
				return MakeRune(X->What == "投射物" ? "rune_near_projectile_count" : "rune_near_count", { { "radius", Num(X->Radius) } });
			}
			else if (X->K == "st")
			{
				return MakeRune("rune_status", { { "subject", "self" }, { "status", X->Name }, { "mode", X->Op == "解除" ? "removed" : "applied" } });
			}
			// 其他種類：複製這一層，子樹逐一轉換
			ExprPtr P = std::make_shared<Expr>(*X);
			P->A = Migrate(X->A);
			P->B = Migrate(X->B);
			P->E = Migrate(X->E);
			P->S = Migrate(X->S);
			P->X = Migrate(X->X);
			P->Y = Migrate(X->Y);
			P->Z = Migrate(X->Z);
			return P;
		}
	}

	ExprPtr MigrateToRunes(const ExprPtr& Source)
	{
		return Migrate(Source);
	}
}
