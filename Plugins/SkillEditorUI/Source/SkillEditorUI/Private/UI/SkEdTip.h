// 統一的浮動提示樣式（原型 #tip：深藍底、金邊、最大寬 260、白金字、可多行）。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class IToolTip;

namespace SkEdUI
{
	TSharedRef<IToolTip> MakeTip(const FString& Text);
}
