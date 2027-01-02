#include "SkEdHistory.h"
#include "DiagLog.h"
#include "SkEdJson.h"
#include "SkEdLayoutDoc.h"
#include "SkEdOps.h"
#include "SkEdStyle.h"
#include "SkEdTestSupport.h"
#include "SkEdValidate.h"

#include <algorithm>

namespace SkEd
{
	namespace
	{
		struct SampleIds
		{
			int Energy = 0, If = 0, ExecA = 0, ExecB = 0;
		};

		// 能量(魔法) → 如果（成立：執行A；不成立：執行B）
		Graph MakeSample(SampleIds& Ids)
		{
			Graph G;
			Ids.Energy = AddNode(G, "Energy", "", 0.f, 0.f).Id;
			Ids.If = AddNode(G, "Structure", "If", 0.f, 0.f).Id;
			Ids.ExecA = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
			Ids.ExecB = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
			ConnectNodes(G, Ids.Energy, "Out", Ids.If);
			ConnectNodes(G, Ids.If, "Then", Ids.ExecA);
			ConnectNodes(G, Ids.If, "Else", Ids.ExecB);
			ToggleManaType(G, Ids.Energy, "mo_fa");
			RelayoutGraph(G, MeasureForTest);
			return G;
		}

		std::string ActionIds(const Graph& G, int NodeId)
		{
			std::string Text;
			auto It = G.Contents.find(NodeId);
			if (It == G.Contents.end())
			{
				SC_EXIT(SkEdExit, "檔案", "It_G_Contents_end");
				return Text;
			}
			for (const Act& A : It->second.Actions)
			{
				Text += A.Id + "[";
				for (const Mod& M : A.Mods)
				{
					Text += M.Id + ",";
				}
				Text += "] ";
			}
			return Text;
		}

		void TestNodeOps(FRecorder& R)
		{
			Graph G;
			const OpResult First = AddNode(G, "Energy", "", 10.f, 20.f);
			R.Check(First.bOk && G.Entry == First.Id && G.Contents.count(First.Id) == 1, "操作：第一個能量圖騰自動成為入口，並有空的內容");
			AddNode(G, "Energy", "", 0.f, 0.f);
			AddNode(G, "Energy", "", 0.f, 0.f);
			const OpResult Fourth = AddNode(G, "Energy", "", 0.f, 0.f);
			R.Check(!Fourth.bOk && Fourth.Message.find("最多 3 個") != std::string::npos, "操作：能量圖騰超過上限 → 拒絕並說明");
			R.Check(AddNode(G, "Energy", "", 0.f, 0.f, 5).bOk, "操作：上限可由遊戲傳入（改成 5）");

			SampleIds Ids;
			Graph S = MakeSample(Ids);
			R.Check(!ConnectNodes(S, Ids.If, "Then", Ids.ExecB).bOk, "操作：連到已被占用的埠 → 拒絕");
			R.Check(!ConnectNodes(S, Ids.Energy, "Gate", Ids.ExecA).bOk, "操作：門檻埠接執行 → 拒絕");
			R.Check(DisconnectChild(S, Ids.ExecA) && S.FindNode(Ids.If)->Ports.count("Then") == 0 && S.FindNode(Ids.ExecA), "操作：把子節點從上游拆下來（節點保留）");
			R.Check(ConnectNodes(S, Ids.If, "Then", Ids.ExecA).bOk && DisconnectPort(S, Ids.If, "Then") && !DisconnectPort(S, Ids.If, "Then"), "操作：斷開埠；沒有連線時回傳 false");

			Graph T = MakeSample(Ids);
			const std::vector<int> Removed = RemoveWithChain(T, Ids.If);
			R.Check(Removed.size() == 3 && T.Nodes.size() == 1 && T.Contents.count(Ids.ExecA) == 0 && T.FindNode(Ids.Energy)->Ports.count("Out") == 0, "操作：刪除連同下游整串，內容與指向它的連線一起清掉");
			Graph U;
			const int E1 = AddNode(U, "Energy", "", 0.f, 0.f).Id;
			const int E2 = AddNode(U, "Energy", "", 0.f, 0.f).Id;
			RemoveNodes(U, { E1 });
			R.Check(U.Entry == E2, "操作：刪掉入口後，入口改選剩下的第一個能量圖騰");
			R.Check(SetEntry(U, E2).bOk && !SetEntry(U, 999).bOk, "操作：入口只能是能量圖騰");
		}

		void TestManaAndArms(FRecorder& R)
		{
			Graph G;
			const int E = AddNode(G, "Energy", "", 0.f, 0.f).Id;
			ToggleManaType(G, E, "a");
			ToggleManaType(G, E, "b");
			ToggleManaType(G, E, "c");
			const OpResult Fourth = ToggleManaType(G, E, "d");
			R.Check(!Fourth.bOk && G.FindNode(E)->Mana.size() == 3, "MP：單一能量圖騰最多 3 種，第 4 種拒絕");
			R.Check(ToggleManaType(G, E, "b").bOk && G.FindNode(E)->Mana.size() == 2, "MP：再點一次就拿掉");
			const int B = AddNode(G, "Structure", "Branch", 0.f, 0.f).Id;
			const int X = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
			R.Check(SetArms(G, B, 4).bOk && G.FindNode(B)->Arms == 4, "分流：支數可增加");
			R.Check(!SetArms(G, B, 1).bOk && !SetArms(G, B, 9).bOk, "分流：支數超出 2～8 拒絕");
			ConnectNodes(G, B, "Arm3", X);
			R.Check(!SetArms(G, B, 3).bOk && SetArms(G, B, 4).bOk, "分流：縮減會截掉已連線的支 → 拒絕");
			R.Check(!SetArms(G, E, 3).bOk, "分流：只有分流與選擇圖騰有支數");
		}

		void TestEngravingOps(FRecorder& R)
		{
			const FTestCatalog Catalog;
			SampleIds Ids;
			Graph G = MakeSample(Ids);
			R.Check(MakeAction("act_area", Catalog).Option == "fan" && MakeMod("attach_element", Catalog).Option == "火" && MakeMod("white_dmg", Catalog).Points == 1, "刻印：新建時預設選第一個選項、修飾加點 1");
			R.Check(!InsertAction(G, Ids.If, MakeAction("act_projectile", Catalog), -1, Catalog).bOk, "刻印：動作只能放執行節點");
			R.Check(!InsertMod(G, Ids.If, MakeMod("white_dmg", Catalog), -1, Catalog).bOk, "刻印：修飾不能放「如果」節點");
			R.Check(InsertAction(G, Ids.ExecA, MakeAction("act_projectile", Catalog), -1, Catalog).bOk && InsertAction(G, Ids.ExecA, MakeAction("act_area", Catalog), -1, Catalog).bOk, "刻印：依序加入兩個動作");
			R.Check(InsertMod(G, Ids.ExecA, MakeMod("white_dmg", Catalog), 1, Catalog).bOk, "刻印：修飾插在第一個動作後面");
			R.Check(ActionIds(G, Ids.ExecA) == "act_projectile[white_dmg,] act_area[] ", "刻印：插在動作後面的修飾歸給前一個動作");
			R.Check(InsertMod(G, Ids.ExecA, MakeMod("white_pen", Catalog), 0, Catalog).bOk && G.Contents[Ids.ExecA].Mods.size() == 1, "刻印：插在最前面的修飾沒有動作可作用，記成節點的「最前面修飾」");
			// 流程刻印不吃修飾
			Graph F = MakeSample(Ids);
			InsertAction(F, Ids.ExecA, MakeAction("act_projectile", Catalog), -1, Catalog);
			InsertAction(F, Ids.ExecA, MakeAction("flow_wait", Catalog), -1, Catalog);
			InsertMod(F, Ids.ExecA, MakeMod("white_dmg", Catalog), -1, Catalog);
			R.Check(ActionIds(F, Ids.ExecA) == "act_projectile[white_dmg,] flow_wait[] ", "刻印：流程刻印不吃修飾，後面的修飾歸給前一個非流程動作");
			// 能量圖騰的全域修飾
			R.Check(InsertMod(G, Ids.Energy, MakeMod("yellow_cd", Catalog), -1, Catalog).bOk && G.Contents[Ids.Energy].Mods.size() == 1, "刻印：修飾可放能量圖騰（全域）");
			// 格子
			const Act Shoot = G.Contents[Ids.ExecA].Actions[0];
			R.Check(!IsCellFree(Shoot, 0, 0) && !IsCellFree(Shoot, 1, 0) && IsCellFree(Shoot, 1, 1) && !IsCellFree(Shoot, 9, 0), "格子：動作自己的格子與已有修飾的格子不可用");
			R.Check(PlaceModInCell(G, Ids.ExecA, 0, MakeMod("white_pen", Catalog), 1, 1).bOk, "格子：放進旁邊的空格");
			R.Check(!PlaceModInCell(G, Ids.ExecA, 0, MakeMod("white_pen", Catalog), 1, 1).bOk && !PlaceModInCell(G, Ids.ExecA, 7, MakeMod("white_pen", Catalog), 1, 1).bOk, "格子：同一格不能放兩個；動作不存在也拒絕");
			bool bFound = false;
			for (const Mod& M : G.Contents[Ids.ExecA].Actions[0].Mods)
			{
				if (M.Id == "white_pen" && M.GridX == 1 && M.GridY == 1)
				{
					bFound = true;
				}
			}
			R.Check(bFound, "格子：新修飾的座標記成 (1,1)");
		}

		void TestMoveOps(FRecorder& R)
		{
			const FTestCatalog Catalog;
			SampleIds Ids;
			Graph G = MakeSample(Ids);
			InsertAction(G, Ids.ExecA, MakeAction("act_projectile", Catalog), -1, Catalog);   // 平坦 0
			InsertMod(G, Ids.ExecA, MakeMod("white_dmg", Catalog), -1, Catalog);               // 1
			InsertMod(G, Ids.ExecA, MakeMod("white_pen", Catalog), -1, Catalog);               // 2
			InsertAction(G, Ids.ExecA, MakeAction("act_area", Catalog), -1, Catalog);          // 3
			// 把第一個動作（連同 2 個修飾，共 3 項）搬到最後
			R.Check(MoveFlatRange(G, Ids.ExecA, 0, 3, -1, Catalog).bOk && ActionIds(G, Ids.ExecA) == "act_area[] act_projectile[white_dmg,white_pen,] ", "搬移：動作連同它的修飾一起搬到最後");
			// 把「傷害增幅」（現在平坦 2）搬到「範圍衝擊」後面（平坦 1）
			R.Check(MoveFlatRange(G, Ids.ExecA, 2, 1, 1, Catalog).bOk && ActionIds(G, Ids.ExecA) == "act_area[white_dmg,] act_projectile[white_pen,] ", "搬移：單一修飾搬到另一個動作後面");
			R.Check(!MoveFlatRange(G, Ids.ExecA, 9, 1, 0, Catalog).bOk, "搬移：來源不存在 → 拒絕");
			// 跨節點
			R.Check(TransferFlatRange(G, Ids.ExecA, 0, 2, Ids.ExecB, -1, Catalog).bOk && ActionIds(G, Ids.ExecB) == "act_area[white_dmg,] " && ActionIds(G, Ids.ExecA) == "act_projectile[white_pen,] ", "搬移：動作連同修飾搬到另一個執行節點");
			const std::string Before = ActionIds(G, Ids.ExecA);
			const OpResult Bad = TransferFlatRange(G, Ids.ExecA, 0, 2, Ids.If, -1, Catalog);
			R.Check(!Bad.bOk && ActionIds(G, Ids.ExecA) == Before, "搬移：目的地不收動作時，來源保持原樣");
			R.Check(RemoveModAt(G, Ids.ExecA, 0, 0) && ActionIds(G, Ids.ExecA) == "act_projectile[] " && RemoveActionAt(G, Ids.ExecA, 0) && ActionIds(G, Ids.ExecA).empty(), "刪除：刪修飾、刪動作");
			R.Check(!RemoveActionAt(G, Ids.ExecA, 0) && !RemoveModAt(G, Ids.ExecA, 5, 0), "刪除：索引不存在 → 回傳 false");
			// 懸空
			Mod Grid = MakeMod("white_dmg", Catalog);
			Grid.GridX = 2;
			Grid.GridY = 1;
			const int FloatId = AddFloatingMod(G, Grid, 100.f, 200.f);
			Floating* F = FindFloating(G, FloatId);
			R.Check(F && F->Type == 'm' && F->Modifier.GridX == -1 && F->Modifier.GridY == -1, "懸空：修飾懸空時清掉格子座標");
			const int ActFloat = AddFloatingAction(G, MakeAction("act_area", Catalog), 5.f, 6.f);
			R.Check(G.Floats.size() == 2 && ActFloat != FloatId && RemoveFloating(G, FloatId) && !RemoveFloating(G, FloatId) && G.Floats.size() == 1, "懸空：加入、移除、重複移除");
		}

		void TestHistory(FRecorder& R)
		{
			Graph G;
			FHistory History(3);
			History.Reset(G);
			R.Check(!History.CanUndo() && !History.CanRedo(), "歷史：剛開始沒有可復原／重做");
			AddNode(G, "Energy", "", 0.f, 0.f);
			History.Commit(G);
			AddNode(G, "Structure", "If", 0.f, 0.f);
			History.Commit(G);
			Graph Snapshot;
			R.Check(History.Undo(Snapshot) && Snapshot.Nodes.size() == 1, "歷史：復原一步");
			R.Check(History.CanRedo() && History.Redo(Snapshot) && Snapshot.Nodes.size() == 2, "歷史：重做一步");
			History.Undo(Snapshot);
			Graph Branch = CloneGraph(Snapshot);
			AddNode(Branch, "Structure", "Execute", 0.f, 0.f);
			History.Commit(Branch);
			R.Check(!History.CanRedo(), "歷史：復原後做了新操作，重做那段就丟掉");
			AddNode(Branch, "Structure", "Execute", 0.f, 0.f);
			History.Commit(Branch);
			AddNode(Branch, "Structure", "Execute", 0.f, 0.f);
			History.Commit(Branch);
			R.Check(History.UndoDepth() <= 2, "歷史：超過上限就丟掉最舊的（上限 3 張快照 → 最多復原 2 步）");
			FHistory Defaults;
			Graph Many;
			Defaults.Reset(Many);
			for (int I = 0; I < 150; I++)
			{
				AddNode(Many, "Structure", "Execute", 0.f, 0.f);
				Defaults.Commit(Many);
			}
			R.Check(Defaults.UndoDepth() == 100, "歷史：預設最多復原 100 步（使用者 2026-12-24 決定）");
			// 快照是獨立的：之後改圖不影響歷史
			Graph Live;
			AddNode(Live, "Energy", "", 0.f, 0.f);
			Live.Contents[Live.Entry].Cond = MakeConst(1.0);
			FHistory H2;
			H2.Reset(Live);
			Live.Contents[Live.Entry].Cond->Value = 99.0;
			Graph Back;
			AddNode(Live, "Structure", "If", 0.f, 0.f);
			H2.Commit(Live);
			H2.Undo(Back);
			R.Check(Back.Contents[Back.Entry].Cond->Value == 1.0, "歷史：快照是深層複製，之後修改運算式不影響歷史");
		}

		void TestValidateAndDescribe(FRecorder& R)
		{
			const FTestCatalog Catalog;
			Graph Empty;
			std::vector<Issue> Issues = ValidateGraph(Empty, Catalog);
			R.Check(HasErrors(Issues) && Issues[0].Message.find("沒有能量圖騰") != std::string::npos, "檢查：空的圖 → 沒有能量圖騰（錯誤）");
			SampleIds Ids;
			Graph G = MakeSample(Ids);
			R.Check(!HasErrors(ValidateGraph(G, Catalog)), "檢查：範例圖（有 MP、全部接上）沒有錯誤");
			ToggleManaType(G, Ids.Energy, "mo_fa");
			Issues = ValidateGraph(G, Catalog);
			bool bNoMana = false;
			for (const Issue& I : Issues)
			{
				if (I.Severity == 'e' && I.Message.find("尚未指定 MP") != std::string::npos)
				{
					bNoMana = true;
				}
			}
			R.Check(bNoMana, "檢查：能量圖騰沒選 MP → 錯誤");
			ToggleManaType(G, Ids.Energy, "mo_fa");
			const int E2 = AddNode(G, "Energy", "", 0.f, 0.f).Id;
			ToggleManaType(G, E2, "wu_dao");
			ToggleManaType(G, E2, "x1");
			ToggleManaType(G, E2, "x2");
			Issues = ValidateGraph(G, Catalog);
			bool bTooMany = false;
			for (const Issue& I : Issues)
			{
				if (I.Message.find("種 MP，上限") != std::string::npos)
				{
					bTooMany = true;
				}
			}
			R.Check(bTooMany, "檢查：全技能 MP 種類超過上限 → 錯誤");
			bool bAllowedWithFive = true;
			for (const Issue& I : ValidateGraph(G, Catalog, 5))
			{
				if (I.Message.find("種 MP，上限") != std::string::npos)
				{
					bAllowedWithFive = false;
				}
			}
			R.Check(bAllowedWithFive, "檢查：MP 種類上限可由遊戲傳入（特殊方式 5 種時不再報錯）");
			RemoveNodes(G, { E2 });
			{   // D13：設定變數／設定實體屬性要有名稱與值運算式
				Graph F = MakeSample(Ids);
				Act SetVarAct = MakeAction("flow_setvar", Catalog);
				Act SetPropAct = MakeAction("flow_setprop", Catalog);
				InsertAction(F, Ids.ExecA, SetVarAct, -1, Catalog);
				InsertAction(F, Ids.ExecA, SetPropAct, -1, Catalog);
				auto Count = [&](const Graph& Gr, const char* Needle)
				{
					int N = 0;
					for (const Issue& I : ValidateGraph(Gr, Catalog))
					{
						if (I.Severity == 'w' && I.Message.find(Needle) != std::string::npos)
						{
							++N;
						}
					}
					return N;
				};
				R.Check(Count(F, "還沒填變數名稱") == 1 && Count(F, "還沒放值") == 2 && Count(F, "還沒放實體") == 1, "檢查：設定變數／設定實體屬性什麼都沒填 → 名稱、值、實體都警告");
				std::vector<Act>& Acts = F.Contents[Ids.ExecA].Actions;
				for (Act& A : Acts)
				{
					if (A.Id == "flow_setvar")
					{
						A.Param = "x1";
						A.Value = MakeConst(3.0);
					}
					if (A.Id == "flow_setprop")
					{
						A.Entity = MakeSelfEntity();
						A.Value = MakeBin("＋", MakeConst(1.0), MakeConst(2.0));
					}
				}
				R.Check(Count(F, "還沒") == 0 && Count(F, "的值：") == 0 && Count(F, "的實體：") == 0, "檢查：填好名稱、值、實體後沒有警告");
				for (Act& A : Acts)
				{
					if (A.Id == "flow_setprop")
					{
						A.Entity = MakeConst(5.0);   // 數值放進實體槽
					}
				}
				R.Check(Count(F, "的實體：") >= 1, "檢查：數值放進實體槽 → 警告");
				Graph Copy = CloneGraph(F);
				R.Check(Copy.Contents[Ids.ExecA].Actions[0].Value.get() != F.Contents[Ids.ExecA].Actions[0].Value.get(), "複製：值運算式是深層複製");
			}
			{   // D11：邊緣觸發的「如果」只有被動形態能用
				Graph P = MakeSample(Ids);
				const int IfId = AddNode(P, "Structure", "If", 0.f, 0.f).Id;
				P.FindNode(IfId)->Trigger = "RisingEdge";
				ConnectNodes(P, Ids.Energy, "out", IfId);
				auto HasEdgeError = [&](const Graph& Gr)
				{
					for (const Issue& I : ValidateGraph(Gr, Catalog))
					{
						if (I.Severity == 'e' && I.NodeId == IfId && I.Message.find("邊緣觸發") != std::string::npos)
						{
							SC_EXIT(SkEdExit, "檔案", "I_Severity_I_NodeId_IfId_I_Message_find_std_string_npos");
							return true;
						}
					}
					return false;
				};
				P.Form = "Instant";
				const bool bInstantErr = HasEdgeError(P);
				P.Form = "Passive";
				R.Check(bInstantErr && !HasEdgeError(P), "檢查：邊緣觸發的「如果」在瞬發形態是錯誤、被動形態才可用");
			}
			const int Loose = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
			AddFloatingAction(G, MakeAction("act_area", Catalog), 0.f, 0.f);
			Issues = ValidateGraph(G, Catalog);
			bool bLoose = false, bFloat = false;
			for (const Issue& I : Issues)
			{
				if (I.NodeId == Loose && I.Severity == 'w')
				{
					bLoose = true;
				}
				if (I.Message.find("懸在空中") != std::string::npos)
				{
					bFloat = true;
				}
			}
			R.Check(bLoose && bFloat && !HasErrors(Issues), "檢查：沒接上的節點與懸空刻印只是警告");
			// 條件的型別問題
			G.Contents[Ids.If].Cond = MakeCmp(MakeNearestEntity(0, 10.0), "<", MakeSelfEntity());
			Issues = ValidateGraph(G, Catalog);
			bool bType = false;
			for (const Issue& I : Issues)
			{
				if (I.NodeId == Ids.If && I.Message.find("座標只能比") != std::string::npos)
				{
					bType = true;
				}
			}
			R.Check(bType, "檢查：條件的型別問題會顯示成警告");
			G.Contents[Ids.If].Cond = MakeCmp(MakeConst(1.0), ">", nullptr);
			bool bHole = false;
			for (const Issue& I : ValidateGraph(G, Catalog))
			{
				if (I.Message.find("空的插槽") != std::string::npos)
				{
					bHole = true;
				}
			}
			R.Check(bHole, "檢查：條件有空插槽會警告");
			// 定義圖騰名稱
			Graph D;
			const int D1 = AddNode(D, "Define", "", 0.f, 0.f).Id;
			const int D2 = AddNode(D, "Define", "", 0.f, 0.f).Id;
			D.FindNode(D1)->Name = "a";
			D.FindNode(D2)->Name = "a";
			bool bDup = false;
			for (const Issue& I : ValidateGraph(D, Catalog))
			{
				if (I.Message.find("名稱「a」重複") != std::string::npos)
				{
					bDup = true;
				}
			}
			R.Check(bDup, "檢查：定義圖騰名稱重複 → 錯誤");

			// 摘要與等級
			Graph S = MakeSample(Ids);
			G = S;
			InsertAction(G, Ids.ExecA, MakeAction("act_area", Catalog), -1, Catalog);
			InsertMod(G, Ids.ExecA, MakeMod("white_dmg", Catalog), -1, Catalog);
			G.Contents[Ids.If].Cond = MakeCmp(MakeAttr(MakeSelfEntity(), "血量"), ">", MakeConst(50.0));
			const auto Lines = DescribeGraph(G, Catalog);
			std::string All;
			for (const auto& Line : Lines)
			{
				All += std::to_string(Line.first) + ":" + Line.second + "\n";
			}
			R.Check(All.find("0:魔法 能量") != std::string::npos && All.find("1:如果（自己的血量 > 50）條件成立時：") != std::string::npos && All.find("2:· 範圍衝擊·扇形衝擊（傷害增幅+1）") != std::string::npos && All.find("1:否則：") != std::string::npos, "摘要：能量、如果、動作與修飾、否則都依層級列出");
			R.Check(ModText(MakeMod("yellow_cd", Catalog), Catalog) == "冷卻-1" && ModText(MakeMod("attach_element", Catalog), Catalog) == "附加元素[火]+1", "摘要：修飾文字（限制型用減號、選項放中括號）");
			// 執行節點最前面的修飾沒有作用對象：不計點、不判定
			const int Before = TotalAp(G, Catalog);
			InsertMod(G, Ids.ExecB, MakeMod("white_dmg", Catalog), 0, Catalog);
			R.Check(TotalAp(G, Catalog) == Before && G.Contents[Ids.ExecB].Mods.size() == 1, "能力點：執行節點最前面的修飾不計點");
			bool bLeadingWarned = false;
			for (const Issue& I : ValidateGraph(G, Catalog))
			{
				if (I.Message.find("最前面的修飾") != std::string::npos)
				{
					bLeadingWarned = true;
				}
			}
			R.Check(!bLeadingWarned, "檢查：最前面的修飾不判定（不出警告）");
			R.Check(Catalog.ActionIds().size() >= 7 && Catalog.ModIds().size() >= 4, "目錄：可列出所有動作與修飾 id");
			R.Check(MaxRequiredLevel(G, Catalog) == 1, "等級：一般動作不需要高等級");
			InsertAction(G, Ids.ExecB, MakeAction("act_summon", Catalog), -1, Catalog);
			R.Check(MaxRequiredLevel(G, Catalog) == 30, "等級：用到召喚（精靈 LV30）→ 最高需要 30");
			DisconnectChild(G, Ids.ExecB);
			R.Check(MaxRequiredLevel(G, Catalog) == 1, "等級：沒接到流程上的節點不算");
		}
		void TestJsonAndLayout(FRecorder& R)
		{
			JsonValue Parsed;
			std::string Error;
			R.Check(ParseJson("{\"a\":[1,2.5,-3e2,true,false,null],\"b\":\"x\\ny\\\"z\\u4e2d\\ud83d\\ude00\"}", Parsed, Error) && Parsed.Find("a") && Parsed.Find("a")->Items.size() == 6 && Parsed.Find("a")->Items[2].Number == -300.0, "JSON：數字、布林、null、陣列");
			R.Check(Parsed.StringOr("b", "") == std::string("x\ny\"z") + "\xE4\xB8\xAD" + "\xF0\x9F\x98\x80", "JSON：跳脫字元、\\u 中文、代理對（表情符號）都正確轉成 UTF-8");
			JsonValue Round;
			const std::string Text = WriteJson(Parsed);
			R.Check(ParseJson(Text, Round, Error) && WriteJson(Round) == Text, "JSON：寫出再讀回，內容不變");
			JsonValue Bad;
			R.Check(!ParseJson("{\"a\":", Bad, Error) && !ParseJson("[1,2", Bad, Error) && !ParseJson("{\"a\" 1}", Bad, Error) && !ParseJson("[1] x", Bad, Error) && !Error.empty(), "JSON：壞掉的內容回傳失敗並說明位置");

			const FTestCatalog Catalog;
			SampleIds Ids;
			Graph G = MakeSample(Ids);
			G.FindNode(Ids.Energy)->X = 123.f;
			G.FindNode(Ids.Energy)->Y = -45.5f;
			InsertAction(G, Ids.ExecA, MakeAction("act_projectile", Catalog), -1, Catalog);
			PlaceModInCell(G, Ids.ExecA, 0, MakeMod("white_dmg", Catalog), 2, 1);
			Act Teleport = MakeAction("act_teleport", Catalog);
			Teleport.Dest = MakeBin("－", MakeNearestEntity(1, 8.0), MakeSelfEntity());
			Teleport.Param = "引號\"與反斜線\\";
			AddFloatingAction(G, Teleport, 300.f, 400.f);
			Act SetProp = MakeAction("flow_setprop", Catalog);
			SetProp.Entity = MakeSelfEntity();
			SetProp.Value = MakeBin("×", MakeConst(2.0), MakeConst(3.0));
			AddFloatingAction(G, SetProp, 320.f, 420.f);
			{ Mod PenMod = MakeMod("white_pen", Catalog); PenMod.Params["mode"] = "hot"; PenMod.Params["duration"] = "8"; AddFloatingMod(G, PenMod, 10.f, 20.f); }
			const std::string Layout = SerializeLayout(G);

			// 模擬「重新載入」：引擎存檔只有圖與內容，沒有座標、格子與懸空刻印
			Graph Fresh = CloneGraph(G);
			Fresh.Floats.clear();
			Fresh.NextFloatId = 1;
			Fresh.FindNode(Ids.Energy)->X = 0.f;
			Fresh.FindNode(Ids.Energy)->Y = 0.f;
			Fresh.Contents[Ids.ExecA].Actions[0].Mods[0].GridX = -1;
			Fresh.Contents[Ids.ExecA].Actions[0].Mods[0].GridY = -1;
			std::vector<std::string> Warnings;
			R.Check(ApplyLayout(Layout, Fresh, Warnings, Error) && Warnings.empty(), "版面檔：套回重新載入的圖，沒有警告");
			R.Check(Fresh.FindNode(Ids.Energy)->X == 123.f && Fresh.FindNode(Ids.Energy)->Y == -45.5f, "版面檔：根節點座標還原");
			const Mod& Restored = Fresh.Contents[Ids.ExecA].Actions[0].Mods[0];
			R.Check(Restored.GridX == 2 && Restored.GridY == 1, "版面檔：修飾格子座標還原");
			R.Check(Fresh.Floats.size() == 3 && Fresh.Floats[0].Type == 'a' && Fresh.Floats[0].Action.Param == Teleport.Param && Fresh.Floats[0].Action.Dest && ExprText(Fresh.Floats[0].Action.Dest.get()) == ExprText(Teleport.Dest.get()) && Fresh.Floats[2].Type == 'm' && Fresh.Floats[2].Modifier.Id == "white_pen", "版面檔：懸空刻印（含帶運算式的目的地、特殊字元）還原");
			R.Check(Fresh.Floats.size() == 3 && Fresh.Floats[1].Action.Entity && Fresh.Floats[1].Action.Value && ExprText(Fresh.Floats[1].Action.Value.get()) == ExprText(SetProp.Value.get()) && ExprText(Fresh.Floats[1].Action.Entity.get()) == ExprText(SetProp.Entity.get()), "版面檔：懸空動作的值與實體運算式也還原");
			R.Check(Fresh.NextFloatId == G.NextFloatId, "版面檔：懸空刻印的編號計數也還原");
			R.Check(Fresh.Floats.size() == 3 && Fresh.Floats[2].Modifier.Params.count("mode") && Fresh.Floats[2].Modifier.Params.at("mode") == "hot" && Fresh.Floats[2].Modifier.Params.at("duration") == "8", "版面檔：多參數刻印的參數值也還原");

			// 圖變了之後的版面檔：節點被刪、動作被換掉 → 略過並警告，不會當掉
			Graph Changed = CloneGraph(G);
			RemoveWithChain(Changed, Ids.ExecA);
			Warnings.clear();
			R.Check(ApplyLayout(Layout, Changed, Warnings, Error) && !Warnings.empty(), "版面檔：圖已經改過時，對不上的項目略過並警告");
			// 壞檔與太新的版本：回傳失敗，圖不變
			Graph Untouched = CloneGraph(G);
			const std::string Before = SerializeLayout(Untouched);
			R.Check(!ApplyLayout("{ 壞掉", Untouched, Warnings, Error) && !ApplyLayout("{\"version\":99}", Untouched, Warnings, Error) && SerializeLayout(Untouched) == Before, "版面檔：壞檔或版本太新 → 失敗，圖完全不變");
		}

		void TestStyle(FRecorder& R)
		{
			R.Check(Style::ModColor("white_dmg") == 0xFF4F9A && Style::ModColor("attach_status") == 0xFF5A5A && Style::ModColor("yellow_cd") == 0xFFD84A, "樣式：修飾顏色依前綴決定（attach_ 與 red_ 同色）");
			R.Check(Style::SpecialModKind("white_pen") == "projectile" && Style::SpecialModKind("zone_range") == "zone" && Style::SpecialModKind("tech_x") == "technique" && Style::SpecialModKind("summon_x") == "summon" && Style::SpecialModKind("mark_x") == "mark" && Style::SpecialModKind("form_x") == "form" && Style::SpecialModKind("white_dmg").empty(), "樣式：特殊修飾依 id 分五種，一般修飾回傳空");
			R.Check(Style::ModColor("attach_buff") == 0x5FCF8F, "樣式：附加增益綠色（不跟附加狀態同紅）");
			R.Check(Style::ModColor("zone_range") == 0x4FA3E8 && Style::ModColor("white_pen") == 0x35D6C4, "樣式：領域修飾天藍、投射物修飾青");
			R.Check(Style::ManaColors().size() == 18 && Style::ManaColor("wu_dao") == 0xFF785A && Style::ManaColor("nope") == 0xFFDC8C, "樣式：18 種 MP 顏色，找不到時用預設淡金色");
			R.Check(Style::GroupColors().size() == 14, "樣式：14 個分組顏色");
			bool bAllInRange = true;
			for (const Style::NamedColor& C : Style::ManaColors())
			{
				if (C.Rgb > 0xFFFFFF) bAllInRange = false;
			}
			R.Check(bAllInRange, "樣式：顏色值都在 0xRRGGBB 範圍內");
		}
	}

	void RunOpsTests(FRecorder& R)
	{
		TestNodeOps(R);
		TestManaAndArms(R);
		TestEngravingOps(R);
		TestMoveOps(R);
		TestHistory(R);
		TestValidateAndDescribe(R);
		TestStyle(R);
		TestJsonAndLayout(R);
	}
}
