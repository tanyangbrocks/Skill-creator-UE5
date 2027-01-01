// 技能符文提供者登記表測試（docs/plan-技能符文.md R3）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "SpellHost/SpellHostRunes.h"
#include "Engraving.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuneProviderTest_Registered, "SkillCreatorRuntime.Rune.Providers",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FRuneProviderTest_Registered::RunTest(const FString&)
{
    // 批次一（資料現成）的符文都要有提供者
    for (const TCHAR* Id : { TEXT("rune_eye_enemy"), TEXT("rune_locked"), TEXT("rune_attacker"), TEXT("rune_emotion"), TEXT("rune_random"),
                             TEXT("rune_height"), TEXT("rune_aim_point"), TEXT("rune_flag"), TEXT("rune_status"), TEXT("rune_status_stacks"),
                             TEXT("rune_weapon"), TEXT("rune_item"), TEXT("rune_element"), TEXT("rune_material"), TEXT("rune_kind"),
                             TEXT("rune_same"), TEXT("rune_action"), TEXT("rune_energy"), TEXT("rune_hurt_amount"), TEXT("rune_game_time"), TEXT("rune_combo"), TEXT("rune_combo_gap"), TEXT("rune_on_beat"), TEXT("rune_beat_streak"), TEXT("rune_skill_energy"), TEXT("rune_mark"), TEXT("rune_weather"), TEXT("rune_weather_value"), TEXT("rune_depth_band"), TEXT("rune_depth_value") })
        TestTrue(*FString::Printf(TEXT("%s 有提供者"), Id), SpellHost::HasRuneProvider(FName(Id)));

    // 提供者的 Id 都必須是登記表裡的符文（防止打錯字）
    for (const FName& Id : SpellHost::RegisteredRuneProviders())
    {
        const FEngraveDef* D = FEngraveRegistry::Find(Id);
        TestNotNull(*FString::Printf(TEXT("提供者 %s 對應到登記表裡的符文"), *Id.ToString()), D);
        if (D) TestTrue(*FString::Printf(TEXT("%s 是符文角色"), *Id.ToString()), D->Role == EEngraveRole::Rune);
    }
    return true;
}
#endif
