#include "RecipeRegistry.h"
#include "DiagLog.h"
#include "GearData.h"

void FRecipeRegistry::Init(TArray<FRecipeEntry>& Out)
{
    auto Add = [&](EItemId Output, int32 OutCount, TArray<FRecipeInput> Inputs, bool bWorkbench)
    {
        FRecipeEntry E; E.Output = Output; E.OutputCount = OutCount;
        E.Inputs = MoveTemp(Inputs); E.bRequiresWorkbench = bWorkbench;
        E.Stations = bWorkbench ? RecipeStation::Workbench : RecipeStation::None;
        Out.Add(MoveTemp(E));
    };
    auto AddAt = [&](EItemId Output, int32 OutCount, TArray<FRecipeInput> Inputs, uint8 Stations)
    {
        FRecipeEntry E; E.Output = Output; E.OutputCount = OutCount;
        E.Inputs = MoveTemp(Inputs); E.Stations = Stations; E.bRequiresWorkbench = (Stations & RecipeStation::Workbench) != 0;
        Out.Add(MoveTemp(E));
    };
    auto In = [](EItemId Id, int32 Count) { FRecipeInput I; I.ItemId = Id; I.Count = Count; return I; };

    // 對應 origin text setting/base item system.txt §加工列表（規格原文「1根木棍、2個木材
    // 可加工為1把木劍」重複寫了兩次，已去重）
    // 2026-12-27 你定：砍樹得到的橡木原木（樹幹單格掉落 OakLog）可以直接做木材，徒手（登錄順序在前，面板優先用它）
    Add(EItemId::MaterialPlank, 4, { In(EItemId::OakLog, 1) }, false);
    Add(EItemId::MaterialPlank, 4, { In(EItemId::BlockWood, 1) }, false);
    Add(EItemId::MaterialStick, 4, { In(EItemId::MaterialPlank, 1) }, false);
    Add(EItemId::PlaceableWoodWorkbench, 1, { In(EItemId::MaterialPlank, 4) }, false);
    Add(EItemId::WeaponWoodSword, 1, { In(EItemId::MaterialStick, 1), In(EItemId::MaterialPlank, 2) }, true);
    Add(EItemId::ToolBasicAxe,    1, { In(EItemId::MaterialStick, 2), In(EItemId::MaterialPlank, 3) }, true);
    Add(EItemId::ToolBasicPick,   1, { In(EItemId::MaterialStick, 2), In(EItemId::MaterialPlank, 3) }, true);
    Add(EItemId::ToolWoodShovel,  1, { In(EItemId::MaterialStick, 2), In(EItemId::MaterialPlank, 1) }, true);
    Add(EItemId::PlaceableWoodChest, 1, { In(EItemId::MaterialPlank, 8) }, true);

    // 2026-12-27 無用材料的用途（G7；數量是【我補的】）：草繩、繩索、玻璃瓶、火藥、炸藥、魔晶燈
    Add(EItemId::MaterialGrassRope, 1, { In(EItemId::Weed, 3) }, false);
    Add(EItemId::MaterialRope,      1, { In(EItemId::MaterialSpiderSilk, 3) }, false);
    AddAt(EItemId::MaterialBottle,  2, { In(EItemId::MaterialGlass, 1) }, RecipeStation::Furnace);
    Add(EItemId::MaterialGunpowder, 2, { In(EItemId::OreSulfur, 2), In(EItemId::MaterialCharcoal, 1) }, true);
    Add(EItemId::ConsumableBomb,    1, { In(EItemId::MaterialGunpowder, 2), In(EItemId::MaterialRope, 1) }, true);       // 繩索當引信
    Add(EItemId::ConsumableBomb,    1, { In(EItemId::MaterialGunpowder, 2), In(EItemId::MaterialGrassRope, 2) }, true);  // 草繩較細，要 2 條
    // G2 皮革：2 獸皮 → 1 皮革（徒手；之後有曬皮架再搬）；皮裝備用量沿用整套 5／8／7／4（工作臺）
    Add(EItemId::MaterialLeather,   1, { In(EItemId::MaterialHide, 2) }, false);
    Add(EItemId::EquipLeatherHelmet, 1, { In(EItemId::MaterialLeather, 5) }, true);
    Add(EItemId::EquipLeatherArmor,  1, { In(EItemId::MaterialLeather, 8) }, true);
    Add(EItemId::EquipLeatherPants,  1, { In(EItemId::MaterialLeather, 7) }, true);
    Add(EItemId::EquipLeatherBoots,  1, { In(EItemId::MaterialLeather, 4) }, true);
    Add(EItemId::PlaceableBed,      1, { In(EItemId::MaterialPlank, 12), In(EItemId::MaterialGrassRope, 2) }, true);   // 床：12 木板＋2 草繩（【我補的】）
    Add(EItemId::BlockCrystalLamp,  1, { In(EItemId::MaterialCrystal, 1), In(EItemId::MaterialGlass, 1) }, true);

    // 碎片合成原材質（100 碎片 → 1 方塊/礦石；plan-mining-placement.md §R-5）
    // 礦石類（Coal/Copper/Iron/MagicCrystal）對應 OreXxx，因為 EItemId 沒有獨立的 Block 版本
    Add(EItemId::BlockDirt,          1, { In(EItemId::FragmentDirt,         100) }, false);
    Add(EItemId::BlockStone,         1, { In(EItemId::FragmentStone,        100) }, false);
    Add(EItemId::BlockSand,          1, { In(EItemId::FragmentSand,         100) }, false);
    Add(EItemId::BlockWood,          1, { In(EItemId::FragmentWood,         100) }, false);
    Add(EItemId::BlockAsh,           1, { In(EItemId::FragmentAsh,          100) }, false);
    Add(EItemId::OreCoal,            1, { In(EItemId::FragmentCoal,         100) }, false);
    Add(EItemId::OreCopperRaw,       1, { In(EItemId::FragmentCopper,       100) }, false);
    Add(EItemId::OreIronRaw,         1, { In(EItemId::FragmentIron,         100) }, false);
    Add(EItemId::OreMagicCrystal,    1, { In(EItemId::FragmentMagicCrystal, 100) }, false);

    // ══ 2026-12-25 地形材質與物品擴充（你已定的配方；見 docs/設定-地形材質與物品.md §八）══
    // 同一個輸出可以有多條配方（加工面板會用「登錄順序第一條材料夠的」）：「木炭或煤炭」二選一＝先登錄木炭版、再登錄煤炭版。
    // 合成臺
    AddAt(EItemId::PlaceableFurnace, 1, { In(EItemId::BlockStone, 8) }, RecipeStation::Workbench);
    AddAt(EItemId::PlaceableAnvil,   1, { In(EItemId::IngotIron, 5) },  RecipeStation::Workbench);
    // 木炭（熔爐燒木製品；原木、橡木原木）、玻璃（8 沙，熔爐）
    AddAt(EItemId::MaterialCharcoal, 1, { In(EItemId::OakLog, 1) }, RecipeStation::Furnace);     // 2026-12-27：橡木原木也能燒木炭
    AddAt(EItemId::MaterialCharcoal, 1, { In(EItemId::BlockWood, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::MaterialGlass,    1, { In(EItemId::BlockSand, 8) }, RecipeStation::Furnace);
    // 錠：礦＋木炭（需熔爐）；鎢／金／鉑金不需燃料
    AddAt(EItemId::IngotCopper,   1, { In(EItemId::OreCopperRaw, 1),  In(EItemId::MaterialCharcoal, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::IngotTin,      1, { In(EItemId::OreTinRaw, 1),     In(EItemId::MaterialCharcoal, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::IngotIron,     1, { In(EItemId::OreIronRaw, 1),    In(EItemId::MaterialCharcoal, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::IngotLead,     1, { In(EItemId::OreLeadRaw, 1),    In(EItemId::MaterialCharcoal, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::IngotSilver,   1, { In(EItemId::OreSilverRaw, 1),  In(EItemId::MaterialCharcoal, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::IngotTungsten, 1, { In(EItemId::OreTungstenRaw, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::IngotGold,     1, { In(EItemId::OreGoldRaw, 1) },     RecipeStation::Furnace);
    AddAt(EItemId::IngotPlatinum, 1, { In(EItemId::OrePlatinumRaw, 1) }, RecipeStation::Furnace);
    // 煤炭版（沒有木炭但有煤炭時改用）
    AddAt(EItemId::IngotCopper,   1, { In(EItemId::OreCopperRaw, 1),  In(EItemId::OreCoal, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::IngotTin,      1, { In(EItemId::OreTinRaw, 1),     In(EItemId::OreCoal, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::IngotIron,     1, { In(EItemId::OreIronRaw, 1),    In(EItemId::OreCoal, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::IngotLead,     1, { In(EItemId::OreLeadRaw, 1),    In(EItemId::OreCoal, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::IngotSilver,   1, { In(EItemId::OreSilverRaw, 1),  In(EItemId::OreCoal, 1) }, RecipeStation::Furnace);
    AddAt(EItemId::ConsumableTorch, 4, { In(EItemId::MaterialStick, 1), In(EItemId::OreCoal, 1) }, RecipeStation::None);
    // 火把（每次 4 支）、打火石、鐵桶
    AddAt(EItemId::ConsumableTorch, 4, { In(EItemId::MaterialStick, 1), In(EItemId::MaterialCharcoal, 1) }, RecipeStation::None);
    AddAt(EItemId::ToolFlintSteel,  1, { In(EItemId::IngotIron, 1), In(EItemId::MaterialFlint, 1) },        RecipeStation::None);
    AddAt(EItemId::ToolIronBucket,  1, { In(EItemId::IngotIron, 3) }, RecipeStation::Workbench);

    // 新材質碎片 100 個合回 1 個（液體與氣體免碎片；泥是半流體，同樣免）
    Add(EItemId::OreTinRaw,         1, { In(EItemId::FragmentTin, 100) }, false);
    Add(EItemId::OreLeadRaw,        1, { In(EItemId::FragmentLead, 100) }, false);
    Add(EItemId::OreSilverRaw,      1, { In(EItemId::FragmentSilver, 100) }, false);
    Add(EItemId::OreTungstenRaw,    1, { In(EItemId::FragmentTungsten, 100) }, false);
    Add(EItemId::OrePlatinumRaw,    1, { In(EItemId::FragmentPlatinum, 100) }, false);
    Add(EItemId::OreDiamond,        1, { In(EItemId::FragmentDiamond, 100) }, false);
    Add(EItemId::OreSulfur,         1, { In(EItemId::FragmentSulfur, 100) }, false);
    Add(EItemId::OreMagnetite,      1, { In(EItemId::FragmentMagnetite, 100) }, false);
    Add(EItemId::BlockObsidian,     1, { In(EItemId::FragmentObsidian, 100) }, false);
    Add(EItemId::BlockBrick,        1, { In(EItemId::FragmentBrick, 100) }, false);
    Add(EItemId::BlockSandstone,    1, { In(EItemId::FragmentSandstone, 100) }, false);
    Add(EItemId::BlockPermafrost,   1, { In(EItemId::FragmentPermafrost, 100) }, false);
    Add(EItemId::BlockAncientStone, 1, { In(EItemId::FragmentAncientStone, 100) }, false);
    Add(EItemId::BlockGravel,       1, { In(EItemId::FragmentGravel, 100) }, false);
    Add(EItemId::MaterialGlass,     1, { In(EItemId::FragmentGlass, 100) }, false);
    Add(EItemId::BlockSnow,         1, { In(EItemId::FragmentSnow, 100) }, false);
    Add(EItemId::BlockIce,          1, { In(EItemId::FragmentIce, 100) }, false);
    Add(EItemId::BlockRedClay,      1, { In(EItemId::FragmentRedClay, 100) }, false);
    Add(EItemId::BlockMoss,         1, { In(EItemId::FragmentMoss, 100) }, false);
    Add(EItemId::BlockGlowFungus,   1, { In(EItemId::FragmentGlowFungus, 100) }, false);
    Add(EItemId::MaterialCrystal,   1, { In(EItemId::FragmentCrystal, 100) }, false);
    Add(EItemId::BlockLimestone,    1, { In(EItemId::FragmentLimestone, 100) }, false);

    // 整套工具與四件裝備：2 木棍＋材料 N（鎬 3、斧 3、鏟 1、鋤 2、鋸 3、鑽 5、錘 4）；裝備 5／8／7／4。
    // 木、砂岩、石、磚、銅、錫＝工作臺；其餘＝鐵砧（GearData 的 bNeedsAnvil）。
    // 沿用舊 ID 且上面已有配方的（木鎬、木斧、木鏟）跳過。
    static const EItemId MatItem[(int32)EGearMaterial::Count] =
    {
        EItemId::MaterialPlank, EItemId::BlockSandstone, EItemId::BlockStone, EItemId::BlockBrick,
        EItemId::IngotCopper, EItemId::IngotTin, EItemId::IngotIron, EItemId::IngotLead,
        EItemId::OreMagnetite, EItemId::OreMagicCrystal, EItemId::BlockAncientStone, EItemId::IngotSilver,
        EItemId::IngotTungsten, EItemId::BlockObsidian, EItemId::IngotGold, EItemId::IngotPlatinum, EItemId::OreDiamond,
    };
    static const int32 ToolCount[(int32)EGearTool::Count]  = { 3, 3, 1, 2, 5, 3, 4, 2 };   // 劍：1 木棍＋2 材料（與木劍一致）
    static const int32 ArmorCount[(int32)EGearArmor::Count] = { 5, 8, 7, 4 };
    auto Has = [&](EItemId Id) { for (const FRecipeEntry& R : Out) if (R.Output == Id) return true; return false; };
    for (int32 m = 0; m < (int32)EGearMaterial::Count; ++m)
    {
        const EGearMaterial GM = static_cast<EGearMaterial>(m);
        const uint8 St = GearData::Mat(GM).bNeedsAnvil ? RecipeStation::Anvil : RecipeStation::Workbench;
        for (int32 t = 0; t < (int32)EGearTool::Count; ++t)
        {
            const EItemId Id = GearToolId(static_cast<EGearTool>(t), GM);
            if (Has(Id)) { SC_EXIT(CoreExit, "FRecipeRegistry::Init", "Has_Id"); continue; }
            AddAt(Id, 1, { In(EItemId::MaterialStick, 2), In(MatItem[m], ToolCount[t]) }, St);
        }
        for (int32 a = 0; a < (int32)EGearArmor::Count; ++a)
            AddAt(GearArmorId(static_cast<EGearArmor>(a), GM), 1, { In(MatItem[m], ArmorCount[a]) }, St);
    }

    // 2027-01-02 捕捉道具（docs/plan-生物捕捉系統.md §五）：捆繩要獸皮與皮革（比一般繩子稀有），網用草繩、蛛絲或繩索
    AddAt(EItemId::CaptureRopeHemp,    1, { In(EItemId::MaterialRope, 2), In(EItemId::MaterialHide, 1) }, RecipeStation::Workbench);
    AddAt(EItemId::CaptureRopeLeather, 1, { In(EItemId::MaterialRope, 2), In(EItemId::MaterialLeather, 2) }, RecipeStation::Workbench);
    AddAt(EItemId::CaptureRopeSilver,  1, { In(EItemId::MaterialRope, 1), In(EItemId::IngotSilver, 1), In(EItemId::MaterialLeather, 2), In(EItemId::MaterialSpiderSilk, 1) }, RecipeStation::Anvil);
    AddAt(EItemId::CaptureNetGrass,    1, { In(EItemId::MaterialGrassRope, 4) }, RecipeStation::Workbench);
    AddAt(EItemId::CaptureNetSilk,     1, { In(EItemId::MaterialSpiderSilk, 6) }, RecipeStation::Workbench);
    AddAt(EItemId::CaptureNetRope,     1, { In(EItemId::MaterialRope, 3), In(EItemId::MaterialStick, 2) }, RecipeStation::Workbench);

    // 2027-01-02 剪刀：2 木棍＋2 材料（銅＝工作臺、其餘＝鐵砧，與同材質工具一致）
    {
        struct FShearsRecipe { EItemId Id; EGearMaterial Mat; };
        for (const FShearsRecipe& R : { FShearsRecipe{ EItemId::ToolShearsCopper, EGearMaterial::Copper }, FShearsRecipe{ EItemId::ToolShearsIron, EGearMaterial::Iron },
                                        FShearsRecipe{ EItemId::ToolShearsSilver, EGearMaterial::Silver }, FShearsRecipe{ EItemId::ToolShearsDiamond, EGearMaterial::Diamond } })
            AddAt(R.Id, 1, { In(EItemId::MaterialStick, 2), In(MatItem[(int32)R.Mat], 2) },
                  GearData::Mat(R.Mat).bNeedsAnvil ? RecipeStation::Anvil : RecipeStation::Workbench);
    }
}

const TArray<FRecipeEntry>& FRecipeRegistry::GetAll()
{
    static TArray<FRecipeEntry> Table;
    if (Table.IsEmpty()) Init(Table);
    return Table;
}
