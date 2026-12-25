#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "SpellSaveSystem.h"
#include "TotemLibrary.h"
#include "SpellCompiler.h"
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
    for (FSpellLoadout& L : Group.Groups) L.Slots.Reset();   // 建構時的預設插槽先清空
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

// ── 舊技能搬進新欄位 ──────────────────────────────────────────────
namespace
{
    // 一個舊式技能：單一圖騰積木（用圖騰庫裡第一個有對應動作刻印的非被動圖騰）
    bool GdjMakeOldSpell(FSpellArray& Out)
    {
        const FTotemData* T = nullptr;
        for (const FTotemData& X : FTotemLibrary::AllTotems())
            if (X.Type != ETotemType::Passive && FTotemLibrary::DefaultActionEngraveId().Contains(X.TotemId)) { T = &X; break; }
        if (!T) return false;
        Out.Name = TEXT("舊技能");
        FSpellSlot S; S.TotemId = T->TotemId; S.TotemType = T->Type; S.AbilityPointCost = T->BaseAbilityPointCost; S.ManaTypeKey = FName(TEXT("fire"));
        Out.Slots.Add(S);
        FTotemBlockArgs TA; TA.TotemId = T->TotemId; TA.TotemType = T->Type; TA.BaseAbilityPointCost = T->BaseAbilityPointCost; TA.ManaTypeKey = FName(TEXT("fire"));
        TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
        B->Type = EBlockType::Totem;
        B->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FTotemBlockArgs>(TA));
        TArray<TUniquePtr<FBlockNode>> Blocks;
        Blocks.Add(MoveTemp(B));
        Out.SetBlocks(MoveTemp(Blocks));
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGraphDocJsonTest_FillGraphDocs,
    "SkillCreatorRuntime.GraphDocJson.FillGraphDocs",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FGraphDocJsonTest_FillGraphDocs::RunTest(const FString&)
{
    FSpellArray Old;
    if (!TestTrue(TEXT("建得出舊技能"), GdjMakeOldSpell(Old))) return false;
    FSpellArray Empty; Empty.Name = TEXT("空");
    FSpellArray Had; Had.Name = TEXT("已有"); Had.GraphDocJson = TEXT("{\"keep\":1}");

    FSpellGroup Group;
    for (FSpellLoadout& L : Group.Groups) L.Slots.Reset();
    Group.Groups[0].Slots.Add(Old);
    Group.Groups[0].Slots.Add(Empty);
    Group.Groups[0].Slots.Add(Had);

    const int32 OldSlotCount = Group.Groups[0].Slots[0].Slots.Num();
    const FGraphDocFillReport Rep = FSpellSaveSystem::FillGraphDocs(Group);
    TestEqual(TEXT("檢查 3 個技能"), Rep.Total, 3);
    TestEqual(TEXT("1 個寫入"), Rep.Filled, 1);
    TestEqual(TEXT("1 個空技能沒動"), Rep.NoBlocks, 1);
    TestEqual(TEXT("1 個本來就有"), Rep.AlreadyHad, 1);
    TestEqual(TEXT("沒有略過"), Rep.Skipped, 0);

    const FSpellArray& Done = Group.Groups[0].Slots[0];
    TestTrue(TEXT("舊技能有了節點圖文件"), Done.HasGraphDoc());
    TestEqual(TEXT("舊的插槽原封不動"), Done.Slots.Num(), OldSlotCount);
    TestTrue(TEXT("舊的積木樹還在"), Done.Blocks.IsValid() && !Done.Blocks->IsEmpty());
    TestFalse(TEXT("空技能沒有被填"), Group.Groups[0].Slots[1].HasGraphDoc());
    TestEqual(TEXT("已有的字串沒被覆蓋"), Group.Groups[0].Slots[2].GraphDocJson, FString(TEXT("{\"keep\":1}")));

    // 寫進去的文件能讀回並降階編譯
    FSpellGraphDocSaveData Doc; FSpellGraph G; FSpellGraphContents C; FString Err;
    if (!TestTrue(TEXT("文件讀得回"), FSpellSaveSystem::LoadGraphDocFromString(Done.GraphDocJson, Doc) && FSpellGraphDocSaveData::ToParts(Doc, G, C, &Err))) return false;
    const FLowerResult L = FNodeContentLowering::LowerEntry(G, C);
    TestTrue(TEXT("降階成功"), L.Ok());

    // 再呼叫一次：全部都「已有」或「沒動」，不重做
    const FGraphDocFillReport Rep2 = FSpellSaveSystem::FillGraphDocs(Group);
    TestEqual(TEXT("第二次不再寫入"), Rep2.Filled, 0);
    TestEqual(TEXT("第二次舊技能算已有"), Rep2.AlreadyHad, 2);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
