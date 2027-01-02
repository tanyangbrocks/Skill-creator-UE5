#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "SpellActionRoute.h"
#include "TotemLibrary.h"

// 資料庫裡每個動作刻印（act_*）都要有去處：DispatchAction 走得到執行器，或明列為「尚未支援」。
// 起因：投射物、變幻、召喚、領域的動作編號和 DispatchAction 比對的編號對不上，整段不可達（2027-01-02）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpellActionRouteTest, "SkillCreatorRuntime.Spell.ActionRoutes",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSpellActionRouteTest::RunTest(const FString&)
{
    // 尚未支援（執行端沒有對應功能；面板應灰顯）。新增動作刻印時要嘛接上執行器，要嘛明列在這裡
    const TSet<FString> Unsupported = { TEXT("act_attach_mark") };
    int32 Checked = 0;
    for (const FEngraveData& E : FTotemLibrary::AllEngravings())
    {
        if (E.Category != EEngraveCategory::Action) continue;
        const FString Id = E.EngraveId.ToString();
        if (!Id.StartsWith(TEXT("act_"))) continue;
        ++Checked;
        if (Unsupported.Contains(Id)) continue;
        TestTrue(FString::Printf(TEXT("動作刻印「%s」要有執行器"), *Id), SpellActionRoute::Of(Id) != SpellActionRoute::ERoute::None);
    }
    TestTrue(TEXT("至少檢查了 20 個動作刻印"), Checked >= 20);
    TestTrue(TEXT("投射物"), SpellActionRoute::Of(TEXT("act_projectile_energy")) == SpellActionRoute::ERoute::Projectile);
    TestTrue(TEXT("召喚"), SpellActionRoute::Of(TEXT("act_summon_turret")) == SpellActionRoute::ERoute::Summon);
    TestTrue(TEXT("領域"), SpellActionRoute::Of(TEXT("act_domain_weather")) == SpellActionRoute::ERoute::Domain);
    TestTrue(TEXT("變幻"), SpellActionRoute::Of(TEXT("act_morph_flight")) == SpellActionRoute::ERoute::Morph);
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
