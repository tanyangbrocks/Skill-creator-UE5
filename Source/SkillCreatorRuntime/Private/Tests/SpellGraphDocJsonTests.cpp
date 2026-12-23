#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "SpellSaveSystem.h"

// 節點圖文件 ↔ JSON 字串（P2d 之後的字串轉換）

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphDocJsonTest_RoundTrip,
    "SkillCreatorRuntime.GraphDocJson.RoundTrip",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphDocJsonTest_RoundTrip::RunTest(const FString&)
{
    FSpellGraph G;
    const int32 E = G.AddEnergy();
    const int32 Ex = G.AddStructure(EStructureKind::Execute);
    G.Connect(E, SpellGraphPorts::Out(), Ex);

    FSpellGraphContents C;
    FActionEntry A; A.MergedId = FName(TEXT("act_summon")); A.Option = FName(TEXT("turret"));
    C.FindOrAdd(Ex).Actions.Add(A);
    C.FindOrAdd(Ex).MpCost = 2.5f;

    const FSpellGraphDocSaveData Doc = FSpellGraphDocSaveData::FromParts(G, C);
    const FString Json = FSpellSaveSystem::SaveGraphDocToString(Doc);
    TestTrue(TEXT("JSON 非空"), !Json.IsEmpty());
    TestEqual(TEXT("同樣的內容存兩次字串相同"), Json, FSpellSaveSystem::SaveGraphDocToString(Doc));

    FSpellGraphDocSaveData Loaded;
    if (!TestTrue(TEXT("讀回成功"), FSpellSaveSystem::LoadGraphDocFromString(Json, Loaded))) return false;
    FSpellGraph G2; FSpellGraphContents C2; FString Err;
    if (!TestTrue(TEXT("還原成功"), FSpellGraphDocSaveData::ToParts(Loaded, G2, C2, &Err))) return false;
    TestEqual(TEXT("節點數相同"), G2.Nodes.Num(), G.Nodes.Num());
    const FNodeContent* X = C2.Find(Ex);
    if (!TestNotNull(TEXT("內容還在"), X)) return false;
    TestEqual(TEXT("動作數相同"), X->Actions.Num(), 1);
    TestTrue(TEXT("合併動作與選單值還在"), X->Actions[0].MergedId == FName(TEXT("act_summon")) && X->Actions[0].Option == FName(TEXT("turret")));
    TestTrue(TEXT("MP 還在"), FMath::IsNearlyEqual(X->MpCost, 2.5f));

    // 壞輸入
    FSpellGraphDocSaveData Untouched; Untouched.FormatVersion = 77;
    TestFalse(TEXT("空字串：拒絕"), FSpellSaveSystem::LoadGraphDocFromString(FString(), Untouched));
    TestFalse(TEXT("壞 JSON：拒絕"), FSpellSaveSystem::LoadGraphDocFromString(TEXT("{ not json"), Untouched));
    TestEqual(TEXT("失敗時輸出不變"), Untouched.FormatVersion, 77);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
