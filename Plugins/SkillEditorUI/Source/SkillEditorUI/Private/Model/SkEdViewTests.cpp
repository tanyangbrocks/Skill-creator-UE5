// 視角、連線幾何、命中判斷的測試。
#include "SkEdTestSupport.h"
#include "SkEdLayout.h"
#include "SkEdOps.h"
#include "SkEdView.h"
#include "SkEdExprEdit.h"
#include "SkEdAnim.h"

#include <cmath>

namespace SkEd
{
	namespace
	{
		bool Near(float A, float B, float Eps = 0.01f) { return std::fabs(A - B) <= Eps; }
	}

	void RunViewTests(FRecorder& R)
	{
		// 視角：座標轉換往返、以游標為中心縮放時游標下的世界點不動
		{
			Camera Cam;
			Cam.PanX = 37.f; Cam.PanY = -12.f; Cam.Zoom = 1.5f;
			const Vec2 W{ 100.f, 80.f };
			const Vec2 V = WorldToView(Cam, W);
			const Vec2 Back = ViewToWorld(Cam, V);
			R.Check(Near(V.X, 37.f + 150.f) && Near(V.Y, -12.f + 120.f) && Near(Back.X, W.X) && Near(Back.Y, W.Y), "視角：世界⇄畫布座標轉換可往返");

			const Vec2 Cursor{ 300.f, 200.f };
			const Vec2 Before = ViewToWorld(Cam, Cursor);
			const Camera Zoomed = ZoomAt(Cam, Cursor, true);
			const Vec2 After = ViewToWorld(Zoomed, Cursor);
			R.Check(Near(Zoomed.Zoom, 1.62f) && Near(Before.X, After.X, 0.05f) && Near(Before.Y, After.Y, 0.05f), "視角：滾輪縮放以游標為中心（游標下的點不動），每格 0.12 並取到 0.01");
			Camera Big = Cam; Big.Zoom = 2.95f;
			Camera Small = Cam; Small.Zoom = 0.25f;
			R.Check(Near(ZoomAt(Big, Cursor, true).Zoom, ZoomMax) && Near(ZoomAt(Small, Cursor, false).Zoom, ZoomMin), "視角：縮放限制在 0.2～3");
			const Camera Moved = PanFrom(Cam, { 10.f, -5.f });
			R.Check(Near(Moved.PanX, 47.f) && Near(Moved.PanY, -17.f) && Near(Moved.Zoom, 1.5f), "視角：拖曳平移只改平移量");
			const Camera Reset = ResetCamera();
			R.Check(Near(Reset.PanX, 20.f) && Near(Reset.PanY, 20.f) && Near(Reset.Zoom, 1.f), "視角：重置回 (20, 20)、縮放 1");
		}

		// MP 分攤、定義名稱、隨機名稱、埠命中
		{
			const FTestCatalog Catalog;
			Graph G = MakeStarterGraph();
			R.Check(MpList(G, Catalog).empty(), "MP 分攤：沒選 MP 類型時是空的");
			ToggleManaType(G, G.Nodes[0].Id, "mo_fa");
			ToggleManaType(G, G.Nodes[0].Id, "wu_dao");
			G.BaseMp = 25;
			const std::vector<MpEntry> Mp = MpList(G, Catalog);
			R.Check(Mp.size() == 2 && Near(static_cast<float>(Mp[0].Value), 12.5f) && Mp[0].Key == "mo_fa" && Mp[1].Key == "wu_dao", "MP 分攤：基礎 MP 平均分給各種類（25 ÷ 2 = 12.5），保持出現順序");
			const int DefId = AddNode(G, "Define", "", 0.f, 0.f).Id;
			R.Check(DefineNames(G).empty(), "定義名稱：空名不列");
			G.FindNode(DefId)->Name = "治療";
			R.Check(DefineNames(G).size() == 1 && DefineNames(G)[0] == "治療", "定義名稱：列出有名字的定義圖騰");
			{   // 定義圖騰與呼叫（2026-12-31）：呼叫的名字＝〔呼叫此容器〕＋〔呼叫〕輸入的名字；空白不列、不重複
				Graph CG;
				AddNode(CG, "Energy", "", 0.f, 0.f);
				const int ExId = AddNode(CG, "Structure", "Execute", 0.f, 0.f).Id;
				Act Zone; Zone.Id = "act_zone";
				Mod Call; Call.Id = "green_call_container"; Call.Text = "毒沼";
				Zone.Mods.push_back(Call);
				Act Call2; Call2.Id = "flow_call"; Call2.Param = "治療";
				Act Call3; Call3.Id = "flow_call"; Call3.Param = "治療";
				CG.Contents[ExId].Actions = { Zone, Call2, Call3 };
				const std::vector<std::string> CN = CallNames(CG);
				R.Check(CN.size() == 2 && CN[0] == "毒沼" && CN[1] == "治療", "呼叫名字：容器名字與呼叫的名字，不重複");
				R.Check(ContainerNameOf(Zone) == "毒沼", "容器名字：優先用〔呼叫此容器〕");
				Act Legacy; Legacy.Id = "act_zone"; Legacy.Param = "舊名";
				R.Check(ContainerNameOf(Legacy) == "舊名", "容器名字：沒有〔呼叫此容器〕時沿用舊的動作參數");
			}
			R.Check(IsLocked(30, 20) && !IsLocked(20, 20) && !IsLocked(1, 20), "等級鎖：需要等級大於玩家等級才鎖");
			const std::vector<std::string> Names = SuggestNames(7, 5);
			R.Check(Names.size() == 5 && Names == SuggestNames(7, 5) && Names != SuggestNames(8, 5) && Names[0] != Names[1], "隨機名稱：同種子同結果、不同種子不同、不重複");
			const Graph Starter = MakeStarterGraph();
			const Node& Energy = Starter.Nodes[0];
			const Vec2 Dot = PortAnchor(Energy, "Out");
			const PortHit Hit = HitTestPort(Starter, { Dot.X + 4.f, Dot.Y - 3.f });
			R.Check(Hit.bFound && Hit.NodeId == Energy.Id && Hit.Port == "Out" && !HitTestPort(Starter, { -900.f, -900.f }).bFound, "埠命中：點在主流程接點附近命中，遠處不命中");
			const Vec2 Gate = PortAnchor(Energy, "Gate");
			R.Check(Near(Gate.X, Energy.X + Energy.W + PortOffsetX) && HitTestPort(Starter, Gate).Port == "Gate", "埠命中：細節埠的接孔在右緣外側");
		}

		// 動畫曲線
		{
			R.Check(Near(CubicBezier(0.2f, 0.9f, 0.3f, 1.15f, 1.f), 1.f) && CubicBezier(0.2f, 0.9f, 0.3f, 1.15f, 0.f) == 0.f && EaseSpawn(0.5f) > 0.5f, "動畫：cubic-bezier 兩端為 0 與 1，出場曲線前段較快");
			const Pose Start = SpawnPose("Execute", 0.f);
			const Pose End = SpawnPose("Execute", 1.f);
			R.Check(Near(Start.Ty, -70.f) && Near(Start.Opacity, 0.f) && Near(End.Ty, 0.f) && Near(End.Opacity, 1.f) && Near(End.Sx, 1.f), "動畫：執行圖騰出場由上方 70px 落下、透明到不透明");
			float Pivot = 0.f;
			SpawnPose("Branch", 0.5f, &Pivot);
			R.Check(Near(Pivot, 1.f) && Near(SpawnPose("Repeat", 0.f).RotDeg, -200.f) && Near(SpawnPose("Choice", 0.f).Sx, 0.f), "動畫：分流以下緣為軸、重複起點旋轉 -200°、選擇由 0 縮放");
			float Dx = 0.f, Dy = 0.f;
			QuakeOffset(QuakeDuration * 0.15f, Dx, Dy);
			const bool bPeak = Near(Dx, -2.5f) && Near(Dy, 1.5f);
			QuakeOffset(QuakeDuration + 0.1f, Dx, Dy);
			R.Check(bPeak && Dx == 0.f && Dy == 0.f, "動畫：畫布震動 15% 處偏移 (-2.5, 1.5)，結束後歸零");
			const RingState Early = RingAt(0.1f, 0);
			R.Check(Early.bVisible && Early.Opacity < 1.f && !RingAt(0.1f, 1).bVisible && RingAt(0.2f, 1).bVisible && !RingAt(RingDuration + 0.5f, 0).bVisible, "動畫：擴散環第二圈晚 160ms 出現，結束後消失");
			float Rot = 0.f, Scale = 0.f;
			SpinPose(SpinDuration * 0.45f, Rot, Scale);
			const bool bMid = Near(Rot, 360.f, 1.f) && Near(Scale, 1.35f, 0.01f);
			SpinPose(SpinDuration + 0.1f, Rot, Scale);
			R.Check(bMid && Near(Rot, 0.f) && Near(Scale, 1.f), "動畫：MP 徽記旋轉 45% 處轉 360° 放大 1.35 倍，結束後復原");
			bool bEmbersOk = true;
			for (int I = 0; I < 50 && bEmbersOk; ++I)
			{
				const EmberState A = EmberAt(I, 3.f, 800.f, 600.f);
				const EmberState B = EmberAt(I, 3.f, 800.f, 600.f);
				bEmbersOk = A.X == B.X && A.Y == B.Y && A.Alpha >= 0.f && A.Alpha <= 1.f && A.Size >= 0.5f && A.Size <= 3.95f;
			}
			R.Check(bEmbersOk && EmberAt(1, 0.f, 800.f, 600.f).X != EmberAt(2, 0.f, 800.f, 600.f).X, "動畫：背景火星同一顆同一刻位置固定、不透明度在 0～1、各顆不同");
			R.Check(Near(FlowDistance(100.f, 0.f, 2.f, 0.f), 0.f) && Near(FlowDistance(100.f, 1.f, 2.f, 0.f), 50.f) && Near(FlowDistance(100.f, 2.f, 2.f, 0.f), 0.f), "動畫：流動光點沿折線循環");
		}

		// 運算式編輯：能放什麼、預設值、參數欄位
		{
			auto Has = [](const std::vector<ExprChoice>& L, const char* Key) { for (const ExprChoice& C : L) { if (C.Key == Key) return true; } return false; };
			const std::vector<ExprChoice> Cond = ChoicesFor('b');
			R.Check(Has(Cond, "cmp") && Has(Cond, "hurt") && Has(Cond, "dist") && !Has(Cond, "nen") && !Has(Cond, "coord") && Cond.front().Key == "cmp", "運算式選單：條件槽收條件與數值（距離要自動轉換；附近敵人數量已改由符文提供，不在選單），不收座標；型別相同的排前面");
			bool bConvertMarked = false;
			for (const ExprChoice& C : Cond) { if (C.Key == "dist") bConvertMarked = C.bConvert; }
			R.Check(bConvertMarked, "運算式選單：自動轉換的項目有標記");
			const std::vector<ExprChoice> Vec = ChoicesFor('v');
			R.Check(Has(Vec, "coord") && Has(Vec, "epos") && !Has(Vec, "self") && !Has(Vec, "hurt"), "運算式選單：座標槽收座標與實體位置（自己／最近敵人已改由符文提供）");
			const std::vector<ExprChoice> Op = ChoicesFor('m');
			R.Check(Has(Op, "const") && Has(Op, "coord") && !Has(Op, "cmp") && !Has(Op, "hurt"), "運算式選單：運算槽收數值與座標，不收條件");
			bool bAllMake = true;
			for (const char* Key : { "cmp", "logic", "hurt", "st", "const", "eattr", "bin", "dist", "comp", "var", "nen", "npr", "coord", "epos", "self", "nearest" })
			{
				bAllMake = bAllMake && MakeExprByKey(Key) != nullptr;
			}
			R.Check(bAllMake && MakeExprByKey("nope") == nullptr, "運算式：每個選單項都能建立預設運算式");
			ExprPtr Logic = MakeExprByKey("logic");
			Logic->B = MakeConst(1.0);
			R.Check(SetField(*Logic, 0, "not") && Logic->K == "not" && !Logic->B && !SetField(*Logic, 0, "nope"), "運算式欄位：邏輯改成「非」會清掉第二個運算元；不在清單內的選項拒絕");
			ExprPtr Num = MakeConst(0.0);
			R.Check(SetField(*Num, 0, "3.5") && Num->Value == 3.5 && !SetField(*Num, 0, "abc") && !SetField(*Num, 0, "") && Num->Value == 3.5, "運算式欄位：數字欄解析，壞輸入拒絕且不改動");
			ExprPtr Nearest = MakeExprByKey("nearest");
			R.Check(FieldsOf(*Nearest).size() == 2 && SetField(*Nearest, 0, "2") && Nearest->Index == 2 && SetField(*Nearest, 1, "7") && Nearest->Radius == 7.0, "運算式欄位：第 N 近的敵人有「第幾近」與「半徑」");
			R.Check(KindLabel(*MakeExprByKey("cmp")) == "比較" && SlotLabel(*MakeExprByKey("coord"), 2) == "Z" && SlotLabel(*MakeExprByKey("epos"), 0) == "實體", "運算式：刻印名稱與子槽名稱");
			ExprPtr Near = MakeExprByKey("npr");
			R.Check(SetField(*Near, 1, "敵人") && Near->What == "敵人" && FieldsOf(*MakeExprByKey("hurt")).empty() && FieldsOf(*MakeExprByKey("st")).size() == 2, "運算式欄位：附近數量可換對象；沒有參數的刻印回傳空欄位");
		}

		// 埠名稱、截斷與節點本體文字
		{
			R.Check(PortLabel("Gate") == "門檻" && PortLabel("Arm2") == "第 3 支" && PortLabel("Out").empty(), "顯示：埠的名稱");
			R.Check(TruncateUtf8("技能名稱很長很長很長", 4) == "技能名稱…" && TruncateUtf8("短", 4) == "短" && TruncateUtf8("abcdef", 3) == "abc…", "顯示：依字數截斷 UTF-8（中文不會被切一半）");
			const FTestCatalog Catalog;
			Graph G = MakeStarterGraph();
			const Node& Energy = G.Nodes[0];
			R.Check(NodeBodyLines(G, Energy, Catalog).at(0) == "尚未選 MP 類型", "節點文字：能量圖騰沒選 MP");
			ToggleManaType(G, Energy.Id, "mo_fa");
			R.Check(NodeBodyLines(G, G.Nodes[0], Catalog).at(0) == TruncateUtf8("MP：" + Catalog.ManaName("mo_fa"), 14), "節點文字：能量圖騰列出 MP 名稱");
			const int ExecId = G.Nodes[1].Id;
			R.Check(NodeBodyLines(G, G.Nodes[1], Catalog).at(0) == "還沒有動作", "節點文字：執行節點沒有動作");
			for (const char* Id : { "act_projectile", "act_area", "act_summon", "act_teleport" })
			{
				InsertAction(G, ExecId, MakeAction(Id, Catalog), -1, Catalog);
			}
			const std::vector<std::string> Lines = NodeBodyLines(G, *G.FindNode(ExecId), Catalog);
			R.Check(Lines.size() == 3 && Lines[2].find("還有 2 項") != std::string::npos, "節點文字：動作超過 3 行時最後一行寫「還有 N 項」");
		}

		// 初始圖與標題
		{
			const Graph Starter = MakeStarterGraph();
			R.Check(Starter.Nodes.size() == 2 && AllLinks(Starter).size() == 1 && Starter.Entry != 0, "初始圖：一個能量圖騰接一個執行圖騰，已設定入口");
			R.Check(Starter.Nodes[1].Y > Starter.Nodes[0].Y && Starter.Nodes[0].W > 0.f && Starter.Nodes[0].H > 0.f, "初始圖：已排版（執行在能量下方、有大小）");
			R.Check(NodeTitle(Starter.Nodes[0]) == "能量" && NodeTitle(Starter.Nodes[1]) == "執行", "標題：能量、執行");
			Node Def; Def.Kind = "Define"; Def.Name = "治療";
			R.Check(NodeTitle(Def) == "定義「治療」", "標題：定義圖騰帶名稱");
		}

		// 連線幾何與命中
		{
			Graph G;
			const int EnergyId = AddNode(G, "Energy", "", 0.f, 0.f).Id;
			const int IfId = AddNode(G, "Structure", "If", 0.f, 0.f).Id;
			const int ThenId = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
			G.FindNode(EnergyId)->Ports["Out"] = IfId;
			G.FindNode(IfId)->Ports["Then"] = ThenId;
			RelayoutGraph(G, MeasureForTest);

			const std::vector<LinkGeom> Links = AllLinks(G);
			R.Check(Links.size() == 2, "連線：兩條連線都有幾何");
			const LinkGeom* Main = nullptr;
			const LinkGeom* Detail = nullptr;
			for (const LinkGeom& L : Links)
			{
				(L.Kind == ELinkKind::Main ? Main : Detail) = &L;
			}
			R.Check(Main && Detail && Main->ParentId == EnergyId && Detail->ChildId == ThenId, "連線：分成主流程與細節兩種");
			if (Main)
			{
				const Node& Parent = *G.FindNode(EnergyId);
				const Node& Child = *G.FindNode(IfId);
				R.Check(Main->Points.size() == 4 && Near(Main->Points[0].X, Parent.X + MainDotOffsetX) && Near(Main->Points[0].Y, Parent.Y + Parent.H)
					&& Near(Main->Points[3].Y, Child.Y - 1.f) && Near(Main->Points[0].X, Main->Points[3].X), "連線：主流程是由上而下的直線（起點在父節點下緣、終點在子節點上緣）");
				const Vec2 OnLine{ Main->Points[0].X, (Main->Points[0].Y + Main->Points[3].Y) / 2.f };
				const LinkHit Hit = HitTestLink(G, { OnLine.X + 3.f, OnLine.Y }, 6.f);
				R.Check(Hit.bFound && Hit.Link.ChildId == IfId && Near(Hit.Distance, 3.f), "命中：點在主流程連線旁 3 單位 → 命中該連線");
				R.Check(!HitTestLink(G, { OnLine.X + 30.f, OnLine.Y }, 6.f).bFound, "命中：離連線太遠 → 沒命中");
			}
			if (Detail)
			{
				const Node& Parent = *G.FindNode(IfId);
				const Node& Child = *G.FindNode(ThenId);
				R.Check(Detail->Points.size() == 4 && Near(Detail->Points[0].X, Parent.X + Parent.W + PortOffsetX) && Near(Detail->Points[3].X, Child.X - 1.f), "連線：細節連線從父節點右側接孔到子節點左側");
			}
			const Node& If = *G.FindNode(IfId);
			R.Check(HitTestNode(G, { If.X + 10.f, If.Y + 10.f }) == IfId && HitTestNode(G, { -500.f, -500.f }) == 0, "命中：點在節點內回傳該節點，空白處回傳 0");
			// 重疊時取最上層（陣列較後面的）
			Graph Overlap;
			const int Under = AddNode(Overlap, "Structure", "Execute", 0.f, 0.f).Id;
			const int Over = AddNode(Overlap, "Structure", "Execute", 0.f, 0.f).Id;
			for (Node& N : Overlap.Nodes) { N.X = 10.f; N.Y = 10.f; N.W = 100.f; N.H = 60.f; }
			R.Check(HitTestNode(Overlap, { 50.f, 40.f }) == Over && Under != Over, "命中：節點重疊時取最上層");
			R.Check(Near(DistanceToPolyline({ { 0.f, 0.f }, { 10.f, 0.f } }, { 5.f, 4.f }), 4.f) && Near(DistanceToPolyline({ { 0.f, 0.f }, { 10.f, 0.f } }, { 13.f, 4.f }), 5.f), "幾何：點到線段的距離（含超出端點的情況）");
		}
	}
}
