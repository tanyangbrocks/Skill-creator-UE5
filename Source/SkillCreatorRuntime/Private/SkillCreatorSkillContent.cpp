#include "SkillCreatorSkillContent.h"
#include "DiagLog.h"
#include "ManaTypeRegistry.h"

void SkillCreatorSkillContent::RegisterManaTypes()
{
    FManaTypeRegistry& Reg = FManaTypeRegistry::Get();
    // 已註冊過則略過（避免重複呼叫，例如 Editor 模組熱重載）
    if (Reg.GetAll().Num() > 0) { SC_EXIT(RuntimeExit, "SkillCreatorSkillContent::RegisterManaTypes", "Reg_GetAll_Num_0"); return; }

    // ── 修煉六道（MP 類型顯示的是各道使用的能量：武道＝真氣、仙道＝靈力、法道＝精神力、意道＝意念、魂道＝魂力；詭道沒有固定能量，維持原名；key 不變，2026-12-28）──────────────────────────────────────────────
    Reg.Register({ 1,  FName("wu_dao"),     FText::FromString(TEXT("真氣")),   EManaRootGroup::Cultivation, false, 1  });
    Reg.Register({ 2,  FName("xian_dao"),   FText::FromString(TEXT("靈力")),   EManaRootGroup::Cultivation, false, 2  });
    Reg.Register({ 3,  FName("fa_dao"),     FText::FromString(TEXT("精神力")),   EManaRootGroup::Cultivation, false, 3  });
    Reg.Register({ 4,  FName("yi_dao"),     FText::FromString(TEXT("意念")),   EManaRootGroup::Cultivation, false, 4  });
    Reg.Register({ 5,  FName("hun_dao"),    FText::FromString(TEXT("魂力")),   EManaRootGroup::Cultivation, false, 5  });
    Reg.Register({ 6,  FName("gui_dao"),    FText::FromString(TEXT("詭道")),   EManaRootGroup::Cultivation, false, 6  });
    // ── 支配六法 ──────────────────────────────────────────────
    Reg.Register({ 7,  FName("mo_fa"),      FText::FromString(TEXT("魔法")),   EManaRootGroup::Domination,  false, 7  });
    Reg.Register({ 8,  FName("yao_li"),     FText::FromString(TEXT("妖力")),   EManaRootGroup::Domination,  false, 8  });
    Reg.Register({ 9,  FName("ao_shu"),     FText::FromString(TEXT("奧術")),   EManaRootGroup::Domination,  false, 9  });
    Reg.Register({ 10, FName("shen_sheng"), FText::FromString(TEXT("神聖力")), EManaRootGroup::Domination,  false, 10 });
    Reg.Register({ 11, FName("yuan_neng"),  FText::FromString(TEXT("源能")),   EManaRootGroup::Domination,  false, 11 });
    Reg.Register({ 12, FName("xing_neng"),  FText::FromString(TEXT("星能")),   EManaRootGroup::Domination,  false, 12 });
    // ── 世界六意 ──────────────────────────────────────────────
    Reg.Register({ 13, FName("ji_neng"),    FText::FromString(TEXT("技能")),   EManaRootGroup::World,       false, 13 });
    Reg.Register({ 14, FName("zhi_ye"),     FText::FromString(TEXT("職業")),   EManaRootGroup::World,       false, 14 });
    Reg.Register({ 15, FName("chao_neng"),  FText::FromString(TEXT("超能")),   EManaRootGroup::World,       false, 15 });
    Reg.Register({ 16, FName("shen_li"),    FText::FromString(TEXT("神力")),   EManaRootGroup::World,       false, 16 });
    Reg.Register({ 17, FName("gai_nian"),   FText::FromString(TEXT("概念")),   EManaRootGroup::World,       false, 17 });
    Reg.Register({ 18, FName("xun_neng"),   FText::FromString(TEXT("尋能")),   EManaRootGroup::World,       false, 18 });
}
