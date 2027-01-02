#include "SkEdValidate.h"
#include "DiagLog.h"

#include <algorithm>
#include <map>
#include <set>

namespace SkEd
{
	namespace
	{
		const Content* ContentOf(const Graph& G, int Id)
		{
			auto It = G.Contents.find(Id);
			return It == G.Contents.end() ? nullptr : &It->second;
		}

		void DescribeChain(const Graph& G, const ISkEdCatalog& Catalog, int Id, int Depth, std::vector<std::pair<int, std::string>>& Out, std::set<int>& Seen)
		{
			const Node* N = G.FindNode(Id);
			if (!N || Seen.count(Id))
			{
				SC_EXIT(SkEdExit, "檔案", "N_Seen_count_Id");
				return;
			}
			Seen.insert(Id);
			const Content* C = ContentOf(G, Id);
			auto Sub = [&](const std::string& Port, int SubDepth)
			{
				auto It = N->Ports.find(Port);
				if (It != N->Ports.end())
				{
					DescribeChain(G, Catalog, It->second, SubDepth, Out, Seen);
				}
			};
			if (N->Structure == "If")
			{
				Out.push_back({ Depth, "如果（" + (C && C->Cond ? ExprText(C->Cond.get()) : std::string("條件")) + "）條件成立時：" });
				Sub("Then", Depth + 1);
				Out.push_back({ Depth, "否則：" });
				Sub("Else", Depth + 1);
				Sub("After", Depth);
			}
			else if (N->Structure == "Execute" && C)
			{
				for (const Act& A : C->Actions)
				{
					const CatalogAction* Def = Catalog.FindAction(A.Id);
					std::string Line = Def ? Def->Name : A.Id;
					if (Def)
					{
						for (const CatalogOption& Opt : Def->Options)
						{
							if (Opt.Value == A.Option)
							{
								Line += "·" + Opt.Name;
							}
						}
					}
					if (!A.Mods.empty())
					{
						Line += "（";
						for (size_t I = 0; I < A.Mods.size(); I++)
						{
							Line += (I ? "、" : "") + ModText(A.Mods[I], Catalog);
						}
						Line += "）";
					}
					Out.push_back({ Depth, "· " + Line });
				}
				Sub("After", Depth);
			}
			else if (N->Structure == "Repeat")
			{
				std::string What = N->Mode == "Count" ? std::to_string(N->Count) + " 次" : N->Mode == "ForEachNearby" ? "對每個附近敵人" : N->Mode == "While" ? "條件成立時" : "直到條件";
				Out.push_back({ Depth, "重複（" + What + "）：" });
				Sub("Body", Depth + 1);
				Sub("After", Depth);
			}
			else if (N->Structure == "Branch" || N->Structure == "Choice")
			{
				Out.push_back({ Depth, N->Structure == "Branch" ? "分流：" : "玩家選一支：" });
				for (int I = 0; I < N->Arms; I++)
				{
					Out.push_back({ Depth + 1, "第 " + std::to_string(I + 1) + " 支：" });
					Sub("Arm" + std::to_string(I), Depth + 2);
				}
				Sub("After", Depth);
			}
		}
	}

	bool HasErrors(const std::vector<Issue>& Issues)
	{
		for (const Issue& I : Issues)
		{
			if (I.Severity == 'e')
			{
				SC_EXIT(SkEdExit, "檔案", "I_Severity");
				return true;
			}
		}
		return false;
	}

	std::vector<Issue> ValidateGraph(const Graph& G, const ISkEdCatalog& Catalog, int ManaTypeLimit)
	{
		(void)Catalog;
		std::vector<Issue> Issues;
		const std::set<int> Active = ActiveNodes(G);
		int EnergyCount = 0;
		for (const Node& N : G.Nodes)
		{
			if (N.Kind == "Energy")
			{
				EnergyCount++;
			}
		}
		for (const auto& Entry : G.Contents)
		{
			const std::vector<Act>& Acts = Entry.second.Actions;
			for (size_t I = 0; I < Acts.size(); ++I)
			{
				if (Acts[I].Id == "act_attach_mark" && (I == 0 || Acts[I - 1].Id.rfind("flow_", 0) == 0))
				{
					Issues.push_back({ 'e', Entry.first, "「使前一個動作附加標記」要接在一個動作之後（前面不能沒有動作，也不能是流程動作）" });
				}
			}
		}
		// 施放形式／投射物形式每個動作只能有一個（2026-12-31）
		for (const auto& Entry : G.Contents)
		{
			for (const Act& A : Entry.second.Actions)
			{
				int TechForms = 0, ProjForms = 0;
				for (const Mod& M : A.Mods)
				{
					TechForms += M.Id == "tech_form" ? 1 : 0;
					ProjForms += M.Id == "proj_form" ? 1 : 0;
				}
				for (const Mod& M : A.Mods)
				{
					const bool bPreset = M.Params.count("mode") == 0 || M.Params.at("mode") == "preset";
					if (M.Id == "tech_custom_path" && bPreset && M.Text.empty())
						Issues.push_back({ 'w', Entry.first, "「自訂路徑」（預先設置）還沒畫路徑，會照預設路徑發動" });
				}
				if (TechForms > 1) Issues.push_back({ 'e', Entry.first, "一個戰技只能有一個「改變施放形式」" });
				if (ProjForms > 1) Issues.push_back({ 'e', Entry.first, "一個投射物只能有一個「改變投射物形式」" });
			}
		}
		// 定義圖騰與呼叫（2026-12-31 規則）：容器名字與「呼叫」的名字同一個命名空間，同一技能整構內不可重名；
		// 定義圖騰從選單選名字，沒有任何呼叫就沒有作用（警告）
		{
			std::map<std::string, int> ContainerCount;
			std::set<std::string> CallNameSet;
			for (const auto& Entry : G.Contents)
			{
				for (const Act& A : Entry.second.Actions)
				{
					if (A.Id == "flow_call" && !A.Param.empty())
					{
						CallNameSet.insert(A.Param);
					}
					for (const Mod& M : A.Mods)
					{
						if (M.Id != "green_call_container")
						{
							SC_EXIT(SkEdExit, "檔案", "M_Id");
							continue;
						}
						if (M.Text.empty())
						{
							Issues.push_back({ 'w', Entry.first, "「呼叫此容器」還沒有命名；沒命名就不會出現在定義圖騰的選單" });
						}
						else
						{
							ContainerCount[M.Text]++;
						}
					}
				}
			}
			for (const auto& KV : ContainerCount)
			{
				if (KV.second > 1 || CallNameSet.count(KV.first))
				{
					Issues.push_back({ 'e', 0, "名字「" + KV.first + "」重複：容器名字與呼叫的名字同一個命名空間，不能重名" });
				}
			}
			for (const Node& N : G.Nodes)
			{
				if (N.Kind == "Define" && !N.Name.empty() && !ContainerCount.count(N.Name) && !CallNameSet.count(N.Name))
				{
					Issues.push_back({ 'w', N.Id, "定義圖騰「" + N.Name + "」沒有任何呼叫，不會有作用" });
				}
			}
		}
		if (!EnergyCount)
		{
			Issues.push_back({ 'e', 0, "沒有能量圖騰：技能要有至少一個能量圖騰當入口" });
		}
		else
		{
			const Node* Entry = G.FindNode(G.Entry);
			if (!Entry || Entry->Kind != "Energy")
			{
				Issues.push_back({ 'e', 0, "沒有入口，或入口不是能量圖騰" });
			}
		}
		std::set<std::string> AllMana;
		for (const Node& N : G.Nodes)
		{
			if (N.Kind != "Energy")
			{
				SC_EXIT(SkEdExit, "檔案", "N_Kind");
				continue;
			}
			if (N.Mana.empty())
			{
				Issues.push_back({ 'e', N.Id, "能量圖騰 #" + std::to_string(N.Id) + " 尚未指定 MP 類型" });
			}
			for (const std::string& Key : N.Mana)
			{
				AllMana.insert(Key);
			}
		}
		if (static_cast<int>(AllMana.size()) > ManaTypeLimit)
		{
			Issues.push_back({ 'e', 0, "整個技能用了 " + std::to_string(AllMana.size()) + " 種 MP，上限 " + std::to_string(ManaTypeLimit) });
		}
		std::map<std::string, int> Names;
		for (const Node& N : G.Nodes)
		{
			if (N.Kind != "Define")
			{
				SC_EXIT(SkEdExit, "檔案", "N_Kind");
				continue;
			}
			if (N.Name.empty())
			{
				Issues.push_back({ 'e', N.Id, "定義圖騰 #" + std::to_string(N.Id) + " 沒有名稱" });
			}
			else
			{
				Names[N.Name]++;
			}
		}
		for (const auto& Entry : Names)
		{
			if (Entry.second > 1)
			{
				Issues.push_back({ 'e', 0, "定義圖騰名稱「" + Entry.first + "」重複" });
			}
		}
		// 「改造」圖騰與「段」（2026-12-27）
		{
			int Stages = 1;
			int EntryId = G.Entry;
			if (const Node* Entry = G.FindNode(EntryId))
			{
				auto Mp = Entry->Ports.find("Modify");
				if (Mp != Entry->Ports.end())
				{
					if (const Content* MC = ContentOf(G, Mp->second))
					{
						for (const Mod& M : MC->Mods)
						{
							if (M.Id == "blue_multi") { Stages = M.Points > 1 ? M.Points : 1; }
						}
					}
				}
			}
			std::set<int> SeenStages;
			for (const Node& N : G.Nodes)
			{
				const std::string Tag = "節點 #" + std::to_string(N.Id) + "：";
				const Content* C = ContentOf(G, N.Id);
				if (N.Structure == "Modify" && C)
				{
					for (const Mod& M : C->Mods)
					{
						if (!IsModifyModId(M.Id))
						{
							Issues.push_back({ 'e', N.Id, Tag + "改造圖騰只能放改造類刻印（多段發動、可儲存式、不可打斷、快速取消、宣告窗口、開關切換）" });
						}
					}
				}
				else if (C)
				{
					bool bBad = false;
					for (const Mod& M : C->Mods) { bBad = bBad || IsModifyModId(M.Id); }
					for (const Act& A : C->Actions) { for (const Mod& M : A.Mods) { bBad = bBad || IsModifyModId(M.Id); } }
					if (bBad)
					{
						Issues.push_back({ 'e', N.Id, Tag + "改造刻印只能放在「改造」圖騰裡" });
					}
				}
				if (C)
				{
					auto CheckChant = [&](const Mod& M)
					{
						if (M.Id == "yellow_chant" && (M.Option.empty() || M.Text.empty()))
						{
							Issues.push_back({ 'e', N.Id, Tag + (M.Option.empty() ? "詠唱還沒選模式（輸入詠唱或發聲詠唱）" : "詠唱還沒填咒語內容") });
						}
					};
					for (const Mod& M : C->Mods) { CheckChant(M); }
					for (const Act& A : C->Actions) { for (const Mod& M : A.Mods) { CheckChant(M); } }
				}
				if (N.Kind == "Define" && N.Stage != 0)
				{
					if (N.Stage < 2)
					{
						Issues.push_back({ 'e', N.Id, Tag + "「段」要從第 2 段起算（被改造的那串是第 1 段）" });
					}
					else if (!SeenStages.insert(N.Stage).second)
					{
						Issues.push_back({ 'e', N.Id, Tag + "第 " + std::to_string(N.Stage) + " 段有不只一個定義圖騰" });
					}
					else if (N.Stage > Stages)
					{
						Issues.push_back({ 'w', N.Id, Tag + "標了第 " + std::to_string(N.Stage) + " 段，但多段發動的段數只有 " + std::to_string(Stages) + "，這一段只能被「呼叫」進入" });
					}
				}
			}
		}
		if (!G.Floats.empty())
		{
			Issues.push_back({ 'w', 0, std::to_string(G.Floats.size()) + " 個刻印懸在空中，沒有放進圖騰，不會生效" });
		}
		for (const Node& N : G.Nodes)
		{
			const std::string Tag = "節點 #" + std::to_string(N.Id) + "：";
			const Content* C = ContentOf(G, N.Id);
			const bool bActive = Active.count(N.Id) > 0;
			// D11：邊緣觸發（剛成立／剛不成立／第一次成立）只有被動形態能用
			if (N.Structure == "If" && N.Trigger != "WhileTrue" && G.Form != "Passive")
			{
				Issues.push_back({ 'e', N.Id, Tag + "邊緣觸發的「如果」只有被動形態能用" });
			}
			const bool bCondNode = N.Structure == "If" || N.Structure == "Require" || (N.Structure == "Repeat" && N.Mode != "Count");
			if (bActive && bCondNode && C && C->Cond)
			{
				if (HasHole(C->Cond.get()))
				{
					Issues.push_back({ 'w', N.Id, "節點 #" + std::to_string(N.Id) + " 的條件還有空的插槽" });
				}
				std::vector<std::string> Problems;
				CollectTypeProblems(C->Cond.get(), (N.Structure == "Repeat" && N.Mode == "ForEachNearby") ? 'n' : 'b', Problems);
				for (const std::string& Message : Problems)
				{
					Issues.push_back({ 'w', N.Id, Tag + Message });
				}
			}
			if (bActive && (N.Structure == "Execute" || N.Structure == "Repeat" || N.Structure == "Branch" || N.Structure == "Choice") && C)
			{
				for (const Act& A : C->Actions)
				{
					if (A.Id == "flow_setvar" || A.Id == "flow_setprop")
					{
						const std::string Name = A.Id == "flow_setvar" ? "設定變數" : "設定實體屬性";
						const std::string Pre = "節點 #" + std::to_string(N.Id) + " 的「" + Name + "」";
						if (A.Id == "flow_setvar" && A.Param.empty())
						{
							Issues.push_back({ 'w', N.Id, Pre + "還沒填變數名稱" });
						}
						if (A.Id == "flow_setprop")
						{
							if (!A.Entity)
							{
								Issues.push_back({ 'w', N.Id, Pre + "還沒放實體" });
							}
							else
							{
								if (HasHole(A.Entity.get()))
								{
									Issues.push_back({ 'w', N.Id, Pre + "實體還有空的插槽" });
								}
								std::vector<std::string> EntityProblems;
								CollectTypeProblems(A.Entity.get(), 'e', EntityProblems);
								for (const std::string& Message : EntityProblems)
								{
									Issues.push_back({ 'w', N.Id, Tag + Name + "的實體：" + Message });
								}
							}
						}
						if (!A.Value)
						{
							Issues.push_back({ 'w', N.Id, Pre + "還沒放值" });
						}
						else
						{
							if (HasHole(A.Value.get()))
							{
								Issues.push_back({ 'w', N.Id, Pre + "值還有空的插槽" });
							}
							std::vector<std::string> ValueProblems;
							CollectTypeProblems(A.Value.get(), 'n', ValueProblems);
							for (const std::string& Message : ValueProblems)
							{
								Issues.push_back({ 'w', N.Id, Tag + Name + "的值：" + Message });
							}
						}
					}
					if (A.Id != "act_teleport" || !A.Dest)
					{
						SC_EXIT(SkEdExit, "檔案", "A_Id_A_Dest");
						continue;
					}
					if (HasHole(A.Dest.get()))
					{
						Issues.push_back({ 'w', N.Id, "節點 #" + std::to_string(N.Id) + " 的瞬移目的地還有空的插槽" });
					}
					std::vector<std::string> Problems;
					CollectTypeProblems(A.Dest.get(), 'v', Problems);
					for (const std::string& Message : Problems)
					{
						Issues.push_back({ 'w', N.Id, Tag + "瞬移目的地：" + Message });
					}
				}
			}
			if (N.Kind == "Structure" && !ParentOf(G, N.Id))
			{
				Issues.push_back({ 'w', N.Id, "結構圖騰 #" + std::to_string(N.Id) + " 沒有接到任何圖騰，不會執行" });
			}
		}
		return Issues;
	}

	std::string ModText(const Mod& M, const ISkEdCatalog& Catalog)
	{
		const CatalogMod* Def = Catalog.FindMod(M.Id);
		if (!Def)
		{
			SC_EXIT(SkEdExit, "檔案", "Def");
			return M.Id;
		}
		std::string Text = Def->Name;
		if (!M.Option.empty() && !Def->Options.empty())
		{
			Text += "[" + M.Option + "]";
		}
		if (M.Points)
		{
			Text += (Def->bRestriction ? "-" : "+") + std::to_string(M.Points);
		}
		return Text;
	}

	std::vector<std::pair<int, std::string>> DescribeGraph(const Graph& G, const ISkEdCatalog& Catalog)
	{
		std::vector<std::pair<int, std::string>> Out;
		std::set<int> Seen;
		for (const Node& N : G.Nodes)
		{
			if (N.Kind != "Energy")
			{
				SC_EXIT(SkEdExit, "檔案", "N_Kind");
				continue;
			}
			std::string Mana;
			for (size_t I = 0; I < N.Mana.size(); I++)
			{
				Mana += (I ? "、" : "") + Catalog.ManaName(N.Mana[I]);
			}
			std::string Gate;
			auto GateIt = N.Ports.find("Gate");
			if (GateIt != N.Ports.end())
			{
				const Content* GateContent = ContentOf(G, GateIt->second);
				if (GateContent && GateContent->Cond)
				{
					Gate = "（需要：" + ExprText(GateContent->Cond.get()) + "）";
				}
			}
			Out.push_back({ 0, (Mana.empty() ? std::string("（未選 MP）") : Mana) + " 能量" + Gate });
			auto OutIt = N.Ports.find("Out");
			if (OutIt != N.Ports.end())
			{
				DescribeChain(G, Catalog, OutIt->second, 1, Out, Seen);
			}
		}
		return Out;
	}

	int MaxRequiredLevel(const Graph& G, const ISkEdCatalog& Catalog)
	{
		int Level = 1;
		const std::set<int> Active = ActiveNodes(G);
		for (const auto& Entry : G.Contents)
		{
			if (!G.FindNode(Entry.first) || !Active.count(Entry.first))
			{
				SC_EXIT(SkEdExit, "檔案", "G_FindNode_Entry_first_Active_count_Entry_first");
				continue;
			}
			for (const Act& A : Entry.second.Actions)
			{
				const CatalogAction* Def = Catalog.FindAction(A.Id);
				if (!Def)
				{
					SC_EXIT(SkEdExit, "檔案", "Def");
					continue;
				}
				int ActionLevel = Def->Level;
				for (const CatalogOption& Opt : Def->Options)
				{
					if (Opt.Value == A.Option)
					{
						ActionLevel = Opt.Level;
					}
				}
				Level = std::max(Level, ActionLevel);
				for (const Mod& M : A.Mods)
				{
					const CatalogMod* ModDef = Catalog.FindMod(M.Id);
					if (!ModDef)
					{
						SC_EXIT(SkEdExit, "檔案", "ModDef");
						continue;
					}
					int ModLevel = 1;
					for (const CatalogOption& Opt : ModDef->Options)
					{
						if (Opt.Value == M.Option)
						{
							ModLevel = Opt.Level;
						}
					}
					Level = std::max(Level, ModLevel);
				}
			}
		}
		return Level;
	}
}
