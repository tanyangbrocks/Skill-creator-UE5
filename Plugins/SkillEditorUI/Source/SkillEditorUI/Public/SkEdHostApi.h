// 遊戲端與技能面板之間的介面。面板本身不知道技能存在哪裡、玩家幾級；這些由遊戲端在開面板前設定。
// 用法（遊戲端）：
//   FSkEdHost::Options().PlayerLevel = 玩家等級;        // 刻印需要的等級超過它會被鎖住（預設 100＝不鎖）
//   FSkEdHost::Options().ManaTypeLimit = 3;              // 整個技能的 MP 種類上限（特殊方式可給 5）
//   FSkEdHost::OnSave().BindLambda([](const FSpellGraph& G, const FSpellGraphContents& C, const FString& Name, const FString& Layout){ …存起來…; return true; });
//   USkEdPanelWidget::OpenWith(World, 圖, 內容, 名稱, 版面檔文字);   // 載入既有技能；或 USkEdPanelWidget::Open(World) 開空白新技能
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "NodeContent.h"
#include "SpellGraph.h"

struct FSkEdOptions
{
	int32 PlayerLevel = 100;     // 玩家等級：刻印需要的等級大於它就鎖住（D1：動作與修飾都鎖）
	int32 ManaTypeLimit = 3;     // 整個技能整構的 MP 種類上限
};

// 按「儲存」且面板自己的檢查都通過後呼叫。參數：引擎格式的圖與內容、技能名稱、編輯器版面檔（JSON 文字，節點座標等，可存可不存）。
// 回傳 true 表示遊戲端已存好（面板會清掉「未儲存」標記）；false 表示沒存成（面板會提示）。
DECLARE_DELEGATE_RetVal_FourParams(bool, FSkEdSaveSkill, const FSpellGraph& /*Graph*/, const FSpellGraphContents& /*Contents*/, const FString& /*Name*/, const FString& /*LayoutJson*/);

// 面板要關閉時（未存確認已通過、輸入還沒還給遊戲、面板還在畫面上）通知遊戲。遊戲端可以在這時播退出動畫，播完呼叫 Proceed() 才真的關閉。
// Proceed 可重複呼叫，只有第一次有效；沒綁定這個委派時，面板立刻關閉（行為和以前一樣）。
//   FSkEdHost::OnBeforeClose().BindLambda([](TFunction<void()> Proceed){ …播收膜動畫…; Proceed(); });
DECLARE_DELEGATE_OneParam(FSkEdBeforeClose, TFunction<void()> /*Proceed*/);

class SKILLEDITORUI_API FSkEdHost
{
public:
	static FSkEdOptions& Options();
	static FSkEdSaveSkill& OnSave();
	static FSkEdBeforeClose& OnBeforeClose();        // 面板要關閉、還沒關：遊戲播動畫後呼叫 Proceed 才真的關
	static FSimpleMulticastDelegate& OnClosed();   // 面板關閉後通知遊戲

	// 開面板前載入既有技能（內部使用：USkEdPanelWidget::OpenWith）
	struct FPendingLoad
	{
		bool bValid = false;
		FSpellGraph Graph;
		FSpellGraphContents Contents;
		FString Name;
		FString LayoutJson;
	};
	static FPendingLoad& Pending();
};
