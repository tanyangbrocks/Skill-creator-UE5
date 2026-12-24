// 技能節點編輯器的規則層（九）：運算式編輯——某個槽能放哪些刻印、新建預設值、一個刻印自己的參數欄位。
// 純 C++（不含 UE 標頭）。移植自 docs/網頁原型 的 CALC 清單與 slotEl 的各 case。
// 畫面層（Slate）只負責把這裡回傳的清單與欄位畫成選單與輸入框。
#pragma once

#include "SkEdExpr.h"

#include <string>
#include <utility>
#include <vector>

namespace SkEd
{
	struct ExprChoice
	{
		std::string Key;      // 傳給 MakeExprByKey
		std::string Label;    // 給玩家看
		char OutType = 'n';   // 放進去之後算出的型別（b 條件／n 數值／v 座標／e 實體／m 數值或座標）
		bool bConvert = false;   // true：型別和槽不同，會自動轉換（選單上標示「自動轉換」）
	};
	// 這種槽（b／n／v／e／m）能放的刻印，型別相同的排前面；運算槽（m）不收條件
	std::vector<ExprChoice> ChoicesFor(char SlotType);
	// 依 Key 建立預設運算式（子槽留空）；不認得回傳 nullptr
	ExprPtr MakeExprByKey(const std::string& Key);

	struct ExprField
	{
		enum class EKind { Number, Text, Option };
		EKind Kind = EKind::Text;
		std::string Label;
		std::string Value;                                      // 目前值（數字轉成文字）
		std::vector<std::pair<std::string, std::string>> Options;   // Option：（值，顯示名稱）
	};
	// 一個刻印自己的參數（不含子運算式槽）；沒有參數的回傳空陣列
	std::vector<ExprField> FieldsOf(const Expr& X);
	// 這個刻印的簡短名稱（編輯樹上顯示）與第 Index 個子運算式槽的名稱（左／右、X／Y／Z…；順序同 SlotsOf）
	std::string KindLabel(const Expr& X);
	std::string SlotLabel(const Expr& X, size_t SlotIndex);
	// 設定第 Index 個欄位；數字欄位解析失敗或選項不在清單內回傳 false（運算式不變）
	bool SetField(Expr& X, size_t Index, const std::string& Value);
}
