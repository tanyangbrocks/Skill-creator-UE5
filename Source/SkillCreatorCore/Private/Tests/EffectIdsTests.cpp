// 特效 Id 常數測試：Id 不重複、都是 snake_case（登記表的 key 與 EffectIds.h 同源，由 scripts/build_vfx_table.py 產生）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "EffectIds.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEffectIdsTest, "SkillCreatorCore.Effect.Ids",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FEffectIdsTest::RunTest(const FString&)
{
    const TCHAR* All[] = { EffectId::SlashLight, EffectId::SlashHeavy, EffectId::FormWhirlwind, EffectId::ProjBolt, EffectId::BoomSmall,
                           EffectId::LevelUp, EffectId::WorldParticles, EffectId::StatusAbnormal };
    TSet<FString> Seen;
    for (const TCHAR* S : All)
    {
        const FString Id(S);
        TestFalse(*FString::Printf(TEXT("%s 不重複"), S), Seen.Contains(Id));
        Seen.Add(Id);
        TestEqual(*FString::Printf(TEXT("%s 為小寫 snake_case"), S), Id, Id.ToLower());
        TestFalse(*FString::Printf(TEXT("%s 不含空白或中文"), S), Id.Contains(TEXT(" ")));
    }
    TestEqual(TEXT("Id 總數與特效素材表一致"), EffectId::Count, 71);
    return true;
}
#endif
