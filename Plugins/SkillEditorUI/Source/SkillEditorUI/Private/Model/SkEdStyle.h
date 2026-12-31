// 技能節點編輯器的樣式表（顏色與版面常數）。純 C++（不含 UE 標頭），UE5 畫面直接讀這裡，不要把數字散落在各個 Widget。
// 數值來源：docs/網頁原型/template.html 與 docs/網頁原型/cpp原型/skill_editor_proto.cpp（兩者一致的部分）。
// 顏色用 0xRRGGBB；轉成 UE 的 FLinearColor／FColor 由畫面層處理（注意 sRGB 與線性空間）。
// 只收「已在原型裡實際使用且逐項核對過」的數值；沒核對過的（動畫曲線等）在 docs/plan-skill-editor-ue5-ui.md 第十節的規格表。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace SkEd
{
	namespace Style
	{
		// ── 版面（畫布像素） ──
		constexpr float LeftPanelWidth = 272.f;
		constexpr float RightPanelWidth = 340.f;
		constexpr float TopBarHeight = 50.f;

		// ── 顏色（0xRRGGBB） ──
		constexpr uint32_t Gold = 0xD8B868;               // 金邊、接孔邊框
		constexpr uint32_t GoldLight = 0xF9E7B0;          // 徽記圖示
		constexpr uint32_t NodeFillTop = 0x2A3A70;        // 節點底色漸層（上）
		constexpr uint32_t NodeFillBottom = 0x141E4C;     // 節點底色漸層（下）
		constexpr uint32_t GlowActive = 0xFF69EB;         // 會被執行的節點的外光暈（255,105,235）
		constexpr uint32_t GlowInactive = 0x96BEFF;       // 沒接上的節點的外光暈（150,190,255）
		constexpr uint32_t LinkMain = 0x6AB4FF;           // 主流程連線
		constexpr uint32_t LinkDetail = 0x5FE6A0;         // 細節分支連線
		constexpr uint32_t LinkGate = 0xFFD84A;           // 門檻連線與門檻埠圖示
		constexpr uint32_t PortThen = 0x8DF0B0;           // 「成立」埠圖示
		constexpr uint32_t PortElse = 0xFF9A9A;           // 「不成立」埠圖示

		// ── 刻印分組顏色（清單分頁、修飾膠囊的色調） ──
		struct NamedColor
		{
			const char* Name;
			uint32_t Rgb;
		};
		inline const std::vector<NamedColor>& GroupColors()
		{
			static const std::vector<NamedColor> Table = {
		{ "行動", 0x66D9FF },
		{ "流程", 0xFF7AB8 },
		{ "運算", 0xC9FF7A },
		{ "白", 0xFF4F9A },
		{ "分析", 0xC9FF7A },
		{ "橙", 0xFF9A3C },
		{ "藍", 0x5A8DFF },
		{ "紅", 0xFF5A5A },
		{ "綠", 0x5FCF8F },
		{ "紫", 0xB07AFF },
		{ "黃", 0xFFD84A },
		{ "黑", 0xAAB0C6 },
		{ "元素", 0x4EE0D0 },
		{ "法則", 0xD08CFF },
			};
			return Table;
		}

		// 特殊修飾的種類（2026-12-28）：回傳 "technique"／"projectile"／"zone"／"summon"／"mark"，一般修飾回傳空字串
		inline std::string SpecialModKind(const std::string& ModId)
		{
			auto Has = [&ModId](const char* Prefix) { return ModId.rfind(Prefix, 0) == 0; };
			if (ModId == "white_pen" || ModId == "green_reflect" || ModId == "green_tracking" || Has("blue_track_")) return "projectile";
			if (Has("proj_")) return "projectile";   // 2026-12-31 新的投射物修飾（連射、多重射擊、散射、路徑改變、陣型改變、改變投射物形式）
			if (Has("tech_")) return "technique";
			if (Has("zone_")) return "zone";
			if (Has("summon_")) return "summon";
			if (Has("mark_")) return "mark";
			if (Has("form_")) return "form";
			return "";
		}

		// 修飾 id 的前綴決定顏色（與原型的 modColor 相同；attach_* 歸紅色侵略類）
		inline uint32_t ModColor(const std::string& ModId)
		{
			auto Has = [&ModId](const char* Prefix) { return ModId.rfind(Prefix, 0) == 0; };
			// 投射物修飾（青）：穿透、軌跡記錄、軌跡回播、反彈、追蹤；戰技修飾（赭）目前沒有刻印（2026-12-27）
			if (ModId == "white_pen" || ModId == "green_reflect" || ModId == "green_tracking" || Has("blue_track_")) return 0x35D6C4;
			if (Has("proj_")) return 0x35D6C4;     // 投射物修飾（青）
			if (Has("tech_")) return 0xC98A4B;     // 戰技修飾（赭）
			if (Has("zone_")) return 0x4FA3E8;     // 領域修飾（天藍）
			if (Has("summon_")) return 0x8FCB5A;   // 召喚物修飾（草綠）
			if (Has("mark_")) return 0xE06FA0;     // 標記修飾（粉）
			if (Has("form_")) return 0xD9B24A;     // 型態修飾（金）
			if (Has("yellow_chant")) return 0xB07AFF;   // 詠唱歸紫色額外操作（2026-12-28；編號仍是 yellow_chant）
			if (Has("white_")) return 0xFF4F9A;
			if (Has("orange_")) return 0xFF9A3C;
			if (Has("blue_")) return 0x5A8DFF;
			if (Has("attach_buff")) return 0x5FCF8F;   // 附加增益歸綠色輔助
			if (Has("red_") || Has("attach_")) return 0xFF5A5A;
			if (Has("green_")) return 0x5FCF8F;
			if (Has("purple_")) return 0xB07AFF;
			return 0xFFD84A;   // yellow_（限制類）與其他
		}

		// ── MP 類型顏色（MP 色光暈、徽記底色）；key 與 FManaType::Key 相同 ──
		inline const std::vector<NamedColor>& ManaColors()
		{
			static const std::vector<NamedColor> Table = {
		{ "wu_dao", 0xFF785A },
		{ "xian_dao", 0x82E6C8 },
		{ "fa_dao", 0xBE96FF },
		{ "yi_dao", 0x78C8FF },
		{ "hun_dao", 0xAAFFDC },
		{ "gui_dao", 0xD264C8 },
		{ "mo_fa", 0xFF96FF },
		{ "yao_li", 0xFFAA5A },
		{ "ao_shu", 0x7896FF },
		{ "shen_sheng", 0xFFF0A0 },
		{ "yuan_neng", 0x6EF0FF },
		{ "xing_neng", 0xFFE178 },
		{ "ji_neng", 0xC8D2E6 },
		{ "zhi_ye", 0xA0BEFF },
		{ "chao_neng", 0xFFFF78 },
		{ "shen_li", 0xFFC850 },
		{ "gai_nian", 0xE6E6FF },
		{ "xun_neng", 0x78FFAA },
			};
			return Table;
		}
		// 找不到時回傳預設的淡金色（與原型相同的 255,220,140）
		inline uint32_t ManaColor(const std::string& ManaKey)
		{
			for (const NamedColor& Entry : ManaColors())
			{
				if (ManaKey == Entry.Name)
				{
					return Entry.Rgb;
				}
			}
			return 0xFFDC8C;
		}
	}
}
