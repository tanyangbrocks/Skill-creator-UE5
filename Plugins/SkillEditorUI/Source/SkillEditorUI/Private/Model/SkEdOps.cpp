#include "SkEdOps.h"
#include "DiagLog.h"

#include <algorithm>

namespace SkEd
{
	OpResult AddNode(Graph& G, const std::string& Kind, const std::string& Structure, float X, float Y, int MaxEnergy)
	{
		if (Kind == "Energy")
		{
			int Count = 0;
			for (const Node& Existing : G.Nodes)
			{
				if (Existing.Kind == "Energy")
				{
					Count++;
				}
			}
			if (Count >= MaxEnergy)
			{
				SC_EXIT(SkEdExit, "檔案", "Count_MaxEnergy");
				return OpResult::Fail("能量圖騰最多 " + std::to_string(MaxEnergy) + " 個");
			}
		}
		Node N;
		N.Id = G.NextId++;
		N.Kind = Kind;
		N.Structure = Structure;
		N.X = X;
		N.Y = Y;
		if (Kind == "Energy" && !G.Entry)
		{
			G.Entry = N.Id;
		}
		const int NewId = N.Id;
		G.Nodes.push_back(N);
		G.Contents[NewId] = Content();
		return OpResult::Ok(NewId);
	}

	std::vector<int> RemoveNodes(Graph& G, const std::vector<int>& Ids)
	{
		const std::set<int> Doomed(Ids.begin(), Ids.end());
		std::vector<int> Removed;
		for (const Node& N : G.Nodes)
		{
			if (Doomed.count(N.Id))
			{
				Removed.push_back(N.Id);
			}
		}
		G.Nodes.erase(std::remove_if(G.Nodes.begin(), G.Nodes.end(), [&Doomed](const Node& N) { return Doomed.count(N.Id) > 0; }), G.Nodes.end());
		for (int Id : Removed)
		{
			G.Contents.erase(Id);
		}
		for (Node& N : G.Nodes)
		{
			for (auto It = N.Ports.begin(); It != N.Ports.end();)
			{
				if (Doomed.count(It->second))
				{
					It = N.Ports.erase(It);
				}
				else
				{
					++It;
				}
			}
		}
		if (Doomed.count(G.Entry))
		{
			G.Entry = 0;
			for (const Node& N : G.Nodes)
			{
				if (N.Kind == "Energy")
				{
					G.Entry = N.Id;
					SC_EXIT(SkEdExit, "檔案", "N_Kind");
					break;
				}
			}
		}
		return Removed;
	}

	std::vector<int> RemoveWithChain(Graph& G, int Id)
	{
		return RemoveNodes(G, ChainOf(G, Id));
	}

	OpResult ConnectNodes(Graph& G, int ParentId, const std::string& Port, int ChildId)
	{
		const Node* Parent = G.FindNode(ParentId);
		const Node* Child = G.FindNode(ChildId);
		const std::string Error = LinkError(G, Parent, Port, Child);
		if (!Error.empty())
		{
			SC_EXIT(SkEdExit, "檔案", "Error_empty");
			return OpResult::Fail(Error);
		}
		G.FindNode(ParentId)->Ports[Port] = ChildId;
		return OpResult::Ok();
	}

	bool DisconnectPort(Graph& G, int ParentId, const std::string& Port)
	{
		Node* Parent = G.FindNode(ParentId);
		return Parent && Parent->Ports.erase(Port) > 0;
	}

	bool DisconnectChild(Graph& G, int ChildId)
	{
		std::string Port;
		const Node* Parent = ParentOf(G, ChildId, &Port);
		if (!Parent)
		{
			SC_EXIT(SkEdExit, "檔案", "Parent");
			return false;
		}
		return DisconnectPort(G, Parent->Id, Port);
	}

	OpResult SetEntry(Graph& G, int EnergyId)
	{
		const Node* N = G.FindNode(EnergyId);
		if (!N || N->Kind != "Energy")
		{
			SC_EXIT(SkEdExit, "檔案", "N_N_Kind");
			return OpResult::Fail("入口只能是能量圖騰");
		}
		G.Entry = EnergyId;
		return OpResult::Ok();
	}

	OpResult ToggleManaType(Graph& G, int EnergyId, const std::string& Key)
	{
		Node* N = G.FindNode(EnergyId);
		if (!N || N->Kind != "Energy")
		{
			SC_EXIT(SkEdExit, "檔案", "N_N_Kind");
			return OpResult::Fail("只有能量圖騰能選 MP 類型");
		}
		auto Found = std::find(N->Mana.begin(), N->Mana.end(), Key);
		if (Found != N->Mana.end())
		{
			N->Mana.erase(Found);
			SC_EXIT(SkEdExit, "檔案", "Found_N_Mana_end");
			return OpResult::Ok();
		}
		if (static_cast<int>(N->Mana.size()) >= MaxManaPerEnergy)
		{
			SC_EXIT(SkEdExit, "檔案", "static_cast_int_N_Mana_size_MaxManaPerEnergy");
			return OpResult::Fail("一個能量圖騰最多 " + std::to_string(MaxManaPerEnergy) + " 種 MP");
		}
		N->Mana.push_back(Key);
		return OpResult::Ok();
	}

	OpResult SetArms(Graph& G, int NodeId, int Arms)
	{
		Node* N = G.FindNode(NodeId);
		if (!N || (N->Structure != "Branch" && N->Structure != "Choice"))
		{
			SC_EXIT(SkEdExit, "檔案", "N_N_Structure_N_Structure");
			return OpResult::Fail("只有分流與選擇圖騰有支數");
		}
		if (Arms < MinArms || Arms > MaxArms)
		{
			SC_EXIT(SkEdExit, "檔案", "Arms_MinArms_Arms_MaxArms");
			return OpResult::Fail("支數要在 " + std::to_string(MinArms) + " 到 " + std::to_string(MaxArms) + " 之間");
		}
		for (int I = Arms; I < N->Arms; I++)
		{
			if (N->Ports.count("Arm" + std::to_string(I)))
			{
				SC_EXIT(SkEdExit, "檔案", "N_Ports_count_std_to_string_I");
				return OpResult::Fail("第 " + std::to_string(I + 1) + " 支還接著節點，先斷開再減少支數");
			}
		}
		N->Arms = Arms;
		return OpResult::Ok();
	}

	Act MakeAction(const std::string& Id, const ISkEdCatalog& Catalog)
	{
		Act A;
		A.Id = Id;
		const CatalogAction* Def = Catalog.FindAction(Id);
		if (Def && !Def->Options.empty())
		{
			A.Option = Def->Options.front().Value;
		}
		return A;
	}

	Mod MakeMod(const std::string& Id, const ISkEdCatalog& Catalog)
	{
		Mod M;
		M.Id = Id;
		const CatalogMod* Def = Catalog.FindMod(Id);
		if (Def && !Def->Options.empty())
		{
			M.Option = Def->Options.front().Value;
		}
		M.Points = 1;
		return M;
	}

	// 能放動作刻印的圖騰：執行，以及包了一層語句的重複、分流、選擇（2026-12-28，docs/plan-statement-execute.md）
	bool HoldsActions(const Node& N)
	{
		return N.Structure == "Execute" || N.Structure == "Repeat" || N.Structure == "Branch" || N.Structure == "Choice";
	}

	std::vector<FlatItem> FlattenContent(const Content& C)
	{
		std::vector<FlatItem> Items;
		for (const Mod& M : C.Mods)
		{
			FlatItem Item;
			Item.Modifier = M;
			Items.push_back(Item);
		}
		for (const Act& A : C.Actions)
		{
			FlatItem ActionItem;
			ActionItem.bAction = true;
			ActionItem.Action = A;
			ActionItem.Action.Mods.clear();
			Items.push_back(ActionItem);
			for (const Mod& M : A.Mods)
			{
				FlatItem ModItem;
				ModItem.Modifier = M;
				Items.push_back(ModItem);
			}
		}
		return Items;
	}

	void UnflattenContent(Content& C, const std::vector<FlatItem>& Items, const ISkEdCatalog& Catalog)
	{
		std::vector<Act> Actions;
		std::vector<Mod> Leading;
		int Current = -1;
		for (const FlatItem& Item : Items)
		{
			if (Item.bAction)
			{
				Act A = Item.Action;
				A.Mods.clear();
				Actions.push_back(A);
				const CatalogAction* Def = Catalog.FindAction(A.Id);
				if (!(Def && Def->bFlow))
				{
					Current = static_cast<int>(Actions.size()) - 1;
				}
			}
			else if (Current >= 0)
			{
				Actions[static_cast<size_t>(Current)].Mods.push_back(Item.Modifier);
			}
			else
			{
				Leading.push_back(Item.Modifier);
			}
		}
		C.Actions = Actions;
		C.Mods = Leading;
	}

	OpResult InsertAction(Graph& G, int NodeId, const Act& Action, int FlatIndex, const ISkEdCatalog& Catalog)
	{
		Node* N = G.FindNode(NodeId);
		if (!N || !HoldsActions(*N))
		{
			SC_EXIT(SkEdExit, "檔案", "N_HoldsActions_N");
			return OpResult::Fail("動作與流程刻印要放在「執行」「重複」「分流」「選擇」圖騰上");
		}
		Content& C = G.Contents[NodeId];
		std::vector<FlatItem> Items = FlattenContent(C);
		const int At = FlatIndex < 0 ? static_cast<int>(Items.size()) : std::min(FlatIndex, static_cast<int>(Items.size()));
		Act Bare = Action;
		const std::vector<Mod> Carried = Bare.Mods;
		Bare.Mods.clear();
		std::vector<FlatItem> Inserted;
		FlatItem Head;
		Head.bAction = true;
		Head.Action = Bare;
		Inserted.push_back(Head);
		const CatalogAction* Def = Catalog.FindAction(Bare.Id);
		if (!(Def && Def->bFlow))
		{
			for (const Mod& M : Carried)
			{
				FlatItem Item;
				Item.Modifier = M;
				Inserted.push_back(Item);
			}
		}
		Items.insert(Items.begin() + At, Inserted.begin(), Inserted.end());
		UnflattenContent(C, Items, Catalog);
		return OpResult::Ok();
	}

	OpResult InsertMod(Graph& G, int NodeId, const Mod& Modifier, int FlatIndex, const ISkEdCatalog& Catalog)
	{
		Node* N = G.FindNode(NodeId);
		if (!N)
		{
			SC_EXIT(SkEdExit, "檔案", "N");
			return OpResult::Fail("找不到節點");
		}
		Mod M = Modifier;
		M.GridX = -1;
		M.GridY = -1;
		Content& C = G.Contents[NodeId];
		// 2026-12-28 使用者更正：「修飾刻印」這個大類別可以放進所有圖騰；只有更細的子類別才限制（例如改造刻印只能進改造圖騰）。
		// 動作以外的圖騰（能量、改造、條件、重複、分流…）一律收進該節點自己的刻印盒；定義圖騰沒有刻印盒。
		if (N->Kind != "Define" && !HoldsActions(*N))
		{
			const int Size = static_cast<int>(C.Mods.size());
			const int At = FlatIndex < 0 ? Size : std::min(FlatIndex, Size);
			C.Mods.insert(C.Mods.begin() + At, M);
			SC_EXIT(SkEdExit, "檔案", "N_Kind_HoldsActions_N");
			return OpResult::Ok();
		}
		if (HoldsActions(*N))
		{
			std::vector<FlatItem> Items = FlattenContent(C);
			const int At = FlatIndex < 0 ? static_cast<int>(Items.size()) : std::min(FlatIndex, static_cast<int>(Items.size()));
			FlatItem Item;
			Item.Modifier = M;
			Items.insert(Items.begin() + At, Item);
			UnflattenContent(C, Items, Catalog);
			SC_EXIT(SkEdExit, "檔案", "HoldsActions_N");
			return OpResult::Ok();
		}
		return OpResult::Fail("定義圖騰上不能放修飾刻印");
	}

	bool IsCellFree(const Act& Action, int GridX, int GridY)
	{
		if (GridX < 0 || GridY < 0 || GridX >= MaxModColumns || (GridX == 0 && GridY == 0))
		{
			SC_EXIT(SkEdExit, "檔案", "GridX_0_GridY_0_GridX_MaxModColumns_GridX_0_GridY_0");
			return false;
		}
		for (const ModCell& Cell : LayoutMods(Action.Mods))
		{
			if (Cell.X == GridX && Cell.Y == GridY)
			{
				SC_EXIT(SkEdExit, "檔案", "Cell_X_GridX_Cell_Y_GridY");
				return false;
			}
		}
		return true;
	}

	OpResult PlaceModInCell(Graph& G, int NodeId, int ActionIndex, const Mod& Modifier, int GridX, int GridY)
	{
		auto It = G.Contents.find(NodeId);
		if (It == G.Contents.end() || ActionIndex < 0 || ActionIndex >= static_cast<int>(It->second.Actions.size()))
		{
			SC_EXIT(SkEdExit, "檔案", "It_G_Contents_end_ActionIndex_0_ActionIndex_static_cast_");
			return OpResult::Fail("找不到要放修飾的動作");
		}
		Act& Target = It->second.Actions[static_cast<size_t>(ActionIndex)];
		if (!IsCellFree(Target, GridX, GridY))
		{
			SC_EXIT(SkEdExit, "檔案", "IsCellFree_Target_GridX_GridY");
			return OpResult::Fail("這一格已經有東西，或不是可放修飾的格子");
		}
		Mod M = Modifier;
		M.GridX = GridX;
		M.GridY = GridY;
		Target.Mods.push_back(M);
		NormalizeMods(Target.Mods);
		return OpResult::Ok();
	}

	namespace
	{
		// 取出 [Start, Start+Count) 的項目，回傳是否成功
		bool ExtractRange(std::vector<FlatItem>& Items, int Start, int Count, std::vector<FlatItem>& Out)
		{
			if (Start < 0 || Count <= 0 || Start + Count > static_cast<int>(Items.size()))
			{
				SC_EXIT(SkEdExit, "檔案", "Start_0_Count_0_Start_Count_static_cast_int_Items_size");
				return false;
			}
			Out.assign(Items.begin() + Start, Items.begin() + Start + Count);
			Items.erase(Items.begin() + Start, Items.begin() + Start + Count);
			return true;
		}
	}

	OpResult MoveFlatRange(Graph& G, int NodeId, int SrcFlat, int SrcCount, int DstFlat, const ISkEdCatalog& Catalog)
	{
		if (!G.FindNode(NodeId))
		{
			SC_EXIT(SkEdExit, "檔案", "G_FindNode_NodeId");
			return OpResult::Fail("找不到節點");
		}
		Content& C = G.Contents[NodeId];
		std::vector<FlatItem> Items = FlattenContent(C);
		std::vector<FlatItem> Moved;
		if (!ExtractRange(Items, SrcFlat, SrcCount, Moved))
		{
			SC_EXIT(SkEdExit, "檔案", "ExtractRange_Items_SrcFlat_SrcCount_Moved");
			return OpResult::Fail("找不到要搬動的刻印");
		}
		// DstFlat 是「取走之前」的攤平位置：在被取走的範圍之後要往前補；落在範圍內就放回原處；負數＝最後
		int At = static_cast<int>(Items.size());
		if (DstFlat >= 0)
		{
			At = DstFlat;
			if (DstFlat > SrcFlat)
			{
				At = DstFlat >= SrcFlat + SrcCount ? DstFlat - SrcCount : SrcFlat;
			}
		}
		At = std::min(At, static_cast<int>(Items.size()));
		Items.insert(Items.begin() + At, Moved.begin(), Moved.end());
		UnflattenContent(C, Items, Catalog);
		return OpResult::Ok();
	}

	OpResult TransferFlatRange(Graph& G, int SrcNodeId, int SrcFlat, int SrcCount, int DstNodeId, int DstFlat, const ISkEdCatalog& Catalog)
	{
		if (SrcNodeId == DstNodeId)
		{
			SC_EXIT(SkEdExit, "檔案", "SrcNodeId_DstNodeId");
			return MoveFlatRange(G, SrcNodeId, SrcFlat, SrcCount, DstFlat, Catalog);
		}
		const Node* Dst = G.FindNode(DstNodeId);
		if (!G.FindNode(SrcNodeId) || !Dst)
		{
			SC_EXIT(SkEdExit, "檔案", "G_FindNode_SrcNodeId_Dst");
			return OpResult::Fail("找不到節點");
		}
		Content& SrcContent = G.Contents[SrcNodeId];
		std::vector<FlatItem> SrcItems = FlattenContent(SrcContent);
		std::vector<FlatItem> Moved;
		if (!ExtractRange(SrcItems, SrcFlat, SrcCount, Moved))
		{
			SC_EXIT(SkEdExit, "檔案", "ExtractRange_SrcItems_SrcFlat_SrcCount_Moved");
			return OpResult::Fail("找不到要搬動的刻印");
		}
		// 先檢查目的地收不收：動作只能放執行節點
		for (const FlatItem& Item : Moved)
		{
			if (Item.bAction && !HoldsActions(*Dst))
			{
				SC_EXIT(SkEdExit, "檔案", "Item_bAction_HoldsActions_Dst");
				return OpResult::Fail("動作與流程刻印要放在「執行」「重複」「分流」「選擇」圖騰上");
			}
			if (!Item.bAction && Dst->Kind == "Define")
			{
				SC_EXIT(SkEdExit, "檔案", "Item_bAction_Dst_Kind");
				return OpResult::Fail("定義圖騰上不能放修飾刻印");
			}
		}
		UnflattenContent(SrcContent, SrcItems, Catalog);
		int Index = DstFlat;
		for (const FlatItem& Item : Moved)
		{
			const OpResult R = Item.bAction ? InsertAction(G, DstNodeId, Item.Action, Index, Catalog) : InsertMod(G, DstNodeId, Item.Modifier, Index, Catalog);
			if (!R.bOk)
			{
				SC_EXIT(SkEdExit, "檔案", "R_bOk");
				return R;
			}
			if (Index >= 0)
			{
				Index++;
			}
		}
		return OpResult::Ok();
	}

	bool RemoveActionAt(Graph& G, int NodeId, int ActionIndex)
	{
		auto It = G.Contents.find(NodeId);
		if (It == G.Contents.end() || ActionIndex < 0 || ActionIndex >= static_cast<int>(It->second.Actions.size()))
		{
			SC_EXIT(SkEdExit, "檔案", "It_G_Contents_end_ActionIndex_0_ActionIndex_static_cast_");
			return false;
		}
		It->second.Actions.erase(It->second.Actions.begin() + ActionIndex);
		return true;
	}

	bool RemoveModAt(Graph& G, int NodeId, int ActionIndex, int ModIndex)
	{
		auto It = G.Contents.find(NodeId);
		if (It == G.Contents.end())
		{
			SC_EXIT(SkEdExit, "檔案", "It_G_Contents_end");
			return false;
		}
		std::vector<Mod>* List = &It->second.Mods;
		if (ActionIndex >= 0)
		{
			if (ActionIndex >= static_cast<int>(It->second.Actions.size()))
			{
				SC_EXIT(SkEdExit, "檔案", "ActionIndex_static_cast_int_It_second_Actions_size");
				return false;
			}
			List = &It->second.Actions[static_cast<size_t>(ActionIndex)].Mods;
		}
		if (ModIndex < 0 || ModIndex >= static_cast<int>(List->size()))
		{
			SC_EXIT(SkEdExit, "檔案", "ModIndex_0_ModIndex_static_cast_int_List_size");
			return false;
		}
		List->erase(List->begin() + ModIndex);
		return true;
	}

	int AddFloatingAction(Graph& G, const Act& Action, float X, float Y)
	{
		Floating F;
		F.Id = G.NextFloatId++;
		F.X = X;
		F.Y = Y;
		F.Type = 'a';
		F.Action = Action;
		G.Floats.push_back(F);
		return F.Id;
	}

	int AddFloatingMod(Graph& G, const Mod& Modifier, float X, float Y)
	{
		Floating F;
		F.Id = G.NextFloatId++;
		F.X = X;
		F.Y = Y;
		F.Type = 'm';
		F.Modifier = Modifier;
		F.Modifier.GridX = -1;
		F.Modifier.GridY = -1;
		G.Floats.push_back(F);
		return F.Id;
	}

	bool RemoveFloating(Graph& G, int FloatId)
	{
		for (auto It = G.Floats.begin(); It != G.Floats.end(); ++It)
		{
			if (It->Id == FloatId)
			{
				G.Floats.erase(It);
				SC_EXIT(SkEdExit, "檔案", "It_Id_FloatId");
				return true;
			}
		}
		return false;
	}

	Floating* FindFloating(Graph& G, int FloatId)
	{
		for (Floating& F : G.Floats)
		{
			if (F.Id == FloatId)
			{
				SC_EXIT(SkEdExit, "檔案", "F_Id_FloatId");
				return &F;
			}
		}
		return nullptr;
	}
}
