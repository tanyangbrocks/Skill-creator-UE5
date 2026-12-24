// 技能節點編輯器的規則層（三）：自動排版與磁吸。
// 節點的實際大小取決於畫面（文字寬度等），所以由呼叫端傳入「量測函式」；規則層只負責位置。
// 純 C++（不含 UE 標頭）。移植自 docs/網頁原型 的 computeLayout／findMagnet／simulate。
#pragma once

#include "SkEdGraph.h"

#include <functional>
#include <set>
#include <string>

namespace SkEd
{
	// 排版常數（與網頁原型相同；單位：畫布像素）
	constexpr float NodeMinWidth = 200.f;
	constexpr float NodeMaxWidth = 600.f;
	constexpr float HorizontalGap = 88.f;     // 細節分支與父節點的水平間距
	constexpr float VerticalGap = 40.f;       // 主流程上下節點的間距
	constexpr float PortOffsetX = 34.f;       // 接孔中心離節點右緣的距離
	constexpr float MainDotOffsetX = 46.f;    // 主流程接點離節點左緣的距離（上下節點的連線因此是直線）
	constexpr float SocketTop = 46.f;
	constexpr float SocketStep = 38.f;
	constexpr float SocketDiameter = 30.f;
	constexpr float MagnetRadius = 300.f;     // 約 1.5 個節點寬

	using MeasureFn = std::function<void(Node&)>;   // 填好 Node 的 W、H；可為空（沿用現有大小）

	// 細節埠（非主流程埠）的中心離節點上緣多遠
	float PortRowCenter(const Node& N, const std::string& Port);

	// 對整個圖重新排版：沒有父節點的節點保持原位置，其餘依「主流程往下、細節往右、左對齊」排。
	void RelayoutGraph(Graph& G, const MeasureFn& Measure);

	struct MagnetResult
	{
		bool bFound = false;
		bool bAsChild = false;     // true：被拖的節點接在目標節點的埠下；false：被拖的節點變成目標節點的父節點
		int TargetNode = 0;
		std::string Port;
		float Distance = 0.f;
		float SnapX = 0.f, SnapY = 0.f;   // 連上後被拖節點的左上角（已模擬排版）
	};

	// 被拖動的節點（連同下游 DragChain）在 (X, Y) 附近時，找最近的可連接埠。
	// 會暫時修改 G 做排版模擬，結束前還原所有位置與連線。
	MagnetResult FindMagnet(Graph& G, const MeasureFn& Measure, int DragRoot, const std::set<int>& DragChain, float X, float Y);
}
