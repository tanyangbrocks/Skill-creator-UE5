// 面板正在編輯的文件：圖、復原歷史、目錄（刻印／MP 資料）、選取、最近一次操作的提示。
// 畫布與面板都讀寫這一份；任何改動呼叫 Commit()（進歷史並通知畫面更新），只改選取或視覺的呼叫 Touch()。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"

#include "Adapter/SkEdEngineCatalog.h"
#include "Adapter/SkEdStrings.h"
#include "Model/SkEdGraph.h"
#include "Model/SkEdHistory.h"
#include "Model/SkEdLayout.h"
#include "Model/SkEdOps.h"
#include "Model/SkEdView.h"

class FSkEdDocument
{
public:
	FSkEdDocument()
	{
		Graph = SkEd::MakeStarterGraph();
		History.Reset(Graph);
	}

	SkEd::Graph Graph;
	SkEd::FHistory History;
	SkEd::FSkEdEngineCatalog Catalog;
	int32 SelectedNode = 0;
	FString Message;                    // 最近一次操作的提示（失敗原因等），空字串＝沒有
	FSimpleMulticastDelegate OnChanged; // 圖、選取或提示變了，畫面要更新

	void Commit()
	{
		History.Commit(Graph);
		OnChanged.Broadcast();
	}
	void Touch() { OnChanged.Broadcast(); }

	bool Undo() { return Step(History.Undo(Graph)); }
	bool Redo() { return Step(History.Redo(Graph)); }

	void Relayout() { SkEd::RelayoutGraph(Graph, SkEd::DefaultMeasure); }

	// 操作結果：成功清掉提示，失敗顯示原因；回傳是否成功
	bool Report(const SkEd::OpResult& Result)
	{
		Message = Result.bOk ? FString() : SkEd::ToFString(Result.Message);
		return Result.bOk;
	}

	SkEd::Node* Selected() { return Graph.FindNode(SelectedNode); }

private:
	bool Step(bool bDone)
	{
		if (!bDone)
		{
			return false;
		}
		if (!Graph.FindNode(SelectedNode))
		{
			SelectedNode = 0;
		}
		Message.Reset();
		OnChanged.Broadcast();
		return true;
	}
};
