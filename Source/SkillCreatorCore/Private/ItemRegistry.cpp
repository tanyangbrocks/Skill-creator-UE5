#include "ItemRegistry.h"
#include "DiagLog.h"
#include "CaptureModel.h"
#include "GearData.h"

FText WeaponCategoryDisplayName(EWeaponCategory Category)
{
    switch (Category)
    {
    case EWeaponCategory::Sword:   return INVTEXT("劍");
    case EWeaponCategory::Dagger:  return INVTEXT("匕");
    case EWeaponCategory::Blade:   return INVTEXT("刀");
    case EWeaponCategory::Halberd: return INVTEXT("戟");
    case EWeaponCategory::Spear:   return INVTEXT("長槍");
    case EWeaponCategory::Staff:   return INVTEXT("棍");
    case EWeaponCategory::Shield:  return INVTEXT("盾");
    case EWeaponCategory::Dart:    return INVTEXT("鏢");
    case EWeaponCategory::Bow:     return INVTEXT("弓");
    case EWeaponCategory::Hammer:  return INVTEXT("鎚");
    case EWeaponCategory::Whip:    return INVTEXT("鞭");
    case EWeaponCategory::Throw:   return INVTEXT("投擲武器");
    case EWeaponCategory::Fan:     return INVTEXT("扇");
    case EWeaponCategory::Axe:     return INVTEXT("斧");
    case EWeaponCategory::Hoe:     return INVTEXT("鋤");
    case EWeaponCategory::Shovel:  return INVTEXT("鏟");
    case EWeaponCategory::Pickaxe: return INVTEXT("鎬");
    case EWeaponCategory::Drill:   return INVTEXT("鑽");
    case EWeaponCategory::Shears:  return INVTEXT("剪");
    case EWeaponCategory::Saw:     return INVTEXT("鋸");
    case EWeaponCategory::Brush:   return INVTEXT("刷");
    case EWeaponCategory::Gun:     return INVTEXT("槍械");
    default:                       return INVTEXT("");
    }
}

static FItemData MakeBlock(EItemId Id, FText Name, EMaterialType Mat)
{
    FItemData D; D.Id = Id; D.DisplayName = Name;
    D.bIsPlaceable = true; D.PlaceAs = Mat; D.MaxStack = 99999; return D;
}
static FItemData MakeTool(EItemId Id, FText Name, int32 Tier, float Speed)
{
    FItemData D; D.Id = Id; D.DisplayName = Name;
    D.bIsTool = true; D.ToolTier = Tier; D.MiningSpeedMult = Speed; D.MaxStack = 1; return D;
}
static FItemData MakeEquip(EItemId Id, FText Name,
    FName Slot, float Atk, float Def, float Mp)
{
    FItemData D; D.Id = Id; D.DisplayName = Name; D.MaxStack = 1;
    D.EquipSlot = Slot; D.AtkMult = Atk; D.DefFlat = Def; D.MpBonus = Mp; return D;
}
static FItemData MakeMat(EItemId Id, FText Name)
{
    FItemData D; D.Id = Id; D.DisplayName = Name; D.MaxStack = 99999; return D;
}
static FItemData MakeWeapon(EItemId Id, FText Name, float AtkMult)
{
    FItemData D; D.Id = Id; D.DisplayName = Name; D.MaxStack = 1;
    D.bIsWeapon = true; D.AtkMult = AtkMult; return D;
}
// 加上武器類別（可多個）
static FItemData WithWeaponCats(FItemData D, std::initializer_list<EWeaponCategory> Cats)
{
    for (const EWeaponCategory C : Cats) D.WeaponCategories.AddUnique(C);
    return D;
}
static FItemData MakeConsumable(EItemId Id, FText Name)
{
    FItemData D; D.Id = Id; D.DisplayName = Name; D.MaxStack = 99;
    D.bIsConsumable = true; return D;
}
// 可塑形可放置物（吃形狀選單，PlaceAs=tile 材質）；素材兼具 bIsComponent=true（可用於加工）
static FItemData MakeMoldablePlaceable(EItemId Id, FText Name, EMaterialType Mat)
{
    FItemData D = MakeBlock(Id, Name, Mat);
    D.bIsMaterial = true; D.bIsComponent = true; return D;
}
// 不可塑形可放置物（固定 Actor，PlaceAsActor 留待對應 Actor 類別存在時——見物品系統 4——
// 在那邊用 FItemRegistry 的後置註冊補上，這裡先建好其餘欄位）
static FItemData MakeFixturePlaceable(EItemId Id, FText Name)
{
    FItemData D; D.Id = Id; D.DisplayName = Name; D.MaxStack = 1;
    D.bIsPlaceable = true; D.bIsComponent = true; return D;
}
// 工具（類別化：木鏟/木斧/木鎬/石鎬等只對匹配的材質類別加速，見 EToolCategory）
static FItemData MakeCategorizedTool(EItemId Id, FText Name, int32 Tier, float Speed, EToolCategory Cat)
{
    FItemData D = MakeTool(Id, Name, Tier, Speed);
    D.ToolCategory = Cat; return D;
}

void FItemRegistry::Init(TArray<FItemData>& Out)
{
    // 2026-12-25：表格大小涵蓋列舉（< COUNT）與公式產生的工具／裝備區段（到 ItemIdRange::TableSize）；沒用到的格是空的 FItemData（Id＝None）
    const int32 Count = ItemIdRange::TableSize;
    Out.SetNum(Count);

    auto Set = [&](FItemData D) { Out[(int32)D.Id] = MoveTemp(D); };

    // None 佔位
    Set(FItemData{});

    // 方塊
    Set(MakeBlock(EItemId::BlockDirt,  INVTEXT("泥土"),  EMaterialType::Dirt_Dry));
    Set(MakeBlock(EItemId::BlockStone, INVTEXT("圓石"),  EMaterialType::Stone_Cobble));
    // BlockWood 顯示「木板」（2026-12-27 你定：原本顯示「原木」，和 OakLog「橡木原木」撞名；砍樹得到的是 OakLog，
    // 木頭碎片 ×100 合成的是這個木板方塊）。MaterialPlank（加工物）仍顯示「木材」。
    Set(MakeMoldablePlaceable(EItemId::BlockWood, INVTEXT("木板"), EMaterialType::Wood));
    Set(MakeBlock(EItemId::BlockSand,  INVTEXT("沙"),    EMaterialType::Sand));
    Set(MakeBlock(EItemId::BlockAsh,   INVTEXT("灰燼"),  EMaterialType::Ash));

    // 工具（2026-06-23：ToolBasicPick/ToolBasicAxe 對齊規格「木鎬」「木斧」語義並補上 ToolCategory，
    // 不新增重複 ID，避免存檔相容性問題——見 docs/plan-item-crafting-system.md §九 開放問題 Q1）
    Set(WithWeaponCats(MakeCategorizedTool(EItemId::ToolBasicPick, INVTEXT("木鎬"), 1, 2.5f, EToolCategory::Pickaxe), { EWeaponCategory::Pickaxe }));
    Set(WithWeaponCats(MakeCategorizedTool(EItemId::ToolBasicAxe,  INVTEXT("木斧"), 0, 2.0f, EToolCategory::Axe), { EWeaponCategory::Axe }));
    Set(WithWeaponCats(MakeCategorizedTool(EItemId::ToolIronPick,  INVTEXT("鐵鎬"), 2, 3.5f, EToolCategory::Pickaxe), { EWeaponCategory::Pickaxe }));
    Set(WithWeaponCats(MakeCategorizedTool(EItemId::ToolWoodShovel, INVTEXT("木鏟"), 0, 2.0f, EToolCategory::Shovel), { EWeaponCategory::Shovel }));
    Set(WithWeaponCats(MakeCategorizedTool(EItemId::ToolStonePick,  INVTEXT("石鎬"), 1, 3.0f, EToolCategory::Pickaxe), { EWeaponCategory::Pickaxe }));

    // 裝備（5 欄：頭盔/鎧甲/褲子/鞋子/飾品，對應 FEquipmentSlotRegistry；武器不佔裝備欄）
    Set(MakeEquip(EItemId::EquipLeatherArmor,  INVTEXT("皮革護甲"), TEXT("Armor"),     1.0f, 2.5f, 0.f));
    Set(MakeEquip(EItemId::EquipAmulet,        INVTEXT("護符"),     TEXT("Accessory"), 1.0f, 0.f, 30.f));
    Set(MakeEquip(EItemId::EquipLeatherHelmet, INVTEXT("皮革頭盔"), TEXT("Helmet"),    1.0f, 1.f, 0.f));
    Set(MakeEquip(EItemId::EquipLeatherPants,  INVTEXT("皮革褲子"), TEXT("Pants"),     1.0f, 1.f, 0.f));
    Set(MakeEquip(EItemId::EquipLeatherBoots,  INVTEXT("皮革鞋子"), TEXT("Boots"),     1.0f, 1.f, 0.f));

    // 武器（規格「★武器」：攻擊力 = 力量 × AtkMult，不佔裝備欄。
    // EquipBasicSword 原本佔用 Weapon 裝備欄，現改成跟新武器同一套 bIsWeapon 機制）
    Set(WithWeaponCats(MakeWeapon(EItemId::EquipBasicSword,  INVTEXT("基礎劍"), 1.3f), { EWeaponCategory::Sword }));
    // 木劍：2026-12-27 起用自己的佔位模型 /Game/Items/SM_WeaponWoodSword（慣例路徑），不再借用魔劍
    Set(WithWeaponCats(MakeWeapon(EItemId::WeaponWoodSword, INVTEXT("木劍"), 1.0f), { EWeaponCategory::Sword }));
    Set(WithWeaponCats(MakeWeapon(EItemId::WeaponStoneSword, INVTEXT("石劍"),   1.3f), { EWeaponCategory::Sword }));

    // 素材（可塑形可放置物，吃形狀選單；同時 bIsComponent=true 可用於加工）
    Set(MakeMoldablePlaceable(EItemId::MaterialPlank, INVTEXT("木材"), EMaterialType::Wood));
    Set(MakeMat(EItemId::MaterialStick, INVTEXT("木棍")));  // 木棍本身不可放置，純加工素材

    // 可放置物（不可塑形：木寶箱/木工作臺，PlaceAsActor 在物品系統 4 補上對應 Actor 類別）
    Set(MakeFixturePlaceable(EItemId::PlaceableWoodChest,     INVTEXT("木寶箱")));
    Set(MakeFixturePlaceable(EItemId::PlaceableWoodWorkbench, INVTEXT("木工作臺")));
    Set(MakeFixturePlaceable(EItemId::PlaceableBed,           INVTEXT("床")));

    // 道具（消耗品，左鍵使用）
    { FItemData Berry = MakeConsumable(EItemId::ConsumableBerry, INVTEXT("野莓")); Berry.bIsFood = true; Berry.FoodSatiety = 6.f; Set(MoveTemp(Berry)); }   // 食物類

    // 樹木產物（W-A）
    Set(MakeMoldablePlaceable(EItemId::OakLog,    INVTEXT("橡木原木"), EMaterialType::Wood));
    Set(MakeMoldablePlaceable(EItemId::FallenLeaf,INVTEXT("落葉"),     EMaterialType::FallenLeaf));
    Set(MakeMat(EItemId::OakSapling, INVTEXT("橡木樹苗")));
    { FItemData Fruit = MakeConsumable(EItemId::OakFruit, INVTEXT("橡木果實")); Fruit.bIsFood = true; Fruit.FoodSatiety = 8.f; Set(MoveTemp(Fruit)); }   // 食物類

    // 地表植物（W-G）
    Set(MakeMat(EItemId::Weed, INVTEXT("雜草")));  // Entity 採集掉落，不可放置

    // 礦石原材料（J-3：OreCoal/Copper/Iron/Magic 可放回地圖重建礦脈，Godot ItemRegistry.cs:41-44）
    Set(MakeBlock(EItemId::OreCoal,         INVTEXT("煤炭"),   EMaterialType::Ore_Coal));
    Set(MakeBlock(EItemId::OreCopperRaw,    INVTEXT("生銅礦"), EMaterialType::Ore_Copper));
    Set(MakeBlock(EItemId::OreIronRaw,      INVTEXT("生鐵礦"), EMaterialType::Ore_Iron));
    Set(MakeMat(EItemId::OreGoldRaw,        INVTEXT("生金礦")));  // UE5 擴充，無 Godot 對應，保持不可放置
    Set(MakeBlock(EItemId::OreMagicCrystal, INVTEXT("魔晶石"), EMaterialType::Ore_MagicCrystal));

    // 材質碎片
    Set(MakeMat(EItemId::FragmentDirt,         INVTEXT("土塊碎片")));
    Set(MakeMat(EItemId::FragmentStone,        INVTEXT("石塊碎片")));
    Set(MakeMat(EItemId::FragmentSand,         INVTEXT("沙礫碎片")));
    Set(MakeMat(EItemId::FragmentWood,         INVTEXT("木屑碎片")));
    Set(MakeMat(EItemId::FragmentAsh,          INVTEXT("灰燼碎片")));
    Set(MakeMat(EItemId::FragmentCoal,         INVTEXT("煤炭碎片")));
    Set(MakeMat(EItemId::FragmentCopper,       INVTEXT("銅礦碎片")));
    Set(MakeMat(EItemId::FragmentIron,         INVTEXT("鐵礦碎片")));
    Set(MakeMat(EItemId::FragmentMagicCrystal, INVTEXT("魔晶碎片")));

    // ══ 2026-12-25 地形材質與物品擴充（設定：docs/設定-地形材質與物品.md §八）══
    auto SetMass = [&](EItemId Id, float Mass) { Out[(int32)Id].Mass = Mass; };
    Set(MakeBlock(EItemId::OreTinRaw,      INVTEXT("生錫礦"),   EMaterialType::Ore_Tin));       SetMass(EItemId::OreTinRaw, 7.3f);
    Set(MakeBlock(EItemId::OreLeadRaw,     INVTEXT("生鉛礦"),   EMaterialType::Ore_Lead));      SetMass(EItemId::OreLeadRaw, 11.3f);
    Set(MakeBlock(EItemId::OreSilverRaw,   INVTEXT("生銀礦"),   EMaterialType::Ore_Silver));    SetMass(EItemId::OreSilverRaw, 10.5f);
    Set(MakeBlock(EItemId::OreTungstenRaw, INVTEXT("生鎢礦"),   EMaterialType::Ore_Tungsten));  SetMass(EItemId::OreTungstenRaw, 19.3f);
    Set(MakeBlock(EItemId::OrePlatinumRaw, INVTEXT("生鉑金礦"), EMaterialType::Ore_Platinum));  SetMass(EItemId::OrePlatinumRaw, 21.5f);
    Set(MakeBlock(EItemId::OreDiamond,     INVTEXT("鑽石"),     EMaterialType::Ore_Diamond));   SetMass(EItemId::OreDiamond, 3.5f);
    Set(MakeBlock(EItemId::OreSulfur,      INVTEXT("硫磺"),     EMaterialType::Ore_Sulfur));    SetMass(EItemId::OreSulfur, 2.0f);
    Set(MakeBlock(EItemId::OreMagnetite,   INVTEXT("磁鐵礦"),   EMaterialType::Ore_Magnetite)); SetMass(EItemId::OreMagnetite, 5.2f);
    Set(MakeBlock(EItemId::BlockObsidian,  INVTEXT("黑曜石"),   EMaterialType::Obsidian));
    Set(MakeBlock(EItemId::BlockBrick,     INVTEXT("燒磚"),     EMaterialType::Brick));
    Set(MakeBlock(EItemId::BlockSandstone, INVTEXT("砂岩"),     EMaterialType::Sandstone));
    Set(MakeBlock(EItemId::BlockPermafrost,INVTEXT("永凍土"),   EMaterialType::Permafrost));
    Set(MakeBlock(EItemId::BlockAncientStone, INVTEXT("古岩"),  EMaterialType::Ancient_Stone));
    Set(MakeBlock(EItemId::BlockGravel,    INVTEXT("礫石"),     EMaterialType::Gravel));
    Set(MakeBlock(EItemId::MaterialGlass,  INVTEXT("玻璃"),     EMaterialType::Glass));          // 玻璃素材放置成玻璃塊
    Set(MakeMat(EItemId::IngotCopper,   INVTEXT("銅錠")));   SetMass(EItemId::IngotCopper, 8.9f);
    Set(MakeMat(EItemId::IngotTin,      INVTEXT("錫錠")));   SetMass(EItemId::IngotTin, 7.3f);
    Set(MakeMat(EItemId::IngotIron,     INVTEXT("鐵錠")));   SetMass(EItemId::IngotIron, 7.9f);
    Set(MakeMat(EItemId::IngotLead,     INVTEXT("鉛錠")));   SetMass(EItemId::IngotLead, 11.3f);
    Set(MakeMat(EItemId::IngotSilver,   INVTEXT("銀錠")));   SetMass(EItemId::IngotSilver, 10.5f);
    Set(MakeMat(EItemId::IngotTungsten, INVTEXT("鎢錠")));   SetMass(EItemId::IngotTungsten, 19.3f);
    Set(MakeMat(EItemId::IngotGold,     INVTEXT("金錠")));   SetMass(EItemId::IngotGold, 19.3f);
    Set(MakeMat(EItemId::IngotPlatinum, INVTEXT("鉑金錠"))); SetMass(EItemId::IngotPlatinum, 21.5f);
    Set(MakeMat(EItemId::MaterialCharcoal, INVTEXT("木炭")));
    Set(MakeMat(EItemId::MaterialFlint,    INVTEXT("燧石")));  SetMass(EItemId::MaterialFlint, 0.05f);
    {   // 打火石：使用時點燃（功能見 ASkillCreatorCharacter 的使用流程；不限耐久）
        FItemData D; D.Id = EItemId::ToolFlintSteel; D.DisplayName = INVTEXT("打火石"); D.MaxStack = 1; D.bIsConsumable = true; Set(MoveTemp(D));   // 用 bIsConsumable 走「左鍵使用」路線，但 UseConsumable 對它不消耗
    }
    Set(MakeBlock(EItemId::ConsumableTorch, INVTEXT("火把"), EMaterialType::Torch));   // 放置成可穿越、亮度 14 的火把格；遇水熄滅
    Set(MakeFixturePlaceable(EItemId::PlaceableFurnace, INVTEXT("熔爐")));
    Set(MakeFixturePlaceable(EItemId::PlaceableAnvil,   INVTEXT("鐵砧")));
    {
        FItemData D; D.Id = EItemId::ToolIronBucket;  D.DisplayName = INVTEXT("鐵桶");   D.MaxStack = 1; Set(MoveTemp(D));
        D = FItemData(); D.Id = EItemId::ToolWaterBucket; D.DisplayName = INVTEXT("水桶");   D.MaxStack = 1; Set(MoveTemp(D));
        D = FItemData(); D.Id = EItemId::ToolLavaBucket;  D.DisplayName = INVTEXT("岩漿桶"); D.MaxStack = 1; Set(MoveTemp(D));
    }

    Set(MakeBlock(EItemId::BlockSnow,       INVTEXT("雪塊"),   EMaterialType::Snow));
    Set(MakeBlock(EItemId::BlockIce,        INVTEXT("冰塊"),   EMaterialType::Ice));   SetMass(EItemId::BlockIce, 0.92f);   // 放置後仍是冰，遇熱融化（現象系統）
    Set(MakeBlock(EItemId::BlockRedClay,    INVTEXT("紅土"),   EMaterialType::Red_Clay));
    Set(MakeBlock(EItemId::BlockMoss,       INVTEXT("苔蘚"),   EMaterialType::Moss));
    Set(MakeBlock(EItemId::BlockGlowFungus, INVTEXT("螢光菌"), EMaterialType::Glow_Fungus));
    {
        FItemData D; D.Id = EItemId::ToolMudBucket; D.DisplayName = INVTEXT("泥桶"); D.MaxStack = 1; Set(MoveTemp(D));
    }
    Set(MakeBlock(EItemId::MaterialCrystal,   INVTEXT("水晶"),   EMaterialType::Crystal));
    Set(MakeMat(EItemId::MaterialSpiderSilk,  INVTEXT("蛛絲")));
    Set(MakeBlock(EItemId::BlockLimestone,    INVTEXT("石灰岩"), EMaterialType::Limestone));
    Set(MakeMat(EItemId::FragmentCrystal,     INVTEXT("水晶碎片")));
    // 2026-12-27 無用材料的用途（質量為【我補的】kg）
    Set(MakeMat(EItemId::MaterialGrassRope,   INVTEXT("草繩")));       SetMass(EItemId::MaterialGrassRope, 0.05f);
    Set(MakeMat(EItemId::MaterialRope,        INVTEXT("繩索")));       SetMass(EItemId::MaterialRope, 0.1f);
    Set(MakeMat(EItemId::MaterialBottle,      INVTEXT("玻璃瓶")));     SetMass(EItemId::MaterialBottle, 0.2f);
    Set(MakeMat(EItemId::MaterialGunpowder,   INVTEXT("火藥")));       SetMass(EItemId::MaterialGunpowder, 0.1f);
    { FItemData Bomb = MakeConsumable(EItemId::ConsumableBomb, INVTEXT("炸藥")); Bomb.Mass = 0.5f; Set(MoveTemp(Bomb)); }   // 左鍵丟出，3 秒後小爆炸
    Set(MakeMat(EItemId::MaterialHide,        INVTEXT("獸皮")));       SetMass(EItemId::MaterialHide, 0.5f);
    Set(MakeMat(EItemId::MaterialLeather,     INVTEXT("皮革")));       SetMass(EItemId::MaterialLeather, 0.3f);
    Set(MakeBlock(EItemId::BlockCrystalLamp,  INVTEXT("魔晶燈"),     EMaterialType::Crystal_Lamp));  SetMass(EItemId::BlockCrystalLamp, 2.6f);
    Set(MakeMat(EItemId::FragmentLimestone,   INVTEXT("石灰岩碎片")));
    // 新材質碎片（不可放置的合成原料；100 個合回 1 個，見 RecipeRegistry）
    struct FFrag { EItemId Id; const TCHAR* Name; };
    static const FFrag Frags[] = {
        { EItemId::FragmentTin, TEXT("錫礦碎片") }, { EItemId::FragmentLead, TEXT("鉛礦碎片") }, { EItemId::FragmentSilver, TEXT("銀礦碎片") },
        { EItemId::FragmentTungsten, TEXT("鎢礦碎片") }, { EItemId::FragmentPlatinum, TEXT("鉑金礦碎片") }, { EItemId::FragmentDiamond, TEXT("鑽石碎片") },
        { EItemId::FragmentSulfur, TEXT("硫磺碎片") }, { EItemId::FragmentMagnetite, TEXT("磁鐵礦碎片") }, { EItemId::FragmentObsidian, TEXT("黑曜石碎片") },
        { EItemId::FragmentBrick, TEXT("燒磚碎片") }, { EItemId::FragmentSandstone, TEXT("砂岩碎片") }, { EItemId::FragmentPermafrost, TEXT("永凍土碎片") },
        { EItemId::FragmentAncientStone, TEXT("古岩碎片") }, { EItemId::FragmentGravel, TEXT("礫石碎片") }, { EItemId::FragmentGlass, TEXT("玻璃碎片") },
        { EItemId::FragmentSnow, TEXT("雪碎片") }, { EItemId::FragmentRedClay, TEXT("紅土碎片") }, { EItemId::FragmentMoss, TEXT("苔蘚碎片") },
        { EItemId::FragmentGlowFungus, TEXT("螢光菌碎片") }, { EItemId::FragmentIce, TEXT("冰碎片") },
    };
    for (const FFrag& F : Frags) Set(MakeMat(F.Id, FText::FromString(F.Name)));

    // ══ 2026-12-25：材質做成的整套工具與四件裝備（資料表見 GearData.h；數值全是我補的待確認）══
    // 17 材質 × 7 工具（鎬斧鏟鋤鑽鋸錘）＋ 4 裝備（頭盔鎧甲褲子鞋子）。
    // 既有五件（木鎬、石鎬、鐵鎬、木斧、木鏟）保留原資料，只補上採集力欄位。
    for (int32 m = 0; m < (int32)EGearMaterial::Count; ++m)
    {
        const EGearMaterial GM = static_cast<EGearMaterial>(m);
        const FGearMatInfo& Info = GearData::Mat(GM);
        for (int32 t = 0; t < (int32)EGearTool::Count; ++t)
        {
            const EGearTool GT = static_cast<EGearTool>(t);
            const EItemId Id = GearToolId(GT, GM);
            const bool bLegacy = (int32)Id < (int32)EItemId::COUNT;      // 沿用舊 ID 的五件
            FItemData D;
            D.Id = Id;
            D.DisplayName = FText::FromString(FString(Info.Prefix) + GearData::ToolName(GT));
            D.bIsTool = true;
            D.MaxStack = 1;
            D.MiningSpeedMult = Info.Speed;
            D.MiningEfficiency = GearData::Efficiency(GM);   // 2027-01-02：挖掘效率
            D.Mass = GearData::ToolMass(GM);
            // 鎬與鑽沿用舊的「工具階」判定（鎬力判定還沒接）：<0.5→1、<0.7→2、其餘 3；斧、鏟、鋤、鋸、錘維持 0
            D.ToolTier = (GT == EGearTool::Pickaxe || GT == EGearTool::Drill)
                ? (Info.Power < 0.5f ? 1 : (Info.Power < 0.7f ? 2 : 3)) : 0;
            switch (GT)
            {
            case EGearTool::Pickaxe: D.ToolCategory = EToolCategory::Pickaxe; D.WeaponCategories.Add(EWeaponCategory::Pickaxe); D.PickPower  = Info.Power; break;
            case EGearTool::Axe:     D.ToolCategory = EToolCategory::Axe;     D.WeaponCategories.Add(EWeaponCategory::Axe);     D.AxePower   = Info.Power; break;
            case EGearTool::Shovel:  D.ToolCategory = EToolCategory::Shovel;  D.WeaponCategories.Add(EWeaponCategory::Shovel);  break;
            case EGearTool::Hoe:     D.ToolCategory = EToolCategory::Hoe;     D.WeaponCategories.Add(EWeaponCategory::Hoe);     break;
            case EGearTool::Drill:   D.ToolCategory = EToolCategory::Drill;   D.WeaponCategories.Add(EWeaponCategory::Drill);   D.DrillPower = Info.Power; break;
            case EGearTool::Saw:     D.ToolCategory = EToolCategory::Saw;     D.WeaponCategories.Add(EWeaponCategory::Saw);     break;
            case EGearTool::Hammer:  D.ToolCategory = EToolCategory::Hammer;  break;     // 工具的錘 ≠ 武器類別的鎚
            case EGearTool::Sword:   // G4：劍是武器（不是採集工具）；舊 ID 的木劍、石劍保留原資料
                D.bIsTool = false; D.MiningSpeedMult = 1.f; D.bIsWeapon = true; D.AtkMult = GearData::SwordAtkMult(GM);
                D.WeaponCategories.Add(EWeaponCategory::Sword); break;            default: break;
            }
            if (bLegacy)
            {
                // 保留原有資料，只補採集力
                FItemData& Old = Out[(int32)Id];
                Old.PickPower = D.PickPower; Old.AxePower = D.AxePower; Old.DrillPower = D.DrillPower;
                if (Old.bIsTool) Old.MiningEfficiency = D.MiningEfficiency;   // 2027-01-02：沿用舊 ID 的工具也補上挖掘效率
            }
            else Set(MoveTemp(D));
        }
        for (int32 a = 0; a < (int32)EGearArmor::Count; ++a)
        {
            const EGearArmor GA = static_cast<EGearArmor>(a);
            FItemData D = MakeEquip(GearArmorId(GA, GM),
                FText::FromString(FString(Info.Prefix) + GearData::ArmorName(GA)),
                FName(GearData::ArmorSlot(GA)), 1.0f, GearData::ArmorDefense(GA, GM), GearData::ArmorMpBonus(GA, GM));
            D.Mass = GearData::ArmorMass(GA, GM);
            Set(MoveTemp(D));
        }
    }

    // 2027-01-02 捕捉道具 6 件（捆繩 3、網 3）：消耗品，左鍵沿準心丟出；力在 CaptureModel.h 的捕捉道具表
    {
        struct FCap { EItemId Id; const char* Dev; float Mass; };
        static const FCap List[] = {
            { EItemId::CaptureRopeHemp, "rope_hemp", 0.4f }, { EItemId::CaptureRopeLeather, "rope_leather", 0.5f }, { EItemId::CaptureRopeSilver, "rope_silver", 0.5f },
            { EItemId::CaptureNetGrass, "net_grass", 0.2f }, { EItemId::CaptureNetSilk, "net_silk", 0.15f }, { EItemId::CaptureNetRope, "net_rope", 0.4f },
        };
        for (const FCap& C : List)
        {
            const Capture::FDevice* Dev = Capture::FindDevice(C.Dev);
            if (!Dev) { SC_EXIT(CoreExit, "FItemRegistry::Init", "Dev"); continue; }
            FItemData D;
            D.Id = C.Id; D.DisplayName = FText::FromString(UTF8_TO_TCHAR(Dev->Name.c_str()));
            D.MaxStack = 20; D.bIsConsumable = true; D.Mass = C.Mass;
            D.CaptureDeviceId = FName(UTF8_TO_TCHAR(C.Dev));
            Set(MoveTemp(D));
        }
    }

    // 2027-01-02 剪刀：4 件獨立物品（銅、鐵、銀、鑽石）；採集力 0（不挖岩礦），只對樹葉、蛛網有專用匹配（MiningModel.h 的 DefaultOverrides）
    {
        struct FShears { EItemId Id; const TCHAR* Name; EGearMaterial Mat; };
        static const FShears List[] = {
            { EItemId::ToolShearsCopper,  TEXT("銅剪"),   EGearMaterial::Copper },
            { EItemId::ToolShearsIron,    TEXT("鐵剪"),   EGearMaterial::Iron },
            { EItemId::ToolShearsSilver,  TEXT("銀剪"),   EGearMaterial::Silver },
            { EItemId::ToolShearsDiamond, TEXT("鑽石剪"), EGearMaterial::Diamond },
        };
        for (const FShears& S : List)
        {
            FItemData D;
            D.Id = S.Id; D.DisplayName = FText::FromString(S.Name);
            D.bIsTool = true; D.MaxStack = 1; D.ToolCategory = EToolCategory::Shears;
            D.MiningSpeedMult = GearData::Mat(S.Mat).Speed;
            D.MiningEfficiency = GearData::Efficiency(S.Mat);
            D.Mass = GearData::ToolMass(S.Mat) * 0.5f;
            Set(MoveTemp(D));
        }
    }
}

TArray<FItemData>& FItemRegistry::GetMutableTable()
{
    static TArray<FItemData> Table;
    if (Table.IsEmpty()) Init(Table);
    return Table;
}

const FItemData& FItemRegistry::Get(EItemId Id)
{
    TArray<FItemData>& Table = GetMutableTable();
    int32 Idx = (int32)Id;
    return (Idx >= 0 && Idx < Table.Num()) ? Table[Idx] : Table[0];
}

void FItemRegistry::SetPlaceAsActor(EItemId Id, TSubclassOf<AActor> ActorClass)
{
    TArray<FItemData>& Table = GetMutableTable();
    int32 Idx = (int32)Id;
    if (Idx >= 0 && Idx < Table.Num())
    {
        Table[Idx].PlaceAsActor = ActorClass;
        Table[Idx].bIsPlaceable = true;
    }
}
