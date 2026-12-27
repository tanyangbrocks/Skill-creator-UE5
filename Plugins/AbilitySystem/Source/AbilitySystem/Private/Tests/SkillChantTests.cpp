#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "SkillChant.h"
#include "NodeContent.h"
#include "SpellSlotSync.h"
#include "SpellCompiler.h"
#include "TotemLibrary.h"

// 詠唱刻印的純邏輯：點數、檢查、比對、文字貫穿降階與重建插槽（docs/plan-chant-engraving.md）

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillChantLogicTest, "AbilitySystem.Chant.Logic",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSkillChantLogicTest::RunTest(const FString&)
{
    using namespace SkillChant;
    TestEqual(TEXT("中文 4 字＝2 點"), PointsForTyped(TEXT("火焰之矛")), 2);
    TestEqual(TEXT("中文 1 字＝1 點（至少 1）"), PointsForTyped(TEXT("火")), 1);
    TestEqual(TEXT("英文 8 字母＝2 點"), PointsForTyped(TEXT("fireball")), 2);
    TestEqual(TEXT("空字串＝0 點"), PointsForTyped(TEXT("   ")), 0);
    TestTrue(TEXT("越長點數越多"), PointsForTyped(TEXT("火焰之矛啊請貫穿我眼前的敵人吧")) > PointsForTyped(TEXT("火焰之矛")));

    TestEqual(TEXT("中文音節＝字數"), CountSyllables(TEXT("火焰之矛")), 4);
    TestEqual(TEXT("日文：小假名不另計（きょう＝2 拍）"), CountSyllables(TEXT("きょう")), 2);
    TestEqual(TEXT("韓文字塊"), CountSyllables(TEXT("불꽃")), 2);
    TestEqual(TEXT("英文 fireball 約 3 音節"), CountSyllables(TEXT("fireball")), 3);
    TestEqual(TEXT("英文結尾不發音的 e：make＝1"), CountSyllables(TEXT("make")), 1);
    TestEqual(TEXT("發聲：4 音節＝2 點"), PointsForVoice(TEXT("火焰之矛")), 2);

    FString Why;
    TestFalse(TEXT("空的不行"), Validate(EMode::Type, TEXT(""), Why));
    TestFalse(TEXT("發聲：只有符號唸不出來"), Validate(EMode::Voice, TEXT("!!!???"), Why));
    TestTrue(TEXT("唸不出來的原因有說明"), Why.Contains(TEXT("唸不出來")));
    TestFalse(TEXT("發聲：只有數字唸不出來"), Validate(EMode::Voice, TEXT("12345"), Why));
    TestTrue(TEXT("輸入：數字也可以"), Validate(EMode::Type, TEXT("12345"), Why));
    TestTrue(TEXT("發聲：中文可以"), Validate(EMode::Voice, TEXT("火焰之矛"), Why));
    TestFalse(TEXT("太長不行"), Validate(EMode::Type, FString::ChrN(MaxChars + 1, 'a'), Why));

    TestTrue(TEXT("比對：大小寫與空白不計"), Matches(TEXT("Fire  Ball"), TEXT("  fire ball ")));
    TestTrue(TEXT("比對：全形半形不計"), Matches(TEXT("ＦＩＲＥ"), TEXT("fire")));
    TestFalse(TEXT("比對：差一個字不行"), Matches(TEXT("火焰之矛"), TEXT("火焰之槍")));

    // 發聲比對：容許標點、大小寫與少量辨識誤差
    TestTrue(TEXT("發聲：完全相同"), SpokenMatches(TEXT("火焰之矛"), TEXT("火焰之矛")));
    TestTrue(TEXT("發聲：標點與大小寫不計"), SpokenMatches(TEXT("Fire ball!"), TEXT("fireball")));
    TestTrue(TEXT("發聲：長咒語差一個字還算過"), SpokenMatches(TEXT("請賜予我貫穿一切的火焰之矛"), TEXT("請賜予我貫穿一切的火焰之茅")));
    TestFalse(TEXT("發聲：短咒語差一個字不過"), SpokenMatches(TEXT("火焰之矛"), TEXT("冰霜之盾")));
    TestFalse(TEXT("發聲：什麼都沒聽到"), SpokenMatches(TEXT("火焰之矛"), TEXT("")));

    EMode M;
    TestTrue(TEXT("刻印編號 → 模式"), ModeFromEngraveId(TEXT("yellow_chant_voice"), M) && M == EMode::Voice);
    TestFalse(TEXT("別的刻印不是詠唱"), IsChantEngraveId(TEXT("yellow_cd")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillChantLoweringTest, "AbilitySystem.Chant.Lowering",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSkillChantLoweringTest::RunTest(const FString&)
{
    // 能量 → 執行（劍技）＋詠唱修飾（咒語文字）：降階後刻印積木帶文字與當場算的點數；重建插槽後文字在局部刻印
    FSpellGraph G; FSpellGraphContents C;
    const int32 E = G.AddEnergy();
    G.Find(E)->ManaTypes.Add(TEXT("mp"));
    const int32 X = G.AddStructure(EStructureKind::Execute);
    G.Connect(E, SpellGraphPorts::Out(), X);
    FActionEntry A; A.LegacyActionId = TEXT("act_technique_sword");
    FModifierEntry Chant; Chant.Id = TEXT("yellow_chant"); Chant.Option = TEXT("type"); Chant.Points = 99; Chant.Text = TEXT("火焰之矛");
    A.Mods.Add(Chant);
    C.FindOrAdd(X).Actions = { A };

    FLowerResult Low = FNodeContentLowering::LowerEntry(G, C);
    TestTrue(TEXT("降階成功"), Low.Ok());
    FSpellArray Spell;
    Spell.SetBlocks(MoveTemp(Low.Blocks));
    FSpellSlotSync::SyncSlotsFromBlocksDeep(Spell);
    // 詠唱在動作之前（執行到動作前才問）→ 重建插槽時前面沒有圖騰，歸全域刻印；文字與當場算的點數都要在
    bool bFound = false;
    for (const FEngraveData& Eng : Spell.GlobalEngravings)
        if (Eng.EngraveId == TEXT("yellow_chant_type"))
        {
            bFound = true;
            TestEqual(TEXT("文字貫穿到刻印"), Eng.ChantText, FString(TEXT("火焰之矛")));
            TestEqual(TEXT("點數由文字當場算（忽略畫面上存的 99）"), Eng.Points, 2);
        }
    TestTrue(TEXT("詠唱刻印有留下來"), bFound);

    // 編譯：ChantWait 要排在叫出劍技動作（InvokeTotem）之前
    TMap<FName, FName> SlotMap;
    for (int32 i = 0; i < Spell.Slots.Num(); ++i) SlotMap.Add(Spell.Slots[i].TotemId, FName(*FString::Printf(TEXT("slot_%d"), i)));
    const TArray<FInstruction> Code = FSpellCompiler::Compile(*Spell.Blocks, SlotMap);
    int32 ChantAt = INDEX_NONE, InvokeAt = INDEX_NONE;
    for (int32 i = 0; i < Code.Num(); ++i)
    {
        if (Code[i].OpCode == EOpCode::ChantWait && ChantAt == INDEX_NONE) ChantAt = i;
        if (Code[i].OpCode == EOpCode::InvokeTotem && InvokeAt == INDEX_NONE) InvokeAt = i;
    }
    TestTrue(TEXT("編出了 ChantWait"), ChantAt != INDEX_NONE);
    TestTrue(TEXT("詠唱在動作之前"), InvokeAt == INDEX_NONE || ChantAt < InvokeAt);

    // 沒填咒語要報錯
    FSpellGraphContents C2;
    FActionEntry A2 = A; A2.Mods[0].Text = FString();
    C2.FindOrAdd(X).Actions = { A2 };
    TestFalse(TEXT("沒填咒語不能降階"), FNodeContentLowering::ToPayloads(G, C2).Ok());
    return true;
}

#endif
