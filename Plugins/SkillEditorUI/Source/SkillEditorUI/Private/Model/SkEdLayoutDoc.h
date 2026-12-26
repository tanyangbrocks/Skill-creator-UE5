// 編輯器專用檔（使用者 2026-12-24 決定：版面相關資料另存，不放進引擎存檔，比較穩）。
// 內容：沒有上游的節點（根節點）的座標、修飾在動作旁邊的格子座標、懸空刻印。
// 這些資料引擎不需要，遺失也不會影響技能的效果，只會讓畫面重新排版。
// 純 C++（不含 UE 標頭）。檔案讀寫由 UE 端負責（路徑由遊戲端決定）。
#pragma once

#include "SkEdGraph.h"

#include <string>

namespace SkEd
{
	constexpr int LayoutDocVersion = 1;

	// 把目前圖的版面資料轉成 JSON 文字
	std::string SerializeLayout(const Graph& G);

	// 把版面檔套回圖上。OutWarnings 列出對不上的項目（例如節點已被刪除、動作數量改了），那些項目直接略過。
	// 檔案壞掉或版本較新時回傳 false，圖不會被修改。
	bool ApplyLayout(const std::string& Json, Graph& G, std::vector<std::string>& OutWarnings, std::string& OutError);
}
