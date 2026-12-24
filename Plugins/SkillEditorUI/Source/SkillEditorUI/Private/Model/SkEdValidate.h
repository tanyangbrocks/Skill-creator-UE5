// 技能節點編輯器的規則層（六）：整張圖的檢查、摘要文字、需要的玩家等級。純 C++。
// 移植自 docs/網頁原型 與 C++ 原型的 validate／describe／maxLevel；文字訊息與原型相同。
// 注意：這是「編輯器端」的檢查（給玩家即時回饋）；存檔前引擎端仍會用 FSpellGraph::Validate 與 FEngraveValidator 再檢查一次。
#pragma once

#include "SkEdGraph.h"

#include <string>
#include <utility>
#include <vector>

namespace SkEd
{
	struct Issue
	{
		char Severity = 'e';   // 'e' 錯誤（不能儲存）／'w' 警告
		int NodeId = 0;        // 0＝與整張圖有關
		std::string Message;
	};
	// ManaTypeLimit：整個技能整構的 MP 種類總上限（預設 3；特殊方式 5 由遊戲端傳入）
	std::vector<Issue> ValidateGraph(const Graph& G, const ISkEdCatalog& Catalog, int ManaTypeLimit = MaxManaTypesTotal);
	bool HasErrors(const std::vector<Issue>& Issues);

	// 摘要：每一行是（縮排層級，文字）
	std::vector<std::pair<int, std::string>> DescribeGraph(const Graph& G, const ISkEdCatalog& Catalog);
	std::string ModText(const Mod& M, const ISkEdCatalog& Catalog);

	// 整張圖（只算會被執行的節點）用到的刻印中，最高的解鎖等級
	int MaxRequiredLevel(const Graph& G, const ISkEdCatalog& Catalog);
}
