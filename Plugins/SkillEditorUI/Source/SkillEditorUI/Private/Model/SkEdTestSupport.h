// 測試共用的小工具（只給測試檔 include）。純 C++。
#pragma once

#include "SkEdGraph.h"
#include "SkEdLayout.h"
#include "SkEdModelTests.h"

#include <map>
#include <string>
#include <vector>

namespace SkEd
{
	class FTestCatalog : public ISkEdCatalog
	{
	public:
		FTestCatalog()
		{
			CatalogAction Projectile;
			Projectile.Name = "投射物";
			Projectile.Ap = 5;
			Actions["act_projectile"] = Projectile;
			CatalogAction Area;
			Area.Name = "範圍衝擊";
			Area.Options = { { "fan", "扇形衝擊", 6, 1 }, { "around", "周身衝擊", 8, 1 } };
			Actions["act_area"] = Area;
			CatalogAction Summon;
			Summon.Name = "召喚";
			Summon.Options = { { "minion", "精靈", 15, 30 }, { "turret", "砲台", 18, 30 } };
			Actions["act_summon"] = Summon;
			CatalogAction Wait;
			Wait.Name = "等待";
			Wait.bFlow = true;
			Actions["flow_wait"] = Wait;
			CatalogAction SetVar;
			SetVar.Name = "設定變數";
			SetVar.bFlow = true;
			Actions["flow_setvar"] = SetVar;
			CatalogAction SetProp;
			SetProp.Name = "設定實體屬性";
			SetProp.bFlow = true;
			SetProp.Options = { { "hp", "血量", 0, 1 }, { "x", "座標 X", 0, 1 } };
			Actions["flow_setprop"] = SetProp;
			CatalogAction Teleport;
			Teleport.Name = "瞬移";
			Teleport.Ap = 4;
			Actions["act_teleport"] = Teleport;
			CatalogMod Damage;
			Damage.Name = "傷害增幅";
			Damage.Ap = 2;
			Mods["white_dmg"] = Damage;
			CatalogMod Pierce;
			Pierce.Name = "穿透";
			Pierce.Ap = 2;
			Mods["white_pen"] = Pierce;
			CatalogMod Cooldown;
			Cooldown.Name = "冷卻";
			Cooldown.Ap = 3;
			Cooldown.bRestriction = true;
			Mods["yellow_cd"] = Cooldown;
			CatalogMod Element;
			Element.Name = "附加元素";
			Element.Options = { { "火", "火", 4, 1 }, { "水", "水", 4, 1 }, { "雷", "雷", 6, 40 } };
			Mods["attach_element"] = Element;
			// 多參數刻印（測試用，仿〔回復〕）：模式（單次／持續 +3）、數量（點數）、持續秒數（只有持續模式）
			CatalogMod Heal;
			Heal.Name = "回復";
			Heal.Ap = 2;
			{
				CatalogParam Mode; Mode.Key = "mode"; Mode.Label = "模式"; Mode.Kind = 0; Mode.DefaultOption = "once";
				Mode.Options = { { "once", "單次", 0, 1 }, { "hot", "持續", 3, 1 } };
				CatalogParam Amt; Amt.Key = "amount"; Amt.Label = "數量"; Amt.Kind = 1; Amt.bIsPoints = true; Amt.Min = 1.f; Amt.Max = 9999.f; Amt.Default = 10.f;
				CatalogParam Dur; Dur.Key = "duration"; Dur.Label = "持續秒數"; Dur.Kind = 1; Dur.Min = 1.f; Dur.Max = 60.f; Dur.Default = 5.f;
				Dur.ShowWhenKey = "mode"; Dur.ShowWhenValue = "hot";
				Heal.Params = { Mode, Amt, Dur };
			}
			Mods["green_heal"] = Heal;
		}
		const CatalogAction* FindAction(const std::string& Id) const override
		{
			auto It = Actions.find(Id);
			return It == Actions.end() ? nullptr : &It->second;
		}
		const CatalogMod* FindMod(const std::string& Id) const override
		{
			auto It = Mods.find(Id);
			return It == Mods.end() ? nullptr : &It->second;
		}
		std::string ManaName(const std::string& Key) const override
		{
			if (Key == "mo_fa") return "魔法";
			if (Key == "wu_dao") return "武道";
			return Key;
		}
		std::vector<std::string> ManaIds() const override { return { "mo_fa", "wu_dao", "x1", "x2" }; }
		std::vector<std::string> ActionIds() const override
		{
			std::vector<std::string> Ids;
			for (const auto& Entry : Actions)
			{
				Ids.push_back(Entry.first);
			}
			return Ids;
		}
		std::vector<std::string> ModIds() const override
		{
			std::vector<std::string> Ids;
			for (const auto& Entry : Mods)
			{
				Ids.push_back(Entry.first);
			}
			return Ids;
		}

	private:
		std::map<std::string, CatalogAction> Actions;
		std::map<std::string, CatalogMod> Mods;
	};

	class FRecorder
	{
	public:
		void Check(bool bOk, const std::string& Name)
		{
			if (bOk)
			{
				Report.Passed++;
				Report.PassedNames.push_back(Name);
			}
			else
			{
				Report.Failures.push_back(Name);
			}
		}
		ModelTestReport Report;
	};

	// 測試用的節點量測：寬 240；高至少 90，有細節埠時要容納所有接孔
	inline void MeasureForTest(Node& N)
	{
		N.W = 240.f;
		const int DetailCount = static_cast<int>(DetailPortsOf(N).size());
		N.H = 90.f;
		if (DetailCount > 0)
		{
			const float Needed = SocketTop + static_cast<float>(DetailCount) * SocketStep + 8.f;
			if (Needed > N.H)
			{
				N.H = Needed;
			}
		}
	}

	void RunOpsTests(FRecorder& R);   // SkEdOpsTests.cpp
	void RunViewTests(FRecorder& R);  // SkEdViewTests.cpp
}
