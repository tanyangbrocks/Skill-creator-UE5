#include "SkEdView.h"
#include "SkEdLayout.h"
#include "SkEdOps.h"

#include <algorithm>
#include <cmath>

namespace SkEd
{
	namespace
	{
		float Clamp(float V, float Lo, float Hi) { return std::min(Hi, std::max(Lo, V)); }

		float DistanceToSegment(Vec2 A, Vec2 B, Vec2 P)
		{
			const float Dx = B.X - A.X;
			const float Dy = B.Y - A.Y;
			const float LenSq = Dx * Dx + Dy * Dy;
			float T = 0.f;
			if (LenSq > 0.f)
			{
				T = Clamp(((P.X - A.X) * Dx + (P.Y - A.Y) * Dy) / LenSq, 0.f, 1.f);
			}
			const float Cx = A.X + T * Dx - P.X;
			const float Cy = A.Y + T * Dy - P.Y;
			return std::sqrt(Cx * Cx + Cy * Cy);
		}
	}

	Camera ResetCamera() { return Camera(); }

	Vec2 WorldToView(const Camera& Cam, Vec2 World)
	{
		return { Cam.PanX + World.X * Cam.Zoom, Cam.PanY + World.Y * Cam.Zoom };
	}

	Vec2 ViewToWorld(const Camera& Cam, Vec2 View)
	{
		return { (View.X - Cam.PanX) / Cam.Zoom, (View.Y - Cam.PanY) / Cam.Zoom };
	}

	Camera ZoomAt(const Camera& Cam, Vec2 CursorInView, bool bWheelUp)
	{
		const float Raw = Cam.Zoom + (bWheelUp ? ZoomStep : -ZoomStep);
		const float NewZoom = Clamp(std::round(Raw * 100.f) / 100.f, ZoomMin, ZoomMax);
		const float K = NewZoom / Cam.Zoom;
		Camera Out;
		Out.PanX = CursorInView.X - (CursorInView.X - Cam.PanX) * K;
		Out.PanY = CursorInView.Y - (CursorInView.Y - Cam.PanY) * K;
		Out.Zoom = NewZoom;
		return Out;
	}

	Camera PanFrom(const Camera& StartCam, Vec2 Delta)
	{
		Camera Out = StartCam;
		Out.PanX += Delta.X;
		Out.PanY += Delta.Y;
		return Out;
	}

	LinkGeom LinkOf(const Node& Parent, const std::string& Port, const Node& Child)
	{
		LinkGeom L;
		L.ParentId = Parent.Id;
		L.Port = Port;
		L.ChildId = Child.Id;
		if (IsMainPort(Parent, Port))
		{
			const float X1 = Parent.X + MainDotOffsetX;
			const float Y1 = Parent.Y + Parent.H;
			const float X2 = Child.X + MainDotOffsetX;
			const float Y2 = Child.Y;
			const float MidY = (Y1 + Y2) / 2.f;
			L.Kind = ELinkKind::Main;
			L.Points = { { X1, Y1 }, { X1, MidY }, { X2, MidY }, { X2, Y2 - 1.f } };
		}
		else
		{
			const float X1 = Parent.X + Parent.W + PortOffsetX;
			const float Y1 = Parent.Y + PortRowCenter(Parent, Port);
			const float X2 = Child.X;
			const float Y2 = Child.Y + 19.f;
			const float MidX = X1 + (X2 - X1) / 2.f;
			L.Kind = Port == "Gate" ? ELinkKind::Gate : ELinkKind::Detail;
			L.Points = { { X1, Y1 }, { MidX, Y1 }, { MidX, Y2 }, { X2 - 1.f, Y2 } };
		}
		return L;
	}

	std::vector<LinkGeom> AllLinks(const Graph& G)
	{
		std::vector<LinkGeom> Out;
		for (const Node& N : G.Nodes)
		{
			for (const auto& Pair : N.Ports)
			{
				const Node* Child = G.FindNode(Pair.second);
				if (Child)
				{
					Out.push_back(LinkOf(N, Pair.first, *Child));
				}
			}
		}
		return Out;
	}

	float DistanceToPolyline(const std::vector<Vec2>& Points, Vec2 P)
	{
		if (Points.empty())
		{
			return 1e30f;
		}
		if (Points.size() == 1)
		{
			return std::sqrt((Points[0].X - P.X) * (Points[0].X - P.X) + (Points[0].Y - P.Y) * (Points[0].Y - P.Y));
		}
		float Best = 1e30f;
		for (size_t i = 0; i + 1 < Points.size(); ++i)
		{
			Best = std::min(Best, DistanceToSegment(Points[i], Points[i + 1], P));
		}
		return Best;
	}

	LinkHit HitTestLink(const Graph& G, Vec2 WorldPoint, float Tolerance)
	{
		LinkHit Best;
		for (const LinkGeom& L : AllLinks(G))
		{
			const float D = DistanceToPolyline(L.Points, WorldPoint);
			if (D <= Tolerance && (!Best.bFound || D < Best.Distance))
			{
				Best.bFound = true;
				Best.Link = L;
				Best.Distance = D;
			}
		}
		return Best;
	}

	std::string NodeTitle(const Node& N)
	{
		if (N.Kind == "Energy") return "能量";
		if (N.Kind == "Define") return N.Name.empty() ? std::string("定義") : "定義「" + N.Name + "」";
		if (N.Structure == "If") return "如果";
		if (N.Structure == "Repeat") return "重複";
		if (N.Structure == "Branch") return "分流";
		if (N.Structure == "Execute") return "執行";
		if (N.Structure == "Choice") return "選擇";
		if (N.Structure == "Require") return "使用條件";
		return N.Kind;
	}

	Graph MakeStarterGraph()
	{
		Graph G;
		const int EnergyId = AddNode(G, "Energy", "", 0.f, 0.f).Id;
		const int ExecId = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
		ConnectNodes(G, EnergyId, "Out", ExecId);
		RelayoutGraph(G, [](Node& N)
		{
			N.W = NodeMinWidth + 40.f;
			const int DetailCount = static_cast<int>(DetailPortsOf(N).size());
			N.H = std::max(90.f, SocketTop + static_cast<float>(DetailCount) * SocketStep + 8.f);
		});
		return G;
	}

	int HitTestNode(const Graph& G, Vec2 WorldPoint)
	{
		for (size_t i = G.Nodes.size(); i-- > 0;)
		{
			const Node& N = G.Nodes[i];
			if (WorldPoint.X >= N.X && WorldPoint.X <= N.X + N.W && WorldPoint.Y >= N.Y && WorldPoint.Y <= N.Y + N.H)
			{
				return N.Id;
			}
		}
		return 0;
	}
}
