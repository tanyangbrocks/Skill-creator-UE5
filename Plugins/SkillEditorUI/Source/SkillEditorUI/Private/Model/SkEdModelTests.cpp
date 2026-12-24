#include "SkEdModelTests.h"

#include "SkEdLayout.h"

#include <cmath>
#include <map>

namespace SkEd
{
	namespace
	{
		class FTestCatalog : public ISkEdCatalog
		{
		public:
			FTestCatalog()
			{
				CatalogAction Projectile;
				Projectile.Ap = 5;
				Actions["act_projectile"] = Projectile;
				CatalogAction Area;
				Area.Options = { { "fan", 6 }, { "around", 8 } };
				Actions["act_area"] = Area;
				CatalogMod Damage;
				Damage.Ap = 2;
				Mods["white_dmg"] = Damage;
				CatalogMod Cooldown;
				Cooldown.Ap = 3;
				Cooldown.bRestriction = true;
				Mods["yellow_cd"] = Cooldown;
				CatalogMod Element;
				Element.Options = { { "火", 4 }, { "水", 4 } };
				Mods["attach_element"] = Element;
			}
			const CatalogAction* FindAction(const std::string& Id) const override
			{
				auto It = Actions.find(Id);
				return It == Actions.end() ? nullptr : &It->second;
			}
			const CatalogMod* FindMod(const std::string& Id) const override
			{
				auto It = Mods.find(Id);
				return It == Mods.end() ? nullptr : &It->second;
			}

		private:
			std::map<std::string, CatalogAction> Actions;
			std::map<std::string, CatalogMod> Mods;
		};

		// 測試用的節點量測：寬 240；高至少 90，有細節埠時要容納所有接孔
		void MeasureForTest(Node& N)
		{
			N.W = 240.f;
			const int DetailCount = static_cast<int>(DetailPortsOf(N).size());
			N.H = 90.f;
			if (DetailCount > 0)
			{
				const float Needed = SocketTop + static_cast<float>(DetailCount) * SocketStep + 8.f;
				if (Needed > N.H)
				{
					N.H = Needed;
				}
			}
		}

		Node& AddNode(Graph& G, const std::string& Kind, const std::string& Structure, float X, float Y)
		{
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
			G.Nodes.push_back(N);
			G.Contents[N.Id] = Content();
			return G.Nodes.back();
		}

		// 能量 → 如果（成立：執行A、不成立：執行B、之後：執行C）
		Graph BuildSampleGraph(int& IfId, int& AId, int& BId, int& CId)
		{
			Graph G;
			// 注意：Nodes 是 vector，加入新節點會使參考失效，所以只記 id
			const int EnergyId = AddNode(G, "Energy", "", 0.f, 0.f).Id;
			IfId = AddNode(G, "Structure", "If", 0.f, 0.f).Id;
			AId = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
			BId = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
			CId = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
			G.FindNode(EnergyId)->Ports["Out"] = IfId;
			G.FindNode(IfId)->Ports["Then"] = AId;
			G.FindNode(IfId)->Ports["Else"] = BId;
			G.FindNode(IfId)->Ports["After"] = CId;
			RelayoutGraph(G, MeasureForTest);
			return G;
		}

		class FRecorder
		{
		public:
			void Check(bool bOk, const std::string& Name)
			{
				if (bOk)
				{
					Report.Passed++;
					Report.PassedNames.push_back(Name);
				}
				else
				{
					Report.Failures.push_back(Name);
				}
			}
			ModelTestReport Report;
		};

		void TestTypeRules(FRecorder& R)
		{
			const ExprPtr Me = MakeSelfEntity();
			const ExprPtr Enemy = MakeNearestEntity(0, 10.0);
			const ExprPtr Five = MakeConst(5.0);
			auto Count = [](const ExprPtr& E, char Slot)
			{
				std::vector<std::string> V;
				CollectTypeProblems(E.get(), Slot, V);
				return V.size();
			};
			{
				ExprPtr E = MakeBin("－", Enemy, Me);
				R.Check(TypeOf(E.get()) == 'v' && Count(E, 'v') == 0, "型別：最近敵人－自己 → 座標，放座標槽沒問題");
				R.Check(Count(E, 'n') == 1, "型別：座標放進數值槽 → 警告");
			}
			{
				ExprPtr E = MakeBin("×", MakeCoord(Five, Five, Five), Five);
				R.Check(TypeOf(E.get()) == 'v' && Count(E, 'v') == 0, "型別：座標×數值 → 座標");
			}
			{
				ExprPtr E = MakeBin("×", Enemy, Me);
				R.Check(TypeOf(E.get()) == 'x' && Count(E, 'v') == 1, "型別：座標×座標 → 不合理，警告");
			}
			{
				ExprPtr E = MakeCmp(MakeDist(Me, Enemy), ">", Five);
				R.Check(TypeOf(E.get()) == 'b' && Count(E, 'b') == 0, "型別：距離 > 5 放條件槽沒問題");
			}
			R.Check(Count(MakeCmp(Enemy, "<", Me), 'b') == 1, "型別：座標用 < 比較 → 警告");
			R.Check(Count(MakeCmp(Enemy, "=", Me), 'b') == 0, "型別：座標 = 座標 沒問題");
			R.Check(TypeOf(MakeNear("敵人", 5.0).get()) == 'n' && Count(MakeNear("敵人", 5.0), 'b') == 0, "型別：附近敵人數量可直接當條件（數值→條件）");
			R.Check(Count(Enemy, 'v') == 0 && Count(Enemy, 'n') == 1, "型別：實體放座標槽可以、放數值槽警告");
			{
				ExprPtr E = MakeAttr(Enemy, "位置");
				R.Check(TypeOf(E.get()) == 'v' && Count(E, 'v') == 0 && Count(E, 'n') == 1, "型別：實體的「位置」屬性 → 座標");
			}
			R.Check(HasHole(MakeCmp(Five, ">", nullptr).get()) && !HasHole(MakeCmp(Five, ">", Five).get()), "型別：有空槽能被偵測");
			{
				ExprPtr Original = MakeBin("＋", Five, Five);
				ExprPtr Copy = CloneExpr(Original);
				Copy->A = MakeConst(9.0);
				R.Check(Original->A->Value == 5.0, "複製運算式後修改複本，原件不受影響");
			}
		}

		void TestLinkRules(FRecorder& R)
		{
			int IfId = 0, AId = 0, BId = 0, CId = 0;
			Graph G = BuildSampleGraph(IfId, AId, BId, CId);
			Node* Energy = G.FindNode(G.Entry);
			Node* If = G.FindNode(IfId);
			Node* ExecA = G.FindNode(AId);
			Node* ExecC = G.FindNode(CId);
			R.Check(Energy && If && ExecA && ExecC, "連線：範例圖建立成功");
			const int RequireId = AddNode(G, "Structure", "Require", 0.f, 0.f).Id;
			Energy = G.FindNode(G.Entry);
			If = G.FindNode(IfId);
			ExecA = G.FindNode(AId);
			ExecC = G.FindNode(CId);
			const Node* Require = G.FindNode(RequireId);
			R.Check(LinkError(G, Energy, "Gate", Require).empty(), "連線：門檻埠接使用條件 → 允許");
			R.Check(!LinkError(G, Energy, "Gate", ExecA, true).empty(), "連線：門檻埠接執行 → 拒絕");
			R.Check(!LinkError(G, ExecC, "After", Require).empty(), "連線：使用條件接在一般埠 → 拒絕");
			R.Check(!LinkError(G, If, "Then", If).empty(), "連線：不能連到自己");
			R.Check(!LinkError(G, If, "Then", ExecC).empty(), "連線：埠已接別的節點 → 拒絕");
			R.Check(!LinkError(G, ExecC, "After", ExecA).empty(), "連線：節點已有上游 → 拒絕");
			// 環：把 A 的 After 接回 If（If 在 A 的上游）
			R.Check(LinkError(G, ExecA, "After", If, true).find("環") != std::string::npos, "連線：會形成環 → 拒絕");
			R.Check(!LinkError(G, Energy, "Out", ExecA).empty(), "連線：能量的輸出埠已接 → 拒絕");
			// 鏈與啟用集合
			const std::vector<int> Chain = ChainOf(G, IfId);
			R.Check(Chain.size() == 4 && Chain.front() == IfId, "鏈：如果節點連同下游共 4 個，從自己開始");
			R.Check(ActiveNodes(G).count(CId) == 1 && ActiveNodes(G).count(RequireId) == 0, "啟用集合：接得到的節點會執行，沒接的不會");
			R.Check(ParentOf(G, AId) && ParentOf(G, AId)->Id == IfId, "父節點查詢");
		}

		void TestLayout(FRecorder& R)
		{
			int IfId = 0, AId = 0, BId = 0, CId = 0;
			Graph G = BuildSampleGraph(IfId, AId, BId, CId);
			const Node* Energy = G.FindNode(G.Entry);
			const Node* If = G.FindNode(IfId);
			const Node* ExecA = G.FindNode(AId);
			const Node* ExecB = G.FindNode(BId);
			const Node* ExecC = G.FindNode(CId);
			R.Check(std::fabs(Energy->X - If->X) < 0.01f, "排版：主流程上下左對齊（連線是直線）");
			R.Check(std::fabs(ExecA->X - (If->X + If->W + HorizontalGap)) < 0.01f, "排版：細節分支在父節點右邊相隔固定間距");
			R.Check(std::fabs(ExecA->X - ExecB->X) < 0.01f, "排版：兩個分支同一欄");
			R.Check(ExecB->Y >= ExecA->Y + ExecA->H, "排版：兩個分支由上到下不重疊");
			R.Check(std::fabs(ExecC->X - If->X) < 0.01f && ExecC->Y >= ExecB->Y + ExecB->H, "排版：「之後」接在下方、與父節點同欄、在所有分支之下");
			R.Check(If->Y >= Energy->Y + Energy->H + VerticalGap - 0.01f, "排版：主流程上下節點間距不小於固定值");
			R.Check(PortRowCenter(*If, "Then") < PortRowCenter(*If, "Else"), "排版：細節埠由上到下依序");
		}

		void TestAp(FRecorder& R)
		{
			const FTestCatalog Catalog;
			Act Shoot;
			Shoot.Id = "act_projectile";
			Mod Dmg;
			Dmg.Id = "white_dmg";
			Dmg.Points = 3;
			Shoot.Mods.push_back(Dmg);
			R.Check(ModAp(Dmg, Catalog) == 5, "能力點：修飾 = 基礎 2 + 加點 3");
			R.Check(ActionAp(Shoot, Catalog) == 10, "能力點：動作 5 + 修飾 5 = 10");
			Act Area;
			Area.Id = "act_area";
			Area.Option = "around";
			R.Check(ActionAp(Area, Catalog) == 8, "能力點：有選項的動作用選項的點數");
			Mod Cd;
			Cd.Id = "yellow_cd";
			Cd.Points = 1;
			R.Check(ModAp(Cd, Catalog) == -4, "能力點：限制類修飾為負值");
			Mod Fire;
			Fire.Id = "attach_element";
			Fire.Option = "火";
			Fire.Points = 0;
			R.Check(ModAp(Fire, Catalog) == 4, "能力點：修飾的選項點數");
			int IfId = 0, AId = 0, BId = 0, CId = 0;
			Graph G = BuildSampleGraph(IfId, AId, BId, CId);
			G.Contents[AId].Actions.push_back(Shoot);
			G.Contents[BId].Actions.push_back(Area);
			R.Check(TotalAp(G, Catalog) == 18, "能力點：整張圖加總（10 + 8）");
			const int LooseId = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
			G.Contents[LooseId].Actions.push_back(Shoot);
			R.Check(TotalAp(G, Catalog) == 18, "能力點：沒接到流程上的節點不計");
		}

		void TestModGrid(FRecorder& R)
		{
			std::vector<Mod> Mods(5);
			std::vector<ModCell> Cells = LayoutMods(Mods);
			R.Check(Cells.size() == 5 && Cells[0].X == 1 && Cells[0].Y == 0 && Cells[2].X == 3 && Cells[3].X == 0 && Cells[3].Y == 1 && Cells[4].X == 1 && Cells[4].Y == 1, "格子：沒座標的修飾依序往右、再換列");
			Mods[0].GridX = 2;
			Mods[0].GridY = 1;
			Mods[1].GridX = 2;
			Mods[1].GridY = 1;   // 與第 0 個衝突
			Cells = LayoutMods(Mods);
			R.Check(Cells[0].X == 2 && Cells[0].Y == 1 && !(Cells[1].X == 2 && Cells[1].Y == 1), "格子：座標衝突時後者改自動排");
			Mods[2].GridX = 0;
			Mods[2].GridY = 0;   // 動作自己的格子，不可使用
			Cells = LayoutMods(Mods);
			R.Check(!(Cells[2].X == 0 && Cells[2].Y == 0), "格子：(0,0) 保留給動作");
			NormalizeMods(Mods);
			bool bSorted = true;
			for (size_t I = 1; I < Mods.size(); I++)
			{
				if (Mods[I].GridY < Mods[I - 1].GridY || (Mods[I].GridY == Mods[I - 1].GridY && Mods[I].GridX < Mods[I - 1].GridX))
				{
					bSorted = false;
				}
			}
			R.Check(bSorted && Mods[0].GridX >= 0, "格子：整理後座標都有值，且依（列、欄）排序");
		}

		void TestMagnet(FRecorder& R)
		{
			Graph G;
			const int EnergyId = AddNode(G, "Energy", "", 100.f, 100.f).Id;
			const int IfId = AddNode(G, "Structure", "If", 100.f, 100.f).Id;
			G.FindNode(EnergyId)->Ports["Out"] = IfId;
			const int DragId = AddNode(G, "Structure", "Execute", 900.f, 900.f).Id;
			RelayoutGraph(G, MeasureForTest);
			const std::set<int> Chain = { DragId };
			const Node* If = G.FindNode(IfId);
			const float SlotX = If->X + If->W + HorizontalGap;
			const float SlotY = If->Y + PortRowCenter(*If, "Then") - 18.f;
			std::vector<std::tuple<int, float, float>> Before;
			for (const Node& N : G.Nodes)
			{
				Before.emplace_back(N.Id, N.X, N.Y);
			}
			const MagnetResult Near = FindMagnet(G, MeasureForTest, DragId, Chain, SlotX + 20.f, SlotY + 10.f);
			R.Check(Near.bFound && Near.bAsChild && Near.TargetNode == IfId && Near.Port == "Then", "磁吸：靠近「成立」埠 → 接在如果節點的成立埠");
			R.Check(Near.bFound && std::fabs(Near.SnapX - SlotX) < 0.01f, "磁吸：吸附位置在父節點右邊固定間距");
			bool bRestored = true;
			for (const auto& Entry : Before)
			{
				const Node* N = G.FindNode(std::get<0>(Entry));
				if (!N || std::fabs(N->X - std::get<1>(Entry)) > 0.001f || std::fabs(N->Y - std::get<2>(Entry)) > 0.001f)
				{
					bRestored = false;
				}
			}
			R.Check(bRestored && G.FindNode(IfId)->Ports.count("Then") == 0, "磁吸：模擬結束後位置與連線都還原");
			const MagnetResult Far = FindMagnet(G, MeasureForTest, DragId, Chain, 5000.f, 5000.f);
			R.Check(!Far.bFound, "磁吸：距離太遠不吸附");
			const Node* Energy = G.FindNode(EnergyId);
			const MagnetResult Below = FindMagnet(G, MeasureForTest, DragId, Chain, If->X + 10.f, If->Y + If->H + VerticalGap + 10.f);
			R.Check(Below.bFound && Below.bAsChild && Below.TargetNode == IfId && Below.Port == "After", "磁吸：靠近下緣 → 接在「之後」埠");
			(void)Energy;
		}

		void TestCloneGraph(FRecorder& R)
		{
			int IfId = 0, AId = 0, BId = 0, CId = 0;
			Graph G = BuildSampleGraph(IfId, AId, BId, CId);
			G.Contents[IfId].Cond = MakeCmp(MakeConst(1.0), ">", MakeConst(0.0));
			Graph Copy = CloneGraph(G);
			Copy.Contents[IfId].Cond->A->Value = 99.0;
			R.Check(G.Contents[IfId].Cond->A->Value == 1.0, "複製節點圖：運算式是深層複製，修改複本不影響原圖");
			Copy.FindNode(IfId)->Ports.clear();
			R.Check(G.FindNode(IfId)->Ports.size() == 3, "複製節點圖：連線也是獨立的");
		}
	}

	ModelTestReport RunModelTests()
	{
		FRecorder Recorder;
		TestTypeRules(Recorder);
		TestLinkRules(Recorder);
		TestLayout(Recorder);
		TestAp(Recorder);
		TestModGrid(Recorder);
		TestMagnet(Recorder);
		TestCloneGraph(Recorder);
		return Recorder.Report;
	}
}
