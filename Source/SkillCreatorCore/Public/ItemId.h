#pragma once
#include "CoreMinimal.h"
#include "ItemId.generated.h"

// 物品 ID 列舉（對應 Godot ItemId.cs）
// 2026-12-25：由 uint8 改成 uint16（上限 256 → 65,536）。Unreal 規定 BlueprintType 的列舉只能是 uint8，
// 所以拿掉 BlueprintType；全專案 Blueprint 暴露的 UPROPERTY／UFUNCTION 已一併改成非 Blueprint。
// ⚠ 列舉值寫進存檔後不可更名或重排；新增只加在 COUNT 前面。
UENUM()
enum class EItemId : uint16
{
    None = 0,

    // ── 方塊物品（可放置）──────────────────────────────────────────
    BlockDirt,
    BlockStone,
    BlockWood,
    BlockSand,
    BlockAsh,

    // ── 工具 ───────────────────────────────────────────────────────
    ToolBasicPick,
    ToolBasicAxe,
    ToolIronPick,

    // ── 裝備 ───────────────────────────────────────────────────────
    EquipBasicSword,
    EquipLeatherArmor,
    EquipAmulet,

    // ── 礦石原材料（W-4）──────────────────────────────────────────
    OreCoal,
    OreCopperRaw,
    OreIronRaw,
    OreGoldRaw,
    OreMagicCrystal,

    // ── 材質碎片（不可放置，合成原料）────────────────────────────
    FragmentDirt,
    FragmentStone,
    FragmentSand,
    FragmentWood,
    FragmentAsh,
    FragmentCoal,
    FragmentCopper,
    FragmentIron,
    FragmentMagicCrystal,

    // ── 武器（對應 origin text setting/base item system.txt §武器）─────
    WeaponWoodSword,
    WeaponStoneSword,

    // ── 工具（補上木系全套；ToolBasicAxe/ToolBasicPick 沿用既有 ID 對齊木斧/木鎬語義，不重複新增）──
    ToolWoodShovel,
    ToolStonePick,

    // ── 裝備（補滿 5 欄：頭盔/鎧甲/褲子/鞋子/飾品；EquipLeatherArmor/EquipAmulet 沿用既有 ID）──
    EquipLeatherHelmet,
    EquipLeatherPants,
    EquipLeatherBoots,

    // ── 素材（木系半成品）────────────────────────────────────────
    MaterialPlank,
    MaterialStick,

    // ── 可放置物（不可塑形，spawn Actor）─────────────────────────
    PlaceableWoodChest,
    PlaceableWoodWorkbench,

    // ── 道具（消耗品）────────────────────────────────────────────
    ConsumableBerry,

    // ── 樹木產物（W-A）───────────────────────────────────────────
    OakLog,         // 橡木原木（樹幹掉落，可放置為 Wood tile，可作加工素材）
    FallenLeaf,     // 落葉（樹葉掉落，可放置為 FallenLeaf tile，可塑形）
    OakSapling,     // 橡木樹苗（樹葉機率掉落；random tick 後可生長為橡木）
    OakFruit,       // 橡木果實（樹葉機率掉落；效果待定）

    // ── 地表植物（W-G）───────────────────────────────────────────
    Weed,           // 雜草（草地長出的採集 Entity；0.5s 採集，掉落 1 根 Weed 物品）

    // ── 2026-12-25 地形材質與物品擴充（只加在這裡之後；程式未編譯）──
    OreTinRaw, OreLeadRaw, OreSilverRaw, OreTungstenRaw, OrePlatinumRaw, OreDiamond, OreSulfur, OreMagnetite,
    IngotCopper, IngotTin, IngotIron, IngotLead, IngotSilver, IngotTungsten, IngotGold, IngotPlatinum,
    MaterialCharcoal,   // 木炭
    MaterialGlass,      // 玻璃（可放置成玻璃塊）
    MaterialFlint,      // 燧石
    ToolFlintSteel,     // 打火石
    ConsumableTorch,    // 火把
    BlockObsidian, BlockBrick, BlockSandstone, BlockPermafrost, BlockAncientStone, BlockGravel,
    PlaceableFurnace,   // 熔爐
    PlaceableAnvil,     // 鐵砧
    ToolIronBucket, ToolWaterBucket, ToolLavaBucket,
    // ── 第二批：新材質方塊、泥桶、新材質碎片（100 碎片合回 1 個）──
    BlockSnow, BlockRedClay, BlockMoss, BlockGlowFungus, ToolMudBucket,
    FragmentTin, FragmentLead, FragmentSilver, FragmentTungsten, FragmentPlatinum, FragmentDiamond, FragmentSulfur, FragmentMagnetite,
    FragmentObsidian, FragmentBrick, FragmentSandstone, FragmentPermafrost, FragmentAncientStone, FragmentGravel, FragmentGlass,
    FragmentSnow, FragmentRedClay, FragmentMoss, FragmentGlowFungus,

    // ── 洞窟結構（P4-5）──
    MaterialCrystal, MaterialSpiderSilk, BlockLimestone, FragmentCrystal, FragmentLimestone,

    // ── 2026-12-27 無用材料的用途（docs/審查-合成與來源缺口.md G7；程式未編譯）──
    MaterialGrassRope,  // 草繩（3 雜草）
    MaterialRope,       // 繩索（3 蛛絲）
    MaterialBottle,     // 玻璃瓶（玻璃；裝藥水等藥水系統做好才有用處）
    MaterialGunpowder,  // 火藥（硫磺＋木炭）
    ConsumableBomb,     // 炸藥（火藥＋繩；左鍵丟出，3 秒後小爆炸）
    BlockCrystalLamp,   // 魔晶燈（水晶＋玻璃；亮度 15 的發光方塊）

    // ── 2026-12-27 G2 獸皮與皮革（皮革裝備的來源）──
    MaterialHide,       // 獸皮（魔獸掉落）
    MaterialLeather,    // 皮革（2 獸皮；牛、馬等直接掉）

    // ── 2026-12-27 G6 冰塊（冰地形原本挖不到）──
    BlockIce, FragmentIce,

    // ── 2026-12-27 睡眠系統 ──
    PlaceableBed,       // 床（右鍵睡覺；夜晚才睡得著）

    // ── 2026-12-27 貨幣面額（docs/設定-貨幣與交易.md §二；名稱與階數屬世界觀相關、之後會調整，資料在 Currency.cpp）──
    CoinCopper1, CoinCopper2, CoinCopper3,
    CoinMana1, CoinMana2, CoinMana3, CoinMana4, CoinMana5,
    CoinSpirit1, CoinSpirit2, CoinSpirit3, CoinSpirit4,
    CoinTech,

    // ── 2027-01-02 剪刀（docs/plan-採掘系統.md §3-5；剪樹葉、蛛網）──
    ToolShearsCopper, ToolShearsIron, ToolShearsSilver, ToolShearsDiamond,

    // ── 2027-01-02 捕捉道具（docs/plan-生物捕捉系統.md §五；力與規則在 CaptureModel.h 的捕捉道具表）──
    CaptureRopeHemp, CaptureRopeLeather, CaptureRopeSilver,   // 捆繩（捕獸與 NPC）
    CaptureNetGrass, CaptureNetSilk, CaptureNetRope,           // 網（捕小生物）

    COUNT UMETA(Hidden),
};

// ── 預留區段：材質做成的工具與裝備，ID 用公式算（設定：docs/設定-地形材質與物品.md §十）──
// 工具 ID ＝ ToolBase + 類型 × Stride + 材質；裝備 ID ＝ ArmorBase + 類型 × Stride + 材質。
// 這些值不在 EItemId 列舉裡手寫，用 static_cast 取得；資料由 GearData.h 的表在 FItemRegistry::Init 產生。
namespace ItemIdRange
{
    constexpr uint16 ToolBase  = 1000;
    constexpr uint16 ArmorBase = 2000;
    constexpr uint16 Stride    = 32;      // 每種類型的材質欄位數（目前 17 種，預留到 32）
    constexpr uint16 TableSize = 2200;    // FItemRegistry 的表格大小（涵蓋到裝備區段結尾）
}
