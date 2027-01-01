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
			{ "rune_combo_gap", "打擊間隔（秒）", 'n', "", "" },
			{ "rune_depth_value", "地下深度", 'n', "kind", "" },
			{ "rune_weather_value", "天氣數值", 'n', "kind", "" },
			{ "rune_beat_streak", "連續準拍數", 'n', "bpm,tolerance", "" },
			{ "rune_loop_index", "迴圈第幾輪", 'n', "", "" },
			{ "rune_cast_time", "技能已執行秒數", 'n', "", "" },
			{ "rune_game_time", "遊戲時間", 'n', "kind", "" },
			{ "rune_status_stacks", "狀態層數", 'n', "subject,nth,radius,status", "status" },
			{ "rune_height", "離地高度", 'n', "subject,nth,radius", "" },
			{ "rune_hurt_amount", "本幀受傷量", 'n', "", "" },
			{ "rune_random", "隨機數", 'n', "min,max", "" },
			// 座標
			{ "rune_aim_point", "準心命中點", 'v', "max_dist", "" },
			{ "rune_anchor", "錨點", 'v', "", "" },
			// 條件
			{ "rune_flag", "狀態旗標", 'b', "subject,nth,radius,flag", "" },
			{ "rune_on_beat", "準拍打擊", 'b', "bpm,tolerance", "" },
			{ "rune_weather", "目前天氣", 'b', "weather", "" },
			{ "rune_depth_band", "所在深度層", 'b', "band", "" },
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
		using OptList = std::vector<std::pair<std::string, std::string>>;

		OptList SubjectOptions(const std::string& RuneId)
		{
			if (RuneId == "rune_entity")
			{
				return { { "self", "自己" }, { "nearest", "最近敵人" } };
			}
			return { { "self", "自己" }, { "nearest", "最近敵人" }, { "eye_enemy", "眼前敵人" }, { "locked", "當前鎖定目標" }, { "attacker", "攻擊者" },
				{ "ally", "友方（任一）" }, { "enemy", "敵方（任一）" }, { "any", "任意（任一）" } };
		}

		// 這個符文的這個參數：種類、標籤、選項。回傳 false＝沒有這個參數
		bool ParamSpec(const std::string& RuneId, const std::string& Key, RuneParamKind& Kind, std::string& Label, OptList& Opts)
		{
			Opts.clear();
			if (Key == "subject" || Key == "subject_b")
			{
				Kind = RuneParamKind::Option; Label = Key == "subject" ? "對象" : "對象乙"; Opts = SubjectOptions(RuneId);
				if (RuneId == "rune_same" && Key == "subject") { Label = "對象甲"; }
				return true;
			}
			if (Key == "filter") { Kind = RuneParamKind::Option; Label = "對象"; Opts = { { "any", "實體" }, { "ally", "友方" }, { "enemy", "敵方" } }; return true; }
			if (Key == "attr")
			{
				Kind = RuneParamKind::Option; Label = "屬性";
				Opts = { { "hp", "血量" }, { "maxhp", "最大血量" }, { "mp", "魔力" }, { "maxmp", "最大魔力" }, { "attack", "攻擊力" }, { "defense", "防禦力" },
					{ "speed", "移動速度" }, { "pos", "位置" }, { "facing", "面向" } };
				return true;
			}
			if (Key == "emotion")
			{
				Kind = RuneParamKind::Option; Label = "情緒";
				Opts = { { "joy", "喜" }, { "disgust", "厭" }, { "pleasure", "樂" }, { "sorrow", "哀" }, { "excitement", "興" }, { "fear", "懼" }, { "anger", "怒" }, { "apathy", "漠" } };
				return true;
			}
			if (Key == "flag")
			{
				Kind = RuneParamKind::Option; Label = "旗標";
				Opts = { { "air", "在空中" }, { "water", "在水中" }, { "ground", "在地面" }, { "day", "白天" }, { "night", "夜晚" } };
				return true;
			}
			if (Key == "mode") { Kind = RuneParamKind::Option; Label = "模式"; Opts = { { "has", "持有中" }, { "applied", "剛施加" }, { "removed", "剛解除" } }; return true; }
			if (Key == "where") { Kind = RuneParamKind::Option; Label = "位置"; Opts = { { "any", "任一" }, { "hand", "手持" }, { "bag", "背包" } }; return true; }
			if (Key == "kind" && RuneId == "rune_depth_value")
			{
				Kind = RuneParamKind::Option; Label = "數值";
				Opts = { { "depth_units", "低於自然地表幾格（地表以上為負）" }, { "fraction", "深度比例（0＝世界頂、1＝世界底）" }, { "blend", "地下程度（0＝地表、1＝完全在地下，平滑）" } };
				return true;
			}
			if (Key == "kind" && RuneId == "rune_weather_value")
			{
				Kind = RuneParamKind::Option; Label = "數值";
				Opts = { { "temperature", "氣溫（°C）" }, { "wind_speed", "風速（格／秒）" }, { "wind_dir", "風向（度，0＝北風）" }, { "humidity", "濕度（0～1）" }, { "uv", "紫外線指數" }, { "aqi", "空氣品質指數" }, { "rain_chance", "降雨機率（%）" }, { "intensity", "天氣強度（0～1）" }, { "visibility", "能見度（0～1）" } };
				return true;
			}
			if (Key == "kind" && RuneId == "rune_game_time") { Kind = RuneParamKind::Option; Label = "種類"; Opts = { { "hour", "時（0～24）" }, { "day", "第幾天" } }; return true; }
			if (Key == "item" && RuneId == "rune_same") { Kind = RuneParamKind::Option; Label = "比對項目"; Opts = { { "element", "元素" }, { "weapon", "武器類別" }, { "kind", "實體種類" } }; return true; }
			if (Key == "nth") { Kind = RuneParamKind::Number; Label = "第幾近（0 最近）"; return true; }
			if (Key == "radius") { Kind = RuneParamKind::Number; Label = "半徑（格）"; return true; }
			if (Key == "max_dist") { Kind = RuneParamKind::Number; Label = "最大距離（格）"; return true; }
			if (Key == "bpm") { Kind = RuneParamKind::Number; Label = "每分鐘拍數（BPM）"; return true; }
			if (Key == "tolerance") { Kind = RuneParamKind::Number; Label = "容許誤差（%）"; return true; }
			if (Key == "min") { Kind = RuneParamKind::Number; Label = "最小"; return true; }
			if (Key == "max") { Kind = RuneParamKind::Number; Label = "最大"; return true; }
			Kind = RuneParamKind::Text;
			if (Key == "status") { Label = "狀態"; return true; }
			if (Key == "weather") { Label = "天氣 Id 或標籤"; return true; }
			if (Key == "band") { Label = "深度帶 Id 或標籤（surface＝地表）"; return true; }
			if (Key == "energy_class") { Label = "能量類別"; return true; }
			if (Key == "weapon_class") { Label = "武器類別"; return true; }
			if (Key == "element") { Label = "元素"; return true; }
			if (Key == "material") { Label = "材質"; return true; }
			if (Key == "item") { Label = "物品"; return true; }
			if (Key == "kind") { Label = "實體種類"; return true; }
			if (Key == "action") { Label = "動作或類別"; return true; }
			if (Key == "mark") { Label = "標記"; return true; }
			if (Key == "name") { Label = "名稱"; return true; }
			return false;
		}
	}

	std::map<std::string, std::string> RuneDefaults(const std::string& Id)
	{
		std::map<std::string, std::string> P;
		const RuneInfo* R = FindRune(Id);
		if (!R)
		{
			return P;
		}
		for (const std::string& Key : Split(R->ParamOrder))
		{
			RuneParamKind Kind = RuneParamKind::Text;
			std::string Label;
			OptList Opts;
			if (!ParamSpec(Id, Key, Kind, Label, Opts))
			{
				continue;
			}
			if (Kind == RuneParamKind::Option && !Opts.empty())
			{
				P[Key] = Opts.front().first;
			}
			else if (Kind == RuneParamKind::Number)
			{
				P[Key] = Key == "radius" ? "10" : Key == "max_dist" ? "30" : Key == "max" ? "1" : Key == "bpm" ? "120" : Key == "tolerance" ? "15" : "0";
			}
		}
		return P;
	}

	std::vector<RuneParam> RuneParams(const Expr& X)
	{
		std::vector<RuneParam> Out;
		const RuneInfo* R = X.K == "rune" ? FindRune(X.Name) : nullptr;
		if (!R)
		{
			return Out;
		}
		const std::map<std::string, std::string> Defaults = RuneDefaults(X.Name);
		const bool bHasSubject = std::string(R->ParamOrder).rfind("subject", 0) == 0;
		const std::string Subject = Param(&X, "subject").empty() ? std::string("self") : Param(&X, "subject");
		for (const std::string& Key : Split(R->ParamOrder))
		{
			if (bHasSubject && (Key == "nth" || Key == "radius") && Subject != "nearest")
			{
				continue;   // 只有「最近敵人」才需要第幾近與半徑
			}
			RuneParam P;
			P.Key = Key;
			if (!ParamSpec(X.Name, Key, P.Kind, P.Label, P.Options))
			{
				continue;
			}
			const auto It = X.Params.find(Key);
			if (It != X.Params.end())
			{
				P.Value = It->second;
			}
			else
			{
				const auto D = Defaults.find(Key);
				P.Value = D == Defaults.end() ? std::string() : D->second;
			}
			Out.push_back(P);
		}
		return Out;
	}

	bool SetRuneParam(Expr& X, const std::string& Key, const std::string& Value)
	{
		RuneParamKind Kind = RuneParamKind::Text;
		std::string Label;
		OptList Opts;
		if (X.K != "rune" || !FindRune(X.Name) || !ParamSpec(X.Name, Key, Kind, Label, Opts))
		{
			return false;
		}
		if (Kind == RuneParamKind::Option)
		{
			bool bFound = false;
			for (const auto& O : Opts)
			{
				bFound = bFound || O.first == Value;
			}
			if (!bFound)
			{
				return false;
			}
			X.Params[Key] = Value;
			return true;
		}
		if (Kind == RuneParamKind::Number)
		{
			char* End = nullptr;
			const double V = std::strtod(Value.c_str(), &End);
			if (Value.empty() || End == Value.c_str() || *End != '\0')
			{
				return false;
			}
			X.Params[Key] = Num(V);
			return true;
		}
		X.Params[Key] = Value;
		return true;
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
