// 統一的浮動提示樣式（原型 #tip：深藍底、金邊、最大寬 260、白金字、可多行）。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class IToolTip;

namespace SkEdUI
{
	TSharedRef<IToolTip> MakeTip(const FString& Text);
	// 文字隨狀態變動的提示（例如圖示選單顯示目前選到的項目名）
	TSharedRef<IToolTip> MakeTipDynamic(TFunction<FString()> GetText);
}
