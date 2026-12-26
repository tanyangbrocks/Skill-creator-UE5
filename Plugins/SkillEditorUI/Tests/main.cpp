// 單獨執行規則層測試：不需要 UE5。
// 用法：sh Tests/run_model_tests.sh        （或手動：g++ -std=c++17 ... 見該腳本）
#include "../Source/SkillEditorUI/Private/Model/SkEdModelTests.h"

#include <cstdio>

int main()
{
	const SkEd::ModelTestReport Report = SkEd::RunModelTests();
	for (const std::string& Name : Report.PassedNames)
	{
		std::printf("  [通過] %s\n", Name.c_str());
	}
	for (const std::string& Name : Report.Failures)
	{
		std::printf("  [失敗] %s\n", Name.c_str());
	}
	std::printf("規則層測試：%d 項通過，%d 項失敗\n", Report.Passed, static_cast<int>(Report.Failures.size()));
	return Report.Failures.empty() ? 0 : 1;
}
