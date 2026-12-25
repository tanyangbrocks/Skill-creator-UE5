// 轉接層（三）：編輯器的節點圖（SkEd::Graph）⇄ 引擎的存檔模型（FSpellGraph＋FSpellGraphContents）。
// 欄位對照見 docs/skill-editor-model-mapping.md。引擎沒有的功能會列在 Unsupported，並讓轉換失敗（不默默丟掉）。
// ⚠️ 尚未在 UE5 編譯過（雲端撰寫）。
#pragma once

#include "CoreMinimal.h"
#include "NodeContent.h"
#include "SpellGraph.h"
#include "Model/SkEdGraph.h"

namespace SkEd
{
	struct FConvertReport
	{
		TArray<FString> Errors;     // 引擎不支援或內容有誤的地方（有任何一條就不該存檔）
		TArray<FString> Warnings;   // 不影響存檔但會遺失的東西（例如懸空刻印不會存）
		bool Ok() const { return Errors.Num() == 0; }
	};

	// 編輯器 → 引擎。引擎端的結構檢查（FSpellGraph::Validate）與刻印檢查由呼叫端接著做。
	bool ToEngineGraph(const Graph& Source, const ISkEdCatalog& Catalog, FSpellGraph& OutGraph, FSpellGraphContents& OutContents, FConvertReport& Report);

	// 引擎 → 編輯器。節點座標與大小不存在於引擎資料，呼叫端要接著用 RelayoutGraph（傳入畫面的量測函式）排版。
	bool FromEngineGraph(const FSpellGraph& Source, const FSpellGraphContents& Contents, const ISkEdCatalog& Catalog, Graph& OutGraph, FConvertReport& Report);
}
