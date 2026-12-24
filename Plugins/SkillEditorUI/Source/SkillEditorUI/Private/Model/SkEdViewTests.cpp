// 視角、連線幾何、命中判斷的測試。
#include "SkEdTestSupport.h"
#include "SkEdLayout.h"
#include "SkEdOps.h"
#include "SkEdView.h"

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
