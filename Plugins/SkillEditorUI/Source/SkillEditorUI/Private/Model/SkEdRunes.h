// 技能符文（編輯器規則層；docs/plan-技能符文.md R5、R7，2026-01-01）。
// 純 C++（不含任何 UE 標頭），可用 g++ 單獨編譯與測試。
// 編輯器這邊只需要知道「符文的型別、中文名稱、必填文字參數、顯示順序」；符文的完整定義（插槽、選單選項）在引擎的刻印登記表，
// 兩邊是否一致由引擎端測試（AbilitySystem.Rune.*／SkEd 轉接測試）對照檢查。
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "SkEdExpr.h"

namespace SkEd
{
	struct RuneInfo
	{
		const char* Id;
		const char* Name;          // 繁體中文
		char Type;                 // 輸出型別：b 條件、n 數值、v 座標、e 實體（rune_attr 依屬性變，見 RuneType）
		const char* ParamOrder;    // 顯示用的參數鍵，以逗號分隔（subject 之後接 nth、radius 的符文，只在 subject＝nearest 時顯示它們）
		const char* Required;      // 必填的文字參數鍵，以逗號分隔；沒有就空字串
	};

	const std::vector<RuneInfo>& AllRunes();                 // 31 個新符文（取變數、本幀受到傷害沿用舊種類 var、hurt）
	const RuneInfo* FindRune(const std::string& Id);
	ExprPtr MakeRune(const std::string& Id, const std::map<std::string, std::string>& Params = {});
	char RuneType(const Expr* X);                            // 這個符文算出的型別（rune_attr 選位置／面向時是座標）
	bool RuneMissingRequired(const Expr* X);                 // 必填的文字參數還沒填
	std::string RuneText(const Expr* X);                     // 給玩家看的文字，例如「自己的血量」「情緒值（怒）」

	// 多值對象（友方、敵方、任意）：只能用在條件裡；編輯器先用這個判斷給提示，最後仍以引擎驗證為準
	bool IsMultiSubject(const std::string& Subject);
	bool RuneUsesMultiSubject(const Expr* X);

	// 符文的參數欄位（給編輯器畫選單與輸入框）：依目前的參數值決定顯示哪些（選「最近敵人」才顯示第幾近、半徑）。
	enum class RuneParamKind { Number, Text, Option };
	struct RuneParam
	{
		std::string Key;                                              // 引擎插槽名（Params 的鍵）
		std::string Label;                                            // 給玩家看
		RuneParamKind Kind = RuneParamKind::Text;
		std::string Value;                                            // 目前值（沒設就用預設）
		std::vector<std::pair<std::string, std::string>> Options;     // Option：（值，顯示名稱）
	};
	std::vector<RuneParam> RuneParams(const Expr& X);
	std::map<std::string, std::string> RuneDefaults(const std::string& Id);   // 新放進槽裡的預設參數（對象＝自己…）
	bool SetRuneParam(Expr& X, const std::string& Key, const std::string& Value);   // Number 必須是數字、Option 必須在選單內；失敗回 false（不變）

	// 舊種類 → 符文（能轉就轉；docs/plan-技能符文.md 第六節）。回傳新樹；轉不了的保留原樣。
	//  attr（自己／最近敵人）→ rune_attr；selfent／nearest → rune_entity；near → rune_near_count／rune_near_projectile_count；st → rune_status（自己）
	// 舊樹不會被修改（回傳的是複製後轉換的新樹）。
	ExprPtr MigrateToRunes(const ExprPtr& Source);
}
