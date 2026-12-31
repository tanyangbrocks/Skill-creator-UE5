// 技能節點編輯器的規則層（八）：視角（平移／縮放）、連線幾何、點擊命中判斷。
// 純 C++（不含 UE 標頭）。移植自 docs/網頁原型/cpp原型 的 toCanvas／滾輪縮放／linkPts。
// UI 層（Slate 或 UMG）只負責把這裡算出來的座標畫出來、把滑鼠位置丟進來。
#pragma once

#include "SkEdGraph.h"

#include <string>
#include <vector>

namespace SkEd
{
	struct Vec2
	{
		float X = 0.f;
		float Y = 0.f;
	};

	// 視角：螢幕座標 ＝ 畫布左上角 ＋ 平移 ＋ 世界座標 × 縮放
	struct Camera
	{
		float PanX = 20.f;
		float PanY = 20.f;
		float Zoom = 1.f;
	};
	constexpr float ZoomMin = 0.2f;
	constexpr float ZoomMax = 3.f;
	constexpr float ZoomStep = 0.12f;

	// 「重置視角」按鈕：回到 (20, 20)、縮放 1
	Camera ResetCamera();
	// 世界 → 畫布內座標（相對畫布左上角）與反向
	Vec2 WorldToView(const Camera& Cam, Vec2 World);
	Vec2 ViewToWorld(const Camera& Cam, Vec2 View);
	// 滾輪縮放：以游標位置（相對畫布左上角）為中心；WheelUp 為 true 放大。縮放值四捨五入到 0.01 並限制在 [ZoomMin, ZoomMax]。
	Camera ZoomAt(const Camera& Cam, Vec2 CursorInView, bool bWheelUp);
	// 拖曳空白處平移：StartCam 是按下時的視角，Delta 是游標位移（螢幕像素）
	Camera PanFrom(const Camera& StartCam, Vec2 Delta);

	// 連線種類（決定顏色）：主流程（上下）、門檻埠 Gate、其他細節埠
	enum class ELinkKind { Main, Gate, Detail };
	struct LinkGeom
	{
		int ParentId = 0;
		std::string Port;
		int ChildId = 0;
		ELinkKind Kind = ELinkKind::Detail;
		std::vector<Vec2> Points;   // 世界座標的折線：起點在父節點的接孔／接點，終點在子節點
	};
	// 一條連線的折線（主流程：下方接點→中線→上方接點；細節：接孔→中線→子節點左側）
	LinkGeom LinkOf(const Node& Parent, const std::string& Port, const Node& Child);
	// 圖裡所有連線（子節點不存在的連線略過）
	std::vector<LinkGeom> AllLinks(const Graph& G);

	// 點到折線的最短距離
	float DistanceToPolyline(const std::vector<Vec2>& Points, Vec2 P);
	// 點擊連線：回傳距離在 Tolerance（世界單位）以內最近的一條；沒有則 bFound = false
	struct LinkHit
	{
		bool bFound = false;
		LinkGeom Link;
		float Distance = 0.f;
	};
	LinkHit HitTestLink(const Graph& G, Vec2 WorldPoint, float Tolerance);
	// 點擊節點：回傳最上層（Nodes 陣列越後面越上層）包含該點的節點 id；沒有則 0
	int HitTestNode(const Graph& G, Vec2 WorldPoint);

	// 節點標題（給玩家看的繁體中文）：能量、定義「名稱」、如果、重複、分流、執行、選擇、使用條件
	std::string NodeTitle(const Node& N);
	// 剛開啟面板時的圖：一個能量圖騰接一個執行圖騰（已排版）。沒有任何刻印、也沒有 MP 類型，驗證會提示要補。
	Graph MakeStarterGraph();
	// ── 面板資訊（不依賴畫面）──
	// MP 消耗分攤：所有能量圖騰用到的 MP 類型（不重複），每種分得 基礎 MP ÷ 種類數（四捨五入到 0.1）；依數值由大到小，同值保持出現順序
	struct MpEntry
	{
		std::string Key;
		std::string Name;
		double Value = 0.0;
	};
	std::vector<MpEntry> MpList(const Graph& G, const ISkEdCatalog& Catalog);
	// 所有定義圖騰的名稱（不含空名；依節點順序）
	std::vector<std::string> DefineNames(const Graph& G);
	// 「呼叫」的名字（定義圖騰選單的選項，2026-12-31 規則）：容器動作上〔呼叫此容器〕輸入的名字＋流程動作〔呼叫〕輸入的名字；空白不列、不重複
	std::vector<std::string> CallNames(const Graph& G);
	// 容器動作的容器名字：優先用〔呼叫此容器〕的名字，沒有時沿用舊的動作參數（舊圖相容）
	std::string ContainerNameOf(const Act& A);
	// 玩家等級不足（需要等級 > 玩家等級）
	inline bool IsLocked(int NeededLevel, int PlayerLevel) { return NeededLevel > PlayerLevel; }
	// 隨機技能名稱（蒼月斬、赤星陣…）：同一個種子產生同一組；回傳 Count 個不重複的名字
	std::vector<std::string> SuggestNames(unsigned Seed, size_t Count);

	// 埠的連線起點（世界座標）：主流程埠在節點下緣、離左緣 MainDotOffsetX；細節埠在右緣外側的接孔中心
	Vec2 PortAnchor(const Node& N, const std::string& Port);
	struct PortHit
	{
		bool bFound = false;
		int NodeId = 0;
		std::string Port;
	};
	// 點擊埠：回傳半徑內最近的一個（越後面的節點優先）
	PortHit HitTestPort(const Graph& G, Vec2 WorldPoint, float Radius = 16.f);

	// 節點大小的預設量測：寬 240；高隨細節埠數增加（Slate 畫布與初始圖共用，排版才會一致）
	void DefaultMeasure(Node& N);

	// 埠的顯示名稱（Out 為空字串）：Gate 門檻、Then 成立、Else 不成立、After 之後、Body 每次、ArmN 第 N+1 支
	std::string PortLabel(const std::string& Port);
	// 依字數（不是位元組）截斷 UTF-8 字串，超過時結尾加「…」
	std::string TruncateUtf8(const std::string& Text, size_t MaxChars);
	// 節點本體顯示的文字行（最多 MaxLines 行，每行最多 MaxChars 字）：MP 類型、條件、次數、動作清單等
	std::vector<std::string> NodeBodyLines(const Graph& G, const Node& N, const ISkEdCatalog& Catalog, size_t MaxLines = 3, size_t MaxChars = 14);
}
