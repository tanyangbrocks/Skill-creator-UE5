#include "SkEdValidate.h"

#include <algorithm>
#include <map>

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
				if (!C->Mods.empty())
				{
					std::string Line = "自身：";
					for (size_t I = 0; I < C->Mods.size(); I++)
					{
						Line += (I ? "、" : "") + ModText(C->Mods[I], Catalog);
					}
					Out.push_back({ Depth, "· " + Line });
				}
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
		if (!G.Floats.empty())
		{
			Issues.push_back({ 'w', 0, std::to_string(G.Floats.size()) + " 個刻印懸在空中，沒有放進圖騰，不會生效" });
		}
		for (const Node& N : G.Nodes)
		{
			const std::string Tag = "節點 #" + std::to_string(N.Id) + "：";
			const Content* C = ContentOf(G, N.Id);
			const bool bActive = Active.count(N.Id) > 0;
			if (bActive && N.Structure == "Execute" && C)
			{
				for (const Mod& M : C->Mods)
				{
					if (M.Id != "attach_status")
					{
						Issues.push_back({ 'w', N.Id, "執行節點 #" + std::to_string(N.Id) + " 最前面的修飾沒有動作可作用（只有附加狀態會作用在自己身上）" });
						break;
					}
				}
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
			if (bActive && N.Structure == "Execute" && C)
			{
				for (const Act& A : C->Actions)
				{
					if (A.Id != "act_teleport" || !A.Dest)
					{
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
				continue;
			}
			for (const Act& A : Entry.second.Actions)
			{
				const CatalogAction* Def = Catalog.FindAction(A.Id);
				if (!Def)
				{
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
