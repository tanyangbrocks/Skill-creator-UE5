// 轉接層（二）：編輯器的運算式（SkEd::Expr 樹）⇄ 引擎的刻印運算式（FEngraveExpr：實例陣列＋索引）。
// 引擎還沒有的功能（xor、狀態剛施加、距離、座標分量、自己、座標乘除、座標比較…）會回報錯誤，不會默默丟掉。
// 對照表見 docs/skill-editor-model-mapping.md 第五節。
// ⚠️ 尚未在 UE5 編譯過（雲端撰寫）。
#pragma once

#include "CoreMinimal.h"
#include "Engraving.h"
#include "Model/SkEdExpr.h"

namespace SkEd
{
	// 編輯器 → 引擎。RootType 是這棵樹應輸出的型別（條件式用 Condition，瞬移目的地用 Vector…）。
	// 回傳 false 時 Errors 說明原因（給玩家看的繁體中文）；Out 的內容不可使用。
	bool ToEngraveExpr(const Expr* Source, ESlotType RootType, FEngraveExpr& Out, TArray<FString>& Errors);

	// 引擎 → 編輯器。有看不懂的刻印時回傳 nullptr 並在 Errors 說明。
	ExprPtr FromEngraveExpr(const FEngraveExpr& Source, TArray<FString>& Errors);
}
