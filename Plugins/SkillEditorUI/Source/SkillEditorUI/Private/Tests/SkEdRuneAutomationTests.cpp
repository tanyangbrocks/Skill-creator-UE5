// 符文：編輯器規則層的符文表（SkEdRunes）與引擎刻印登記表要一致，並且編輯器 ⇄ 引擎轉換往返不變（docs/plan-技能符文.md R5、R7）。
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engraving.h"
#include "Model/SkEdRunes.h"
#include "Adapter/SkEdExprConvert.h"
#include "Adapter/SkEdStrings.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkEdRuneTableMatchesEngine, "SkillEditorUI.Rune.TableMatchesEngine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FSkEdRuneTableMatchesEngine::RunTest(const FString&)
{
	int32 EngineRunes = 0;
	for (const FEngraveDef& D : FEngraveRegistry::All())
	{
		if (D.Role == EEngraveRole::Rune && D.Id != FName(TEXT("var")) && D.Id != FName(TEXT("took_damage"))) ++EngineRunes;   // var、took_damage 在編輯器沿用舊種類
	}
	TestEqual(TEXT("編輯器的符文表與引擎的符文數量一致"), static_cast<int32>(SkEd::AllRunes().size()), EngineRunes);
	for (const SkEd::RuneInfo& R : SkEd::AllRunes())
	{
		const FEngraveDef* D = FEngraveRegistry::Find(FName(UTF8_TO_TCHAR(R.Id)));
		if (!TestNotNull(*FString::Printf(TEXT("引擎有符文 %s"), UTF8_TO_TCHAR(R.Id)), D)) continue;
		TestEqual(*FString::Printf(TEXT("%s 的中文名稱一致"), UTF8_TO_TCHAR(R.Id)), D->DisplayName, FString(UTF8_TO_TCHAR(R.Name)));
		ESlotType Out = D->Output;
		const char Expect = Out == ESlotType::Condition ? 'b' : Out == ESlotType::Vector ? 'v' : Out == ESlotType::Entity ? 'e' : 'n';
		TestEqual(*FString::Printf(TEXT("%s 的輸出型別一致"), UTF8_TO_TCHAR(R.Id)), R.Type, Expect);
		// 顯示與必填用到的參數鍵都要是引擎定義裡真的有的插槽
		for (const char* List : { R.ParamOrder, R.Required })
		{
			FString S(UTF8_TO_TCHAR(List));
			TArray<FString> Keys; S.ParseIntoArray(Keys, TEXT(","), true);
			for (const FString& K : Keys)
				TestTrue(*FString::Printf(TEXT("%s 有插槽 %s"), UTF8_TO_TCHAR(R.Id), *K), D->Slots.ContainsByPredicate([&K](const FEngraveSlotDef& Sl) { return Sl.Name == FName(*K); }));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkEdRuneRoundTrip, "SkillEditorUI.Rune.RoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FSkEdRuneRoundTrip::RunTest(const FString&)
{
	using namespace SkEd;
	// 編輯器 → 引擎 → 編輯器：符文與參數不變；敵方.血量 < 50 是合法的條件
	ExprPtr Src = MakeCmp(MakeRune("rune_attr", { { "subject", "enemy" }, { "attr", "hp" } }), "<", MakeConst(50));
	FEngraveExpr Engine; TArray<FString> Errors;
	TestTrue(TEXT("轉成引擎刻印成功"), ToEngraveExpr(Src.get(), ESlotType::Condition, Engine, Errors));
	for (const FString& E : Errors) AddError(E);
	TArray<FString> ReadErrors;
	const ExprPtr Back = FromEngraveExpr(Engine, ReadErrors);
	TestTrue(TEXT("讀回來有東西"), Back != nullptr);
	if (Back && Back->A)
	{
		TestEqual(TEXT("符文 Id 不變"), FString(UTF8_TO_TCHAR(Back->A->Name.c_str())), FString(TEXT("rune_attr")));
		TestEqual(TEXT("對象不變"), FString(UTF8_TO_TCHAR(Back->A->Params["subject"].c_str())), FString(TEXT("enemy")));
		TestEqual(TEXT("屬性不變"), FString(UTF8_TO_TCHAR(Back->A->Params["attr"].c_str())), FString(TEXT("hp")));
	}
	// 字面數字參數（最近敵人的第幾近、半徑）
	ExprPtr Near = MakeCmp(MakeRune("rune_attr", { { "subject", "nearest" }, { "nth", "1" }, { "radius", "8" }, { "attr", "mp" } }), ">", MakeConst(5));
	FEngraveExpr E2; TArray<FString> Err2;
	TestTrue(TEXT("最近敵人的魔力轉成引擎刻印"), ToEngraveExpr(Near.get(), ESlotType::Condition, E2, Err2));
	bool bFoundNth = false;
	for (const FEngraveInst& N : E2.Nodes)
		if (N.DefId == FName(TEXT("rune_attr")))
			if (const FEngraveFill* F = N.Fills.Find(FName(TEXT("nth")))) bFoundNth = F->bHasNumber && FMath::IsNearlyEqual(F->Number, 1.f);
	TestTrue(TEXT("第幾近寫成字面數字 1"), bFoundNth);
	// 舊式引擎刻印（entity_prop＋self_entity）讀進來自動轉成符文
	FEngraveExpr Old;
	const int32 Self = Old.Add(FName(TEXT("self_entity")));
	const int32 Prop = Old.Add(FName(TEXT("entity_prop")));
	Old.SetText(Prop, FName(TEXT("prop")), FName(TEXT("hp")));
	Old.SetChild(Prop, FName(TEXT("entity")), Self);
	Old.Root = Prop;
	TArray<FString> Err3;
	const ExprPtr Migrated = FromEngraveExpr(Old, Err3);
	TestTrue(TEXT("舊刻印讀進來是符文"), Migrated && Migrated->K == "rune" && Migrated->Name == "rune_attr");
	return true;
}

#endif
