// 技能節點編輯器的規則層（二）：節點圖資料模型、連線規則、能力點、修飾格子。
// 純 C++（不含 UE 標頭），可用 g++ 單獨編譯與測試。
// 這是「編輯器端」的資料模型（含座標與懸空刻印）；存檔格式仍以 AbilitySystem 的 FSpellGraph 為準，之後由轉接層互轉。
#pragma once

#include "SkEdExpr.h"

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace SkEd
{
	// ── 內容目錄（名稱、能力點、等級等資料由 AbilitySystem 提供；這裡只定義介面，方便測試與換遊戲） ──
	struct CatalogOption
	{
		std::string Value;
		std::string Name;       // 給玩家看的名稱
		int Ap = 0;
		int Level = 1;          // 解鎖所需玩家等級
	};
	// 多參數刻印的一個參數（2026-12-28；從引擎的 FEngraveParamDef 轉來）
	struct CatalogParam
	{
		std::string Key;
		std::string Label;
		int Kind = 0;                 // 0 選單、1 數字、2 文字、3 定義圖騰
		std::vector<CatalogOption> Options;   // 選單：Value＝選項 Id，Name＝名稱，Ap＝額外成本
		std::string DefaultOption;    // 選單預設（空＝第一項）
		float Min = 0.f, Max = 0.f, Default = 0.f;
		bool bIsPoints = false;       // 數字：綁到 Points
		std::string ShowWhenKey, ShowWhenValue;   // 只有另一個參數等於某值時才顯示與生效
	};
	struct CatalogAction
	{
		std::string Name;
		int Ap = 0;
		int Level = 1;
		bool bFlow = false;     // 流程刻印：不吃修飾（修飾會歸給前一個動作）
		std::string Container;  // 容器專屬動作（2026-12-31）：technique／projectile／zone／summon／mark／form；通用動作為空
		std::vector<CatalogOption> Options;
		std::vector<struct CatalogParam> Params;   // 合併選單動作附帶的多參數（例如附加狀態的持續秒數）
	};
	struct CatalogMod
	{
		std::string Name;
		int Ap = 0;
		bool bRestriction = false;   // 限制類修飾：能力點為負
		bool bUnimplemented = false; // 執行端沒有處理：調色盤灰顯並註明「尚未實作」（仍可放置）
		std::vector<CatalogOption> Options;
		std::vector<CatalogParam> Params;   // 多參數刻印（有的話用參數畫面，不走 Options）
	};
	class ISkEdCatalog
	{
	public:
		virtual ~ISkEdCatalog() = default;
		virtual const CatalogAction* FindAction(const std::string& Id) const = 0;
		virtual const CatalogMod* FindMod(const std::string& Id) const = 0;
		virtual std::string ManaName(const std::string& Key) const = 0;
		virtual std::vector<std::string> ManaIds() const = 0;   // 能量圖騰可選的 MP 類型（依顯示順序）
		// 清單用：所有可用的動作／修飾 id（已排除引擎不允許或已被合併刻印取代的項目）
		virtual std::vector<std::string> ActionIds() const = 0;
		virtual std::vector<std::string> ModIds() const = 0;
		// 改造類刻印（2026-12-28 獨立成一類，和運算刻印同級）：只能放在改造圖騰；預設沒有（測試用目錄）
		virtual std::vector<std::string> RemodelIds() const { return {}; }
	};

	// ── 資料模型 ──
	struct Mod
	{
		std::string Id;
		std::string Option;
		int Points = 1;
		std::string Text;   // 詠唱刻印（yellow_chant）的咒語文字（UTF-8）；其他刻印為空
		std::map<std::string, std::string> Params;   // 多參數刻印的參數值（2026-12-28）；沒有的用目錄宣告的預設值
		int GridX = -1;   // 動作右邊／下面的格子座標；-1 表示尚未指定（自動排）
		int GridY = -1;
	};
	struct Act
	{
		std::string Id;
		std::string Option;
		std::string Param;
		ExprPtr Dest;
		ExprPtr Value;   // 設定變數／設定實體屬性：要設成的值（數值運算式）
		ExprPtr Entity;  // 設定實體屬性：目標實體（實體運算式）
		std::vector<Mod> Mods;
	};
	struct Content
	{
		ExprPtr Cond;                // 條件類節點的運算式
		std::vector<Act> Actions;    // 執行節點的動作
		std::vector<Mod> Mods;       // 能量圖騰的全域修飾
	};
	struct Node
	{
		int Id = 0;
		std::string Kind;            // Energy／Define／Structure
		std::string Structure;       // If／Repeat／Branch／Execute／Choice／Require（Kind 為 Structure 時）
		float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
		std::map<std::string, int> Ports;   // 埠名稱 → 子節點 id
		std::vector<std::string> Mana;
		std::string Name;
		std::string Trigger = "WhileTrue";
		std::string Mode = "Count";
		std::string BranchMode = "Random";
		int Count = 1;
		int Arms = 2;
		int Stage = 0;               // 定義圖騰：第幾段（多段發動；0＝不是段；從 2 起算）
	};
	struct Floating
	{
		int Id = 0;
		float X = 0.f, Y = 0.f;
		char Type = 'a';             // 'a' 動作／'m' 修飾
		Act Action;
		Mod Modifier;
	};
	struct Graph
	{
		std::string Form = "Instant";
		std::vector<Node> Nodes;
		int Entry = 0;
		int NextId = 1;
		int BaseMp = 20;
		std::map<int, Content> Contents;
		std::vector<Floating> Floats;
		int NextFloatId = 1;

		Node* FindNode(int Id);
		const Node* FindNode(int Id) const;
	};
	Graph CloneGraph(const Graph& Source);

	constexpr int MaxEnergyTotems = 3;
	constexpr int MaxManaPerEnergy = 3;
	constexpr int MaxManaTypesTotal = 3;      // 整個技能整構的 MP 種類上限（特殊方式可由遊戲加大）
	constexpr int MinArms = 2;
	constexpr int MaxArms = 8;

	// 改造刻印（只能放在「改造」圖騰）：多段發動、可儲存式、不可打斷、快速取消（2026-12-27）
	bool IsModifyModId(const std::string& Id);

	// ── 埠與連線規則 ──
	std::vector<std::string> PortsOf(const Node& N);
	bool IsMainPort(const Node& N, const std::string& Port);
	std::vector<std::string> DetailPortsOf(const Node& N);
	const Node* ParentOf(const Graph& G, int Id, std::string* OutPort = nullptr);
	std::vector<int> ChainOf(const Graph& G, int Id);         // 此節點與它下游的所有節點（深度優先、依埠順序）
	std::set<int> ActiveNodes(const Graph& G);                // 從能量／定義圖騰能走到的節點（會被執行）
	// 回傳空字串表示可以連；否則是給玩家看的原因。bIgnoreExistingParent 用於預覽磁吸。
	std::string LinkError(const Graph& G, const Node* Parent, const std::string& Port, const Node* Child, bool bIgnoreExistingParent = false);

	// ── 能力點 ──
	int ModAp(const Mod& M, const ISkEdCatalog& Catalog);
	// 多參數：目前選的選單值（沒填用預設）、這個參數有沒有生效（ShowWhen）
	std::string ParamMenuValue(const CatalogMod& Def, const Mod& M, const CatalogParam& P);
	bool ParamActive(const CatalogMod& Def, const Mod& M, const CatalogParam& P);
	int ActionAp(const Act& A, const ISkEdCatalog& Catalog);
	int NodeAp(const Graph& G, const Node& N, const ISkEdCatalog& Catalog);
	int TotalAp(const Graph& G, const ISkEdCatalog& Catalog);

	// ── 修飾格子（動作在 (0,0)，修飾向右、向下、右下；沒有座標的依序自動排；每列最多 4 格） ──
	constexpr int MaxModColumns = 4;
	struct ModCell
	{
		int Index = 0;
		int X = 0;
		int Y = 0;
	};
	std::vector<ModCell> LayoutMods(const std::vector<Mod>& Mods);
	void NormalizeMods(std::vector<Mod>& Mods);               // 把自動排的格子寫回 GridX/GridY，並依 (列,欄) 排序
}
