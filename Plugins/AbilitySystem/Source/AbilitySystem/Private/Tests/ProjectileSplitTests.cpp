// 投射物分裂規則測試（2026-12-31）
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ProjectileSplit.h"
#include "ContainerDef.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectileSplitTest, "AbilitySystem.ProjectileSplit.Rules",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FProjectileSplitTest::RunTest(const FString&)
{
    using namespace ProjectileSplit;
    TestEqual(TEXT("數量夾在 2～12"), ClampPieces(1.f), 2);
    TestEqual(TEXT("數量上限"), ClampPieces(99.f), 12);
    TestEqual(TEXT("數量四捨五入"), ClampPieces(3.4f), 3);
    TestTrue(TEXT("傷害÷N，總傷害不變"), FMath::IsNearlyEqual(DamageEach(30.f, 3) * 3.f, 30.f));
    TestEqual(TEXT("成本 3＋N"), MpCost(5), 8);
    TestTrue(TEXT("世代 0、1 可執行定義圖騰；2 不行"), CanRunDefine(0) && CanRunDefine(1) && !CanRunDefine(2));

    const FVector Fwd(1.f, 0.f, 0.f);
    const TArray<FVector> D = Directions(Fwd, 4, 30.f);
    TestEqual(TEXT("N 個方向"), D.Num(), 4);
    bool bOk = true;
    for (const FVector& V : D)
    {
        bOk &= FMath::IsNearlyEqual(V.Size(), 1.f, 0.001f);
        const float Ang = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(V, Fwd)));
        bOk &= FMath::IsNearlyEqual(Ang, 15.f, 0.1f);   // 全角 30°＝每個偏離原方向 15°
    }
    TestTrue(TEXT("每個都是單位向量、偏離原方向 15°"), bOk);
    FVector Sum = FVector::ZeroVector; for (const FVector& V : D) Sum += V;
    TestTrue(TEXT("均勻分佈：平均方向＝原方向"), (Sum.GetSafeNormal() - Fwd).IsNearlyZero(0.01f));
    TestEqual(TEXT("零向量沒有方向"), Directions(FVector::ZeroVector, 3).Num(), 0);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FContainerRegistryTest, "AbilitySystem.Container.Registry",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FContainerRegistryTest::RunTest(const FString&)
{
    TestEqual(TEXT("六種容器"), FContainerRegistry::All().Num(), 6);
    TestTrue(TEXT("投射物分裂、等待命中是投射物專屬"), FContainerRegistry::ContainerOfAction(TEXT("proj_split")) == FName(TEXT("projectile")) && FContainerRegistry::ContainerOfAction(TEXT("proj_wait_hit")) == FName(TEXT("projectile")));
    TestTrue(TEXT("一般流程動作是通用動作"), FContainerRegistry::ContainerOfAction(TEXT("wait")).IsNone());
    TestNotNull(TEXT("找得到領域"), FContainerRegistry::Find(TEXT("zone")));
    return true;
}
#endif
