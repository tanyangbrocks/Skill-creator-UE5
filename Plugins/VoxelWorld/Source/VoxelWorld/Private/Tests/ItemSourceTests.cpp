// 物品來源預防測試（2026-12-27；docs/審查-合成與來源缺口.md 第三節）
// 每個 EItemId 至少要有一個來源；每條配方的每個輸入也要有來源（擋下像舊礦碎片那種死配方）。
// 來源＝配方輸出／材質掉落與碎片／掉落表（敵人、寶箱、出生贈送）／採集植物／特殊來源清單（下方資料）。
// ⚠ 這個測試在雲端寫成、還沒跑過：目前缺口只用 AddWarning 列出（前綴 [SourceGap]），不讓測試失敗；
//   電腦端第一次跑後，把「確定暫時放行」的缺口填進 KnownGaps，再把 bFailOnNewGap 改成 true，之後新增物品忘了做來源就會紅燈。
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "MaterialRegistry.h"
#include "ItemRegistry.h"
#include "RecipeRegistry.h"
#include "DropTable.h"
#include "ForageDef.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemSourceTest, "VoxelWorld.Items.Sources",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FItemSourceTest::RunTest(const FString&)
{
    constexpr bool bFailOnNewGap = false;   // 第一次跑完、填好 KnownGaps 後改成 true

    // 特殊來源清單（資料）：不在配方、材質、掉落表裡，但確實拿得到的物品與說明
    static const TMap<EItemId, const TCHAR*> Special = {
        { EItemId::Weed, TEXT("雜草 Entity 採集（AWeedEntity）") },
    };
    // 已知暫時放行的缺口（電腦端第一次跑完後填入）
    static const TSet<EItemId> KnownGaps = {};

    TSet<EItemId> HasSource;
    for (const FRecipeEntry& R : FRecipeRegistry::GetAll()) HasSource.Add(R.Output);
    for (int32 m = 0; m < static_cast<int32>(EMaterialType::Count); ++m)
    {
        const EMaterialType Mat = static_cast<EMaterialType>(m);
        for (const FItemDrop& D : FMaterialRegistry::GetDefaultDrops(Mat)) HasSource.Add(D.ItemId);
        const EItemId Frag = FMaterialRegistry::GetFragmentItem(Mat);
        if (Frag != EItemId::None) HasSource.Add(Frag);
    }
    for (const FDropTableDef& T : FDropTableRegistry::All())
        for (const FDropEntry& E : T.Entries) HasSource.Add(E.Item);
    for (const FForageDef& F : FForageRegistry::All()) HasSource.Add(F.DropItem);
    for (const TPair<EItemId, const TCHAR*>& P : Special) HasSource.Add(P.Key);

    int32 Gaps = 0;
    for (int32 i = 1; i < static_cast<int32>(EItemId::COUNT); ++i)
    {
        const EItemId Id = static_cast<EItemId>(i);
        if (HasSource.Contains(Id) || KnownGaps.Contains(Id)) continue;
        ++Gaps;
        AddWarning(FString::Printf(TEXT("[SourceGap] 物品 %d（%s）沒有任何來源"), i, *FItemRegistry::Get(Id).DisplayName.ToString()));
        if (bFailOnNewGap) AddError(FString::Printf(TEXT("物品 %d 沒有來源"), i));
    }
    for (const FRecipeEntry& R : FRecipeRegistry::GetAll())
        for (const FRecipeInput& In : R.Inputs)
        {
            if (HasSource.Contains(In.ItemId) || KnownGaps.Contains(In.ItemId)) continue;
            ++Gaps;
            AddWarning(FString::Printf(TEXT("[SourceGap] 配方輸出 %d 的輸入 %d（%s）沒有來源（死配方）"),
                static_cast<int32>(R.Output), static_cast<int32>(In.ItemId), *FItemRegistry::Get(In.ItemId).DisplayName.ToString()));
            if (bFailOnNewGap) AddError(TEXT("配方輸入沒有來源"));
        }
    AddInfo(FString::Printf(TEXT("[SourceGap] 共 %d 項缺口（警告列表即是；填進 KnownGaps 後改 bFailOnNewGap）"), Gaps));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
