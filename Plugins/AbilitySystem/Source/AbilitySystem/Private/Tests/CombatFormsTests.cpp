// 戰技施放形式與投射物修飾規則測試（2026-12-31）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "CombatForms.h"
#include "ProjectilePatterns.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatFormsTest, "AbilitySystem.CombatForms.Rules",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FCombatFormsTest::RunTest(const FString&)
{
    using namespace CombatForms;
    TestEqual(TEXT("七種施放形式"), AllForms().Num(), 7);
    TestTrue(TEXT("預設：徒手／棍／刷＝打擊"), DefaultForm(TEXT("none")) == FName(TEXT("strike")) && DefaultForm(TEXT("staff")) == FName(TEXT("strike")) && DefaultForm(TEXT("brush")) == FName(TEXT("strike")));
    TestTrue(TEXT("預設：刀劍扇剪鋸＝斬擊；匕槍戟鑽＝刺擊；錘＝敲擊；斧鋤鎬鏟＝砍擊"),
        DefaultForm(TEXT("sword")) == FName(TEXT("slash")) && DefaultForm(TEXT("saw")) == FName(TEXT("slash")) && DefaultForm(TEXT("dagger")) == FName(TEXT("pierce"))
        && DefaultForm(TEXT("drill")) == FName(TEXT("pierce")) && DefaultForm(TEXT("hammer")) == FName(TEXT("smash")) && DefaultForm(TEXT("pickaxe")) == FName(TEXT("chop")));
    TestTrue(TEXT("每個武器的預設都在限定內"), [&]() { for (const TCHAR* W : { TEXT("none"), TEXT("staff"), TEXT("brush"), TEXT("blade"), TEXT("sword"), TEXT("dagger"), TEXT("fan"), TEXT("shears"), TEXT("saw"), TEXT("spear"), TEXT("halberd"), TEXT("drill"), TEXT("hammer"), TEXT("axe"), TEXT("hoe"), TEXT("shovel"), TEXT("pickaxe"), TEXT("other") }) if (!IsFormAllowed(DefaultForm(W), W)) return false; return true; }());
    TestTrue(TEXT("限定：斧不能斬擊、槍不能斬擊、錘不能刺擊；劍可斬可刺"), !IsFormAllowed(TEXT("slash"), TEXT("axe")) && !IsFormAllowed(TEXT("slash"), TEXT("spear")) && !IsFormAllowed(TEXT("pierce"), TEXT("hammer")) && IsFormAllowed(TEXT("slash"), TEXT("sword")) && IsFormAllowed(TEXT("pierce"), TEXT("sword")));
    TestTrue(TEXT("無限定：徒手也能敲擊、扇形衝擊、多重連擊"), IsFormAllowed(TEXT("smash"), TEXT("none")) && IsFormAllowed(TEXT("fan_blast"), TEXT("none")) && IsFormAllowed(TEXT("multi_hit"), TEXT("none")));
    TestTrue(TEXT("刺擊傷害更高、範圍更窄；敲擊範圍更大、傷害略低"), StatsOf(TEXT("pierce")).DamageMul > 1.f && StatsOf(TEXT("pierce")).WidthUnits < StatsOf(TEXT("strike")).WidthUnits + 1.f && StatsOf(TEXT("smash")).RangeUnits > StatsOf(TEXT("strike")).RangeUnits && StatsOf(TEXT("smash")).DamageMul < 1.f);
    TestTrue(TEXT("迴旋旋風：任何武器（含徒手）都能用，6 段"), IsFormAllowed(TEXT("whirlwind"), TEXT("hammer")) && IsFormAllowed(TEXT("whirlwind"), TEXT("none")) && StatsOf(TEXT("whirlwind")).Hits == 6);
    TestEqual(TEXT("多重連擊 5 次、同時裝快速連擊 3＝15 次"), TotalHits(TEXT("multi_hit"), 3), 15);
    TestEqual(TEXT("窮盡：剩 100、單次 30＝3 次"), ExhaustRepeats(100.f, 30.f), 3);
    TestEqual(TEXT("窮盡上限 20 次"), ExhaustRepeats(10000.f, 1.f), 20);
    TestEqual(TEXT("多重身窮盡：剩 100、單次 30＝（30×1.4＝42）2 個"), ExhaustBodies(100.f, 30.f), 2);
    TestTrue(TEXT("多重身 3 個＝1.8 倍 MP；快速連擊 3 次＝3 倍"), FMath::IsNearlyEqual(BodiesMpCost(3, 10.f), 18.f) && FMath::IsNearlyEqual(RepeatsMpCost(3, 10.f), 30.f));

    using namespace ProjectilePatterns;
    const FBasis B = BasisOf(FVector(1, 0, 0));
    TestTrue(TEXT("散射角度只有 30／60／90／120／360"), IsScatterAngle(60.f) && IsScatterAngle(360.f) && !IsScatterAngle(45.f));
    TestEqual(TEXT("散射方向數＝發數"), ScatterDirections(B, 5, 90.f).Num(), 5);
    {
        const TArray<FVector> D = ScatterDirections(B, 3, 60.f);
        TestTrue(TEXT("散射 60°：兩端偏 ±30°、中間是原方向"), FMath::IsNearlyEqual(FVector::DotProduct(D[0], B.Forward), FMath::Cos(FMath::DegreesToRadians(30.f)), 0.001f) && FMath::IsNearlyEqual(FVector::DotProduct(D[1], B.Forward), 1.f, 0.001f));
        TestEqual(TEXT("單發散射＝原方向"), ScatterDirections(B, 1, 90.f).Num(), 1);
        TestTrue(TEXT("沒有散射＝5° 微散"), FMath::IsNearlyEqual(FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(ScatterDirections(B, 2, 0.f)[0], B.Forward))), 2.5f, 0.1f));
    }
    TestEqual(TEXT("次數夾在 2～10"), ClampCount(1.f), 2); TestEqual(TEXT("次數上限"), ClampCount(99.f), 10);
    for (FName F : AllFormations()) TestEqual(*FString::Printf(TEXT("陣型 %s 有 6 個偏移"), *F.ToString()), FormationOffsets(F, B, 6).Num(), 6);
    TestTrue(TEXT("橫排以發射點為中心左右對稱"), (FormationOffsets(TEXT("row"), B, 4)[0] + FormationOffsets(TEXT("row"), B, 4)[3]).IsNearlyZero());
    TestTrue(TEXT("環形半徑 1 格"), FMath::IsNearlyEqual(FormationOffsets(TEXT("ring"), B, 5)[2].Size(), 1.f, 0.001f));
    TestTrue(TEXT("楔形：第 0 發領先（最前面）"), FormationOffsets(TEXT("wedge"), B, 5)[0].X >= FormationOffsets(TEXT("wedge"), B, 5)[3].X);
    TestEqual(TEXT("八種路徑"), AllPaths().Num(), 8);
    TestTrue(TEXT("蛇形：第 1 格最大側移約 1 格、第 4 格回到中線"), FMath::IsNearlyEqual(PathOffset(TEXT("snake"), B, 1.f, 0.f, 1).Size(), 1.f, 0.001f) && PathOffset(TEXT("snake"), B, 4.f, 0.f, 1).Size() < 0.001f);
    TestTrue(TEXT("螺旋半徑 0.8 格"), FMath::IsNearlyEqual(PathOffset(TEXT("spiral"), B, 1.f, 0.f, 1).Size(), 0.8f, 0.001f));
    TestTrue(TEXT("無序：同種子同時間同結果"), PathOffset(TEXT("chaos"), B, 0.f, 1.f, 7).Equals(PathOffset(TEXT("chaos"), B, 0.f, 1.f, 7)));
    TestTrue(TEXT("超重力往下、反重力往上"), PathOffset(TEXT("super_gravity"), B, 0.f, 1.f, 1).Dot(B.Up) < 0.f && PathOffset(TEXT("anti_gravity"), B, 0.f, 1.f, 1).Dot(B.Up) > 0.f);
    TestTrue(TEXT("乒乓：前進 4、退 2；一個週期淨前進 2"), FMath::IsNearlyEqual(EffectiveForward(TEXT("pingpong"), 4.f), 4.f) && FMath::IsNearlyEqual(EffectiveForward(TEXT("pingpong"), 6.f), 2.f) && FMath::IsNearlyEqual(EffectiveForward(TEXT("pingpong"), 5.f), 3.f));
    TestTrue(TEXT("追蹤三級"), HomingOf(TEXT("small")).TurnDegPerSec < HomingOf(TEXT("long")).TurnDegPerSec && HomingOf(TEXT("long")).bLockAtCast && HomingOf(TEXT("absolute")).bIgnoreEverything && !HomingOf(TEXT("long")).bIgnoreEverything);
    TestTrue(TEXT("加速累加、上限 ×4"), FMath::IsNearlyEqual(AccelerateMul(1.f, 50.f), 1.5f) && FMath::IsNearlyEqual(AccelerateMul(3.f, 100.f), 4.f));
    TestTrue(TEXT("路徑變換：繞 z 軸 90° 把 x 轉成 y"), RotateDirection(FVector(1, 0, 0), 'z', 90.f).Equals(FVector(0, 1, 0), 0.001f));
    return true;
}
#endif
