#include "SkEdEngineCatalog.h"

#include "SkEdStrings.h"

#include "Engraving.h"
#include "EngraveParams.h"
#include "ManaTypeRegistry.h"
#include "NodeContent.h"
#include "SpellArray.h"
#include "TotemLibrary.h"

namespace SkEd
{
	namespace
	{
		struct FFlowPair
		{
			const char* EditorId;
			const char* EngineId;
		};
		const FFlowPair GFlowPairs[] = {
			{ "flow_setvar", "set_var" },
			{ "flow_setprop", "set_entity_prop" },
			{ "flow_wait", "wait" },
			{ "flow_broadcast", "broadcast" },
			{ "flow_anchor", "anchor" },
			{ "flow_rewind", "rollback" },
			{ "flow_end", "terminate" },
			{ "flow_call", "call_define" },
			{ "flow_cast", "cast_spell" },
		};

		// 編輯器清單上顯示的合併動作名稱（引擎的刻印只有各選項的名稱）
		const char* MergedActionName(const std::string& Id)
		{
			if (Id == "act_summon") return "召喚";
			if (Id == "act_area") return "範圍衝擊";
			if (Id == "act_projectile") return "投射物";
			if (Id == "act_technique") return "戰技發動";
			return "";
		}
		const char* MergedModName(const std::string& Id)
		{
			if (Id == "attach_status") return "附加狀態";
			if (Id == "attach_element") return "附加元素";
			if (Id == "attach_law") return "附加法則";
			if (Id == "white_chain") return "連續傷害";
			if (Id == "white_chain_power") return "連續傷害強度";
			if (Id == "red_dot") return "持續傷害";
			if (Id == "red_dot_rate") return "持續傷害頻率";
			if (Id == "attach_status_time") return "附加狀態持續時間";
			if (Id == "blue_declare_window") return "宣告窗口";
			if (Id == "blue_toggle") return "開關切換";
			if (Id == "blue_multi") return "多段發動";
			if (Id == "yellow_chant") return "詠唱";
			if (Id == "red_skill") return "技能（奪取／複製）";
			if (Id == "yellow_negative_cost") return "負面代價";
			if (Id == "white_ignore_def") return "無視防禦";
			if (Id == "white_ignore_res") return "無視抗性";
			return "";
		}

		const TArray<FName>* MergedActionOptions(const std::string& Id)
		{
			if (Id == "act_summon") return &FNodeContentLowering::SummonOptions();
			if (Id == "act_area") return &FNodeContentLowering::AreaOptions();
			if (Id == "act_projectile") return &FNodeContentLowering::ProjectileOptions();
			if (Id == "act_technique") return &FNodeContentLowering::TechniqueOptions();
			return nullptr;
		}
		const TArray<FName>* MergedModOptions(const std::string& Id)
		{
			if (Id == "attach_status") return &FNodeContentLowering::StatusOptions();
			if (Id == "attach_element") return &FNodeContentLowering::ElementOptions();
			if (Id == "attach_law") return &FNodeContentLowering::LawOptions();
			if (Id == "white_chain") return &FNodeContentLowering::DotIntervalOptions();
			if (Id == "white_chain_power") return &FNodeContentLowering::ChainPowerOptions();
			if (Id == "red_dot") return &FNodeContentLowering::RedDotDurationOptions();
			if (Id == "red_dot_rate") return &FNodeContentLowering::RedDotRateOptions();
			if (Id == "attach_status_time") return &FNodeContentLowering::StatusTimeOptions();
			if (Id == "blue_declare_window") return &FNodeContentLowering::DeclareWindowOptions();
			if (Id == "blue_toggle") return &FNodeContentLowering::ToggleOptions();
			if (Id == "blue_multi") return &FNodeContentLowering::StageWindowOptions();
			if (Id == "yellow_chant") return &FTotemLibrary::ChantModeOptions();
			if (Id == "red_skill") return &FNodeContentLowering::SkillTransferOptions();
			if (Id == "yellow_negative_cost") return &FNodeContentLowering::NegativeCostOptions();
			if (Id == "white_ignore_def") return &FNodeContentLowering::IgnoreDefOptions();
			if (Id == "white_ignore_res") return &FNodeContentLowering::IgnoreResOptions();
			return nullptr;
		}

		// 動作刻印所屬的「技能因子」解鎖等級：動作刻印本身的等級與預設圖騰的等級取大
		int32 ActionLevel(FName LegacyId)
		{
			int32 Level = 1;
			if (const FEngraveData* Engrave = FTotemLibrary::FindEngraving(LegacyId))
			{
				Level = FMath::Max(Level, Engrave->RequiredPlayerLevel);
			}
			for (const TPair<FName, FName>& Pair : FTotemLibrary::DefaultActionEngraveId())
			{
				if (Pair.Value == LegacyId)
				{
					if (const FTotemData* Totem = FTotemLibrary::FindTotem(Pair.Key))
					{
						Level = FMath::Max(Level, Totem->RequiredPlayerLevel);
					}
					break;
				}
			}
			return Level;
		}
	}

	std::string FSkEdEngineCatalog::FlowToEngineId(const std::string& EditorId)
	{
		for (const FFlowPair& Pair : GFlowPairs)
		{
			if (EditorId == Pair.EditorId)
			{
				return Pair.EngineId;
			}
		}
		return std::string();
	}

	std::string FSkEdEngineCatalog::EngineToFlowId(const std::string& EngineId)
	{
		for (const FFlowPair& Pair : GFlowPairs)
		{
			if (EngineId == Pair.EngineId)
			{
				return Pair.EditorId;
			}
		}
		return std::string();
	}

	bool FSkEdEngineCatalog::IsMergedAction(const std::string& Id) { return MergedActionOptions(Id) != nullptr; }
	bool FSkEdEngineCatalog::IsMergedMod(const std::string& Id) { return MergedModOptions(Id) != nullptr; }

	const CatalogAction* FSkEdEngineCatalog::FindAction(const std::string& Id) const
	{
		auto Cached = ActionCache.find(Id);
		if (Cached != ActionCache.end())
		{
			return &Cached->second;
		}
		if (ActionMissing.count(Id))
		{
			return nullptr;
		}
		CatalogAction Result;
		bool bFound = false;
		if (Id == "flow_loopctl")
		{
			// 跳出／繼續：編輯器是一張卡片兩個選項，引擎是兩個刻印（loop_break／loop_continue）
			const FEngraveDef* Break = FEngraveRegistry::Find(FName(TEXT("loop_break")));
			const FEngraveDef* Continue = FEngraveRegistry::Find(FName(TEXT("loop_continue")));
			if (Break && Continue)
			{
				Result.Name = "跳出／繼續";
				Result.bFlow = true;
				CatalogOption BreakOpt; BreakOpt.Value = "break"; BreakOpt.Name = ToStd(Break->DisplayName);
				CatalogOption ContinueOpt; ContinueOpt.Value = "continue"; ContinueOpt.Name = ToStd(Continue->DisplayName);
				Result.Options.push_back(BreakOpt);
				Result.Options.push_back(ContinueOpt);
				bFound = true;
			}
		}
		else if (Id.rfind("flow_", 0) == 0)
		{
			const FEngraveDef* Def = FEngraveRegistry::Find(ToFName(FlowToEngineId(Id)));
			if (Def)
			{
				Result.Name = ToStd(Def->DisplayName);
				Result.bFlow = true;
				bFound = true;
			}
		}
		else if (const TArray<FName>* Options = MergedActionOptions(Id))
		{
			Result.Name = MergedActionName(Id);
			for (const FName& Option : *Options)
			{
				FActionEntry Entry;
				Entry.MergedId = ToFName(Id);
				Entry.Option = Option;
				FName LegacyId;
				FString Error;
				if (!FNodeContentLowering::ResolveAction(Entry, LegacyId, Error))
				{
					continue;
				}
				CatalogOption Opt;
				Opt.Value = ToStd(Option);
				const FEngraveData* Engrave = FTotemLibrary::FindEngraving(LegacyId);
				Opt.Name = Engrave ? ToStd(Engrave->DisplayName) : Opt.Value;
				Opt.Ap = FNodeContentLowering::ActionPoints(Entry);
				Opt.Level = ActionLevel(LegacyId);
				Result.Options.push_back(Opt);
			}
			bFound = !Result.Options.empty();
		}
		else
		{
			const FEngraveData* Engrave = FTotemLibrary::FindEngraving(ToFName(Id));
			if (Engrave && Engrave->Category == EEngraveCategory::Action)
			{
				FActionEntry Entry;
				Entry.LegacyActionId = Engrave->EngraveId;
				Result.Name = ToStd(Engrave->DisplayName);
				Result.Ap = FNodeContentLowering::ActionPoints(Entry);
				Result.Level = ActionLevel(Engrave->EngraveId);
				bFound = true;
			}
		}
		if (!bFound)
		{
			ActionMissing[Id] = true;
			return nullptr;
		}
		return &(ActionCache[Id] = Result);
	}

	const CatalogMod* FSkEdEngineCatalog::FindMod(const std::string& Id) const
	{
		auto Cached = ModCache.find(Id);
		if (Cached != ModCache.end())
		{
			return &Cached->second;
		}
		if (ModMissing.count(Id))
		{
			return nullptr;
		}
		CatalogMod Result;
		bool bFound = false;
		if (const TArray<FName>* Options = MergedModOptions(Id))
		{
			Result.Name = MergedModName(Id);
			for (const FName& Option : *Options)
			{
				FModifierEntry Entry;
				Entry.Id = ToFName(Id);
				Entry.Option = Option;
				FName LegacyId;
				FString Error;
				if (!FNodeContentLowering::ResolveModifier(Entry, LegacyId, Error))
				{
					continue;
				}
				const FEngraveData* Engrave = FTotemLibrary::FindEngraving(LegacyId);
				if (!Engrave)
				{
					continue;
				}
				CatalogOption Opt;
				Opt.Value = ToStd(Option);
				Opt.Name = ToStd(Engrave->DisplayName);
				Opt.Ap = Engrave->BaseCost;
				Opt.Level = FMath::Max(1, Engrave->RequiredPlayerLevel);
				Result.bRestriction = Result.bRestriction || Engrave->bIsRestriction;
				Result.Options.push_back(Opt);
			}
			bFound = !Result.Options.empty();
		}
		else
		{
			const FEngraveData* Engrave = FTotemLibrary::FindEngraving(ToFName(Id));
			FModifierEntry Entry;
			Entry.Id = ToFName(Id);
			FName LegacyId;
			FString Error;
			if (Engrave && (Engrave->Category == EEngraveCategory::Modifier || Engrave->Category == EEngraveCategory::Remodel) && FNodeContentLowering::ResolveModifier(Entry, LegacyId, Error))
			{
				Result.Name = ToStd(Engrave->DisplayName);
				Result.Ap = Engrave->BaseCost;
				Result.bRestriction = Engrave->bIsRestriction;
				if (const FEngraveParamSet* PS = FEngraveParams::Find(Engrave->EngraveId))   // 多參數刻印：把參數宣告轉成面板用的目錄
				{
					for (const FEngraveParamDef& D : PS->Defs)
					{
						CatalogParam P;
						P.Key = ToStd(D.Key); P.Label = ToStd(D.Label);
						P.Kind = D.Kind == EEngraveParamKind::Menu ? 0 : D.Kind == EEngraveParamKind::Number ? 1 : D.Kind == EEngraveParamKind::Text ? 2 : 3;
						for (const FEngraveParamOption& O : D.Options)
						{
							CatalogOption CO; CO.Value = ToStd(O.Id); CO.Name = ToStd(O.Label); CO.Ap = O.ExtraCost;
							P.Options.push_back(CO);
						}
						P.DefaultOption = D.DefaultOption.IsNone() ? std::string() : ToStd(D.DefaultOption);
						P.Min = D.Min; P.Max = D.Max; P.Default = D.Default; P.bIsPoints = D.bIsPoints;
						P.ShowWhenKey = D.ShowWhenKey.IsNone() ? std::string() : ToStd(D.ShowWhenKey);
						P.ShowWhenValue = D.ShowWhenValue.IsNone() ? std::string() : ToStd(D.ShowWhenValue);
						Result.Params.push_back(P);
					}
				}
				bFound = true;
			}
		}
		if (!bFound)
		{
			ModMissing[Id] = true;
			return nullptr;
		}
		return &(ModCache[Id] = Result);
	}

	std::string FSkEdEngineCatalog::ManaName(const std::string& Key) const
	{
		if (const FManaType* Type = FManaTypeRegistry::Get().Find(ToFName(Key)))
		{
			return ToStd(Type->DisplayName);
		}
		return Key;
	}

	std::vector<std::string> FSkEdEngineCatalog::ManaIds() const
	{
		std::vector<std::string> Ids;
		for (const FManaType* Type : FManaTypeRegistry::Get().GetSortedForHud())
		{
			if (Type)
			{
				Ids.push_back(ToStd(Type->Key));
			}
		}
		return Ids;
	}

	std::vector<std::string> FSkEdEngineCatalog::ActionIds() const
	{
		static const char* const Ordered[] = {
			"act_summon", "act_area", "act_projectile", "act_technique", "act_technique_shield", "act_passive_continuous",
			"act_morph_speed", "act_morph_flight", "act_morph_invisible", "act_morph_strengthen", "act_morph_possession",
			"act_dash", "act_teleport", "act_dodge", "act_portal", "act_domain_barrier", "act_domain_terrain", "act_domain_weather",
			"flow_setvar", "flow_setprop", "flow_wait", "flow_broadcast", "flow_anchor", "flow_rewind", "flow_end" };
		std::vector<std::string> Ids;
		for (const char* Id : Ordered)
		{
			if (FindAction(Id))
			{
				Ids.push_back(Id);
			}
		}
		return Ids;
	}

	std::vector<std::string> FSkEdEngineCatalog::ModIds() const
	{
		// 被合併刻印取代的舊刻印不單獨列出
		TSet<FName> Hidden;
		for (const char* MergedId : { "attach_status", "attach_element", "attach_law", "white_chain", "white_chain_power", "red_dot", "red_dot_rate", "blue_multi", "yellow_chant", "red_skill", "yellow_negative_cost", "white_ignore_def", "white_ignore_res", "attach_status_time", "blue_declare_window", "blue_toggle" })
		{
			if (const TArray<FName>* Options = MergedModOptions(MergedId))
			{
				for (const FName& Option : *Options)
				{
					FModifierEntry Entry;
					Entry.Id = ToFName(MergedId);
					Entry.Option = Option;
					FName LegacyId;
					FString Error;
					if (FNodeContentLowering::ResolveModifier(Entry, LegacyId, Error))
					{
						Hidden.Add(LegacyId);
					}
				}
			}
		}
		std::vector<std::string> Ids;
		for (const FEngraveData& Engrave : FTotemLibrary::AllEngravings())
		{
			if (Engrave.Category != EEngraveCategory::Modifier || Hidden.Contains(Engrave.EngraveId))
			{
				continue;
			}
			if (FindMod(ToStd(Engrave.EngraveId)))
			{
				Ids.push_back(ToStd(Engrave.EngraveId));
			}
		}
		for (const char* MergedId : { "attach_status", "attach_element", "attach_law", "white_chain", "white_chain_power", "red_dot", "red_dot_rate", "yellow_chant", "red_skill", "yellow_negative_cost", "white_ignore_def", "white_ignore_res", "attach_status_time" })
		{
			if (FindMod(MergedId))
			{
				Ids.push_back(MergedId);
			}
		}
		return Ids;
	}

	std::vector<std::string> FSkEdEngineCatalog::RemodelIds() const
	{
		// 改造類刻印：合併選單刻印（多段發動、宣告窗口、開關切換）取代展開的各選項列，其餘（可儲存式、不可打斷、快速取消）單獨列出
		static const char* const RemodelMerged[] = { "blue_multi", "blue_declare_window", "blue_toggle" };
		TSet<FName> Hidden;
		for (const char* MergedId : RemodelMerged)
		{
			if (const TArray<FName>* Options = MergedModOptions(MergedId))
			{
				for (const FName& Option : *Options)
				{
					FModifierEntry Entry;
					Entry.Id = ToFName(MergedId);
					Entry.Option = Option;
					FName LegacyId;
					FString Error;
					if (FNodeContentLowering::ResolveModifier(Entry, LegacyId, Error)) Hidden.Add(LegacyId);
				}
			}
		}
		std::vector<std::string> Ids;
		for (const FEngraveData& Engrave : FTotemLibrary::AllEngravings())
		{
			if (Engrave.Category != EEngraveCategory::Remodel || Hidden.Contains(Engrave.EngraveId)) continue;
			if (FindMod(ToStd(Engrave.EngraveId))) Ids.push_back(ToStd(Engrave.EngraveId));
		}
		for (const char* MergedId : RemodelMerged)
			if (FindMod(MergedId)) Ids.push_back(MergedId);
		return Ids;
	}
}
