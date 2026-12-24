// 面板正在編輯的文件：圖、復原歷史、目錄（刻印／MP 資料）、選取、名稱、是否有未儲存的變更、提示訊息、動畫計時。
// 畫布與面板都讀寫這一份；任何改動呼叫 Commit()（進歷史、標記未儲存、通知畫面更新），只改選取或視覺的呼叫 Touch()。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "NodeContent.h"
#include "SpellGraph.h"

#include "Adapter/SkEdEngineCatalog.h"
#include "Adapter/SkEdStrings.h"
#include "Model/SkEdGraph.h"
#include "Model/SkEdHistory.h"
#include "Model/SkEdLayout.h"
#include "Model/SkEdOps.h"
#include "Model/SkEdValidate.h"
#include "Model/SkEdView.h"

#include <map>
#include <set>

// 要在畫布上放的特效（由操作端排進佇列，畫布每幀取走）
struct FSkEdFx
{
	enum class EKind : uint8 { Connect, Spark, Spin };
	EKind Kind = EKind::Connect;
	int32 NodeId = 0;
	bool bPower = false;
};

struct FSkEdToast
{
	FString Text;
	bool bError = false;
	double Expire = 0.0;
};

class FSkEdDocument
{
public:
	FSkEdDocument();

	SkEd::Graph Graph;
	SkEd::FHistory History;
	SkEd::FSkEdEngineCatalog Catalog;
	int32 SelectedNode = 0;
	FString SkillName;
	bool bDirty = false;                 // 有未儲存的變更
	bool bEverSaved = false;             // 載入的或儲存過（顯示「已存」）
	bool bShowGrid = false;
	int32 PlayerLevel = 100;             // 開啟時從 FSkEdHost::Options() 複製
	int32 ManaTypeLimit = 3;
	FString Message;                     // 最近一次操作失敗的原因（右側檢查器最上面一行），空字串＝沒有
	TArray<FSkEdToast> Toasts;           // 彈出訊息（由面板在 Tick 裡清掉過期的）
	TMap<int32, double> SpawnTimes;      // 節點 id → 出場動畫開始時間（秒）
	double QuakeStart = -100.0;          // 連上後畫布震動開始時間
	TArray<FSkEdFx> FxQueue;
	int32 HotNode = 0;                   // 拖刻印經過、可以放下的節點（畫白環）
	void QueueFx(FSkEdFx::EKind Kind, int32 NodeId, bool bPower = false) { FSkEdFx F; F.Kind = Kind; F.NodeId = NodeId; F.bPower = bPower; FxQueue.Add(F); }
	void ConnectFx(int32 NodeId) { MarkQuake(); QueueFx(FSkEdFx::EKind::Connect, NodeId); }
	TFunction<void()> OnRequestClearAll; // 垃圾桶長按：請面板彈出確認
	FSimpleMulticastDelegate OnChanged;  // 圖、選取或提示變了，畫面要更新

	// 內容版本：每次 Commit／復原／重做／載入就加一。節點控件靠它判斷要不要重建內容。
	uint32 Revision = 0;
	bool bDraggingMod = false;           // 正在拖修飾刻印：動作旁邊顯示虛線空格
	// 依 Revision 重算的快取（畫布每幀呼叫 EnsureCaches，版本沒變就不重算）
	std::set<int> ActiveCache;           // 會被執行的節點
	std::set<int> BadCache;              // 有錯誤的節點
	std::map<int, uint32> ChainColor;    // 節點 id → 沿鏈傳下來的 MP 顏色（0xRRGGBB）
	std::vector<SkEd::Issue> IssueCache;
	uint32 CacheRevision = 0xFFFFFFFFu;
	void EnsureCaches();
	// 驗證問題「新出現才彈出」（同原型 popIssues）；靜音時只更新記錄
	TSet<FString> LastIssueKeys;
	void PopNewIssues(bool bSilent = false);

	static double Now();

	void Commit();
	void Touch() { OnChanged.Broadcast(); }
	bool Undo();
	bool Redo();
	void Relayout();

	// 操作結果：成功清掉提示，失敗顯示原因並彈出提示；回傳是否成功
	bool Report(const SkEd::OpResult& Result);
	void PushToast(const FString& Text, bool bError = false);
	void MarkSpawn(int32 NodeId);
	void MarkQuake();

	SkEd::Node* Selected() { return Graph.FindNode(SelectedNode); }
	bool IsLocked(int NeededLevel) const { return SkEd::IsLocked(NeededLevel, PlayerLevel); }

	// 載入引擎格式的技能（失敗時文件不變，原因寫在 Message）；LayoutJson 可為空
	bool LoadFromEngine(const FSpellGraph& EngineGraph, const FSpellGraphContents& Contents, const FString& Name, const FString& LayoutJson);
	// 儲存：先做面板自己的檢查、轉成引擎格式、再交給遊戲端（FSkEdHost::OnSave）。回傳空陣列＝成功；否則是要給玩家看的原因。
	TArray<FString> TrySave();
	// 技能組：五組各自獨立的圖（各有自己的名稱、復原歷史、已存／未存狀態）。目前這組的內容就在 Graph／History 等欄位裡，
	// 切換時把它收進 Groups[ActiveGroup]，再把目標組換進來（沒用過的組是空圖）。
	static constexpr int32 GroupCount = 5;
	int32 ActiveGroup = 0;
	bool SwitchGroup(int32 Index);
	bool GroupHasContent(int32 Index) const;
	// 清空整張圖（垃圾桶長按確認後）
	void ClearAll();

private:
	struct FGroupState
	{
		bool bUsed = false;
		SkEd::Graph Graph;
		SkEd::FHistory History;
		FString SkillName;
		bool bDirty = false;
		bool bEverSaved = false;
	};
	FGroupState Groups[GroupCount];
	bool Step(bool bDone, bool bUndo);
};
