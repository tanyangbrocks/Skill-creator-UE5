// 圖示貼圖查找。圖示 key 同網頁原型的 ICON 表（如 act_area:fan、mod:white_dmg、calc:cmp、tr:RisingEdge、emb:If、mana:wu_dao）。
// 貼圖是 /Game/SkEdIcons/SkEd_###（白線透明底 128x128，由 scripts/gen-skill-icons.js 產生、scripts/import_skill_icons.py 匯入）。
// 找不到貼圖（還沒匯入或 key 不存在）時回傳 nullptr，畫面改畫文字符號頂替（原型的 iconEl 也是這個做法）。
// ⚠️ 尚未編譯。
#pragma once

#include "CoreMinimal.h"

struct FSlateBrush;

namespace SkEdUI
{
	const FSlateBrush* FindIconBrush(const FString& Key);
	// 文字符號頂替：原型是取名稱第一個字（單字 15px、雙字 11px…）；這裡回傳要顯示的字串
	FString GlyphFallback(const FString& Key, const FString& Hint);
}
