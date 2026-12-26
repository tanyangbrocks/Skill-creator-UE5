// UE5 Automation 入口：呼叫 Private/Model/SkEdModelTests.cpp 的同一份測試。
// （同一份測試也能用 Tests/run_model_tests.sh 以 g++ 單獨執行，不需要 UE5。）
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Model/SkEdModelTests.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillEditorUIModelRulesTest,
	"SkillEditorUI.Model.AllRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSkillEditorUIModelRulesTest::RunTest(const FString& Parameters)
{
	const SkEd::ModelTestReport Report = SkEd::RunModelTests();
	for (const std::string& Failure : Report.Failures)
	{
		AddError(FString(UTF8_TO_TCHAR(Failure.c_str())));
	}
	TestTrue(TEXT("規則層至少要有測試項目通過"), Report.Passed > 0);
	return Report.Failures.empty();
}

#endif // WITH_DEV_AUTOMATION_TESTS
