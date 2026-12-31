#include "Misc/AutomationTest.h"
#include "PathStroke.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPathStrokeTest, "AbilitySystem.PathStroke.Rules", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPathStrokeTest::RunTest(const FString&)
{
    TestEqual(TEXT("一個點不成路徑"), PathStroke::Parse(TEXT("0.1,0.0")).Num(), 0);
    TArray<FVector2D> P = PathStroke::Parse(TEXT("0,0;0.5,0.5;1,0"));
    TestEqual(TEXT("三點"), P.Num(), 3);
    TestEqual(TEXT("來回序列化"), PathStroke::Parse(PathStroke::Serialize(P)).Num(), 3);
    TArray<FVector2D> Many;
    for (int32 i = 0; i <= 100; ++i) Many.Add(FVector2D(float(i) / 100.f, 0.f));
    const TArray<FVector2D> R = PathStroke::Resample(Many);
    TestEqual(TEXT("最多 16 點"), R.Num(), PathStroke::MaxPoints);
    TestTrue(TEXT("起點保留"), R[0].Equals(FVector2D(0, 0), 1e-3f));
    TestTrue(TEXT("終點保留"), R.Last().Equals(FVector2D(1, 0), 1e-3f));
    TestEqual(TEXT("全是同一點＝空"), PathStroke::Resample({ FVector2D(0.2f, 0.f), FVector2D(0.2f, 0.f) }).Num(), 0);
    TestTrue(TEXT("點到線距離"), FMath::IsNearlyEqual(PathStroke::DistanceToPolyline(R, FVector2D(0.5f, 0.3f)), 0.3f, 1e-3f));
    return true;
}
