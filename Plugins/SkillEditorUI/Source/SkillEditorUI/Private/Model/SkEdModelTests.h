// 規則層測試案例（純 C++，不含 UE 標頭）。
// 同一份測試有兩個入口：
//   1. Plugins/SkillEditorUI/Tests/main.cpp：用 g++ 單獨編譯執行（不需要 UE5；雲端與一般電腦都能跑）
//   2. Private/Tests/SkEdModelAutomationTests.cpp：UE5 Automation（名稱前綴 "SkillEditorUI."）
#pragma once

#include <string>
#include <vector>

namespace SkEd
{
	struct ModelTestReport
	{
		int Passed = 0;
		std::vector<std::string> Failures;        // 失敗項目的說明
		std::vector<std::string> PassedNames;     // 通過項目的名稱（給人讀）
	};
	ModelTestReport RunModelTests();
}
