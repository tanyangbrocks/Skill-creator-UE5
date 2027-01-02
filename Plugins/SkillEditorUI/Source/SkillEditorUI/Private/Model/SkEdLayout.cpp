#include "SkEdLayout.h"
#include "DiagLog.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <vector>

namespace SkEd
{
	float PortRowCenter(const Node& N, const std::string& Port)
	{
		const std::vector<std::string> Detail = DetailPortsOf(N);
		const auto It = std::find(Detail.begin(), Detail.end(), Port);
		const int Row = static_cast<int>(It - Detail.begin());
		return SocketTop + static_cast<float>(Row) * SocketStep + SocketDiameter / 2.f;
	}

	namespace
	{
		struct Extent
		{
			float Right = 0.f;
			float Bottom = 0.f;
		};

		Extent PlaceNode(Graph& G, std::set<int>& Seen, Node& N, float X, float Y)
		{
			Seen.insert(N.Id);
			N.X = X;
			N.Y = Y;
			Extent Result;
			Result.Right = X + N.W;
			Result.Bottom = Y + N.H;
			float Cursor = Y;
			const float ChildX = X + N.W + HorizontalGap;
			for (const std::string& Port : DetailPortsOf(N))
			{
				auto It = N.Ports.find(Port);
				if (It == N.Ports.end() || Seen.count(It->second))
				{
					SC_EXIT(SkEdExit, "檔案", "It_N_Ports_end_Seen_count_It_second");
					continue;
				}
				Node* Child = G.FindNode(It->second);
				if (!Child)
				{
					SC_EXIT(SkEdExit, "檔案", "Child");
					continue;
				}
				const float ChildY = std::max(Y + PortRowCenter(N, Port) - 18.f, Cursor);
				const Extent Sub = PlaceNode(G, Seen, *Child, ChildX, ChildY);
				Cursor = Sub.Bottom + VerticalGap * 0.6f;
				Result.Right = std::max(Result.Right, Sub.Right);
				Result.Bottom = std::max(Result.Bottom, Sub.Bottom);
			}
			for (const std::string& Port : PortsOf(N))
			{
				if (!IsMainPort(N, Port))
				{
					SC_EXIT(SkEdExit, "檔案", "IsMainPort_N_Port");
					continue;
				}
				auto It = N.Ports.find(Port);
				if (It == N.Ports.end() || Seen.count(It->second))
				{
					SC_EXIT(SkEdExit, "檔案", "It_N_Ports_end_Seen_count_It_second");
					break;
				}
				Node* Next = G.FindNode(It->second);
				if (!Next)
				{
					SC_EXIT(SkEdExit, "檔案", "Next");
					break;
				}
				const Extent Sub = PlaceNode(G, Seen, *Next, X, Result.Bottom + VerticalGap);
				Result.Right = std::max(Result.Right, Sub.Right);
				Result.Bottom = Sub.Bottom;
				break;
			}
			return Result;
		}
	}

	void RelayoutGraph(Graph& G, const MeasureFn& Measure)
	{
		if (Measure)
		{
			for (Node& N : G.Nodes)
			{
				Measure(N);
			}
		}
		std::set<int> Seen;
		for (Node& N : G.Nodes)
		{
			if (!ParentOf(G, N.Id) && !Seen.count(N.Id))
			{
				PlaceNode(G, Seen, N, N.X, N.Y);
			}
		}
	}

	MagnetResult FindMagnet(Graph& G, const MeasureFn& Measure, int DragRoot, const std::set<int>& DragChain, float X, float Y)
	{
		MagnetResult Best;
		Node* Dragged = G.FindNode(DragRoot);
		if (!Dragged)
		{
			SC_EXIT(SkEdExit, "檔案", "Dragged");
			return Best;
		}
		const float DragW = Dragged->W;
		const float DragH = Dragged->H;
		auto Consider = [&Best](float Distance, MagnetResult Candidate)
		{
			if (Distance < MagnetRadius && (!Best.bFound || Distance < Best.Distance))
			{
				Candidate.Distance = Distance;
				Candidate.bFound = true;
				Best = Candidate;
			}
		};
		for (const Node& Target : G.Nodes)
		{
			if (DragChain.count(Target.Id))
			{
				SC_EXIT(SkEdExit, "檔案", "DragChain_count_Target_Id");
				continue;
			}
			// 被拖的節點接在 Target 的某個埠下
			std::vector<std::string> FreePorts;
			std::vector<std::string> FreeDetail;
			for (const std::string& Port : PortsOf(Target))
			{
				if (LinkError(G, &Target, Port, Dragged, true).empty())
				{
					FreePorts.push_back(Port);
					if (!IsMainPort(Target, Port))
					{
						FreeDetail.push_back(Port);
					}
				}
			}
			for (const std::string& Port : FreePorts)
			{
				const bool bMain = IsMainPort(Target, Port);
				const float SnapX = bMain ? Target.X : Target.X + Target.W + HorizontalGap;
				const float SnapY = bMain ? Target.Y + Target.H + VerticalGap : Target.Y + PortRowCenter(Target, Port) - 18.f;
				float Distance = std::hypot(X - SnapX, Y - SnapY);
				if (!bMain && FreeDetail.size() == 1 && X >= Target.X + Target.W - 20.f && X <= Target.X + Target.W + HorizontalGap + MagnetRadius && Y >= Target.Y - 100.f && Y <= Target.Y + Target.H + 100.f)
				{
					Distance = std::min(Distance, MagnetRadius * 0.9f);
				}
				if (bMain && X >= Target.X - 100.f && X <= Target.X + Target.W - 100.f && Y >= Target.Y + Target.H - 20.f && Y <= Target.Y + Target.H + VerticalGap + MagnetRadius)
				{
					Distance = std::min(Distance, MagnetRadius * 0.9f);
				}
				MagnetResult Candidate;
				Candidate.bAsChild = true;
				Candidate.TargetNode = Target.Id;
				Candidate.Port = Port;
				Candidate.SnapX = SnapX;
				Candidate.SnapY = SnapY;
				Consider(Distance, Candidate);
			}
			// 被拖的節點變成 Target 的父節點
			for (const std::string& Port : PortsOf(*Dragged))
			{
				if (!LinkError(G, Dragged, Port, &Target).empty())
				{
					SC_EXIT(SkEdExit, "檔案", "LinkError_G_Dragged_Port_Target_empty");
					continue;
				}
				const bool bMain = IsMainPort(*Dragged, Port);
				const float SnapX = bMain ? Target.X : Target.X - DragW - HorizontalGap;
				const float SnapY = bMain ? Target.Y - DragH - VerticalGap : Target.Y + 18.f - PortRowCenter(*Dragged, Port);
				MagnetResult Candidate;
				Candidate.bAsChild = false;
				Candidate.TargetNode = Target.Id;
				Candidate.Port = Port;
				Candidate.SnapX = SnapX;
				Candidate.SnapY = SnapY;
				Consider(std::hypot(X - SnapX, Y - SnapY), Candidate);
			}
		}
		if (!Best.bFound)
		{
			SC_EXIT(SkEdExit, "檔案", "Best_bFound");
			return Best;
		}
		// 模擬：暫時接上並排版，取得連上後被拖節點的位置，再還原
		std::vector<std::tuple<int, float, float>> Saved;
		for (const Node& N : G.Nodes)
		{
			Saved.emplace_back(N.Id, N.X, N.Y);
		}
		Node* Target = G.FindNode(Best.TargetNode);
		float ResultX = 0.f;
		float ResultY = 0.f;
		if (Best.bAsChild)
		{
			Target->Ports[Best.Port] = Dragged->Id;
			RelayoutGraph(G, Measure);
			ResultX = Dragged->X;
			ResultY = Dragged->Y;
			Target->Ports.erase(Best.Port);
		}
		else
		{
			const float TargetX0 = Target->X;
			const float TargetY0 = Target->Y;
			Dragged->X = 0.f;
			Dragged->Y = 0.f;
			Dragged->Ports[Best.Port] = Target->Id;
			RelayoutGraph(G, Measure);
			const float TargetX1 = Target->X;
			const float TargetY1 = Target->Y;
			Dragged->Ports.erase(Best.Port);
			ResultX = TargetX0 - TargetX1;
			ResultY = TargetY0 - TargetY1;
		}
		for (const auto& Entry : Saved)
		{
			if (Node* N = G.FindNode(std::get<0>(Entry)))
			{
				N->X = std::get<1>(Entry);
				N->Y = std::get<2>(Entry);
			}
		}
		Best.SnapX = ResultX;
		Best.SnapY = ResultY;
		return Best;
	}
}
