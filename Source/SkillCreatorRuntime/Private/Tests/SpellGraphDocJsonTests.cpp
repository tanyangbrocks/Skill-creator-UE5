#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "SpellSaveSystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Dom/JsonObject.h"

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

// ── FSpellArray::GraphDocJson 欄位：跟著存讀檔走；舊存檔沒有此欄位時讀入為空 ─────────────
namespace
{
    void GdjRemoveField(const TSharedPtr<FJsonObject>& O, const FString& Name)
    {
        if (!O.IsValid()) return;
        O->RemoveField(Name);
        for (const TPair<FString, TSharedPtr<FJsonValue>>& KV : O->Values)
        {
            if (KV.Value->Type == EJson::Object) GdjRemoveField(KV.Value->AsObject(), Name);
            else if (KV.Value->Type == EJson::Array)
                for (const TSharedPtr<FJsonValue>& E : KV.Value->AsArray())
                    if (E->Type == EJson::Object) GdjRemoveField(E->AsObject(), Name);
        }
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphDocJsonTest_SpellArrayField,
    "SkillCreatorRuntime.GraphDocJson.SpellArrayField",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphDocJsonTest_SpellArrayField::RunTest(const FString&)
{
    FSpellArray Spell; Spell.Name = TEXT("g");
    TestFalse(TEXT("預設沒有節點圖文件"), Spell.HasGraphDoc());

    FSpellGraph G; G.AddEnergy();
    const FString DocJson = FSpellSaveSystem::SaveGraphDocToString(FSpellGraphDocSaveData::FromParts(G, FSpellGraphContents()));
    Spell.GraphDocJson = DocJson;
    TestTrue(TEXT("填入後 HasGraphDoc"), Spell.HasGraphDoc());

    FSpellGroup Group;
    Group.Groups[0].Slots.Add(Spell);   // FSpellGroup 建構時就有固定組數

    const FString Json = FSpellSaveSystem::SaveGroupToString(Group);
    FSpellGroup Back;
    if (!TestTrue(TEXT("整組讀回"), FSpellSaveSystem::LoadGroupFromString(Json, Back))) return false;
    if (!TestTrue(TEXT("結構還在"), Back.Groups.Num() > 0 && Back.Groups[0].Slots.Num() == 1)) return false;
    TestEqual(TEXT("節點圖文件字串原樣帶回"), Back.Groups[0].Slots[0].GraphDocJson, DocJson);

    // 舊存檔：JSON 裡沒有這個欄位 → 讀入為空，技能維持舊模型
    TSharedPtr<FJsonObject> Root;
    TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
    if (!TestTrue(TEXT("可解析成 JSON 物件"), FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid())) return false;
    GdjRemoveField(Root, TEXT("GraphDocJson"));
    FString Old;
    TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Old);
    FJsonSerializer::Serialize(Root.ToSharedRef(), Writer);
    TestFalse(TEXT("舊存檔字串裡沒有此欄位"), Old.Contains(TEXT("GraphDocJson")));
    FSpellGroup OldBack;
    if (!TestTrue(TEXT("舊存檔讀得進來"), FSpellSaveSystem::LoadGroupFromString(Old, OldBack))) return false;
    TestTrue(TEXT("舊存檔的技能沒有節點圖文件"), OldBack.Groups.Num() > 0 && OldBack.Groups[0].Slots.Num() == 1 && !OldBack.Groups[0].Slots[0].HasGraphDoc());
    TestEqual(TEXT("舊存檔的技能名稱不變"), OldBack.Groups[0].Slots[0].Name, FString(TEXT("g")));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
