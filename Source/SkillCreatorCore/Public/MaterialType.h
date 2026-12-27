#pragma once
#include "CoreMinimal.h"
#include "MaterialType.generated.h"

// Tile 的 gameplay 分類（決定資料流向，M-10 雙軌制的基礎）
UENUM(BlueprintType)
enum class ETileCategory : uint8
{
    // 實心碰撞 tile（石頭/城牆/技能護盾）
    // → CPU authoritative，變更後即時推 GPU
    GameplayBlock   UMETA(DisplayName="Gameplay Block"),

    // 純視覺 CA 擴散（煙霧/裝飾水流）
    // → GPU 模擬，async readback 允許 ≤1 幀延遲
    VisualCA        UMETA(DisplayName="Visual CA"),
};

// 材質 ID（查表用；FTileCell.MaterialID 存的是此值）
UENUM(BlueprintType)
enum class EMaterialType : uint8
{
    Air           = 0,
    Stone_Cobble  = 1,   // 圓石（石頭唯一當前子類型，舊 Stone ID 保留以對齊存檔）
    Dirt_Dry      = 2,   // 乾泥（泥土唯一當前子類型，舊 Dirt ID 保留以對齊存檔）
    Grass         = 3,
    Sand          = 4,
    Water         = 5,
    Lava          = 6,
    Wood          = 7,
    Leaves        = 8,
    Ore_Iron        =  9,
    Ore_Gold        = 10,
    Fire            = 11,  // Gas（CA 模擬）；CA_State = 倒計時 30-90 frames
    Steam           = 12,  // Gas（CA 模擬）；CA_State = 倒計時 60-120 frames
    Ash             = 13,  // Static（燃燒殘留）
    Ore_Coal        = 14,  // Static + Flammable（可燃礦石）
    Ore_Copper      = 15,  // Static
    Ore_MagicCrystal= 16,  // Static
    // 不可塑形可放置物的占位 tile（寶箱/工作臺等 PlacedFixtureActor 腳下格，純粹標記占用，
    // 不可採、不影響 Greedy Meshing 顯示——Actor 自己有 mesh，見 docs/plan-item-crafting-system.md §六）
    Fixture         = 17,
    FallenLeaf      = 18,  // 落葉 tile（可放置可塑形；EItemId::FallenLeaf 物品放回地面即此材質）
    // 2026-12-25（元素反應補完用；docs/設定-元素作用與克制.md §九；程式未編譯）
    Ice             = 19,  // 冰（Static；Water 的 FreezeToMaterial、Melt 回 Water；表面很滑）
    Mist            = 20,  // 霧氣（Gas；濃霧反應；接觸＝視線遮蔽：霧）
    Miasma          = 21,  // 瘴氣（Gas；腐化、毒瘴、磷光等；接觸＝中毒）
    Wood_Rotten     = 22,  // 腐木（Static；腐化、朽木；可燃）
    // 2026-12-25（地形材質與物品擴充；docs/設定-地形材質與物品.md；程式未編譯）
    Ore_Tin         = 23,  // 錫礦（鎬力 30%）
    Ore_Lead        = 24,  // 鉛礦（40%）
    Ore_Silver      = 25,  // 銀礦（50%）
    Ore_Tungsten    = 26,  // 鎢礦（50%）
    Ore_Platinum    = 27,  // 鉑金礦（60%）
    Ore_Diamond     = 28,  // 鑽石礦（70%）
    Ore_Sulfur      = 29,  // 硫磺礦（10%）
    Ore_Magnetite   = 30,  // 磁鐵礦（45%）
    Obsidian        = 31,  // 黑曜石（70%）
    Brick           = 32,  // 燒磚（20%）
    Sandstone       = 33,  // 砂岩（20%）
    Permafrost      = 34,  // 永凍土（20%）
    Ancient_Stone   = 35,  // 古岩（60%）
    Gravel          = 36,  // 礫石（粉末）
    Glass           = 37,  // 玻璃塊
    // 2026-12-25 第二批（半流體、雪、紅土、苔蘚、螢光菌、靜水、火把格）
    Snow            = 38,  // 雪（Static；火元素命中變水；移速 0.8、滑 0.3）
    Red_Clay        = 39,  // 紅土（Static；火元素命中燒成燒磚）
    Mud             = 40,  // 泥（半流體：黏度 0.95、流速 0.10；晾乾→乾泥；鐵桶可撈）
    Moss            = 41,  // 苔蘚（Static，可燃）
    Glow_Fungus     = 42,  // 螢光菌（Static，亮度 6）
    Water_Still     = 43,  // 靜水（流速 0、黏度 0 的水；湖泊用；旁邊挖開或有流水碰到就變回 Water；鐵桶只能撈它）
    Torch           = 44,  // 火把格（可穿越、亮度 14；遇水熄滅）
    // 2026-12-25 群系用（櫻花木森林）
    Wood_Cherry     = 45,  // 櫻花木（同 Wood 的欄位，顏色偏粉）
    Leaves_Cherry   = 46,  // 櫻花葉（同 Leaves，粉紅半透明）
    // 2026-12-25 洞窟結構用（P4-5）
    Crystal         = 47,  // 水晶（光元素、亮度 8、半透明、易碎）
    Cobweb          = 48,  // 蛛網（可穿越、黏滯、可燃）
    Stalactite      = 49,  // 鐘乳石（易碎；破壞留礫石）
    Limestone       = 50,  // 石灰岩（石類）
    Crystal_Lamp    = 51,  // 魔晶燈（水晶＋玻璃做成；亮度 15；2026-12-27）
    // 繼續追加，不要重編已有 ID
    Count    UMETA(Hidden)
};

// 材質的「物理分類」（不同於 ETileCategory 的 gameplay 分類）：
// 工具類別（EToolCategory，ItemData.h）要跟這個比對才給 MiningSpeedMult 加成
// （docs/plan-item-crafting-system.md §四：木鏟只加速挖土/木斧只加速木製品/木鎬只加速石頭礦物）
UENUM(BlueprintType)
enum class EMaterialCategory : uint8
{
    None,
    Soil,
    Wood,
    Stone,
    Ore,
};

// Tile 資料單元：純 POD，背景 thread FArchive 序列化安全
// ⚠️ 禁止加 UObject 指標、FString、或任何需要 GC 的欄位
struct FTileCell
{
    uint8 MaterialID = 0;    // EMaterialType（查表取 UMaterialInstanceDynamic* 在 Game Thread）
    uint8 CA_State   = 0;    // CA 模擬狀態（流體、煙霧等）
    uint8 Category   = 0;    // ETileCategory（GameplayBlock / VisualCA）
    uint8 Flags      = 0;    // bit 0 = dirty, bit 1 = occupied, 其餘預留
    uint8 Variant    = 0;    // 0-255，微小色差用（Godot TileCell.cs:8）；生成時隨機指派
};
static_assert(sizeof(FTileCell) == 5, "FTileCell must be 5 bytes for cache efficiency");
