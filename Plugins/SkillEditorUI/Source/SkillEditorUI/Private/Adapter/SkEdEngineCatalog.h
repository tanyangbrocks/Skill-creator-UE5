// 轉接層（一）：用 AbilitySystem 的真實資料（刻印庫、圖騰庫、MP 登錄表）實作規則層的 ISkEdCatalog。
// ⚠️ 尚未在 UE5 編譯過（雲端撰寫）。欄位與函式名稱依 docs/skill-editor-model-mapping.md 對照 AbilitySystem 的 Public 標頭寫成。
#pragma once

#include "Model/SkEdGraph.h"

#include <map>
#include <string>
#include <vector>

namespace SkEd
{
	class FSkEdEngineCatalog : public ISkEdCatalog
	{
	public:
		virtual const CatalogAction* FindAction(const std::string& Id) const override;
		virtual const CatalogMod* FindMod(const std::string& Id) const override;
		virtual std::string ManaName(const std::string& Key) const override;
		virtual std::vector<std::string> ManaIds() const override;
		virtual std::vector<std::string> ActionIds() const override;
		virtual std::vector<std::string> ModIds() const override;
		virtual std::vector<std::string> RemodelIds() const override;

		// 編輯器的流程刻印 id（flow_*）⇄ 引擎刻印註冊表的 id（set_var…）；沒有對應的回傳空字串
		static std::string FlowToEngineId(const std::string& EditorId);
		static std::string EngineToFlowId(const std::string& EngineId);
		// 合併動作（有選單）與合併修飾
		static bool IsMergedAction(const std::string& Id);
		static bool IsMergedMod(const std::string& Id);

	private:
		mutable std::map<std::string, CatalogAction> ActionCache;
		mutable std::map<std::string, CatalogMod> ModCache;
		mutable std::map<std::string, bool> ActionMissing;
		mutable std::map<std::string, bool> ModMissing;
	};
}
