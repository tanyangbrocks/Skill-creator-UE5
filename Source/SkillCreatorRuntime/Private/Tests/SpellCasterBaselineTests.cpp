#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "SpellArray.h"
#include "AbilityPointCalculator.h"
#include "../SpellHost/SpellHost.h"
#include "ICombatant.h"
#include "FactionRelation.h"

// 施法器解耦 步驟 0（docs/plan-spellcaster-decouple.md）：把 USpellCaster 目前「不碰世界也能驗」的行為鎖住，
// 之後改認介面（步驟 2）、敵人查詢改標籤（步驟 3）時，這些必須維持不變。
// 需要世界的部分（投射物、接觸、VM）由 SpellBaseline 指令與 docs/給電腦端-施法解耦驗證清單.md 負責。

namespace
{
    FSpellSlot MakeSlot(const TCHAR* Totem, const TCHAR* Mana, ETotemType Type = ETotemType::Projectile)
    {
        FSpellSlot S; S.TotemId = Totem; S.ManaTypeKey = Mana; S.TotemType = Type; return S;
    }
}

// TryCast 的法力分配：依 ManaTypeKey 按非空、非被動、已綁插槽數比例分攤（USpellCaster::TryCast 的 CostByType）
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpellCasterBaseline_ManaSplit, "SkillCreatorRuntime.SpellCaster.Baseline.ManaSplit",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSpellCasterBaseline_ManaSplit::RunTest(const FString&)
{
    FSpellArray S; S.Name = TEXT("t"); S.BaseMpCost = 10.f;
    S.Slots.Add(MakeSlot(TEXT("projectile_energy"), TEXT("mo_fa")));
    S.Slots.Add(MakeSlot(TEXT("technique_punch"),   TEXT("wu_dao"), ETotemType::Technique));
    TestEqual(TEXT("總成本＝BaseMpCost（無啟動方式乘數）"), FAbilityPointCalculator::CalculateMpCost(S), 10.f);
    TMap<FName, float> Cost = FAbilityPointCalculator::CalculateSlotCostByType(S);
    TestEqual(TEXT("兩種 MP 類型"), Cost.Num(), 2);
    TestEqual(TEXT("魔法分攤一半"), Cost.FindRef(TEXT("mo_fa")), 5.f);
    TestEqual(TEXT("武道分攤一半"), Cost.FindRef(TEXT("wu_dao")), 5.f);

    // 同類型兩個插槽＋另一類型一個：2/3、1/3
    FSpellArray T = S; T.Slots.Add(MakeSlot(TEXT("projectile_physical"), TEXT("mo_fa")));
    T.BaseMpCost = 9.f;
    Cost = FAbilityPointCalculator::CalculateSlotCostByType(T);
    TestEqual(TEXT("魔法 6"), Cost.FindRef(TEXT("mo_fa")), 6.f);
    TestEqual(TEXT("武道 3"), Cost.FindRef(TEXT("wu_dao")), 3.f);

    // 被動插槽與空插槽不參與分攤；沒有任何已綁插槽 → 空表（TryCast 此時回退用 ActiveManaSlots[0]）
    FSpellArray U; U.Name = TEXT("u"); U.BaseMpCost = 8.f;
    U.Slots.Add(MakeSlot(TEXT("passive_continuous"), TEXT("mo_fa"), ETotemType::Passive));
    U.Slots.Add(FSpellSlot());
    U.Slots.Add(MakeSlot(TEXT("projectile_energy"), TEXT("")));
    TestTrue(TEXT("被動、空、未綁 → 空表"), FAbilityPointCalculator::CalculateSlotCostByType(U).IsEmpty());
    return true;
}

// 等級上限（TryCast 開頭的 ExceedsLevelCap）：能力點總消耗 > TierApCap(等級) 就拒放
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpellCasterBaseline_LevelCap, "SkillCreatorRuntime.SpellCaster.Baseline.LevelCap",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSpellCasterBaseline_LevelCap::RunTest(const FString&)
{
    TestEqual(TEXT("等級 1"),   FAbilityPointCalculator::TierApCap(1),   50);
    TestEqual(TEXT("等級 9"),   FAbilityPointCalculator::TierApCap(9),   50);
    TestEqual(TEXT("等級 10"),  FAbilityPointCalculator::TierApCap(10),  120);
    TestEqual(TEXT("等級 20"),  FAbilityPointCalculator::TierApCap(20),  200);
    TestEqual(TEXT("等級 35"),  FAbilityPointCalculator::TierApCap(35),  350);
    TestEqual(TEXT("等級 99"),  FAbilityPointCalculator::TierApCap(99),  900);
    TestEqual(TEXT("等級 100"), FAbilityPointCalculator::TierApCap(100), 1500);

    FSpellArray S; S.Name = TEXT("cap");
    FSpellSlot Slot = MakeSlot(TEXT("projectile_energy"), TEXT("mo_fa")); Slot.AbilityPointCost = 50;
    S.Slots.Add(Slot);
    TestFalse(TEXT("恰好 50 點、等級 1：不超過"), FAbilityPointCalculator::ExceedsLevelCap(S, 1));
    S.Slots[0].AbilityPointCost = 51;
    TestTrue(TEXT("51 點、等級 1：超過"), FAbilityPointCalculator::ExceedsLevelCap(S, 1));
    TestFalse(TEXT("51 點、等級 10：不超過"), FAbilityPointCalculator::ExceedsLevelCap(S, 10));
    return true;
}

// 轉接層座標轉換：核心的 FVector（tile）↔ 遊戲格座標，轉回以 (int32) 截斷（與拆分前 ExecutionLoop 一致）
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpellCasterBaseline_GridConv, "SkillCreatorRuntime.SpellCaster.Baseline.GridConv",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSpellCasterBaseline_GridConv::RunTest(const FString&)
{
    const FGridPos G(3, -4, 7);
    const FVector V = SpellHost::GridToVec(G);
    TestEqual(TEXT("X"), V.X, 3.0); TestEqual(TEXT("Y"), V.Y, -4.0); TestEqual(TEXT("Z"), V.Z, 7.0);
    const FGridPos B = SpellHost::VecToGrid(FVector(2.9, -1.9, 0.99));
    TestEqual(TEXT("正數截斷"), B.X, 2);
    TestEqual(TEXT("負數往 0 截斷"), B.Y, -1);
    TestEqual(TEXT("小數截斷"), B.Z, 0);
    return true;
}


// ── 步驟 3：敵對判定的預設規則（ICombatant::IsHostileTo）與勢力關係表 ──
namespace
{
    struct FFakeCombatant : ICombatant
    {
        ECreatureKind Kind; bool bHostile; FName Faction; FCharacterStats Stats;
        FFakeCombatant(ECreatureKind K, bool H, FName F = NAME_None) : Kind(K), bHostile(H), Faction(F) {}
        virtual FGridPos GetPosition() const override { return FGridPos(); }
        virtual float GetHp() const override { return 1.f; }
        virtual float GetMaxHp() const override { return 1.f; }
        virtual bool IsAlive() const override { return true; }
        virtual FCharacterStats& GetStats() override { return Stats; }
        virtual const FCharacterStats& GetStats() const override { return Stats; }
        virtual ECreatureKind GetCreatureKind() const override { return Kind; }
        virtual UElementalAuraComponent* GetAuraComp() const override { return nullptr; }
        virtual AActor* AsActor() override { return nullptr; }
        virtual IElementalTarget* AsElementalTarget() override { return nullptr; }
        virtual bool IsHostile() const override { return bHostile; }
        virtual FName GetFactionId() const override { return Faction; }
        virtual void ApplyFinalDamage(float) override {}
        virtual void TakePhysicalDamage(float, const FCharacterStats*, AActor*, const FAttackerInfo*) override {}
        virtual void TakeEnergyDamage(float, FName, const FCharacterStats*, const FAttackerInfo*) override {}
        virtual void TakeElementalDamage(float, ESkillElementType, bool, const FCharacterStats*, const FAttackerInfo*) override {}
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpellCasterBaseline_Hostility, "SkillCreatorRuntime.SpellCaster.Hostility.DefaultRules",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FSpellCasterBaseline_Hostility::RunTest(const FString&)
{
    FFactionRelationRegistry::Get().Clear();
    FFakeCombatant Player(ECreatureKind::Player, false);
    FFakeCombatant Beast(ECreatureKind::Beast, true);
    FFakeCombatant HostileNpc(ECreatureKind::NPC, true);
    FFakeCombatant NeutralNpc(ECreatureKind::NPC, false);
    TestTrue (TEXT("玩家對敵對野獸敵對"),  Player.IsHostileTo(Beast));
    TestTrue (TEXT("玩家對敵對 NPC 敵對"), Player.IsHostileTo(HostileNpc));
    TestFalse(TEXT("玩家對中立 NPC 不敵對"), Player.IsHostileTo(NeutralNpc));
    TestFalse(TEXT("對自己不敵對"), Player.IsHostileTo(Player));
    TestFalse(TEXT("NPC 之間預設不敵對"), NeutralNpc.IsHostileTo(HostileNpc));
    TestTrue (TEXT("敵對野獸對玩家敵對（對稱）"), Beast.IsHostileTo(Player));

    // 勢力表：明列敵對 → 兩個中立 NPC 互相敵對；明列中立 → 蓋過預設的玩家對敵對者
    FFakeCombatant A(ECreatureKind::NPC, false, TEXT("fa")), B(ECreatureKind::NPC, false, TEXT("fb"));
    FFactionRelationRegistry::Get().SetRelation(TEXT("fa"), TEXT("fb"), EFactionRelation::Hostile);
    TestTrue(TEXT("表列敵對（A→B）"), A.IsHostileTo(B));
    TestTrue(TEXT("表列敵對對稱（B→A）"), B.IsHostileTo(A));
    FFakeCombatant PlayerF(ECreatureKind::Player, false, TEXT("fp")), BeastF(ECreatureKind::Beast, true, TEXT("fq"));
    FFactionRelationRegistry::Get().SetRelation(TEXT("fp"), TEXT("fq"), EFactionRelation::Neutral);
    TestFalse(TEXT("表列中立蓋過預設"), PlayerF.IsHostileTo(BeastF));
    FFactionRelationRegistry::Get().Clear();
    TestTrue(TEXT("清空表後回到預設"), PlayerF.IsHostileTo(BeastF));
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
