#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "NPCSpellTemplates.h"
#include "NPCBehavior.h"
#include "SpellSaveSystem.h"
#include "SpellGroup.h"
#include "SkillCreatorSkillContent.h"
#include "SpellDescriptionGenerator.h"
#include "AbilityPointCalculator.h"
#include "FBlockNode.h"

// NPC 技能組合範本（2026-12-26）：必須是技能面板能組出來、能存讀檔、能被描述的技能

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNPCSpellTemplateTest, "SkillCreatorRuntime.NPC.SpellTemplates",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FNPCSpellTemplateTest::RunTest(const FString&)
{
    SkillCreatorSkillContent::RegisterManaTypes();   // 已註冊會略過
    TestTrue(TEXT("至少一個範本"), FNPCSpellTemplates::All().Num() > 0);
    for (const FNPCSpellTemplate& T : FNPCSpellTemplates::All())
    {
        FString Err;
        const bool bOk = FNPCSpellTemplates::Validate(T.Spell, Err);
        TestTrue(*FString::Printf(TEXT("範本 %s 可由面板組出：%s"), *T.Id.ToString(), *Err), bOk);
        TestTrue(*FString::Printf(TEXT("範本 %s NPC 可執行"), *T.Id.ToString()), FNPCSpellTemplates::IsExecutableByNPC(T.Spell));
        TestFalse(*FString::Printf(TEXT("範本 %s 不超過預設施法等級（%d）的能力點上限"), *T.Id.ToString(), FNPCBehaviorDef().FallbackSpellLevel),
            FAbilityPointCalculator::ExceedsLevelCap(T.Spell, FNPCBehaviorDef().FallbackSpellLevel));
        TestTrue(TEXT("可產生描述（探查用）"), !FSpellDescriptionGenerator::GenerateStructured(T.Spell).IsEmpty());

        // 面板存讀檔往返：放進技能組存成字串再讀回，名稱與插槽因子不變
        FSpellGroup G;
        G.GetActiveLoadout().SetSlot(0, T.Spell);
        const FString Json = FSpellSaveSystem::SaveGroupToString(G);
        FSpellGroup G2;
        if (TestTrue(TEXT("存讀檔讀回成功"), FSpellSaveSystem::LoadGroupFromString(Json, G2)))
        {
            const FSpellArray& R = G2.GetActiveLoadout().GetSlot(0);
            TestEqual(TEXT("名稱相同"), R.Name, T.Spell.Name);
            TestEqual(TEXT("因子相同"), R.Slots.Num() > 0 ? R.Slots[0].TotemId : FName(), T.Spell.Slots[0].TotemId);
            TestEqual(TEXT("元素相同"), R.PrimaryElement(), T.Spell.PrimaryElement());
            TestEqual(TEXT("容器相同"), R.Container, T.Spell.Container);
            TestEqual(TEXT("有無積木相同"), R.Blocks.IsValid() && !R.Blocks->IsEmpty(), T.Spell.Blocks.IsValid() && !T.Spell.Blocks->IsEmpty());
            if (T.Spell.Blocks.IsValid() && R.Blocks.IsValid())
                TestEqual(TEXT("積木數相同"), R.Blocks->Num(), T.Spell.Blocks->Num());
        }
    }
    // 行為資料引用的技能池都存在，池內範本都存在
    for (const FNPCBehaviorDef& D : FNPCBehaviorRegistry::All())
        for (const FNPCLoadoutPick& Pk : D.SpellPicks)
        {
            const TArray<FName>& Pool = FNPCSpellTemplates::Pool(Pk.PoolId);
            TestTrue(*FString::Printf(TEXT("%s 的技能池 %s 存在"), *D.SubtypeId.ToString(), *Pk.PoolId.ToString()), Pool.Num() > 0);
            for (const FName& Id : Pool) TestNotNull(*FString::Printf(TEXT("池內範本 %s 存在"), *Id.ToString()), FNPCSpellTemplates::Find(Id));
        }
    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
