// 結構占領測試（2026-12-25；docs/設定-生物群系與地形.md §十一）
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "StructureOccupation.h"
#include "StructurePlanner.h"
#include "StructureRegistry.h"
#include "StructureTemplate.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStructureOccupationTest, "VoxelWorld.Structure.Occupation",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FStructureOccupationTest::RunTest(const FString&)
{
    const TArray<FStructureDef> Defs = FStructureRegistry::BuildDefaultDefs();
    const FOccupationRule* Rule = FOccupationRegistry::FindRule(FName("CityState"));
    TestNotNull(TEXT("城邦有占領規則"), Rule);
    if (!Rule) return true;
    TestTrue(TEXT("有兩個占領者"), Rule->Occupiers.Num() == 2);
    for (const FOccupierDef& O : Rule->Occupiers)
    {
        TestNotNull(TEXT("占領者的編隊存在"), FOccupationRegistry::FindSquad(O.SquadId));
        TestNotNull(TEXT("占領者的俘虜編隊存在"), FOccupationRegistry::FindSquad(O.CaptiveSquadId));
        TestNotNull(TEXT("占領外觀模板存在"), FStructureTemplateRegistry::Find(O.OverlayTemplateId));
    }

    int32 Cities = 0, Occupied = 0;
    for (int32 si = 0; si < 30; ++si)
    {
        const FStructurePlanner Planner(Defs, 3000 + si * 211, WorldScale::DefaultWorldHeight, FIntPoint(0, 0));
        const int32 CityIdx = Planner.FindDefIndex(FName("CityState"));
        for (int32 rz = -3; rz <= 2; ++rz)
        for (int32 rx = -3; rx <= 2; ++rx)
        {
            const TArray<FStructurePlacement> All = Planner.PlanRegionForDef(CityIdx, FIntPoint(rx, rz));
            int32 OccHere = 0;
            for (const FStructurePlacement& P : All)
            {
                ++Cities;
                const FStructureState S = FStructureOccupation::InitialState(Planner, P);
                // 決定是固定的
                TestTrue(TEXT("初始狀態可重現"), S == FStructureOccupation::InitialState(Planner, P));
                if (S.State == StructureStateId::Occupied())
                {
                    ++Occupied; ++OccHere;
                    TestTrue(TEXT("占領者是登錄表裡的一個"), FOccupationRegistry::FindOccupier(*Rule, S.Occupier) != nullptr);
                    TestFalse(TEXT("出生點保證的城邦永遠不被占領"), P.bForced);
                }
                else TestTrue(TEXT("自由狀態沒有占領者"), S.Occupier.IsNone());
            }
            TestTrue(TEXT("每區域最多 1 座被占領"), OccHere <= Rule->MaxOccupiedPerRegion);
            TestTrue(TEXT("每區域至少留 1 座不被占領"), All.Num() - OccHere >= FMath::Min(All.Num(), Rule->MinFreeInRegion));
            if (All.Num() == 1) TestEqual(TEXT("區域只有 1 座＝不被占領"), OccHere, 0);
        }
    }
    AddInfo(FString::Printf(TEXT("取樣：城邦 %d 座，被占領 %d 座（%.1f%%；規則上限是每區域 1 座所以低於 25%% 是正常的）"), Cities, Occupied, Cities > 0 ? 100.0 * Occupied / Cities : 0.0));

    // 狀態表：覆寫存檔再讀回
    const FString Path = FPaths::ProjectSavedDir() / TEXT("Tests") / TEXT("structures_test.txt");
    IFileManager::Get().Delete(*Path, false, true, true);
    FStructureStateTable T1; T1.SetSavePath(Path);
    FStructureState Lib; Lib.State = StructureStateId::Liberated(); Lib.Occupier = FName("Goblin"); Lib.bCaptivesFreed = true;
    T1.Set(FName("CityState_1_2"), Lib);
    FStructureStateTable T2; T2.SetSavePath(Path);
    TestTrue(TEXT("讀檔成功"), T2.Load());
    TestEqual(TEXT("覆寫筆數一致"), T2.NumOverrides(), 1);
    const FStructurePlanner P0(Defs, 1, WorldScale::DefaultWorldHeight, FIntPoint(0, 0));
    FStructurePlacement Fake; Fake.DefId = FName("CityState"); Fake.StructureId = FName("CityState_1_2");
    TestTrue(TEXT("狀態往返一致（Liberated＋占領者＋俘虜已釋放）"), T2.Get(P0, Fake) == Lib);
    IFileManager::Get().Delete(*Path, false, true, true);

    // 占領外觀：城牆缺口變空氣
    if (const FStructureTemplate* Ov = FStructureTemplateRegistry::Find(FName("CityState_Occupied_Goblin")))
    {
        FStructurePlacement P; P.Center = FIntVector(0, 100, 0); P.Radius = 150; P.HalfHeight = 24;
        EMaterialType Out = EMaterialType::Stone_Cobble;
        TestTrue(TEXT("城牆缺口被打穿"), EvalStructureCell(*Ov, P, FMath::RoundToInt(FMath::Cos(0.52f) * 150), 100 - 10, FMath::RoundToInt(FMath::Sin(0.52f) * 150), EMaterialType::Stone_Cobble, 1u, Out) && Out == EMaterialType::Air);
    }
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
