#include "RecipeRegistry.h"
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
    Add(EItemId::MaterialPlank, 4, { In(EItemId::BlockWood, 1) }, false);
    Add(EItemId::MaterialStick, 4, { In(EItemId::MaterialPlank, 1) }, false);
    Add(EItemId::PlaceableWoodWorkbench, 1, { In(EItemId::MaterialPlank, 4) }, false);
    Add(EItemId::WeaponWoodSword, 1, { In(EItemId::MaterialStick, 1), In(EItemId::MaterialPlank, 2) }, true);
    Add(EItemId::ToolBasicAxe,    1, { In(EItemId::MaterialStick, 2), In(EItemId::MaterialPlank, 3) }, true);
    Add(EItemId::ToolBasicPick,   1, { In(EItemId::MaterialStick, 2), In(EItemId::MaterialPlank, 3) }, true);
    Add(EItemId::ToolWoodShovel,  1, { In(EItemId::MaterialStick, 2), In(EItemId::MaterialPlank, 1) }, true);
    Add(EItemId::PlaceableWoodChest, 1, { In(EItemId::MaterialPlank, 8) }, true);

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
    // ⚠ 配方用「輸出物品」當索引（UCraftingPanelWidget::OnCardClicked 取第一個符合的），所以同一個輸出只能有一條；
    //   「木炭或煤炭」二選一的配方目前只做木炭版（煤炭做不到，要先把加工面板改成可選配方）。
    // 合成臺
    AddAt(EItemId::PlaceableFurnace, 1, { In(EItemId::BlockStone, 8) }, RecipeStation::Workbench);
    AddAt(EItemId::PlaceableAnvil,   1, { In(EItemId::IngotIron, 5) },  RecipeStation::Workbench);
    // 木炭（熔爐燒木製品；原木、橡木原木）、玻璃（8 沙，熔爐）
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
    // 火把（每次 4 支）、打火石、鐵桶
    AddAt(EItemId::ConsumableTorch, 4, { In(EItemId::MaterialStick, 1), In(EItemId::MaterialCharcoal, 1) }, RecipeStation::None);
    AddAt(EItemId::ToolFlintSteel,  1, { In(EItemId::IngotIron, 1), In(EItemId::MaterialFlint, 1) },        RecipeStation::None);
    AddAt(EItemId::ToolIronBucket,  1, { In(EItemId::IngotIron, 3) }, RecipeStation::Workbench);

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
    static const int32 ToolCount[(int32)EGearTool::Count]  = { 3, 3, 1, 2, 5, 3, 4 };
    static const int32 ArmorCount[(int32)EGearArmor::Count] = { 5, 8, 7, 4 };
    auto Has = [&](EItemId Id) { for (const FRecipeEntry& R : Out) if (R.Output == Id) return true; return false; };
    for (int32 m = 0; m < (int32)EGearMaterial::Count; ++m)
    {
        const EGearMaterial GM = static_cast<EGearMaterial>(m);
        const uint8 St = GearData::Mat(GM).bNeedsAnvil ? RecipeStation::Anvil : RecipeStation::Workbench;
        for (int32 t = 0; t < (int32)EGearTool::Count; ++t)
        {
            const EItemId Id = GearToolId(static_cast<EGearTool>(t), GM);
            if (Has(Id)) continue;
            AddAt(Id, 1, { In(EItemId::MaterialStick, 2), In(MatItem[m], ToolCount[t]) }, St);
        }
        for (int32 a = 0; a < (int32)EGearArmor::Count; ++a)
            AddAt(GearArmorId(static_cast<EGearArmor>(a), GM), 1, { In(MatItem[m], ArmorCount[a]) }, St);
    }
}

const TArray<FRecipeEntry>& FRecipeRegistry::GetAll()
{
    static TArray<FRecipeEntry> Table;
    if (Table.IsEmpty()) Init(Table);
    return Table;
}
