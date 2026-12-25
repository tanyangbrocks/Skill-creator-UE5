// 技能節點編輯器的規則層（四）：編輯操作。
// 畫面只負責「滑鼠做了什麼」，真正改資料的動作都在這裡；每個操作回傳 OpResult，失敗時帶給玩家看的原因。
// 純 C++（不含 UE 標頭），可用 g++ 單獨編譯與測試。移植自 docs/網頁原型 與 C++ 原型的 addNode／removeNodes／insertEng／putFloat 等。
#pragma once

#include "SkEdGraph.h"

#include <string>
#include <vector>

namespace SkEd
{
	struct OpResult
	{
		bool bOk = false;
		std::string Message;     // 失敗時：給玩家看的原因（繁體中文）
		int Id = 0;              // 成功時：新建物件的 id（節點或懸空刻印）

		static OpResult Ok(int NewId = 0) { OpResult R; R.bOk = true; R.Id = NewId; return R; }
		static OpResult Fail(const std::string& Why) { OpResult R; R.Message = Why; return R; }
	};

	// ── 節點 ──
	OpResult AddNode(Graph& G, const std::string& Kind, const std::string& Structure, float X, float Y, int MaxEnergy = MaxEnergyTotems);
	std::vector<int> RemoveNodes(Graph& G, const std::vector<int>& Ids);   // 連同其內容、指向它們的連線一起清掉；入口被刪時自動改選
	std::vector<int> RemoveWithChain(Graph& G, int Id);                    // 刪除節點與其下游整串，回傳被刪的 id
	OpResult ConnectNodes(Graph& G, int ParentId, const std::string& Port, int ChildId);
	bool DisconnectPort(Graph& G, int ParentId, const std::string& Port);  // 斷開某個埠的連線（子節點與其下游保留）
	bool DisconnectChild(Graph& G, int ChildId);                           // 把子節點從上游拆下來
	OpResult SetEntry(Graph& G, int EnergyId);
	OpResult ToggleManaType(Graph& G, int EnergyId, const std::string& Key);   // 有就拿掉、沒有就加上（單一能量圖騰最多 MaxManaPerEnergy 種）
	OpResult SetArms(Graph& G, int NodeId, int Arms);                      // 範圍 [MinArms, MaxArms]；縮減會截掉已連線的支時拒絕

	// ── 刻印 ──
	Act MakeAction(const std::string& Id, const ISkEdCatalog& Catalog);    // 預設選第一個選項
	Mod MakeMod(const std::string& Id, const ISkEdCatalog& Catalog);       // 預設選第一個選項、加點 1

	// 「平坦清單」：執行節點內的動作與修飾依序攤平（能量圖騰的全域修飾在最前面；每個動作後面接它自己的修飾），用來決定縫隙與插入位置。
	struct FlatItem
	{
		bool bAction = false;
		Act Action;       // bAction 時有效（Mods 為空，修飾另列）
		Mod Modifier;     // !bAction 時有效
	};
	std::vector<FlatItem> FlattenContent(const Content& C);
	void UnflattenContent(Content& C, const std::vector<FlatItem>& Items, const ISkEdCatalog& Catalog);   // 流程刻印不吃修飾（修飾歸給前一個非流程動作）

	// 插入：FlatIndex 為攤平後的位置，負數＝最後。動作只能放執行節點；修飾可放執行節點或能量圖騰。
	OpResult InsertAction(Graph& G, int NodeId, const Act& Action, int FlatIndex, const ISkEdCatalog& Catalog);
	OpResult InsertMod(Graph& G, int NodeId, const Mod& Modifier, int FlatIndex, const ISkEdCatalog& Catalog);
	// 把某個動作的「一格」修飾放進它旁邊的空格（動作自己是 (0,0)）
	bool IsCellFree(const Act& Action, int GridX, int GridY);
	OpResult PlaceModInCell(Graph& G, int NodeId, int ActionIndex, const Mod& Modifier, int GridX, int GridY);
	// 同一節點內搬移（動作帶著它的修飾）；SrcCount 為搬動的項目數（動作＝1＋它的修飾數；修飾＝1）
	OpResult MoveFlatRange(Graph& G, int NodeId, int SrcFlat, int SrcCount, int DstFlat, const ISkEdCatalog& Catalog);
	// 搬到另一個節點
	OpResult TransferFlatRange(Graph& G, int SrcNodeId, int SrcFlat, int SrcCount, int DstNodeId, int DstFlat, const ISkEdCatalog& Catalog);
	bool RemoveActionAt(Graph& G, int NodeId, int ActionIndex);
	bool RemoveModAt(Graph& G, int NodeId, int ActionIndex, int ModIndex);   // ActionIndex < 0：能量圖騰（或執行節點最前面）的修飾

	// ── 懸空刻印（編輯器專有，不屬於任何圖騰，不會生效） ──
	int AddFloatingAction(Graph& G, const Act& Action, float X, float Y);
	int AddFloatingMod(Graph& G, const Mod& Modifier, float X, float Y);     // 清掉格子座標
	bool RemoveFloating(Graph& G, int FloatId);
	Floating* FindFloating(Graph& G, int FloatId);
}
