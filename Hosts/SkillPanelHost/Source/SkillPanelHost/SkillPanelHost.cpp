// 宿主專案的主模組：讓專案成為合法的 C++ 專案，好讓 UBT 編譯外掛；
// 另外在啟動時註冊「宿主端」的內容（技能系統外掛本身不帶內容，遊戲端各自註冊）。
#include "Modules/ModuleManager.h"
#include "ManaTypeRegistry.h"

namespace
{
	// 與遊戲端 SkillCreatorSkillContent::RegisterManaTypes() 的 18 種基礎 MP 相同，
	// 否則面板的能量圖騰 MP 選單是空的。
	void RegisterHostManaTypes()
	{
		FManaTypeRegistry& Reg = FManaTypeRegistry::Get();
		if (Reg.GetAll().Num() > 0) return;
		struct FRow { int32 Id; const TCHAR* Key; const TCHAR* Name; EManaRootGroup Group; };
		static const FRow Rows[] = {
			{ 1,  TEXT("wu_dao"),     TEXT("真氣"),   EManaRootGroup::Cultivation },
			{ 2,  TEXT("xian_dao"),   TEXT("靈力"),   EManaRootGroup::Cultivation },
			{ 3,  TEXT("fa_dao"),     TEXT("精神力"),   EManaRootGroup::Cultivation },
			{ 4,  TEXT("yi_dao"),     TEXT("意念"),   EManaRootGroup::Cultivation },
			{ 5,  TEXT("hun_dao"),    TEXT("魂力"),   EManaRootGroup::Cultivation },
			{ 6,  TEXT("gui_dao"),    TEXT("詭道"),   EManaRootGroup::Cultivation },
			{ 7,  TEXT("mo_fa"),      TEXT("魔法"),   EManaRootGroup::Domination },
			{ 8,  TEXT("yao_li"),     TEXT("妖力"),   EManaRootGroup::Domination },
			{ 9,  TEXT("ao_shu"),     TEXT("奧術"),   EManaRootGroup::Domination },
			{ 10, TEXT("shen_sheng"), TEXT("神聖力"), EManaRootGroup::Domination },
			{ 11, TEXT("yuan_neng"),  TEXT("源能"),   EManaRootGroup::Domination },
			{ 12, TEXT("xing_neng"),  TEXT("星能"),   EManaRootGroup::Domination },
			{ 13, TEXT("ji_neng"),    TEXT("技能"),   EManaRootGroup::World },
			{ 14, TEXT("zhi_ye"),     TEXT("職業"),   EManaRootGroup::World },
			{ 15, TEXT("chao_neng"),  TEXT("超能"),   EManaRootGroup::World },
			{ 16, TEXT("shen_li"),    TEXT("神力"),   EManaRootGroup::World },
			{ 17, TEXT("gai_nian"),   TEXT("概念"),   EManaRootGroup::World },
			{ 18, TEXT("xun_neng"),   TEXT("尋能"),   EManaRootGroup::World },
		};
		for (const FRow& R : Rows)
		{
			Reg.Register({ R.Id, FName(R.Key), FText::FromString(R.Name), R.Group, false, R.Id });
		}
	}

	class FSkillPanelHostModule : public FDefaultGameModuleImpl
	{
	public:
		virtual void StartupModule() override { RegisterHostManaTypes(); }
	};
}

IMPLEMENT_PRIMARY_GAME_MODULE(FSkillPanelHostModule, SkillPanelHost, "SkillPanelHost");
