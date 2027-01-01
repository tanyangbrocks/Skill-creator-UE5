// 統一的浮動提示樣式（原型 #tip：深藍底、金邊、最大寬 260、白金字、可多行）。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

class IToolTip;
class SWidget;

namespace SkEdUI
{
	TSharedRef<IToolTip> MakeTip(const FString& Text);
	// 文字隨狀態變動的提示（例如圖示選單顯示目前選到的項目名）
	TSharedRef<IToolTip> MakeTipDynamic(TFunction<FString()> GetText);
	// Style A 浮動框：深靛底＋橘粉細邊＋右上如意收筆。提示、圖示選單、MP 分攤選單共用，不各自疊一層舊的金邊深藍框
	TSharedRef<SWidget> StylePopupFrame(const TSharedRef<SWidget>& Content, float Radius = 14.f, const FMargin& Pad = FMargin(14.f, 8.f));
}
