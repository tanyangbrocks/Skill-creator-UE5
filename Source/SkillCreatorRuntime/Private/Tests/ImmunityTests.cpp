#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbnormalStatusEffects.h"

// 免疫異常狀態（2026-12-28）：狀態分類（控制類／減益類／暫時重傷／正面）與免疫狀態的位元
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FImmunityClassTest, "SkillCreatorRuntime.Status.ImmunityClass",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FImmunityClassTest::RunTest(const FString&)
{
    using C = AbnormalStatusClass::EClass;
    TestTrue(TEXT("暈眩＝控制類"), AbnormalStatusClass::Of(AbnormalStatusId::Dizzy, true) == C::Control);
    TestTrue(TEXT("結凍＝控制類"), AbnormalStatusClass::Of(AbnormalStatusId::Frozen, true) == C::Control);
    TestTrue(TEXT("封技＝控制類"), AbnormalStatusClass::Of(AbnormalStatusId::SkillSeal, true) == C::Control);
    TestTrue(TEXT("燒傷＝減益類"), AbnormalStatusClass::Of(AbnormalStatusId::Burn, true) == C::Debuff);
    TestTrue(TEXT("減速＝減益類"), AbnormalStatusClass::Of(AbnormalStatusId::Slow, true) == C::Debuff);
    TestTrue(TEXT("恐懼＝減益類（極度恐懼才是控制類）"), AbnormalStatusClass::Of(AbnormalStatusId::Fear, true) == C::Debuff && AbnormalStatusClass::Of(AbnormalStatusId::ExtremeFear, true) == C::Control);
    TestTrue(TEXT("跛行＝暫時重傷，不受免疫影響"), AbnormalStatusClass::Of(AbnormalStatusId::Limp, true) == C::Injury && AbnormalStatusClass::MaskOf(C::Injury) == 0);
    TestTrue(TEXT("正面狀態不分類"), AbnormalStatusClass::Of(AbnormalStatusId::SuperArmor, false) == C::None);
    TestEqual(TEXT("控制類位元 1"), (int32)AbnormalStatusClass::MaskOf(C::Control), 1);
    TestEqual(TEXT("減益類位元 2"), (int32)AbnormalStatusClass::MaskOf(C::Debuff), 2);
    FImmunityStatus All(3, 5.f);
    TestTrue(TEXT("免疫狀態：正面、位元 3、可疊"), All.GetPolarity() == EAbnormalPolarity::Positive && All.GetImmunityMask() == 3 && All.IsStackable());
    TestTrue(TEXT("減速可疊 10 層、每層移速 −10%"), FSlowStatus().GetMaxStacks() == 10 && FMath::IsNearlyEqual(FSlowStatus().GetSpeedPenalty(), 0.1f));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
