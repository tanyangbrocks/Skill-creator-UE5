#pragma once
#include "CoreMinimal.h"

// 遊戲端提供給技能核心（AbilitySystem）的內容註冊。
// 技能核心只有機制，不內建遊戲內容；內容在 SkillCreatorRuntime 模組啟動時註冊。
// 拆分對應見 docs/split-record-skill-system.md（S4）。
namespace SkillCreatorSkillContent
{
    // 註冊 18 種基礎 MP 類型（修煉六道／支配六法／世界六意）。
    void RegisterManaTypes();
}
