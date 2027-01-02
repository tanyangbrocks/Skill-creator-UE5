// ══════════════════════════════════════════════════════════════════════
//  SkillCreatorCoreTests — UE5 Automation Tests（引擎內跑，不需 Editor）
//
//  執行方式：
//    Editor 內：Window -> Test Automation -> "SkillCreatorCore.*"
//    命令列（CI）：
//      UnrealEditor-Cmd.exe "<uproject>" -ExecCmds="Automation RunTests SkillCreatorCore; Quit"
//        -unattended -nopause -nullrhi -log
// ══════════════════════════════════════════════════════════════════════

#if WITH_DEV_AUTOMATION_TESTS

#include "DropTable.h"
#include "DiagLog.h"
#include "Misc/AutomationTest.h"
#include "GridPos.h"
#include "ItemRegistry.h"
#include "ItemId.h"
#include "CharacterStats.h"
#include "ElementCounter.h"
#include "ImpactDamage.h"
#include "Knockback.h"
#include "Phenomenon.h"
#include "ElementalReactionTable.h"
#include "GearData.h"
#include "RecipeRegistry.h"
#include "BodyPart.h"
#include "BodyInjury.h"
#include "NPCBehavior.h"

// ══════════════════════════════════════════════════════════════════
//  T01 — FGridPos.ChebyshevDistance 對角線 = 1 tile（L11 bug fix 驗證）
//
//  L11 修復前：UBTTask_AttackPlayer 用 ManhattanDistance，斜角相鄰格為距離 2，
//  導致攻擊範圍判斷在 45° 對角線方向多消耗一格「追擊步數」。
//  這個測試確認 ChebyshevDistance 對角線正確回傳 1，而不是 2。
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_ChebyshevDiagonal,
    "SkillCreatorCore.GridPos.ChebyshevDiagonal",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_ChebyshevDiagonal::RunTest(const FString&)
{
    const FGridPos Origin(0, 0, 0);

    // XY 平面對角：Manhattan=2，但 Chebyshev 應為 1
    const FGridPos Diag2D(1, 1, 0);
    TestEqual(TEXT("XY對角（棋盤格距離）= 1"),  Origin.ChebyshevDistance(Diag2D), 1);
    TestEqual(TEXT("XY對角（曼哈頓距離）= 2"),   Origin.ManhattanDistance(Diag2D), 2);

    // 3D 全對角：Manhattan=3，但 Chebyshev 應為 1
    const FGridPos Diag3D(1, 1, 1);
    TestEqual(TEXT("3D對角（棋盤格距離）= 1"),   Origin.ChebyshevDistance(Diag3D), 1);
    TestEqual(TEXT("3D對角（曼哈頓距離）= 3"),   Origin.ManhattanDistance(Diag3D), 3);

    // 直線相鄰：兩者都是 1
    const FGridPos StraightX(1, 0, 0);
    TestEqual(TEXT("直線（棋盤格距離）= 1"), Origin.ChebyshevDistance(StraightX), 1);
    TestEqual(TEXT("直線（曼哈頓距離）= 1"), Origin.ManhattanDistance(StraightX), 1);

    // 同點：距離 = 0
    TestEqual(TEXT("自身距離 = 0"), Origin.ChebyshevDistance(Origin), 0);

    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T02 — FGridPos.ChebyshevDistance 最大軸主導（混合距離）
//
//  Chebyshev 距離 = max(|dX|, |dY|, |dZ|)。
//  確認當各軸不同時，取最大那個軸的值。
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_ChebyshevMaxAxis,
    "SkillCreatorCore.GridPos.ChebyshevMaxAxis",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_ChebyshevMaxAxis::RunTest(const FString&)
{
    const FGridPos Origin(0, 0, 0);

    // |dX|=3, |dY|=1, |dZ|=2 → Chebyshev = 3
    TestEqual(TEXT("max(3,1,2) = 3"), Origin.ChebyshevDistance(FGridPos(3, 1, 2)), 3);

    // |dX|=2, |dY|=4, |dZ|=1 → Chebyshev = 4
    TestEqual(TEXT("max(2,4,1) = 4"), Origin.ChebyshevDistance(FGridPos(2, 4, 1)), 4);

    // 負方向：絕對值相同
    TestEqual(TEXT("負方向對稱"), FGridPos(5, 5, 5).ChebyshevDistance(FGridPos(3, 3, 3)), 2);

    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T03 — FItemRegistry 包含 OreGoldRaw（L13 bug fix 驗證）
//
//  L13 修復前：EItemId 缺少 OreGoldRaw，金礦採掘掉落為 None（空）。
//  這個測試確認：
//    1. FItemRegistry::Get(OreGoldRaw) 回傳 Id = OreGoldRaw（不是 None）
//    2. DisplayName 非空（表示 ItemRegistry.cpp 有填入該條目）
//    3. MaxStack > 1（是可堆疊原材料，不是單一裝備）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_OreGoldRawItem,
    "SkillCreatorCore.ItemRegistry.OreGoldRaw",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_OreGoldRawItem::RunTest(const FString&)
{
    const FItemData& Item = FItemRegistry::Get(EItemId::OreGoldRaw);

    TestEqual(TEXT("Id == OreGoldRaw"), Item.Id, EItemId::OreGoldRaw);
    TestFalse(TEXT("DisplayName 非空"), Item.DisplayName.IsEmpty());
    TestTrue(TEXT("MaxStack > 1（可堆疊原材料）"), Item.MaxStack > 1);
    TestFalse(TEXT("不是工具"), Item.bIsTool);
    TestFalse(TEXT("不是可放置方塊"), Item.bIsPlaceable);

    SC_DIAG(SkillCreatorCoreTest, Info, TEXT("OreGoldRaw DisplayName = %s"),
        *Item.DisplayName.ToString());

    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T04 — FItemRegistry 所有非 None 條目 Id 一致性
//
//  確認 EItemId 枚舉的每個值（除 None 和 COUNT）在 ItemRegistry
//  中都有對應條目，且條目的 Id 與查詢 key 一致（防止 Set() 順序錯誤）。
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_ItemRegistryConsistency,
    "SkillCreatorCore.ItemRegistry.Consistency",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_ItemRegistryConsistency::RunTest(const FString&)
{
    int32 MismatchCount = 0;
    const int32 Count = (int32)EItemId::COUNT;

    for (int32 i = 1; i < Count; ++i)   // 從 1 跳過 None
    {
        EItemId ExpectedId = (EItemId)i;
        if (ExpectedId >= EItemId::CoinCopper1 && ExpectedId <= EItemId::CoinTech) continue;   // 貨幣面額由 FCurrencyRegistry 管（Currency.cpp），不登記在物品表
        const FItemData& D = FItemRegistry::Get(ExpectedId);

        if (D.Id != ExpectedId)
        {
            AddError(FString::Printf(
                TEXT("ItemRegistry[%d] Id 不一致：期望 %d，實際 %d"),
                i, (int32)ExpectedId, (int32)D.Id));
            ++MismatchCount;
        }
    }

    TestEqual(TEXT("所有條目 Id 一致（0 個不符）"), MismatchCount, 0);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  T05 — FCharacterStats::ResolvePhysicalDmg 兩步防禦公式（確定性路徑）
//
//  B-3 修復（C-1/H-1）後共用的靜態方法。Atk=nullptr 跳過命中/閃避/暴擊隨機
//  分支，只驗證兩步防禦公式：
//    Step1 = max(0, PhysAtk - PhysicalDefense)
//    Final = max(0, Step1  - PhysicalDamageReduction)
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_ResolvePhysicalDmg,
    "SkillCreatorCore.CharacterStats.ResolvePhysicalDmgTwoStepDefense",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_ResolvePhysicalDmg::RunTest(const FString&)
{
    FCharacterStats Def;
    Def.PhysicalDefense         = 30.f;
    Def.PhysicalDamageReduction = 10.f;

    // Atk=nullptr → 確定性（無隨機）：100-30=70 → 70-10=60
    float Result = FCharacterStats::ResolvePhysicalDmg(100.f, Def, nullptr);
    TestTrue(TEXT("atk=100, def=30, reduct=10 → 60"),
        FMath::IsNearlyEqual(Result, 60.f, 0.01f));

    // PhysAtk < PhysicalDefense → Step1=0 → Final=0（不能負傷害）
    float Zero = FCharacterStats::ResolvePhysicalDmg(10.f, Def, nullptr);
    TestEqual(TEXT("atk=10 < def=30 → 0"), Zero, 0.f);

    // 防禦 = 0：Step1=PhysAtk，Final=max(0, PhysAtk-Reduct)
    FCharacterStats NoDefDef;
    NoDefDef.PhysicalDefense = 0.f;
    NoDefDef.PhysicalDamageReduction = 5.f;
    float NoDefResult = FCharacterStats::ResolvePhysicalDmg(20.f, NoDefDef, nullptr);
    TestTrue(TEXT("atk=20, def=0, reduct=5 → 15"),
        FMath::IsNearlyEqual(NoDefResult, 15.f, 0.01f));

    return true;
}

// ══════════════════════════════════════════════════════════════════
//  武器類別（docs/設定-武器類別.md）：劍有劍類別、工具也能當武器、一件物品可有多類別
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_WeaponCategory,
    "SkillCreatorCore.Items.WeaponCategory",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_WeaponCategory::RunTest(const FString&)
{
    const FItemData& Wood = FItemRegistry::Get(EItemId::WeaponWoodSword);
    TestTrue(TEXT("木劍是劍"), Wood.HasWeaponCategory(EWeaponCategory::Sword));
    TestFalse(TEXT("木劍不是斧"), Wood.HasWeaponCategory(EWeaponCategory::Axe));
    TestTrue(TEXT("石劍是劍"), FItemRegistry::Get(EItemId::WeaponStoneSword).HasWeaponCategory(EWeaponCategory::Sword));

    const FItemData& Axe = FItemRegistry::Get(EItemId::ToolBasicAxe);
    TestTrue(TEXT("木斧是工具"), Axe.bIsTool);
    TestTrue(TEXT("工具也能當武器：木斧有斧類別"), Axe.HasWeaponCategory(EWeaponCategory::Axe));
    TestTrue(TEXT("木鏟有鏟類別"), FItemRegistry::Get(EItemId::ToolWoodShovel).HasWeaponCategory(EWeaponCategory::Shovel));

    // 一件物品可兼屬多類
    FItemData Multi;
    Multi.WeaponCategories.AddUnique(EWeaponCategory::Spear);
    Multi.WeaponCategories.AddUnique(EWeaponCategory::Blade);
    Multi.WeaponCategories.AddUnique(EWeaponCategory::Blade);
    TestEqual(TEXT("重複的類別不會加兩次"), Multi.WeaponCategories.Num(), 2);
    TestTrue(TEXT("戟兼具長槍與刀"), Multi.HasWeaponCategory(EWeaponCategory::Spear) && Multi.HasWeaponCategory(EWeaponCategory::Blade));
    TestFalse(TEXT("長槍與槍械是不同類別"), Multi.HasWeaponCategory(EWeaponCategory::Gun));

    // 顯示名稱：每一類都有，且長槍與槍械不同
    for (uint8 i = 1; i <= (uint8)EWeaponCategory::Gun; ++i)
        TestFalse(*FString::Printf(TEXT("類別 %d 有顯示名稱"), (int32)i), WeaponCategoryDisplayName((EWeaponCategory)i).IsEmpty());
    TestFalse(TEXT("長槍與槍械顯示名稱不同"),
        WeaponCategoryDisplayName(EWeaponCategory::Spear).EqualTo(WeaponCategoryDisplayName(EWeaponCategory::Gun)));
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  元素克制（docs/設定-元素作用與克制.md §三、§四）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_ElementCounterTable,
    "SkillCreatorCore.Element.CounterTable",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_ElementCounterTable::RunTest(const FString&)
{
    using E = ESkillElementType;
    // 已定的單向關係
    TestTrue(TEXT("火剋木（已定）"),   ElementCounter::Counters(E::Fire, E::Wood));
    TestFalse(TEXT("木不被金剋（已定）"), ElementCounter::Counters(E::Metal, E::Wood));
    TestTrue(TEXT("木剋水（已定）"),   ElementCounter::Counters(E::Wood, E::Water));
    TestFalse(TEXT("水不被土剋（已定）"), ElementCounter::Counters(E::Earth, E::Water));
    TestFalse(TEXT("木不被暗剋（已定）"), ElementCounter::Counters(E::Dark, E::Wood));
    TestFalse(TEXT("光不剋毒（已定）"), ElementCounter::Counters(E::Light, E::Poison));
    TestFalse(TEXT("暗不被雷剋（已定）"), ElementCounter::Counters(E::Thunder, E::Dark));
    TestTrue(TEXT("毒剋土（已定）"),   ElementCounter::Counters(E::Poison, E::Earth));
    TestTrue(TEXT("金剋冰（已定）"),   ElementCounter::Counters(E::Metal, E::Ice));
    // 互剋四組
    auto Mutual = [this](E A, E B, const TCHAR* Name)
    {
        TestTrue(Name, ElementCounter::Counters(A, B) && ElementCounter::Counters(B, A));
    };
    Mutual(E::Fire, E::Ice, TEXT("火⇄冰互剋"));
    Mutual(E::Earth, E::Wind, TEXT("土⇄風互剋"));
    Mutual(E::Wood, E::Poison, TEXT("木⇄毒互剋"));
    Mutual(E::Light, E::Dark, TEXT("光⇄暗互剋"));

    // 平衡上限：每個元素「單向剋」「單向被剋」各最多 2 個（互剋不計）
    for (uint8 i = 1; i <= (uint8)E::Poison; ++i)
    {
        int32 OneWayOut = 0, OneWayIn = 0;
        for (uint8 j = 1; j <= (uint8)E::Poison; ++j)
        {
            if (i == j) continue;
            const bool Out = ElementCounter::Counters((E)i, (E)j);
            const bool In  = ElementCounter::Counters((E)j, (E)i);
            if (Out && !In) ++OneWayOut;
            if (In && !Out) ++OneWayIn;
        }
        TestTrue(*FString::Printf(TEXT("元素 %d 單向剋 <= 2"), (int32)i),   OneWayOut <= 2);
        TestTrue(*FString::Printf(TEXT("元素 %d 單向被剋 <= 2"), (int32)i), OneWayIn  <= 2);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_ElementCounterMultiplier,
    "SkillCreatorCore.Element.CounterMultiplier",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_ElementCounterMultiplier::RunTest(const FString&)
{
    using E = ESkillElementType;
    using TS = TArray<ESkillElementType>;
    TestEqual(TEXT("無關係 ×1"),                 ElementCounter::DamageMultiplier(TS{E::Light}, TS{E::Metal}), 1.f);
    TestEqual(TEXT("空集合 ×1"),                 ElementCounter::DamageMultiplier(TS{E::Fire}, TS{}), 1.f);
    TestEqual(TEXT("火打金 1 次克制 ×2"),        ElementCounter::DamageMultiplier(TS{E::Fire}, TS{E::Metal}), 2.f);
    TestEqual(TEXT("水打木 被克 1 次 ×0.5"),     ElementCounter::DamageMultiplier(TS{E::Water}, TS{E::Wood}), 0.5f);
    TestEqual(TEXT("火打冰 互剋 ×2"),            ElementCounter::DamageMultiplier(TS{E::Fire}, TS{E::Ice}), 2.f);
    TestEqual(TEXT("冰打火 互剋 ×2"),            ElementCounter::DamageMultiplier(TS{E::Ice}, TS{E::Fire}), 2.f);
    TestEqual(TEXT("火木打金土 2 次 ×4"),        ElementCounter::DamageMultiplier(TS{E::Fire, E::Wood}, TS{E::Metal, E::Earth}), 4.f);
    TestEqual(TEXT("木毒打土水 3 次 ×6"),        ElementCounter::DamageMultiplier(TS{E::Wood, E::Poison}, TS{E::Earth, E::Water}), 6.f);
    TestEqual(TEXT("重複元素只算一次"),          ElementCounter::DamageMultiplier(TS{E::Fire, E::Fire}, TS{E::Metal, E::Metal}), 2.f);
    // 上限：4 次 ×8（木剋土水毒、火剋金木冰共 ≥4 次）
    TestEqual(TEXT("克制次數上限 ×8"),
        ElementCounter::DamageMultiplier(TS{E::Wood, E::Fire}, TS{E::Earth, E::Water, E::Metal, E::Poison, E::Ice}), 8.f);
    // 被克也封頂：土被木、毒剋；對木毒的防守者攻擊 → 0.125 下限
    TestEqual(TEXT("被克上限 ×0.125"),
        ElementCounter::DamageMultiplier(TS{E::Earth, E::Water}, TS{E::Wood, E::Poison, E::Ice}), 0.125f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  撞擊傷害（docs/設定-擊退.md §六；K 與安全閾值是暫代值）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_ImpactDamage,
    "SkillCreatorCore.Impact.KineticEnergyDamage",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_ImpactDamage::RunTest(const FString&)
{
    constexpr float G = 980.f / 30.f;    // 格/s²（遊戲有效重力，與 Grain 無關）
    const float Gr = static_cast<float>(WorldScale::GrainCurrent);   // 傷害函式吃 tile/秒，下面「格/秒」要乘 Grain
    const float Mass = 70.f;
    TestEqual(TEXT("動能 = ½mv²"), ImpactDamage::KineticEnergy(70.f, 10.f * Gr), 3500.f);
    TestEqual(TEXT("速度方向無關"), ImpactDamage::KineticEnergy(70.f, -10.f * Gr), 3500.f);
    TestEqual(TEXT("零速度不扣血"), ImpactDamage::Damage(Mass, 0.f), 0.f);
    // 撞擊傷害 ＝ K × (動能 − E_安全)（K、E_安全是 2026-12-25 重新調過的暫代值，所以這裡不釘死點數，改驗公式與單調性）
    {
        auto DmgAtHeight = [&](float H) { return ImpactDamage::Damage(Mass, ImpactDamage::FallSpeedFromHeight(H, G) * Gr); };
        const float SafeSpeedTiles = FMath::Sqrt(2.f * ImpactDamage::SafeEnergy / Mass) * Gr;   // 剛好等於安全能量的速度
        TestEqual(TEXT("動能不超過 E_安全 不扣血"), ImpactDamage::Damage(Mass, SafeSpeedTiles * 0.99f), 0.f);
        TestTrue(TEXT("超過 E_安全 才扣血"), ImpactDamage::Damage(Mass, SafeSpeedTiles * 1.5f) > 0.f);
        const float E48 = ImpactDamage::KineticEnergy(Mass, ImpactDamage::FallSpeedFromHeight(48.f, G) * Gr);
        TestTrue(TEXT("傷害 ＝ K×(E−E_安全)"),
            FMath::IsNearlyEqual(DmgAtHeight(48.f), ImpactDamage::DamageCoefficient * (E48 - ImpactDamage::SafeEnergy), 0.01f + 1e-4f * DmgAtHeight(48.f)));
        TestTrue(TEXT("越高越痛"), DmgAtHeight(48.f) < DmgAtHeight(80.f) && DmgAtHeight(80.f) < DmgAtHeight(160.f) && DmgAtHeight(160.f) < DmgAtHeight(240.f));
    }
    // 墜落專用（2026-12-27：安全高度 2.5 格，與質量無關；起扣後每格約 11 點（質量 70））
    {
        const float GNew = WorldScale::GravityCmPerSec2 / WorldScale::TileSizeCm;   // tile/s²
        auto FallAt = [&](float M, float Units) { return ImpactDamage::FallDamage(M, ImpactDamage::FallSpeedFromHeight(WorldScale::Units(Units), GNew)); };
        TestEqual(TEXT("墜落：2.4 格不扣血"), FallAt(Mass, 2.4f), 0.f);
        TestTrue(TEXT("墜落：3 格約 5.5 點"), FMath::IsNearlyEqual(FallAt(Mass, 3.f), 5.5f, 0.6f));
        TestTrue(TEXT("墜落：5 格約 27 點"), FMath::IsNearlyEqual(FallAt(Mass, 5.f), 27.4f, 1.f));
        TestTrue(TEXT("墜落：10 格約 82 點"), FMath::IsNearlyEqual(FallAt(Mass, 10.f), 82.3f, 1.5f));
        TestEqual(TEXT("正常跳高 1.25 格落地不扣血"), FallAt(Mass, WorldScale::JumpHeightUnits), 0.f);
        // 二段跳最高點必須低於安全高度，而且任何質量都一樣（裝備變重也不會因為跳躍扣血）
        TestTrue(TEXT("二段跳最高點 < 安全高度"), WorldScale::DoubleJumpApexUnits < ImpactDamage::FallSafeHeightUnits);
        for (float M : { 50.f, 70.f, 120.f, 200.f })
            TestEqual(TEXT("二段跳落地不扣血（各質量）"), FallAt(M, WorldScale::DoubleJumpApexUnits), 0.f);
        TestTrue(TEXT("超過安全高度：質量越大傷害越大"), FallAt(140.f, 6.f) > FallAt(70.f, 6.f));
    }
    // 質量越大、速度越快，傷害越大
    const float V = ImpactDamage::FallSpeedFromHeight(160.f, G);
    TestTrue(TEXT("質量加倍傷害變大"), ImpactDamage::Damage(140.f, V) > ImpactDamage::Damage(70.f, V));
    TestTrue(TEXT("速度加倍傷害暴增"), ImpactDamage::Damage(Mass, V * 2.f) > ImpactDamage::Damage(Mass, V) * 3.f);
    TestEqual(TEXT("質量為負視為 0"), ImpactDamage::Damage(-5.f, V), 0.f);
    // 單位換算
    TestEqual(TEXT("cm/s 換成格/s"), ImpactDamage::CmPerSecToTilesPerSec(625.f, 6.25f), 100.f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  擊退（docs/設定-擊退.md）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_Knockback,
    "SkillCreatorCore.Knockback.Formula",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_Knockback::RunTest(const FString&)
{
    // 單體距離：D = clamp(P × 70÷質量 × (1−抗擊退), P÷4, 2P)
    TestEqual(TEXT("風 P=8、質量 70 → 8 格"),   Knockback::Distance(8.f, 70.f, 0.f), 8.f);
    TestEqual(TEXT("質量 140 → 4 格"),          Knockback::Distance(8.f, 140.f, 0.f), 4.f);
    TestTrue(TEXT("質量 200（重型）→ 2.8 格"),   FMath::IsNearlyEqual(Knockback::Distance(8.f, 200.f, 0.f), 2.8f, 0.01f));
    TestEqual(TEXT("質量極大 → 下限 P÷4＝2 格"),  Knockback::Distance(8.f, 1000.f, 0.f), 2.f);
    TestEqual(TEXT("質量極小 → 上限 2P＝16 格"),  Knockback::Distance(8.f, 10.f, 0.f), 16.f);
    TestEqual(TEXT("抗擊退 0.5 → 4 格"),          Knockback::Distance(8.f, 70.f, 0.5f), 4.f);
    TestEqual(TEXT("抗擊退 1（霸體）→ 免疫"),      Knockback::Distance(8.f, 70.f, 1.f), 0.f);
    TestEqual(TEXT("擊退力 0 → 不擊退"),          Knockback::Distance(0.f, 70.f, 0.f), 0.f);
    // 歷時
    TestTrue(TEXT("8 格歷時 0.31 秒"),            FMath::IsNearlyEqual(Knockback::Duration(WorldScale::Units(8.f)), 0.31f, 0.001f));
    TestEqual(TEXT("歷時下限 0.15"),              Knockback::Duration(0.f), 0.15f);
    TestEqual(TEXT("歷時上限 0.6"),               Knockback::Duration(WorldScale::Units(100.f)), 0.6f);
    // 群體衰減
    TestEqual(TEXT("爆心衰減 1"),                 Knockback::Falloff(0.f, 10.f), 1.f);
    TestEqual(TEXT("半徑一半衰減 0.5"),           Knockback::Falloff(5.f, 10.f), 0.5f);
    TestEqual(TEXT("半徑邊緣衰減 0"),             Knockback::Falloff(10.f, 10.f), 0.f);
    TestEqual(TEXT("半徑外衰減 0"),               Knockback::Falloff(20.f, 10.f), 0.f);
    TestEqual(TEXT("半徑 0 視為單體不衰減"),       Knockback::Falloff(3.f, 0.f), 1.f);
    // ease-out 進度與瞬時速度
    TestEqual(TEXT("進度 0"),                     Knockback::Progress(0.f), 0.f);
    TestEqual(TEXT("進度 0.5 → 0.75（先快後慢）"), Knockback::Progress(0.5f), 0.75f);
    TestEqual(TEXT("進度 1"),                     Knockback::Progress(1.f), 1.f);
    TestEqual(TEXT("結束時速度 0"),                Knockback::SpeedTilesPerSec(8.f, 0.31f, 0.31f), 0.f);
    TestTrue(TEXT("起始速度 = 2D÷T"),              FMath::IsNearlyEqual(Knockback::SpeedTilesPerSec(8.f, 0.31f, 0.f), 16.f / 0.31f, 0.01f));
    // 動量傳遞：由初速反推位移（與 SpeedTilesPerSec 互為反函數）
    {
        const float D30 = Knockback::DistanceForInitialSpeed(WorldScale::Units(30.f));
        TestTrue(TEXT("初速 30 單位/秒 → 3.21 單位"),   FMath::IsNearlyEqual(D30, WorldScale::Units(3.214f), 0.1f));
        TestTrue(TEXT("反推後起始速度回到 30"),       FMath::IsNearlyEqual(Knockback::SpeedTilesPerSec(D30, Knockback::Duration(D30), 0.f), WorldScale::Units(30.f), 0.5f));
        TestTrue(TEXT("初速 75 兩段公式相接 22.5 格"), FMath::IsNearlyEqual(Knockback::DistanceForInitialSpeed(WorldScale::Units(75.f)), WorldScale::Units(22.5f), 0.1f));
        TestTrue(TEXT("初速 100 → 30 格（歷時封頂 0.6）"), FMath::IsNearlyEqual(Knockback::DistanceForInitialSpeed(WorldScale::Units(100.f)), WorldScale::Units(30.f), 0.1f));
        TestEqual(TEXT("共同速度：質量相同、一動一靜 → 一半"), Knockback::CommonVelocity(70.f, 20.f, 70.f, 0.f), 10.f);
        TestEqual(TEXT("共同速度：迎面等速等質量 → 0"),      Knockback::CommonVelocity(70.f, 20.f, 70.f, -20.f), 0.f);
        TestEqual(TEXT("蓄力攻擊 0 → 3"), Knockback::ChargedAttackP(0.f), WorldScale::Units(3.f));
        TestEqual(TEXT("蓄力攻擊滿 → 12"), Knockback::ChargedAttackP(1.f), WorldScale::Units(12.f));
        TestEqual(TEXT("爆炸半徑 6 → 小"), Knockback::ExplosionPByRadius(WorldScale::Units(6.f)), WorldScale::Units(6.f));
        TestEqual(TEXT("爆炸半徑 16 → 大"), Knockback::ExplosionPByRadius(WorldScale::Units(16.f)), WorldScale::Units(16.f));
        TestEqual(TEXT("爆炸半徑 40 → 超大"), Knockback::ExplosionPByRadius(WorldScale::Units(40.f)), WorldScale::Units(40.f));
    }
    return true;
}

// 兩個物體相撞：總動能按質量反比分配（A 質量是 B 的 3 倍 → A 受 1/4、B 受 3/4 的動能）
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_ImpactCollision,
    "SkillCreatorCore.Impact.Collision",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_ImpactCollision::RunTest(const FString&)
{
    const float Gr = static_cast<float>(WorldScale::GrainCurrent);
    const float V = 200.f * Gr;   // 200 格/秒，換成 tile/秒（傷害函式吃 tile/秒）
    // A 210、B 70：總動能 ½×52.5×200² ＝ 1,050,000；A 分 1/4＝262,500、B 分 3/4＝787,500
    const ImpactDamage::FCollisionDamage R = ImpactDamage::Collision(210.f, 70.f, V);
    TestTrue(TEXT("A（重）分到 1/4 動能"),  FMath::IsNearlyEqual(R.DamageA, ImpactDamage::DamageFromEnergy(262500.f), 1.f + 1e-4f * R.DamageA));
    TestTrue(TEXT("B（輕）分到 3/4 動能"), FMath::IsNearlyEqual(R.DamageB, ImpactDamage::DamageFromEnergy(787500.f), 1.f + 1e-4f * R.DamageB));
    TestTrue(TEXT("輕的吃得比重的多"), R.DamageB > R.DamageA);
    // 質量相同 → 對半
    const ImpactDamage::FCollisionDamage Eq = ImpactDamage::Collision(70.f, 70.f, V);
    TestTrue(TEXT("質量相同則傷害相同"), FMath::IsNearlyEqual(Eq.DamageA, Eq.DamageB, 0.01f));
    // 撞牆（質量 0＝無限重）：與單體 Damage() 相同，牆不受傷
    const ImpactDamage::FCollisionDamage Wall = ImpactDamage::Collision(70.f, 0.f, V);
    TestTrue(TEXT("撞牆＝單體撞擊傷害"), FMath::IsNearlyEqual(Wall.DamageA, ImpactDamage::Damage(70.f, V), 0.01f));
    TestEqual(TEXT("牆不受傷"), Wall.DamageB, 0.f);
    const ImpactDamage::FCollisionDamage WallA = ImpactDamage::Collision(0.f, 70.f, V);
    TestEqual(TEXT("牆在 A 邊也一樣"), WallA.DamageA, 0.f);
    // 輕物撞重物：被撞者只分到一點點
    const ImpactDamage::FCollisionDamage Item = ImpactDamage::Collision(70.f, 0.1f, 512.f * Gr);
    TestEqual(TEXT("0.1 公斤的物品以 512 格/秒撞人不扣血"), Item.DamageA, 0.f);
    const ImpactDamage::FCollisionDamage Heavy = ImpactDamage::Collision(70.f, 10.f, 512.f * Gr);
    // 10 公斤 × 70 公斤：μ＝8.75，E_總＝½×8.75×512²＝1,146,880；70 公斤的一方分到 10/80 ＝ 143,360
    TestTrue(TEXT("10 公斤以 512 格/秒撞 70 公斤的人：分到 1/8 動能"), FMath::IsNearlyEqual(Heavy.DamageA, ImpactDamage::DamageFromEnergy(143360.f), 1.f + 1e-4f * Heavy.DamageA));
    TestEqual(TEXT("兩邊質量都 0 不扣血"), ImpactDamage::Collision(0.f, 0.f, V).DamageA, 0.f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  現象（docs/設定-現象.md；2026-12-25）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_Phenomenon,
    "SkillCreatorCore.Phenomenon.Numbers",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_Phenomenon::RunTest(const FString&)
{
    using namespace Phenomenon;
    TestEqual(TEXT("小爆炸半徑 6 格"),   ExplosionRadiusTiles(EExplosionTier::Small), WorldScale::Units(6.f));
    TestEqual(TEXT("大爆炸半徑 16 格"),  ExplosionRadiusTiles(EExplosionTier::Large), WorldScale::Units(16.f));
    TestEqual(TEXT("超大爆炸半徑 40 格"), ExplosionRadiusTiles(EExplosionTier::Huge), WorldScale::Units(40.f));
    TestEqual(TEXT("大爆炸擊退力 16"),   ExplosionKnockbackP(EExplosionTier::Large), WorldScale::Units(16.f));
    TestTrue(TEXT("中心傷害隨等級變大"), ExplosionCenterDamage(EExplosionTier::Small) < ExplosionCenterDamage(EExplosionTier::Large)
                                       && ExplosionCenterDamage(EExplosionTier::Large) < ExplosionCenterDamage(EExplosionTier::Huge));
    TestTrue(TEXT("爆炸強度：小 3、大 5、超大 8"),
        ExplosionStrength(EExplosionTier::Small) == 3.f && ExplosionStrength(EExplosionTier::Large) == 5.f && ExplosionStrength(EExplosionTier::Huge) == 8.f);
    TestTrue(TEXT("半徑 6 → 小、16 → 大、30 → 超大"),
        TierByRadius(WorldScale::Units(6.f)) == EExplosionTier::Small && TierByRadius(WorldScale::Units(16.f)) == EExplosionTier::Large && TierByRadius(WorldScale::Units(30.f)) == EExplosionTier::Huge);
    // 現象資料表
    const FPhenomenonDef* Large = FindDef(FName(TEXT("explosion_large")));
    TestNotNull(TEXT("資料表有 explosion_large"), Large);
    if (Large) TestEqual(TEXT("大爆炸資料表半徑 16"), Large->RadiusTiles, WorldScale::Units(16.f));
    const FPhenomenonDef* Harmony = FindDef(FName(TEXT("field_harmony")));
    TestNotNull(TEXT("資料表有 field_harmony"), Harmony);
    if (Harmony) TestEqual(TEXT("調和領域 8 秒"), Harmony->Duration, 8.f);
    TestNull(TEXT("不存在的 Id 回傳 null"), FindDef(FName(TEXT("no_such_phenomenon"))));
    TestTrue(TEXT("磁性名單：生鐵礦是、金礦不是"), IsMagneticItem(EItemId::OreIronRaw) && !IsMagneticItem(EItemId::OreGoldRaw));
    TestTrue(TEXT("磁性材質：鐵礦是、銅礦不是"), IsMagneticMaterial(EMaterialType::Ore_Iron) && !IsMagneticMaterial(EMaterialType::Ore_Copper));
    TestEqual(TEXT("強磁：質量 70 被拉 20 格"), FMath::Clamp(MagnetEntityBaseTiles * (Knockback::ReferenceMass / 70.f), WorldScale::Units(5.f), WorldScale::Units(40.f)), WorldScale::Units(20.f));
    TestEqual(TEXT("強磁：質量 200 被拉約 7 格"), FMath::RoundToFloat(FMath::Clamp(MagnetEntityBaseTiles * (Knockback::ReferenceMass / 200.f), WorldScale::Units(5.f), WorldScale::Units(40.f))), WorldScale::Units(7.f));
    TestTrue(TEXT("紮根：重複只有 1 秒"), RootRepeatDuration < RootDuration);
    {
        FCharacterStats St;
        TestEqual(TEXT("沒設定的現象抗性＝0"), St.GetPhenomenonResistance(FName(TEXT("lightning"))), 0.f);
        St.PhenomenonResistance.Add(FName(TEXT("lightning")), 1.5f);
        TestEqual(TEXT("現象抗性夾在 0～1"), St.GetPhenomenonResistance(FName(TEXT("lightning"))), 1.f);
    }
    TestEqual(TEXT("調和：最大生命 200 → 傷害 2"),  HarmonyAmount(200.f, true), 2.f);
    TestEqual(TEXT("調和：最大生命 200 → 治療 −2"), HarmonyAmount(200.f, false), -2.f);
    TestEqual(TEXT("調和：最大生命很小至少 1 點"),   HarmonyAmount(10.f, true), 1.f);
    return true;
}

// 55 組元素組合全部有反應，且 A+B 與 B+A 一致
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_ReactionTableComplete,
    "SkillCreatorCore.Element.ReactionTableComplete",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_ReactionTableComplete::RunTest(const FString&)
{
    int32 Count = 0;
    for (int32 a = 1; a <= 11; ++a)
    for (int32 b = a + 1; b <= 11; ++b)
    {
        const FReactionDef* F = FElementalReactionTable::Lookup(static_cast<ESkillElementType>(a), static_cast<ESkillElementType>(b));
        const FReactionDef* R = FElementalReactionTable::Lookup(static_cast<ESkillElementType>(b), static_cast<ESkillElementType>(a));
        if (!F || !R || F != R) AddError(FString::Printf(TEXT("元素組合 %d＋%d 沒有反應或不對稱"), a, b));
        else ++Count;
    }
    TestEqual(TEXT("11 種元素 55 組都有反應"), Count, 55);
    return true;
}

// 材質工具與裝備：ID 公式、資料表（2026-12-25）
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkillCreatorCoreTest_GearIds,
    "SkillCreatorCore.ItemRegistry.GearIds",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FSkillCreatorCoreTest_GearIds::RunTest(const FString&)
{
    TestTrue(TEXT("EItemId 是 16 位元（可超過 256）"), sizeof(EItemId) == 2);
    TSet<int32> Seen;
    int32 Generated = 0;
    for (int32 m = 0; m < (int32)EGearMaterial::Count; ++m)
    {
        for (int32 t = 0; t < (int32)EGearTool::Count; ++t)
        {
            const EItemId Id = GearToolId((EGearTool)t, (EGearMaterial)m);
            TestFalse(TEXT("工具 ID 不重複"), Seen.Contains((int32)Id));
            Seen.Add((int32)Id);
            const FItemData& D = FItemRegistry::Get(Id);
            TestEqual(TEXT("登錄表的 Id 與公式一致"), (int32)D.Id, (int32)Id);
            if ((EGearTool)t == EGearTool::Sword)
                TestTrue(TEXT("劍是有名稱的武器"), !D.DisplayName.IsEmpty() && D.bIsWeapon && D.AtkMult >= 1.f && D.WeaponCategories.Contains(EWeaponCategory::Sword));
            else
                TestTrue(TEXT("工具有名稱與採集類別"), !D.DisplayName.IsEmpty() && D.bIsTool && D.ToolCategory != EToolCategory::None);
            EGearTool OT; EGearMaterial OM;
            if (DecodeGearTool(Id, OT, OM)) { ++Generated; TestTrue(TEXT("反查一致"), OT == (EGearTool)t && OM == (EGearMaterial)m); }
        }
        for (int32 a = 0; a < (int32)EGearArmor::Count; ++a)
        {
            const EItemId Id = GearArmorId((EGearArmor)a, (EGearMaterial)m);
            TestFalse(TEXT("裝備 ID 不重複"), Seen.Contains((int32)Id));
            Seen.Add((int32)Id);
            const FItemData& D = FItemRegistry::Get(Id);
            TestEqual(TEXT("裝備登錄表 Id 與公式一致"), (int32)D.Id, (int32)Id);
            TestFalse(TEXT("裝備有欄位"), D.EquipSlot.IsNone());
            EGearArmor OA; EGearMaterial OM;
            TestTrue(TEXT("裝備反查"), DecodeGearArmor(Id, OA, OM) && OA == (EGearArmor)a && OM == (EGearMaterial)m);
        }
    }
    // 數量由列舉算（器物 8 種［鎬斧鏟鋤鑽鋸錘＋劍；劍是武器，只是共用同一套 ID 公式］＋裝備 4 種，各 17 種材質）；沿用舊 ID 的 7 件：木／石／鐵鎬、木斧、木鏟、木劍、石劍
    const int32 NumMat = (int32)EGearMaterial::Count, NumTool = (int32)EGearTool::Count, NumArmor = (int32)EGearArmor::Count;
    TestEqual(TEXT("工具＋裝備 ID 總數＝(工具種類＋裝備種類)×材質數"), Seen.Num(), (NumTool + NumArmor) * NumMat);
    TestEqual(TEXT("公式產生的工具＝工具種類×材質數 − 7（沿用舊 ID）"), Generated, NumTool * NumMat - 7);
    TestEqual(TEXT("舊 ID 沿用：木鎬"), (int32)GearToolId(EGearTool::Pickaxe, EGearMaterial::Wood), (int32)EItemId::ToolBasicPick);
    TestEqual(TEXT("鐵鎧甲防禦 5.5（直接加、不乘係數；基準 5×2.4×0.45 取到 0.5）"), FItemRegistry::Get(GearArmorId(EGearArmor::Chest, EGearMaterial::Iron)).DefFlat, 5.5f);
    TestEqual(TEXT("鑽石套裝防禦 22.5"), GearData::SetDefense(EGearMaterial::Diamond), 22.5f);
    TestEqual(TEXT("魔晶鎧甲 MP +25"), FItemRegistry::Get(GearArmorId(EGearArmor::Chest, EGearMaterial::MagicCrystal)).MpBonus, 25.f);
    TestEqual(TEXT("鑽石鎬鎬力 0.85"), FItemRegistry::Get(GearToolId(EGearTool::Pickaxe, EGearMaterial::Diamond)).PickPower, 0.85f);
    TestEqual(TEXT("鑽石斧斧力 0.85"), FItemRegistry::Get(GearToolId(EGearTool::Axe, EGearMaterial::Diamond)).AxePower, 0.85f);
    TestEqual(TEXT("木鎬（舊 ID）補上鎬力 0.2"), FItemRegistry::Get(EItemId::ToolBasicPick).PickPower, 0.2f);
    return true;
}

// 2026-12-25：配方——每件材質工具／裝備都有配方、臺類型對、同輸出不重複
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRecipeGearTest, "SkillCreatorCore.Recipe.Gear",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FRecipeGearTest::RunTest(const FString&)
{
    TSet<int32> Outs;
    for (const FRecipeEntry& R : FRecipeRegistry::GetAll())
        Outs.Add((int32)R.Output);   // 同一個輸出可以有多條配方（木炭版、煤炭版）
    for (int32 m = 0; m < (int32)EGearMaterial::Count; ++m)
    {
        for (int32 t = 0; t < (int32)EGearTool::Count; ++t)
            TestTrue(TEXT("每件工具有配方"), Outs.Contains((int32)GearToolId((EGearTool)t, (EGearMaterial)m)));
        for (int32 a = 0; a < (int32)EGearArmor::Count; ++a)
            TestTrue(TEXT("每件裝備有配方"), Outs.Contains((int32)GearArmorId((EGearArmor)a, (EGearMaterial)m)));
    }
    auto Find = [&](EItemId Id) -> const FRecipeEntry* { for (const FRecipeEntry& R : FRecipeRegistry::GetAll()) if (R.Output == Id) return &R; return nullptr; };
    const FRecipeEntry* IronPick = Find(GearToolId(EGearTool::Pickaxe, EGearMaterial::Iron));
    TestTrue(TEXT("鐵鎬需要鐵砧"), IronPick && IronPick->Stations == RecipeStation::Anvil);
    const FRecipeEntry* CopperPick = Find(GearToolId(EGearTool::Pickaxe, EGearMaterial::Copper));
    TestTrue(TEXT("銅鎬需要工作臺"), CopperPick && CopperPick->Stations == RecipeStation::Workbench);
    const FRecipeEntry* Torch = Find(EItemId::ConsumableTorch);
    TestTrue(TEXT("火把一次 4 支、徒手可做"), Torch && Torch->OutputCount == 4 && Torch->Stations == 0);
    int32 IronIngotRecipes = 0;
    for (const FRecipeEntry& R : FRecipeRegistry::GetAll()) if (R.Output == EItemId::IngotIron) ++IronIngotRecipes;
    TestEqual(TEXT("鐵錠有木炭版與煤炭版兩條配方"), IronIngotRecipes, 2);
    const FRecipeEntry* Ingot = Find(EItemId::IngotGold);
    TestTrue(TEXT("金錠要熔爐"), Ingot && Ingot->Stations == RecipeStation::Furnace);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  身體部位：命中點換算（2026-12-26；docs/設定-身體部位.md）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBodyPartTest, "SkillCreatorCore.BodyPart.Resolve",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FBodyPartTest::RunTest(const FString& Parameters)
{
    // 做法 A：每個姿勢一張部位表，方盒直接用「格」寫
    const FBodyPartSet& S = BodyParts::HumanoidShared();
    const FBodyPartTable& T = S.Get(BodyPostureId::Stand);
    const FBodyPartTable& C = S.Get(BodyPostureId::Crouch);
    auto Id = [](const FBodyPartDef* P) { return P ? P->Id : NAME_None; };
    // 站立：單點
    TestTrue(TEXT("頭頂中央＝頭"), Id(T.FindByPoint(0.f, 1.9f)) == BodyPartId::Head);
    TestTrue(TEXT("胸口＝軀幹"), Id(T.FindByPoint(0.f, 1.2f)) == BodyPartId::Torso);
    TestTrue(TEXT("左側同高＝左臂"), Id(T.FindByPoint(-0.4f, 1.2f)) == BodyPartId::ArmL);
    TestTrue(TEXT("右側同高＝右臂"), Id(T.FindByPoint(0.4f, 1.2f)) == BodyPartId::ArmR);
    TestTrue(TEXT("右下＝右腿"), Id(T.FindByPoint(0.2f, 0.4f)) == BodyPartId::LegR);
    TestTrue(TEXT("左下＝左腿"), Id(T.FindByPoint(-0.2f, 0.4f)) == BodyPartId::LegL);
    TestTrue(TEXT("臂與軀幹交界取較外層（臂）"), Id(T.FindByPoint(-0.25f, 1.2f)) == BodyPartId::ArmL);
    TestTrue(TEXT("頭與軀幹交界取頭"), Id(T.FindByPoint(0.f, 1.7f)) == BodyPartId::Head);
    TestTrue(TEXT("身體外沒有部位"), T.FindByPoint(1.4f, 1.0f) == nullptr);
    TestTrue(TEXT("身體外夾進方盒取最近的部位"), Id(T.FindByPointClamped(1.4f, 1.0f)) == BodyPartId::ArmR);
    TestTrue(TEXT("比頭還高夾到頭"), Id(T.FindByPointClamped(0.f, 3.f)) == BodyPartId::Head);
    // 蹲下：同一個高度（1.1 格）站立是軀幹、蹲下是頭——這就是做法 A 要解決的
    TestTrue(TEXT("站立 1.1 格＝軀幹"), Id(T.FindByPoint(0.f, 1.1f)) == BodyPartId::Torso);
    TestTrue(TEXT("蹲下 1.1 格＝頭"), Id(C.FindByPoint(0.f, 1.1f)) == BodyPartId::Head);
    TestTrue(TEXT("蹲下 0.6 格＝軀幹"), Id(C.FindByPoint(0.f, 0.6f)) == BodyPartId::Torso);
    TestTrue(TEXT("蹲下腿"), Id(C.FindByPoint(0.2f, 0.3f)) == BodyPartId::LegR);
    TestEqual(TEXT("蹲下身高 1.2 格"), C.HeightUnits, 1.2f);
    TestEqual(TEXT("站立身高 2 格"), T.HeightUnits, 2.0f);
    TestEqual(TEXT("不認識的姿勢退回第一張（站立）"), S.Get(FName("Nope")).HeightUnits, 2.0f);
    // 滑鏟（腳朝前橫躺）：Z 前方為正，頭在最後面、腿在最前面
    const FBodyPartTable& SL = S.Get(BodyPostureId::Slide);
    TestEqual(TEXT("滑鏟身體厚 0.5 格"), SL.HeightUnits, 0.5f);
    TestTrue(TEXT("滑鏟：後方 −0.85＝頭"), Id(SL.FindByPoint(0.f, 0.25f, -0.85f)) == BodyPartId::Head);
    TestTrue(TEXT("滑鏟：中段＝軀幹"), Id(SL.FindByPoint(0.f, 0.25f, -0.3f)) == BodyPartId::Torso);
    TestTrue(TEXT("滑鏟：中段側邊＝臂"), Id(SL.FindByPoint(0.4f, 0.25f, -0.3f)) == BodyPartId::ArmR);
    TestTrue(TEXT("滑鏟：前方＝腿"), Id(SL.FindByPoint(-0.2f, 0.25f, 0.6f)) == BodyPartId::LegL);
    TestTrue(TEXT("站立時前後位置不影響（同一點 Z＝−0.85 還是軀幹高度的判定看 Y）"), Id(T.FindByPoint(0.f, 1.2f, -0.85f)) == BodyPartId::Torso);
    TestTrue(TEXT("滑鏟：腿的腳端是 Z 正向末端（鞋子）"), SL.Find(BodyPartId::LegL)->AlongFromFoot(0.25f, 0.95f) < 0.5f);
    TestTrue(TEXT("滑鏟：靠臀端是褲子"), SL.Find(BodyPartId::LegL)->AlongFromFoot(0.25f, 0.2f) >= 0.5f);
    TestTrue(TEXT("站立：靠腳底是鞋子"), T.Find(BodyPartId::LegL)->AlongFromFoot(0.1f, 0.f) < 0.5f);
    TestTrue(TEXT("滑鏟：頭端的範圍攻擊只擦到頭"), Id(SL.ResolveArea(-0.1f, 0.1f, 0.f, 0.5f, -1.0f, -0.8f)) == BodyPartId::Head);
    float PX = 0.f, PY = 0.f, PZ = 0.f;
    BodyParts::ProjectHitUnits3(FVector2D(0, 0), FVector2D(0.6, 0.25), FVector2D(1, 0), 0.3f, PX, PY, PZ);
    TestEqual(TEXT("面向 +X：前方 0.6 格＝Z 0.6"), PZ, 0.6f);
    TestEqual(TEXT("面向 +X：右 0.25 格＝X 0.25"), PX, 0.25f);
    // 範圍攻擊（站立）
    TestTrue(TEXT("大範圍蓋到全身＝軀幹"), Id(T.ResolveArea(-0.5f, 0.5f, 0.f, 2.f)) == BodyPartId::Torso);
    TestTrue(TEXT("只擦到頭頂＝頭"), Id(T.ResolveArea(-0.1f, 0.1f, 1.8f, 2.f)) == BodyPartId::Head);
    TestTrue(TEXT("只擦到左腳＝左腿（四肢）"), Id(T.ResolveArea(-0.5f, -0.3f, 0.f, 0.4f)) == BodyPartId::LegL);
    TestTrue(TEXT("沒碰軀幹但碰到頭與左臂＝頭（倍率最高）"), Id(T.ResolveArea(-0.5f, -0.3f, 1.2f, 1.9f)) == BodyPartId::Head);
    TestTrue(TEXT("完全沒碰到"), T.ResolveArea(1.6f, 1.8f, 0.f, 2.f) == nullptr);
    // 倍率
    TestEqual(TEXT("頭 ×1.5"), T.Find(BodyPartId::Head)->DamageMult, 1.5f);
    TestEqual(TEXT("腿 ×0.75"), T.Find(BodyPartId::LegL)->DamageMult, 0.75f);
    // 依體型縮放（一般敵人 1 格寬 1 格高）
    const FBodyPartSet Small = BodyParts::Scaled(S, 1.f, 0.5f);
    TestEqual(TEXT("縮放後身高 1 格"), Small.Get(BodyPostureId::Stand).HeightUnits, 1.0f);
    TestTrue(TEXT("縮放後 0.95 格＝頭"), Id(Small.Get(BodyPostureId::Stand).FindByPoint(0.f, 0.95f)) == BodyPartId::Head);
    // 世界座標換算（格）：面向 +X，右手邊＝(0,1)（Z 正向）
    float X = 0.f, Y = 0.f;
    BodyParts::ProjectHitUnits(FVector2D(10, 10), FVector2D(10, 10.25), FVector2D(1, 0), 1.9f, X, Y);
    TestEqual(TEXT("右 0.25 格"), X, 0.25f);
    TestEqual(TEXT("高 1.9 格"), Y, 1.9f);
    TestTrue(TEXT("該點＝頭"), Id(T.FindByPoint(X, Y)) == BodyPartId::Head);
    BodyParts::ProjectHitUnits(FVector2D(0, 0), FVector2D(0, 0.25), FVector2D(-1, 0), 1.f, X, Y);
    TestEqual(TEXT("面向 −X 時，+Z 在左邊"), X, -0.25f);
    return true;
}

// ══════════════════════════════════════════════════════════════════
//  暫時重傷：傷勢累計與衰減（2026-12-26；docs/設定-身體部位.md §八）
// ══════════════════════════════════════════════════════════════════
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBodyInjuryTest, "SkillCreatorCore.BodyPart.Injury",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FBodyInjuryTest::RunTest(const FString& Parameters)
{
    FBodyInjuryTracker T;
    // 單次達門檻（腿 25%）
    TestFalse(TEXT("24% 不重傷"), T.AddDamage(BodyPartId::LegL, 0.24f, 0.25f));
    TestFalse(TEXT("再 1%：單次沒達 25%、累計 25% 也不到 60%＝仍未重傷"), T.AddDamage(BodyPartId::LegL, 0.01f, 0.25f));
    TestTrue(TEXT("單次 25% 重傷"), T.AddDamage(BodyPartId::LegR, 0.25f, 0.25f));
    TestEqual(TEXT("重傷後傷勢值清零"), T.GetRatio(BodyPartId::LegR), 0.f);
    // 頭門檻較低（20%）
    TestTrue(TEXT("頭單次 20% 重傷"), T.AddDamage(BodyPartId::Head, 0.20f, 0.20f));
    // 累計達 60%
    FBodyInjuryTracker C;
    bool bTriggered = false;
    for (int32 i = 0; i < 7 && !bTriggered; ++i) bTriggered = C.AddDamage(BodyPartId::Torso, 0.1f, 0.25f);
    TestTrue(TEXT("每次 10% 累計到 60% 重傷（第 6～7 次）"), bTriggered);
    // 衰減：10 秒沒被打之後，每秒 −0.5%
    FBodyInjuryTracker D;
    D.AddDamage(BodyPartId::ArmL, 0.2f, 0.25f);
    D.Tick(5.f);
    TestEqual(TEXT("5 秒內不衰減"), D.GetRatio(BodyPartId::ArmL), 0.2f);
    D.Tick(5.f);     // SinceHit＝10，還沒超過
    D.Tick(10.f);    // 超過 10 秒後這 10 秒每秒 −0.005
    TestTrue(TEXT("開始衰減"), D.GetRatio(BodyPartId::ArmL) < 0.2f);
    // 各部位分開計
    FBodyInjuryTracker E;
    E.AddDamage(BodyPartId::ArmL, 0.3f, 0.5f);
    TestEqual(TEXT("另一部位不受影響"), E.GetRatio(BodyPartId::ArmR), 0.f);
    return true;
}

// ── NPC 行為資料表（2026-12-26；docs/plan-npc-framework.md）──
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNPCBehaviorRegistryTest, "SkillCreatorCore.NPC.BehaviorRegistry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FNPCBehaviorRegistryTest::RunTest(const FString&)
{
    const FNPCBehaviorDef& Bard = FNPCBehaviorRegistry::Get(TEXT("WanderingBard"));
    TestEqual(TEXT("詩人 Id"), Bard.SubtypeId, FName(TEXT("WanderingBard")));
    TestTrue(TEXT("詩人被打會反擊"), Bard.OnHurt == ENPCHurtReaction::Fight);
    TestTrue(TEXT("詩人走 1 格 > 0 秒"), Bard.SecPerUnit > 0.f);
    const FNPCBehaviorDef& Unknown = FNPCBehaviorRegistry::Get(TEXT("NoSuchSubtype"));
    TestTrue(TEXT("查不到回預設（中立遊蕩者）"), Unknown.OnHurt == ENPCHurtReaction::Fight && !Unknown.bAggressive);
    TestTrue(TEXT("昏迷者出生昏迷、不反應"), FNPCBehaviorRegistry::Get(TEXT("Unconscious")).bStartsUnconscious
        && FNPCBehaviorRegistry::Get(TEXT("Unconscious")).OnHurt == ENPCHurtReaction::None);
    TestTrue(TEXT("商人有物品格"), FNPCBehaviorRegistry::Get(TEXT("CartMerchant")).GoodsSlots > 0);
    TestTrue(TEXT("詩人出生帶食物"), Bard.StartItems.Num() > 0);
    // 抽取規則引用的物品池都存在、非空，權重為正
    for (const FNPCBehaviorDef& D : FNPCBehaviorRegistry::All())
        for (const FNPCLoadoutPick& Pk : D.ItemPicks)
        {
            const TArray<FNPCItemPoolEntry>& Pool = FNPCItemPoolRegistry::Get(Pk.PoolId);
            TestTrue(*FString::Printf(TEXT("%s 的物品池 %s 存在"), *D.SubtypeId.ToString(), *Pk.PoolId.ToString()), Pool.Num() > 0);
            for (const FNPCItemPoolEntry& E : Pool) TestTrue(TEXT("池內物品有效、權重>0"), E.Item != EItemId::None && E.Weight > 0.f && E.Count > 0);
        }
    TestTrue(TEXT("攻擊力與出手間隔 > 0"), Bard.AttackPower > 0.f && Bard.AttackIntervalSec > 0.f);
    TestTrue(TEXT("進食／喝水門檻在 0～100"), Bard.EatBelow > 0.f && Bard.EatBelow <= 100.f && Bard.DrinkBelow > 0.f && Bard.DrinkBelow <= 100.f);
    TArray<FName> Seen;
    for (const FNPCBehaviorDef& D : FNPCBehaviorRegistry::All())
    {
        TestFalse(*FString::Printf(TEXT("Id 不重複：%s"), *D.SubtypeId.ToString()), Seen.Contains(D.SubtypeId));
        Seen.Add(D.SubtypeId);
        TestTrue(TEXT("半徑 >= 0、血量 > 0"), D.WanderRadiusUnits >= 0.f && D.MaxHp > 0.f);
    }
    return true;
}

// 2026-12-27：橡木原木（砍樹掉落）→ 木材 4 個，徒手；木頭方塊顯示「木板」；木炭也吃橡木原木
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRecipeLogToPlankTest, "SkillCreatorCore.Recipe.LogToPlank",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FRecipeLogToPlankTest::RunTest(const FString&)
{
    const FRecipeEntry* FromLog = nullptr; const FRecipeEntry* FromBlock = nullptr; const FRecipeEntry* CharLog = nullptr;
    for (const FRecipeEntry& R : FRecipeRegistry::GetAll())
    {
        if (R.Output == EItemId::MaterialPlank && R.Inputs.Num() == 1)
        {
            if (R.Inputs[0].ItemId == EItemId::OakLog) FromLog = &R;
            if (R.Inputs[0].ItemId == EItemId::BlockWood) FromBlock = &R;
        }
        if (R.Output == EItemId::MaterialCharcoal && R.Inputs.Num() == 1 && R.Inputs[0].ItemId == EItemId::OakLog) CharLog = &R;
    }
    TestTrue(TEXT("橡木原木 1 → 木材 4，徒手"), FromLog && FromLog->OutputCount == 4 && FromLog->Stations == 0);
    TestTrue(TEXT("木板方塊 1 → 木材 4 仍在"), FromBlock && FromBlock->OutputCount == 4);
    TestTrue(TEXT("橡木原木可燒木炭（熔爐）"), CharLog && CharLog->Stations == RecipeStation::Furnace);
    TestEqual(TEXT("木頭方塊顯示木板"), FItemRegistry::Get(EItemId::BlockWood).DisplayName.ToString(), FString(TEXT("木板")));
    TestEqual(TEXT("橡木原木名稱不變"), FItemRegistry::Get(EItemId::OakLog).DisplayName.ToString(), FString(TEXT("橡木原木")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRecipeG7UsesTest, "SkillCreatorCore.Recipe.G7Uses",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FRecipeG7UsesTest::RunTest(const FString&)
{
    auto Has = [](EItemId Out, EItemId In, int32 InCount, uint8 Stations) {
        for (const FRecipeEntry& R : FRecipeRegistry::GetAll())
            if (R.Output == Out && R.Stations == Stations)
                for (const FRecipeInput& I : R.Inputs) if (I.ItemId == In && I.Count == InCount) return true;
        return false;
    };
    TestTrue(TEXT("3 雜草 → 草繩（徒手）"), Has(EItemId::MaterialGrassRope, EItemId::Weed, 3, 0));
    TestTrue(TEXT("3 蛛絲 → 繩索（徒手）"), Has(EItemId::MaterialRope, EItemId::MaterialSpiderSilk, 3, 0));
    TestTrue(TEXT("玻璃 → 玻璃瓶（熔爐）"), Has(EItemId::MaterialBottle, EItemId::MaterialGlass, 1, RecipeStation::Furnace));
    TestTrue(TEXT("硫磺＋木炭 → 火藥（工作臺）"), Has(EItemId::MaterialGunpowder, EItemId::OreSulfur, 2, RecipeStation::Workbench));
    TestTrue(TEXT("火藥＋繩索 → 炸藥"), Has(EItemId::ConsumableBomb, EItemId::MaterialRope, 1, RecipeStation::Workbench));
    TestTrue(TEXT("火藥＋草繩 → 炸藥"), Has(EItemId::ConsumableBomb, EItemId::MaterialGrassRope, 2, RecipeStation::Workbench));
    TestTrue(TEXT("水晶＋玻璃 → 魔晶燈"), Has(EItemId::BlockCrystalLamp, EItemId::MaterialCrystal, 1, RecipeStation::Workbench));
    TestTrue(TEXT("炸藥是消耗品"), FItemRegistry::Get(EItemId::ConsumableBomb).bIsConsumable);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDropTableTest, "SkillCreatorCore.Drops.Table",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FDropTableTest::RunTest(const FString&)
{
    for (int32 I = 0; I < 4; ++I)
        TestNotNull(*FString::Printf(TEXT("敵人型態 %d 有掉落表"), I), FDropTableRegistry::Find(FDropTableRegistry::EnemyTableId(I)));
    for (const TCHAR* Id : { TEXT("chest_village"), TEXT("chest_citystate"), TEXT("chest_liberation") })
        TestNotNull(*FString::Printf(TEXT("寶箱表 %s"), Id), FDropTableRegistry::Find(Id));
    TestEqual(TEXT("查不到表回空"), FDropTableRegistry::Roll(TEXT("no_such_table"), *MakeUnique<FRandomStream>(1)).Num(), 0);

    // 條目必填：物品有效、數量範圍合理、機率 0～1
    for (const FDropTableDef& T : FDropTableRegistry::All())
        for (const FDropEntry& E : T.Entries)
        {
            TestTrue(*FString::Printf(TEXT("%s：物品有效"), *T.Id.ToString()), E.Item != EItemId::None && E.Item != EItemId::COUNT);
            TestTrue(*FString::Printf(TEXT("%s：數量範圍"), *T.Id.ToString()), E.MinCount >= 1 && E.MaxCount >= E.MinCount);
            TestTrue(*FString::Printf(TEXT("%s：機率"), *T.Id.ToString()), E.Chance > 0.f && E.Chance <= 1.f);
        }

    // 機率 1 的條目一定掉、數量落在範圍內；機率 0.05 的大量抽樣約 5%
    FRandomStream Rng(12345);
    for (int32 I = 0; I < 50; ++I)
    {
        bool bIron = false;
        for (const FRolledDrop& R : FDropTableRegistry::Roll(TEXT("chest_citystate"), Rng))
            if (R.Item == EItemId::IngotIron) { bIron = true; TestTrue(TEXT("鐵錠 1～4"), R.Count >= 1 && R.Count <= 4); }
        TestTrue(TEXT("城邦寶箱必掉鐵錠"), bIron);
    }
    int32 Hits = 0; const int32 N = 4000;
    for (int32 I = 0; I < N; ++I)
        for (const FRolledDrop& R : FDropTableRegistry::Roll(TEXT("enemy_heavy"), Rng))
            if (R.Item == EItemId::CoinMana1) ++Hits;
    TestTrue(TEXT("重裝魔晶約 5%"), FMath::Abs(Hits / static_cast<float>(N) - 0.05f) < 0.02f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLeatherChainTest, "SkillCreatorCore.Recipe.LeatherChain",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FLeatherChainTest::RunTest(const FString&)
{
    auto Need = [](EItemId Out, EItemId In, int32 N) {
        for (const FRecipeEntry& R : FRecipeRegistry::GetAll())
            if (R.Output == Out) for (const FRecipeInput& I : R.Inputs) if (I.ItemId == In && I.Count == N) return true;
        return false;
    };
    TestTrue(TEXT("2 獸皮 → 皮革"), Need(EItemId::MaterialLeather, EItemId::MaterialHide, 2));
    TestTrue(TEXT("皮頭盔 5 皮革"), Need(EItemId::EquipLeatherHelmet, EItemId::MaterialLeather, 5));
    TestTrue(TEXT("皮鎧甲 8 皮革"), Need(EItemId::EquipLeatherArmor,  EItemId::MaterialLeather, 8));
    TestTrue(TEXT("皮褲 7 皮革"),   Need(EItemId::EquipLeatherPants,  EItemId::MaterialLeather, 7));
    TestTrue(TEXT("皮靴 4 皮革"),   Need(EItemId::EquipLeatherBoots,  EItemId::MaterialLeather, 4));
    // 獸皮來源：每種戰鬥型態都可能掉；牛、馬直接掉皮革
    FRandomStream Rng(777);
    auto Drops = [&](const TCHAR* Table, EItemId Item) { for (int32 I = 0; I < 400; ++I) for (const FRolledDrop& R : FDropTableRegistry::Roll(Table, Rng)) if (R.Item == Item) return true; return false; };
    for (const TCHAR* T : { TEXT("enemy_melee"), TEXT("enemy_ranged"), TEXT("enemy_patrol"), TEXT("enemy_heavy") })
        TestTrue(*FString::Printf(TEXT("%s 會掉獸皮"), T), Drops(T, EItemId::MaterialHide));
    TestTrue(TEXT("野牛掉皮革"), Drops(TEXT("beast_wild_ox"), EItemId::MaterialLeather));
    TestTrue(TEXT("野馬掉皮革"), Drops(TEXT("beast_wild_horse"), EItemId::MaterialLeather));
    TestFalse(TEXT("野牛不掉獸皮"), Drops(TEXT("beast_wild_ox"), EItemId::MaterialHide));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
