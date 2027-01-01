// 技能節點編輯器的規則層（一）：運算式與型別。
// 純 C++（不含任何 UE 標頭），可用 g++ 單獨編譯與測試；移植自 docs/網頁原型 的 typeOf／accepts／typeProblems。
// 型別代號：'b' 條件、'n' 數值、'v' 座標、'e' 實體、'm' 數值或座標（運算槽）、'x' 不合理的四則組合、0 未知（有洞）。
#pragma once

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace SkEd
{
	struct Expr;
	using ExprPtr = std::shared_ptr<Expr>;

	// k（種類）：cmp and or xor not hurt st const var attr selfent nearest bin dist comp near coord epos vop txt rune
	// rune（2026-01-01，技能符文；docs/plan-技能符文.md R5）：Name＝符文 Id（rune_attr…），Params＝選單／文字／字面數字參數（鍵＝引擎插槽名，值一律存成字串）
	struct Expr
	{
		std::string K;
		std::string Op;
		std::string Name;
		std::string Comp;   // comp 的分量：x／y／z
		std::string What;   // near 的對象：敵人／投射物
		double Value = 0.0;
		double Radius = 0.0;
		int Index = 0;
		std::map<std::string, std::string> Params;   // 符文的參數（k＝rune 才用）
		ExprPtr A, B, E, S, X, Y, Z;
	};

	ExprPtr MakeExpr(const std::string& Kind);
	ExprPtr MakeConst(double Value);
	ExprPtr MakeSelfEntity();
	ExprPtr MakeNearestEntity(int Index, double Radius);
	ExprPtr MakeAttr(const ExprPtr& Entity, const std::string& AttrName);
	ExprPtr MakeBin(const std::string& Op, const ExprPtr& A, const ExprPtr& B);
	ExprPtr MakeCmp(const ExprPtr& A, const std::string& Op, const ExprPtr& B);
	ExprPtr MakeDist(const ExprPtr& A, const ExprPtr& B);
	ExprPtr MakeCoord(const ExprPtr& X, const ExprPtr& Y, const ExprPtr& Z);
	ExprPtr MakeNear(const std::string& What, double Radius);
	ExprPtr CloneExpr(const ExprPtr& Source);

	// 型別推導
	char AsValueType(char T);                       // 條件→數值、實體→座標，其餘不變
	char TypeOf(const Expr* X);
	bool Accepts(char SlotType, char T);            // 這種型別能不能放進這種槽
	const char* TypeName(char T);                   // 給玩家看的型別名稱（繁體中文）
	std::string ExprText(const Expr* X);            // 給玩家看的文字描述

	// 一個運算式裡的子槽：成員指標＋該槽要求的型別
	struct SlotRef
	{
		ExprPtr Expr::* Member;
		char SlotType;
	};
	std::vector<SlotRef> SlotsOf(const Expr* X);

	void CollectTypeProblems(const Expr* X, char SlotType, std::vector<std::string>& Out);
	bool HasHole(const Expr* X);                    // 有沒有還沒填的槽
}
