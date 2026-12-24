// 技能節點編輯器的規則層（五）：復原／重做。以整張圖的快照實作（與網頁原型相同）。純 C++。
#pragma once

#include "SkEdGraph.h"

#include <vector>

namespace SkEd
{
	class FHistory
	{
	public:
		// 容量：使用者已確認最多保留 50 步（docs/plan-skill-node-graph.md 撤銷與重做規格）；快照數 = 步數 + 1
		explicit FHistory(size_t InMaxSteps = 51) : MaxSteps(InMaxSteps) {}

		// 以目前的圖當作起點（清掉歷史）
		void Reset(const Graph& G)
		{
			Snapshots.clear();
			Snapshots.push_back(CloneGraph(G));
			Cursor = 0;
		}
		// 圖改變後呼叫：丟掉「重做」那一段，加入新快照
		void Commit(const Graph& G)
		{
			if (Snapshots.empty())
			{
				Reset(G);
				return;
			}
			Snapshots.resize(Cursor + 1);
			Snapshots.push_back(CloneGraph(G));
			if (Snapshots.size() > MaxSteps)
			{
				Snapshots.erase(Snapshots.begin());
			}
			Cursor = Snapshots.size() - 1;
		}
		bool CanUndo() const { return Cursor > 0; }
		bool CanRedo() const { return !Snapshots.empty() && Cursor + 1 < Snapshots.size(); }
		bool Undo(Graph& Out)
		{
			if (!CanUndo())
			{
				return false;
			}
			Cursor--;
			Out = CloneGraph(Snapshots[Cursor]);
			return true;
		}
		bool Redo(Graph& Out)
		{
			if (!CanRedo())
			{
				return false;
			}
			Cursor++;
			Out = CloneGraph(Snapshots[Cursor]);
			return true;
		}
		size_t UndoDepth() const { return Cursor; }

	private:
		std::vector<Graph> Snapshots;
		size_t Cursor = 0;
		size_t MaxSteps = 51;
	};
}
