#include "SkEdView.h"
#include "DiagLog.h"
#include "SkEdLayout.h"
#include "SkEdOps.h"
#include "SkEdValidate.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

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
			SC_EXIT(SkEdExit, "檔案", "Points_empty");
			return 1e30f;
		}
		if (Points.size() == 1)
		{
			SC_EXIT(SkEdExit, "檔案", "Points_size_1");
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
		if (N.Kind == "Energy") { SC_EXIT(SkEdExit, "檔案", "N_Kind_Energy"); return "能量"; }
		if (N.Kind == "Define") { SC_EXIT(SkEdExit, "檔案", "N_Kind_Define"); return N.Name.empty() ? std::string("定義") : "定義「" + N.Name + "」"; }
		if (N.Structure == "If") { SC_EXIT(SkEdExit, "檔案", "N_Structure_If"); return "如果"; }
		if (N.Structure == "Repeat") { SC_EXIT(SkEdExit, "檔案", "N_Structure_Repeat"); return "重複"; }
		if (N.Structure == "Branch") { SC_EXIT(SkEdExit, "檔案", "N_Structure_Branch"); return "分流"; }
		if (N.Structure == "Execute") { SC_EXIT(SkEdExit, "檔案", "N_Structure_Execute"); return "執行"; }
		if (N.Structure == "Choice") { SC_EXIT(SkEdExit, "檔案", "N_Structure_Choice"); return "選擇"; }
		if (N.Structure == "Require") { SC_EXIT(SkEdExit, "檔案", "N_Structure_Require"); return "使用條件"; }
		if (N.Structure == "Modify") { SC_EXIT(SkEdExit, "檔案", "N_Structure_Modify"); return "改造"; }
		return N.Kind;
	}

	std::string PortLabel(const std::string& Port)
	{
		if (Port == "Gate") { SC_EXIT(SkEdExit, "檔案", "Port_Gate"); return "門檻"; }
		if (Port == "Modify") { SC_EXIT(SkEdExit, "檔案", "Port_Modify"); return "改造"; }
		if (Port == "Then") { SC_EXIT(SkEdExit, "檔案", "Port_Then"); return "成立"; }
		if (Port == "Else") { SC_EXIT(SkEdExit, "檔案", "Port_Else"); return "不成立"; }
		if (Port == "After") { SC_EXIT(SkEdExit, "檔案", "Port_After"); return "之後"; }
		if (Port == "Body") { SC_EXIT(SkEdExit, "檔案", "Port_Body"); return "每次"; }
		if (Port.rfind("Arm", 0) == 0 && Port.size() > 3)
		{
			SC_EXIT(SkEdExit, "檔案", "Port_rfind_0_0_Port_size_3");
			return "第 " + std::to_string(std::atoi(Port.c_str() + 3) + 1) + " 支";
		}
		return std::string();
	}

	std::string TruncateUtf8(const std::string& Text, size_t MaxChars)
	{
		size_t Chars = 0;
		size_t I = 0;
		while (I < Text.size())
		{
			if (Chars == MaxChars)
			{
				SC_EXIT(SkEdExit, "檔案", "Chars_MaxChars");
				return Text.substr(0, I) + "…";
			}
			I++;
			while (I < Text.size() && (static_cast<unsigned char>(Text[I]) & 0xC0) == 0x80)
			{
				I++;   // 續位元組
			}
			Chars++;
		}
		return Text;
	}

	std::vector<std::string> NodeBodyLines(const Graph& G, const Node& N, const ISkEdCatalog& Catalog, size_t MaxLines, size_t MaxChars)
	{
		std::vector<std::string> Lines;
		auto ContentIt = G.Contents.find(N.Id);
		const Content* C = ContentIt == G.Contents.end() ? nullptr : &ContentIt->second;
		auto CondText = [&]() { return C && C->Cond ? ExprText(C->Cond.get()) : std::string("尚未設定條件"); };
		if (N.Kind == "Energy")
		{
			if (N.Mana.empty())
			{
				Lines.push_back("尚未選 MP 類型");
			}
			else
			{
				std::string Text = "MP：";
				for (size_t I = 0; I < N.Mana.size(); ++I)
				{
					Text += (I ? "、" : "") + Catalog.ManaName(N.Mana[I]);
				}
				Lines.push_back(Text);
			}
		}
		else if (N.Kind == "Define")
		{
			Lines.push_back(N.Name.empty() ? "尚未命名" : N.Name);
		}
		else if (N.Structure == "If" || N.Structure == "Require")
		{
			Lines.push_back(CondText());
			if (N.Structure == "If" && N.Trigger != "WhileTrue")
			{
				Lines.push_back(N.Trigger == "RisingEdge" ? "剛成立才觸發" : N.Trigger == "FallingEdge" ? "剛不成立才觸發" : "第一次成立才觸發");
			}
		}
		else if (N.Structure == "Repeat")
		{
			if (N.Mode == "Count")
			{
				Lines.push_back(std::to_string(N.Count) + " 次");
			}
			else
			{
				Lines.push_back(std::string(N.Mode == "ForEachNearby" ? "對每個附近敵人" : N.Mode == "While" ? "條件成立時" : "直到條件") + (N.Mode == "ForEachNearby" ? "" : "：" + CondText()));
			}
		}
		else if (N.Structure == "Branch" || N.Structure == "Choice")
		{
			Lines.push_back(N.Structure == "Choice" ? std::to_string(N.Arms) + " 選 1" : std::to_string(N.Arms) + " 支・" + (N.BranchMode == "Sequential" ? "依序" : N.BranchMode == "OddEven" ? "單雙交替" : "隨機"));
		}
		else if (N.Structure == "Execute")
		{
			if (!C || C->Actions.empty())
			{
				Lines.push_back("還沒有動作");
			}
			else
			{
				for (const Act& A : C->Actions)
				{
					const CatalogAction* Def = Catalog.FindAction(A.Id);
					std::string Text = Def ? Def->Name : A.Id;
					if (Def)
					{
						for (const CatalogOption& O : Def->Options)
						{
							if (O.Value == A.Option)
							{
								Text += "・" + O.Name;
							}
						}
					}
					Lines.push_back(Text);
				}
			}
		}
		if (Lines.size() > MaxLines)
		{
			const size_t More = Lines.size() - (MaxLines - 1);
			Lines.resize(MaxLines - 1);
			Lines.push_back("…還有 " + std::to_string(More) + " 項");
		}
		for (std::string& Line : Lines)
		{
			Line = TruncateUtf8(Line, MaxChars);
		}
		return Lines;
	}

	std::vector<MpEntry> MpList(const Graph& G, const ISkEdCatalog& Catalog)
	{
		std::vector<std::string> Types;
		for (const Node& N : G.Nodes)
		{
			if (N.Kind != "Energy")
			{
				SC_EXIT(SkEdExit, "檔案", "N_Kind");
				continue;
			}
			for (const std::string& Key : N.Mana)
			{
				if (std::find(Types.begin(), Types.end(), Key) == Types.end())
				{
					Types.push_back(Key);
				}
			}
		}
		std::vector<MpEntry> Out;
		if (Types.empty())
		{
			SC_EXIT(SkEdExit, "檔案", "Types_empty");
			return Out;
		}
		const double Each = std::round(static_cast<double>(G.BaseMp) / static_cast<double>(Types.size()) * 10.0) / 10.0;
		for (const std::string& Key : Types)
		{
			Out.push_back({ Key, Catalog.ManaName(Key), Each });
		}
		std::stable_sort(Out.begin(), Out.end(), [](const MpEntry& A, const MpEntry& B) { return A.Value > B.Value; });
		return Out;
	}

	std::vector<std::string> DefineNames(const Graph& G)
	{
		std::vector<std::string> Out;
		for (const Node& N : G.Nodes)
		{
			if (N.Kind == "Define" && !N.Name.empty())
			{
				Out.push_back(N.Name);
			}
		}
		return Out;
	}

	std::string ContainerNameOf(const Act& A)
	{
		for (const Mod& M : A.Mods)
		{
			if (M.Id == "green_call_container")
			{
				SC_EXIT(SkEdExit, "檔案", "M_Id");
				return M.Text;
			}
		}
		return A.Param;
	}

	std::vector<std::string> CallNames(const Graph& G)
	{
		std::vector<std::string> Out;
		auto Add = [&Out](const std::string& Name)
		{
			if (!Name.empty() && std::find(Out.begin(), Out.end(), Name) == Out.end())
			{
				Out.push_back(Name);
			}
		};
		for (const auto& Entry : G.Contents)
		{
			for (const Act& A : Entry.second.Actions)
			{
				if (A.Id == "flow_call")
				{
					Add(A.Param);
				}
				for (const Mod& M : A.Mods)
				{
					if (M.Id == "green_call_container")
					{
						Add(M.Text);
					}
				}
			}
		}
		return Out;
	}

	std::vector<std::string> SuggestNames(unsigned Seed, size_t Count)
	{
		static const char* const A[] = { "蒼", "赤", "玄", "霜", "雷", "焰", "星", "月", "風", "影", "潮", "曜", "霧", "煌", "寂", "翠", "銀", "紫電", "白羽", "夜", "朔", "炎", "凜", "幽", "天" };
		static const char* const B[] = { "月", "星", "牙", "翼", "淵", "嵐", "火", "雪", "鋒", "夢", "塵", "輪", "雨", "光", "灰", "刃", "潮", "烙", "鳴", "環" };
		static const char* const C[] = { "斬", "訣", "陣", "咒", "擊", "舞", "歌", "劫", "印", "引", "葬", "弧", "祭", "域", "閃", "絕", "式", "願" };
		unsigned State = Seed * 2654435761u + 12345u;
		auto Next = [&State]() { State = State * 1664525u + 1013904223u; return State >> 8; };
		std::vector<std::string> Out;
		int Guard = 0;
		while (Out.size() < Count && Guard++ < 1000)
		{
			const std::string Name = std::string(A[Next() % (sizeof(A) / sizeof(A[0]))]) + B[Next() % (sizeof(B) / sizeof(B[0]))] + C[Next() % (sizeof(C) / sizeof(C[0]))];
			if (std::find(Out.begin(), Out.end(), Name) == Out.end())
			{
				Out.push_back(Name);
			}
		}
		return Out;
	}

	Vec2 PortAnchor(const Node& N, const std::string& Port)
	{
		if (IsMainPort(N, Port))
		{
			SC_EXIT(SkEdExit, "檔案", "IsMainPort_N_Port");
			return { N.X + MainDotOffsetX, N.Y + N.H };
		}
		return { N.X + N.W + PortOffsetX, N.Y + PortRowCenter(N, Port) };
	}

	PortHit HitTestPort(const Graph& G, Vec2 WorldPoint, float Radius)
	{
		PortHit Best;
		float BestDistance = Radius;
		for (size_t I = G.Nodes.size(); I-- > 0;)
		{
			const Node& N = G.Nodes[I];
			for (const std::string& Port : PortsOf(N))
			{
				const Vec2 P = PortAnchor(N, Port);
				const float D = std::hypot(WorldPoint.X - P.X, WorldPoint.Y - P.Y);
				if (D <= BestDistance)
				{
					BestDistance = D;
					Best.bFound = true;
					Best.NodeId = N.Id;
					Best.Port = Port;
				}
			}
		}
		return Best;
	}

	Graph MakeStarterGraph()
	{
		Graph G;
		const int EnergyId = AddNode(G, "Energy", "", 0.f, 0.f).Id;
		const int ExecId = AddNode(G, "Structure", "Execute", 0.f, 0.f).Id;
		ConnectNodes(G, EnergyId, "Out", ExecId);
		RelayoutGraph(G, DefaultMeasure);
		return G;
	}

	void DefaultMeasure(Node& N)
	{
		N.W = NodeMinWidth + 40.f;
		const int DetailCount = static_cast<int>(DetailPortsOf(N).size());
		N.H = std::max(90.f, SocketTop + static_cast<float>(DetailCount) * SocketStep + 8.f);
	}

	int HitTestNode(const Graph& G, Vec2 WorldPoint)
	{
		for (size_t i = G.Nodes.size(); i-- > 0;)
		{
			const Node& N = G.Nodes[i];
			if (WorldPoint.X >= N.X && WorldPoint.X <= N.X + N.W && WorldPoint.Y >= N.Y && WorldPoint.Y <= N.Y + N.H)
			{
				SC_EXIT(SkEdExit, "檔案", "WorldPoint_X_N_X_WorldPoint_X_N_X_N_W_WorldPoint_Y_N_Y_W");
				return N.Id;
			}
		}
		return 0;
	}
}
