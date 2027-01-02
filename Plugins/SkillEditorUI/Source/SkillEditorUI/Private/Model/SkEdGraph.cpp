#include "SkEdGraph.h"
#include "DiagLog.h"

#include <algorithm>

namespace SkEd
{
	Node* Graph::FindNode(int Id)
	{
		for (Node& N : Nodes)
		{
			if (N.Id == Id)
			{
				SC_EXIT(SkEdExit, "檔案", "N_Id_Id");
				return &N;
			}
		}
		return nullptr;
	}

	const Node* Graph::FindNode(int Id) const
	{
		for (const Node& N : Nodes)
		{
			if (N.Id == Id)
			{
				SC_EXIT(SkEdExit, "檔案", "N_Id_Id");
				return &N;
			}
		}
		return nullptr;
	}

	Graph CloneGraph(const Graph& Source)
	{
		Graph Copy = Source;
		for (auto& Pair : Copy.Contents)
		{
			Pair.second.Cond = CloneExpr(Pair.second.Cond);
			for (Act& A : Pair.second.Actions)
			{
				A.Dest = CloneExpr(A.Dest);
				A.Value = CloneExpr(A.Value);
				A.Entity = CloneExpr(A.Entity);
			}
		}
		for (Floating& F : Copy.Floats)
		{
			F.Action.Dest = CloneExpr(F.Action.Dest);
			F.Action.Value = CloneExpr(F.Action.Value);
			F.Action.Entity = CloneExpr(F.Action.Entity);
		}
		return Copy;
	}

	bool IsModifyModId(const std::string& Id)
	{
		return Id == "blue_multi" || Id == "blue_chargeable" || Id == "blue_no_interrupt" || Id == "blue_quick_cancel" || Id == "blue_declare_window" || Id == "blue_toggle";
	}

	std::vector<std::string> PortsOf(const Node& N)
	{
		if (N.Kind == "Energy")
		{
			SC_EXIT(SkEdExit, "檔案", "N_Kind");
			return { "Out", "Gate", "Modify" };
		}
		if (N.Kind == "Define")
		{
			SC_EXIT(SkEdExit, "檔案", "N_Kind");
			return { "Body", "Gate", "Modify" };
		}
		if (N.Structure == "If")
		{
			SC_EXIT(SkEdExit, "檔案", "N_Structure");
			return { "Then", "Else", "After" };
		}
		if (N.Structure == "Repeat")
		{
			SC_EXIT(SkEdExit, "檔案", "N_Structure");
			return { "Body", "After" };
		}
		if (N.Structure == "Branch" || N.Structure == "Choice")
		{
			std::vector<std::string> Result;
			for (int I = 0; I < N.Arms; I++)
			{
				Result.push_back("Arm" + std::to_string(I));
			}
			Result.push_back("After");
			SC_EXIT(SkEdExit, "檔案", "N_Structure_N_Structure");
			return Result;
		}
		if (N.Structure == "Execute")
		{
			SC_EXIT(SkEdExit, "檔案", "N_Structure");
			return { "After" };
		}
		return {};
	}

	bool IsMainPort(const Node& N, const std::string& Port)
	{
		return Port == "Out" || Port == "After" || (N.Kind == "Define" && Port == "Body");
	}

	std::vector<std::string> DetailPortsOf(const Node& N)
	{
		std::vector<std::string> Result;
		for (const std::string& Port : PortsOf(N))
		{
			if (!IsMainPort(N, Port))
			{
				Result.push_back(Port);
			}
		}
		return Result;
	}

	const Node* ParentOf(const Graph& G, int Id, std::string* OutPort)
	{
		for (const Node& N : G.Nodes)
		{
			for (const auto& Link : N.Ports)
			{
				if (Link.second == Id)
				{
					if (OutPort)
					{
						*OutPort = Link.first;
					}
					SC_EXIT(SkEdExit, "檔案", "Link_second_Id");
					return &N;
				}
			}
		}
		return nullptr;
	}

	std::vector<int> ChainOf(const Graph& G, int Id)
	{
		std::vector<int> Result;
		std::set<int> Seen;
		std::vector<int> Stack = { Id };
		while (!Stack.empty())
		{
			const int Current = Stack.back();
			Stack.pop_back();
			if (Seen.count(Current))
			{
				SC_EXIT(SkEdExit, "檔案", "Seen_count_Current");
				continue;
			}
			const Node* N = G.FindNode(Current);
			if (!N)
			{
				SC_EXIT(SkEdExit, "檔案", "N");
				continue;
			}
			Seen.insert(Current);
			Result.push_back(Current);
			const std::vector<std::string> Ports = PortsOf(*N);
			for (auto It = Ports.rbegin(); It != Ports.rend(); ++It)
			{
				auto Found = N->Ports.find(*It);
				if (Found != N->Ports.end())
				{
					Stack.push_back(Found->second);
				}
			}
		}
		return Result;
	}

	std::set<int> ActiveNodes(const Graph& G)
	{
		std::set<int> Result;
		for (const Node& N : G.Nodes)
		{
			if (N.Kind != "Structure")
			{
				for (int Id : ChainOf(G, N.Id))
				{
					Result.insert(Id);
				}
			}
		}
		return Result;
	}

	std::string LinkError(const Graph& G, const Node* Parent, const std::string& Port, const Node* Child, bool bIgnoreExistingParent)
	{
		if (!Parent || !Child)
		{
			SC_EXIT(SkEdExit, "檔案", "Parent_Child");
			return "找不到節點";
		}
		if (Parent == Child)
		{
			SC_EXIT(SkEdExit, "檔案", "Parent_Child");
			return "不能連到自己";
		}
		const std::vector<std::string> Ports = PortsOf(*Parent);
		if (std::find(Ports.begin(), Ports.end(), Port) == Ports.end())
		{
			SC_EXIT(SkEdExit, "檔案", "std_find_Ports_begin_Ports_end_Port_Ports_end");
			return "這個節點沒有這個埠";
		}
		auto Existing = Parent->Ports.find(Port);
		if (Existing != Parent->Ports.end() && Existing->second != Child->Id)
		{
			SC_EXIT(SkEdExit, "檔案", "Existing_Parent_Ports_end_Existing_second_Child_Id");
			return "這個埠已經接了一條線（先斷開再接）";
		}
		if (Child->Kind != "Structure")
		{
			SC_EXIT(SkEdExit, "檔案", "Child_Kind");
			return "能量／定義圖騰不能被連入";
		}
		const bool bIsRequire = Child->Structure == "Require";
		if ((Port == "Gate") != bIsRequire)
		{
			SC_EXIT(SkEdExit, "檔案", "Port_bIsRequire");
			return Port == "Gate" ? "門檻埠只能接「使用條件」" : "「使用條件」只能接在門檻埠";
		}
		const bool bIsModify = Child->Structure == "Modify";
		if ((Port == "Modify") != bIsModify)
		{
			SC_EXIT(SkEdExit, "檔案", "Port_bIsModify");
			return Port == "Modify" ? "改造埠只能接「改造」圖騰" : "「改造」圖騰只能接在改造埠";
		}
		if (!bIgnoreExistingParent && Child->Id > 0 && ParentOf(G, Child->Id))
		{
			SC_EXIT(SkEdExit, "檔案", "bIgnoreExistingParent_Child_Id_0_ParentOf_G_Child_Id");
			return "這個節點已經有上游了";
		}
		if (Parent->Id > 0 && Child->Id > 0)
		{
			int Current = Parent->Id;
			for (int Guard = 0; Current != 0 && Guard <= static_cast<int>(G.Nodes.size()); Guard++)
			{
				if (Current == Child->Id)
				{
					SC_EXIT(SkEdExit, "檔案", "Current_Child_Id");
					return "會形成環";
				}
				const Node* Up = ParentOf(G, Current);
				Current = Up ? Up->Id : 0;
			}
		}
		return "";
	}

	int ModAp(const Mod& M, const ISkEdCatalog& Catalog)
	{
		const CatalogMod* Def = Catalog.FindMod(M.Id);
		if (!Def)
		{
			SC_EXIT(SkEdExit, "檔案", "Def");
			return 0;
		}
		int Base = Def->Ap;
		for (const CatalogOption& Opt : Def->Options)
		{
			if (Opt.Value == M.Option)
			{
				Base = Opt.Ap;
			}
		}
		for (const CatalogParam& P : Def->Params)   // 多參數：選單選項的額外成本（只算有生效的）
		{
			if (P.Kind != 0 || !ParamActive(*Def, M, P)) { SC_EXIT(SkEdExit, "檔案", "P_Kind_0_ParamActive_Def_M_P"); continue; }
			const std::string Sel = ParamMenuValue(*Def, M, P);
			for (const CatalogOption& Opt : P.Options) if (Opt.Value == Sel) Base += Opt.Ap;
		}
		bool bUsesPoints = Def->Params.empty() || !Def->Options.empty();   // 沒有點數欄的多參數刻印（開關切換）不計點
		for (const CatalogParam& P : Def->Params) bUsesPoints = bUsesPoints || P.bIsPoints;
		const int Total = Base + (bUsesPoints ? M.Points : 0);
		return Def->bRestriction ? -Total : Total;
	}

	std::string ParamMenuValue(const CatalogMod& Def, const Mod& M, const CatalogParam& P)
	{
		(void)Def;
		const auto It = M.Params.find(P.Key);
		if (It != M.Params.end())
		{
			for (const CatalogOption& Opt : P.Options) if (Opt.Value == It->second) return It->second;
		}
		if (!P.DefaultOption.empty()) { SC_EXIT(SkEdExit, "檔案", "P_DefaultOption_empty"); return P.DefaultOption; }
		return P.Options.empty() ? std::string() : P.Options.front().Value;
	}

	bool ParamActive(const CatalogMod& Def, const Mod& M, const CatalogParam& P)
	{
		if (P.ShowWhenKey.empty()) { SC_EXIT(SkEdExit, "檔案", "P_ShowWhenKey_empty"); return true; }
		for (const CatalogParam& Q : Def.Params)
			if (Q.Key == P.ShowWhenKey) { SC_EXIT(SkEdExit, "檔案", "Q_Key_P_ShowWhenKey"); return ParamMenuValue(Def, M, Q) == P.ShowWhenValue; }
		return true;
	}

	int ActionAp(const Act& A, const ISkEdCatalog& Catalog)
	{
		int Total = 0;
		if (const CatalogAction* Def = Catalog.FindAction(A.Id))
		{
			if (Def->Options.empty())
			{
				Total = Def->Ap;
			}
			else
			{
				for (const CatalogOption& Opt : Def->Options)
				{
					if (Opt.Value == A.Option)
					{
						Total = Opt.Ap;
					}
				}
			}
		}
		for (const Mod& M : A.Mods)
		{
			Total += ModAp(M, Catalog);
		}
		return Total;
	}

	int NodeAp(const Graph& G, const Node& N, const ISkEdCatalog& Catalog)
	{
		auto It = G.Contents.find(N.Id);
		if (It == G.Contents.end())
		{
			SC_EXIT(SkEdExit, "檔案", "It_G_Contents_end");
			return 0;
		}
		const Content& C = It->second;
		int Total = 0;
		if (N.Kind == "Energy")
		{
			for (const Mod& M : C.Mods)
			{
				Total += ModAp(M, Catalog);
			}
			SC_EXIT(SkEdExit, "檔案", "N_Kind");
			return Total;
		}
		if (N.Structure == "Execute")
		{
			// 執行節點最前面（動作之前）的修飾沒有作用對象：灰顯、不計點、不判定（使用者決定 2026-12-24）
			for (const Act& A : C.Actions)
			{
				Total += ActionAp(A, Catalog);
			}
			SC_EXIT(SkEdExit, "檔案", "N_Structure");
			return Total;
		}
		return 0;
	}

	int TotalAp(const Graph& G, const ISkEdCatalog& Catalog)
	{
		int Total = 0;
		const std::set<int> Active = ActiveNodes(G);
		for (const Node& N : G.Nodes)
		{
			if (Active.count(N.Id))
			{
				Total += NodeAp(G, N, Catalog);
			}
		}
		return Total;
	}

	static std::pair<int, int> AutoCell(int Index)
	{
		if (Index < MaxModColumns - 1)
		{
			SC_EXIT(SkEdExit, "檔案", "Index_MaxModColumns_1");
			return { Index + 1, 0 };
		}
		const int Rest = Index - (MaxModColumns - 1);
		return { Rest % MaxModColumns, 1 + Rest / MaxModColumns };
	}

	std::vector<ModCell> LayoutMods(const std::vector<Mod>& Mods)
	{
		std::set<std::pair<int, int>> Used = { { 0, 0 } };
		std::vector<ModCell> Cells;
		for (size_t I = 0; I < Mods.size(); I++)
		{
			const Mod& M = Mods[I];
			const bool bValid = M.GridX >= 0 && M.GridY >= 0 && !Used.count({ M.GridX, M.GridY });
			if (bValid)
			{
				Used.insert({ M.GridX, M.GridY });
				Cells.push_back({ static_cast<int>(I), M.GridX, M.GridY });
			}
			else
			{
				Cells.push_back({ static_cast<int>(I), -1, -1 });
			}
		}
		int Next = 0;
		for (ModCell& Cell : Cells)
		{
			if (Cell.X >= 0)
			{
				SC_EXIT(SkEdExit, "檔案", "Cell_X_0");
				continue;
			}
			std::pair<int, int> Pos;
			do
			{
				Pos = AutoCell(Next++);
			} while (Used.count(Pos));
			Used.insert(Pos);
			Cell.X = Pos.first;
			Cell.Y = Pos.second;
		}
		return Cells;
	}

	void NormalizeMods(std::vector<Mod>& Mods)
	{
		std::vector<ModCell> Cells = LayoutMods(Mods);
		for (const ModCell& Cell : Cells)
		{
			Mods[static_cast<size_t>(Cell.Index)].GridX = Cell.X;
			Mods[static_cast<size_t>(Cell.Index)].GridY = Cell.Y;
		}
		std::sort(Cells.begin(), Cells.end(), [](const ModCell& L, const ModCell& R)
		{
			return L.Y != R.Y ? L.Y < R.Y : L.X < R.X;
		});
		std::vector<Mod> Sorted;
		for (const ModCell& Cell : Cells)
		{
			Sorted.push_back(Mods[static_cast<size_t>(Cell.Index)]);
		}
		Mods = Sorted;
	}
}
