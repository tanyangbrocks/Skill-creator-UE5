#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "NodeContent.h"
#include "TotemLibrary.h"
#include "SkillModify.h"
#include "ContentSaveData.h"
#include "SpellGraphSaveData.h"

// 「改造」圖騰（docs/plan-modify-totem.md）：埠與連線規則、段的檢查、存檔來回、設定讀取、次數儲存器與多段按鍵進度

namespace
{
    FModifierEntry MMod(const TCHAR* Id, float Points, const TCHAR* Option = TEXT(""))
    {
        FModifierEntry M; M.Id = FName(Id); M.Points = Points; M.Option = FName(Option);
        return M;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FModifyTotemGraphTest, "AbilitySystem.ModifyTotem.Graph",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FModifyTotemGraphTest::RunTest(const FString&)
{
    FSpellGraph G;
    const int32 E = G.AddEnergy();
    const int32 D = G.AddDefine(TEXT("second"));
    const int32 M1 = G.AddStructure(EStructureKind::Modify);
    const int32 M2 = G.AddStructure(EStructureKind::Modify);
    const int32 X = G.AddStructure(EStructureKind::Execute);

    TestTrue(TEXT("能量圖騰有改造埠"), FSpellGraph::IsValidPort(*G.Find(E), SpellGraphPorts::Modify()));
    TestTrue(TEXT("定義圖騰有改造埠"), FSpellGraph::IsValidPort(*G.Find(D), SpellGraphPorts::Modify()));
    TestFalse(TEXT("改造圖騰沒有輸出埠"), FSpellGraph::PortsOf(*G.Find(M1)).Num() > 0);
    TestTrue(TEXT("改造圖騰不能接在輸出埠"), G.Connect(E, SpellGraphPorts::Out(), M1) == EGraphConnectResult::InvalidPort);
    TestTrue(TEXT("改造圖騰不能接在門檻埠"), G.Connect(E, SpellGraphPorts::Gate(), M1) == EGraphConnectResult::InvalidPort);
    TestTrue(TEXT("執行不能接在改造埠"), G.Connect(E, SpellGraphPorts::Modify(), X) == EGraphConnectResult::InvalidPort);
    TestTrue(TEXT("改造圖騰接到改造埠"), G.Connect(E, SpellGraphPorts::Modify(), M1) == EGraphConnectResult::Ok);
    TestTrue(TEXT("改造埠只能一個"), G.Connect(E, SpellGraphPorts::Modify(), M2) == EGraphConnectResult::PortOccupied);
    TestTrue(TEXT("定義圖騰的改造埠"), G.Connect(D, SpellGraphPorts::Modify(), M2) == EGraphConnectResult::Ok);
    TestEqual(TEXT("FindModify"), G.FindModify(E), M1);

    // 段：從 2 起算，不可重複
    G.Find(D)->Stage = 1;
    TestTrue(TEXT("第 1 段不合法"), FSpellGraph::HasErrors(G.Validate()));
    G.Find(D)->Stage = 2;
    const int32 D2 = G.AddDefine(TEXT("third"));
    G.Find(D2)->Stage = 2;
    TestTrue(TEXT("段重複不合法"), FSpellGraph::HasErrors(G.Validate()));
    G.Find(D2)->Stage = 3;
    G.Find(E)->ManaTypes.Add(TEXT("mp"));
    TestFalse(TEXT("段不重複、從 2 起算：合法"), FSpellGraph::HasErrors(G.Validate()));

    // 存檔來回：段與改造埠都保留
    const FSpellGraphSaveData Saved = FSpellGraphSaveData::FromGraph(G);
    FSpellGraph Back; FString Err;
    TestTrue(TEXT("讀回"), FSpellGraphSaveData::ToGraph(Saved, Back, &Err));
    TestEqual(TEXT("段保留"), Back.Find(D)->Stage, 2);
    TestEqual(TEXT("改造埠保留"), Back.FindModify(E), M1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FModifyTotemConfigTest, "AbilitySystem.ModifyTotem.Config",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FModifyTotemConfigTest::RunTest(const FString&)
{
    FSpellGraph G; FSpellGraphContents C;
    const int32 E = G.AddEnergy();
    const int32 M = G.AddStructure(EStructureKind::Modify);
    G.Connect(E, SpellGraphPorts::Modify(), M);

    TestTrue(TEXT("沒放刻印：預設設定"), FNodeContentLowering::ReadModifyConfig(G, C).IsDefault());

    FNodeContent& MC = C.FindOrAdd(M);
    MC.ModifyMods = { MMod(TEXT("blue_multi"), 3, TEXT("w3")), MMod(TEXT("blue_chargeable"), 4), MMod(TEXT("blue_no_interrupt"), 0), MMod(TEXT("blue_quick_cancel"), 0) };
    const FSkillModifyConfig Cfg = FNodeContentLowering::ReadModifyConfig(G, C);
    TestEqual(TEXT("段數＝點數"), Cfg.Stages, 3);
    TestEqual(TEXT("時間限制 3 秒"), Cfg.StageWindowSec, 3.f);
    TestEqual(TEXT("次數上限＝點數"), Cfg.MaxCharges, 4);
    TestTrue(TEXT("不可打斷"), Cfg.bNoInterrupt);
    TestTrue(TEXT("快速取消"), Cfg.bQuickCancel);

    // 改造刻印放在動作上要報錯；改造圖騰放別的刻印要報錯
    FSpellGraph G2; FSpellGraphContents C2;
    const int32 E2 = G2.AddEnergy();
    const int32 X2 = G2.AddStructure(EStructureKind::Execute);
    G2.Connect(E2, SpellGraphPorts::Out(), X2);
    FActionEntry A; A.LegacyActionId = TEXT("act_dash"); A.Mods = { MMod(TEXT("blue_chargeable"), 2) };
    C2.FindOrAdd(X2).Actions = { A };
    TestFalse(TEXT("改造刻印放在動作上：有問題"), FNodeContentLowering::ToPayloads(G2, C2).Ok());

    FSpellGraph G3; FSpellGraphContents C3;
    const int32 E3 = G3.AddEnergy();
    const int32 M3 = G3.AddStructure(EStructureKind::Modify);
    G3.Connect(E3, SpellGraphPorts::Modify(), M3);
    C3.FindOrAdd(M3).ModifyMods = { MMod(TEXT("white_dmg"), 1) };
    TestFalse(TEXT("改造圖騰放傷害刻印：有問題"), FNodeContentLowering::ToPayloads(G3, C3).Ok());

    // 存檔來回
    const FNodeContentSaveData Saved = FNodeContentSaveData::FromContents(C);
    FSpellGraphContents Back; FString Err;
    TestTrue(TEXT("內容讀回"), FNodeContentSaveData::ToContents(Saved, Back, &Err));
    TestEqual(TEXT("改造刻印保留"), Back.FindChecked(M).ModifyMods.Num(), 4);
    TestEqual(TEXT("設定相同"), FNodeContentLowering::ReadModifyConfig(G, Back).Stages, 3);

    // 選單：每個時間限制選項都要能解析
    for (const FName& O : FNodeContentLowering::StageWindowOptions())
    {
        FName Id; FString E1;
        TestTrue(*FString::Printf(TEXT("多段發動 %s"), *O.ToString()), FNodeContentLowering::ResolveModifier(MMod(TEXT("blue_multi"), 2, *O.ToString()), Id, E1) && FTotemLibrary::FindEngraving(Id));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FModifyTotemTrackersTest, "AbilitySystem.ModifyTotem.Trackers",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FModifyTotemTrackersTest::RunTest(const FString&)
{
    // 次數儲存器：不管次數怎麼來，只管加與扣
    FSkillChargeTracker Ch;
    Ch.Configure(3);
    TestTrue(TEXT("開始是滿的"), Ch.IsFull());
    TestTrue(TEXT("用一次"), Ch.TryConsume());
    TestTrue(TEXT("用兩次"), Ch.TryConsume());
    TestTrue(TEXT("用三次"), Ch.TryConsume());
    TestFalse(TEXT("沒次數"), Ch.TryConsume());
    TestTrue(TEXT("冷卻完加一次"), Ch.GainOne());
    TestEqual(TEXT("剩一次"), Ch.Current, 1);
    Ch.GainOne(); Ch.GainOne();
    TestFalse(TEXT("存滿不再加"), Ch.GainOne());
    TestEqual(TEXT("最多三次"), Ch.Current, 3);
    Ch.Configure(2);
    TestEqual(TEXT("上限變小：次數跟著降"), Ch.Current, 2);

    // 多段按鍵進度：超過最後一段結束；冷卻整串結束才算
    FSkillStageTracker St;
    St.Configure(3, 2.f);
    TestEqual(TEXT("第一次按：第 1 段"), St.Press(), 1);
    TestFalse(TEXT("整串還沒結束"), St.ConsumeSessionEnded());
    TestEqual(TEXT("再按：第 2 段"), St.Press(), 2);
    TestEqual(TEXT("再按：第 3 段"), St.Press(), 3);
    TestTrue(TEXT("最後一段後整串結束"), St.ConsumeSessionEnded());
    TestFalse(TEXT("通知只讀一次"), St.ConsumeSessionEnded());
    TestFalse(TEXT("結束後回到待機"), St.IsActive());
    TestEqual(TEXT("再按：重新從第 1 段"), St.Press(), 1);
    St.Tick(1.f);
    TestTrue(TEXT("時間內還在進行"), St.IsActive());
    St.Tick(1.5f);
    TestFalse(TEXT("逾時：整串結束"), St.IsActive());
    TestTrue(TEXT("逾時也通知冷卻開始"), St.ConsumeSessionEnded());

    FSkillStageTracker One;
    One.Configure(1, 0.f);
    TestEqual(TEXT("不分段永遠第 1 段"), One.Press(), 1);
    TestTrue(TEXT("不分段每次都整串結束"), One.ConsumeSessionEnded());
    return true;
}

#endif
