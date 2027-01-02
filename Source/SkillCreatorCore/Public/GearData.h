#pragma once
#include "CoreMinimal.h"
#include "ItemId.h"

// 材質做成整套工具與四件裝備（設定：docs/設定-地形材質與物品.md §十；2026-12-25）
// 17 種材質 × 7 種工具（鎬、斧、鏟、鋤、鑽、鋸、錘）＋ 4 件裝備（頭盔、鎧甲、褲子、鞋子）。
// 物品 ID 不手寫在列舉裡，而是用公式算（見 ItemId.h 的 ItemIdRange、GearToolId、GearArmorId）；
// 資料（名稱、力、速度、防禦、質量）由本表在 FItemRegistry::Init 產生。數值全是【我補的，待確認】。
// 皮革裝備不在這 17 種材質裡（維持原有 ID）。

enum class EGearMaterial : uint8
{
    Wood, Sandstone, Stone, Brick, Copper, Tin, Iron, Lead, Magnetite, MagicCrystal,
    AncientStone, Silver, Tungsten, Obsidian, Gold, Platinum, Diamond,
    Count
};

enum class EGearTool : uint8 { Pickaxe, Axe, Shovel, Hoe, Drill, Saw, Hammer, Sword, Count };  // 鎬 斧 鏟 鋤 鑽 鋸 錘 劍（劍是武器、不是採集工具；2026-12-27 G4 尾端追加）
enum class EGearArmor : uint8 { Helmet, Chest, Pants, Boots, Count };                        // 頭盔 鎧甲 褲子 鞋子

struct FGearMatInfo
{
    const TCHAR* Prefix;    // 物品名稱前綴（例：鐵 → 鐵鎬、鐵頭盔）
    float        Power;     // 鎬力／斧力／鑽力（0～1）
    float        Speed;     // 採掘速度倍率
    float        DefCoef;   // 防禦係數（皮革 2／5／2／2 為 1.0）
    float        Density;   // 質量計算用的密度（水＝1）
    bool         bNeedsAnvil;   // false＝工作臺、true＝鐵砧（配方還沒做，先記資料）
};

namespace GearData
{
    inline const FGearMatInfo& Mat(EGearMaterial M)
    {
        static const FGearMatInfo Table[(int32)EGearMaterial::Count] =
        {
            { TEXT("木"),     0.20f, 2.5f, 0.8f,  0.6f,  false },
            { TEXT("砂岩"),   0.25f, 2.8f, 0.9f,  2.2f,  false },
            { TEXT("石"),     0.35f, 3.0f, 1.2f,  2.5f,  false },
            { TEXT("磚"),     0.35f, 3.0f, 1.5f,  1.9f,  false },
            { TEXT("銅"),     0.45f, 3.3f, 1.6f,  8.9f,  false },
            { TEXT("錫"),     0.45f, 3.3f, 1.6f,  7.3f,  false },
            { TEXT("鐵"),     0.55f, 3.5f, 2.4f,  7.9f,  true  },
            { TEXT("鉛"),     0.55f, 3.4f, 2.2f,  11.3f, true  },
            { TEXT("磁鐵"),   0.55f, 3.6f, 2.4f,  5.2f,  true  },
            { TEXT("魔晶"),   0.60f, 3.8f, 2.8f,  2.8f,  true  },
            { TEXT("古岩"),   0.60f, 4.0f, 3.0f,  3.0f,  true  },
            { TEXT("銀"),     0.65f, 3.8f, 3.0f,  10.5f, true  },
            { TEXT("鎢"),     0.65f, 4.2f, 3.8f,  19.3f, true  },
            { TEXT("黑曜石"), 0.70f, 4.2f, 3.4f,  2.6f,  true  },
            { TEXT("金"),     0.75f, 4.0f, 3.2f,  19.3f, true  },
            { TEXT("鉑金"),   0.75f, 4.4f, 3.6f,  21.5f, true  },
            { TEXT("鑽石"),   0.85f, 5.5f, 4.6f,  3.5f,  true  },
        };
        return Table[(int32)M];
    }

    // 挖掘效率 E（2027-01-02；docs/plan-採掘系統.md §3-2；數值【我補的，你 2027-01-02 同意】）
    inline float Efficiency(EGearMaterial M)
    {
        static const float E[(int32)EGearMaterial::Count] =
        {
            1.0f, 1.2f, 1.5f, 1.5f, 1.8f, 1.8f, 2.2f, 2.2f, 2.2f, 2.5f,   // 木 砂岩 石 磚 銅 錫 鐵 鉛 磁鐵 魔晶
            2.6f, 2.6f, 3.0f, 3.0f, 2.8f, 3.2f, 4.0f,                       // 古岩 銀 鎢 黑曜石 金 鉑金 鑽石
        };
        return E[(int32)M];
    }

    inline const TCHAR* ToolName(EGearTool T)
    {
        static const TCHAR* const N[] = { TEXT("鎬"), TEXT("斧"), TEXT("鏟"), TEXT("鋤"), TEXT("鑽"), TEXT("鋸"), TEXT("錘"), TEXT("劍") };
        return N[(int32)T];
    }
    inline const TCHAR* ArmorName(EGearArmor A)
    {
        static const TCHAR* const N[] = { TEXT("頭盔"), TEXT("鎧甲"), TEXT("褲子"), TEXT("鞋子") };
        return N[(int32)A];
    }
    inline const TCHAR* ArmorSlot(EGearArmor A)
    {
        static const TCHAR* const N[] = { TEXT("Helmet"), TEXT("Armor"), TEXT("Pants"), TEXT("Boots") };
        return N[(int32)A];
    }

    // 防禦（2026-12-26 你定「直接加、不要係數」）：物品上寫多少，戰鬥就加多少；沒有隱藏的轉換常數。
    // 數字已經是戰鬥尺度：皮革基準 2／5／2／2 ×材質係數 ×ArmorScale(0.45)，四捨五入到 0.5。
    // （0.45＝讓「依命中面積加權的平均防禦」跟舊制「總和×0.15」相同；只用在這裡產生資料，不在戰鬥時乘。）
    constexpr float ArmorScale = 0.45f;
    inline float ArmorDefense(EGearArmor A, EGearMaterial M)
    {
        static const float Base[] = { 2.f, 5.f, 2.f, 2.f };
        return FMath::RoundToFloat(Base[(int32)A] * Mat(M).DefCoef * ArmorScale * 2.f) / 2.f;
    }
    // 魔晶礦套裝額外 MP（頭盔 10、鎧甲 25、褲子 15、鞋子 10）；其他材質 0
    inline float ArmorMpBonus(EGearArmor A, EGearMaterial M)
    {
        static const float Mp[] = { 10.f, 25.f, 15.f, 10.f };
        return M == EGearMaterial::MagicCrystal ? Mp[(int32)A] : 0.f;
    }
    // 裝備質量（kg）：密度 × 係數（頭盔 0.4、鎧甲 1.2、褲子 0.8、鞋子 0.3）
    inline float ArmorMass(EGearArmor A, EGearMaterial M)
    {
        static const float K[] = { 0.4f, 1.2f, 0.8f, 0.3f };
        return Mat(M).Density * K[(int32)A];
    }
    // 劍的攻擊倍率（G4，【我補的，待確認】）：1.0 ＋ （鎬力 − 0.2）× 2。沿用既有值：木 1.0、石 1.3；鑽石 2.3
    inline float SwordAtkMult(EGearMaterial M) { return 1.f + (Mat(M).Power - 0.2f) * 2.f; }
    // 工具質量（kg）：密度 × 0.25（至少 0.1）
    inline float ToolMass(EGearMaterial M) { return FMath::Max(0.1f, Mat(M).Density * 0.25f); }

    // 命中面積比例【我補的，待確認；docs/設定-身體部位.md §四】：身體部位系統做好之前，戰鬥用「各件防禦 × 該件保護的面積比例」
    // 加總當平均物理防禦；做好之後改成命中哪個部位就只吃那個部位的防具（這個比例表就不再用）。
    constexpr float HitShareHelmet = 0.15f;   // 頭
    constexpr float HitShareChest  = 0.55f;   // 軀幹 0.35 ＋ 兩臂 0.20（鎧甲）
    constexpr float HitSharePants  = 0.15f;   // 腿上半
    constexpr float HitShareBoots  = 0.15f;   // 腿下半

    // 套裝防禦總和（只是參考與測試用；戰鬥不用總和）
    inline float SetDefense(EGearMaterial M)
    {
        float T = 0.f;
        for (int32 a = 0; a < (int32)EGearArmor::Count; ++a) T += ArmorDefense((EGearArmor)a, M);
        return T;
    }
}

// ── ID 公式（放在最後，因為需要 EGearTool／EGearMaterial 的定義）──
// 既有的五件（木鎬、石鎬、鐵鎬、木斧、木鏟）沿用舊 ID，不重複產生。
inline EItemId GearToolId(EGearTool T, EGearMaterial M)
{
    if (T == EGearTool::Pickaxe && M == EGearMaterial::Wood)  return EItemId::ToolBasicPick;
    if (T == EGearTool::Pickaxe && M == EGearMaterial::Stone) return EItemId::ToolStonePick;
    if (T == EGearTool::Pickaxe && M == EGearMaterial::Iron)  return EItemId::ToolIronPick;
    if (T == EGearTool::Axe     && M == EGearMaterial::Wood)  return EItemId::ToolBasicAxe;
    if (T == EGearTool::Shovel  && M == EGearMaterial::Wood)  return EItemId::ToolWoodShovel;
    if (T == EGearTool::Sword   && M == EGearMaterial::Wood)  return EItemId::WeaponWoodSword;
    if (T == EGearTool::Sword   && M == EGearMaterial::Stone) return EItemId::WeaponStoneSword;
    return static_cast<EItemId>(ItemIdRange::ToolBase + static_cast<uint16>(T) * ItemIdRange::Stride + static_cast<uint16>(M));
}
inline EItemId GearArmorId(EGearArmor A, EGearMaterial M)
{
    return static_cast<EItemId>(ItemIdRange::ArmorBase + static_cast<uint16>(A) * ItemIdRange::Stride + static_cast<uint16>(M));
}
// 反查：這個 ID 是不是公式產生的工具／裝備（舊 ID 不會被認出來）
inline bool DecodeGearTool(EItemId Id, EGearTool& OutT, EGearMaterial& OutM)
{
    const int32 V = static_cast<int32>(Id) - ItemIdRange::ToolBase;
    if (V < 0 || V >= (int32)EGearTool::Count * ItemIdRange::Stride) return false;
    const int32 M = V % ItemIdRange::Stride;
    if (M >= (int32)EGearMaterial::Count) return false;
    OutT = static_cast<EGearTool>(V / ItemIdRange::Stride);
    OutM = static_cast<EGearMaterial>(M);
    return true;
}
inline bool DecodeGearArmor(EItemId Id, EGearArmor& OutA, EGearMaterial& OutM)
{
    const int32 V = static_cast<int32>(Id) - ItemIdRange::ArmorBase;
    if (V < 0 || V >= (int32)EGearArmor::Count * ItemIdRange::Stride) return false;
    const int32 M = V % ItemIdRange::Stride;
    if (M >= (int32)EGearMaterial::Count) return false;
    OutA = static_cast<EGearArmor>(V / ItemIdRange::Stride);
    OutM = static_cast<EGearMaterial>(M);
    return true;
}
