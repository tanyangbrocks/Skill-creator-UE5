#include "MaterialRegistry.h"
#include "DiagLog.h"

using E  = ESkillElementType;
using P  = EPhysicsCategory;
using I  = EItemId;
using M  = EMaterialType;
using EC = EContactEffect;

// 材質資料表（與 EMaterialType 一一對應，依 ID 順序）
// 欄位順序（前 16）：Physics, Density, bFlammable, BurnMin, BurnMax, NativeElement,
//   bIsMineable, Hardness, RequiredToolTier, BlastResistance, MagicResistance, Opacity,
//   FragmentItem, bIsTransparent, Category, Brittleness
// 欄位順序（Plan-MP 新增 17-35）：
//   AutoignitionTemp, MeltToMaterial, FreezeToMaterial, ElectricalConductivity, LuminanceLevel,
//   LiquidFlowSpeed, LiquidViscosity, GasUpwardSpeed, GasHorizontalSpeed, GasLifetime,
//   BreakToMaterial, ContactEffect, SpeedFactor, Stickyness, Slippery,
//   Restitution, JumpFactor, PlatformType, DangerFlags
// 省略尾端欄位 = 使用 struct 預設值
// Density 說明：Sand=6.0f 為 CA 排擠比例尺（非現實密度）；其餘材質使用現實相對密度（水=1.0）
static const FMaterialData GMatData[] =
{
    // ID  0 — Air（全預設）
    { P::Empty,  0.f,  false, 0,   0,   E::None,  false, 0.f,  0, 0.f,  0.f,  0,   I::None },

    // ID  1 — Stone_Cobble（圓石）
    // Density 2.5（現實花崗岩）；ElecCond 0.05（微導電）；Restitution 0.02
    { P::Static, 2.5f, false, 0,   0,   E::Earth, true,  3.f,  1, 2.f,  0.5f, 255, I::FragmentStone, false, EMaterialCategory::Stone, 1.2f,
      -1.f, M::Air, M::Air, 0.05f },

    // ID  2 — Dirt_Dry（乾泥）
    // Density 1.3；Restitution 0.02（些微緩衝）
    { P::Static, 1.3f, false, 0,   0,   E::Earth, true,  1.f,  0, 0.5f, 0.f,  255, I::FragmentDirt,  false, EMaterialCategory::Soil,  0.5f,
      -1.f, M::Air, M::Air, 0.f, 0, 1.0f, 0.f, 1.0f, 1.0f, 0, M::Air, EC::None, 1.0f, 0.f, 0.f, 0.02f },

    // ID  3 — Grass
    // Density 1.0；AutoIgn 180°C；Restitution 0.05（草皮緩衝）
    { P::Static, 1.0f, false, 0,   0,   E::Wood,  true,  1.f,  0, 0.5f, 0.f,  255, I::FragmentDirt,  false, EMaterialCategory::Soil,  0.5f,
      180.f, M::Air, M::Air, 0.f, 0, 1.0f, 0.f, 1.0f, 1.0f, 0, M::Air, EC::None, 1.0f, 0.f, 0.f, 0.05f },

    // ID  4 — Sand（Godot MaterialRegistry.cs:31 Density=6.0f > Water → 沙沉入水成立；保持 CA 比例尺）
    { P::Powder, 6.0f, false, 0,   0,   E::Earth, true,  0.5f, 0, 0.2f, 0.f,  255, I::FragmentSand,  false, EMaterialCategory::Soil,  0.4f },

    // ID  5 — Water（H-6：Opacity 140 + bIsTransparent；Godot MaterialRegistry.cs:16-17）
    // ElecCond 0.8；FreezeToMaterial=Ice（2026-12-25 冰材質建立）；Stickyness 0.3
    { P::Liquid, 1.0f, false, 0,   0,   E::Water, false, 0.f,  0, 0.f,  0.2f, 140, I::None,          true,  EMaterialCategory::None,  1.0f,
      -1.f, M::Air, M::Ice, 0.8f, 0, 1.0f, 0.f, 1.0f, 1.0f, 0, M::Air, EC::None, 1.0f, 0.3f },

    // ID  6 — Lava（H-6：Godot 未標 IsTransparent，完全不透明；Godot MaterialRegistry.cs:18-19）
    // FreezeToMaterial=Stone_Cobble；LuminanceLevel=15；LiquidFlowSpeed=0.333（Godot TileWorld3D.cs:265 每3幀）
    // LiquidViscosity=0.9；ContactEffect=Burning；Stickyness=0.95；DangerFlags=bit0(Fire)
    { P::Liquid, 3.0f, false, 0,   0,   E::Fire,  false, 0.f,  0, 0.f,  0.5f, 255, I::None,          false, EMaterialCategory::None,  1.0f,
      -1.f, M::Air, M::Stone_Cobble, 0.f, 15,
      0.333f, 0.9f, 1.0f, 1.0f, 0, M::Air,
      EC::Burning, 1.0f, 0.95f, 0.f, 0.f, 1.0f, 0, 0b0001 },

    // ID  7 — Wood（H-5：Godot RequiredToolTier=0 徒手砍樹）
    // Density 0.6（松木）；AutoIgn 250°C；ElecCond 0.01
    { P::Static, 0.6f, true,  80,  200, E::Wood,  true,  1.5f, 0, 0.5f, 0.f,  255, I::FragmentWood,  false, EMaterialCategory::Wood,  0.7f,
      250.f, M::Air, M::Air, 0.01f },

    // ID  8 — Leaves
    // Density 0.3；AutoIgn 180°C
    { P::Static, 0.3f, true,  20,  60,  E::Wood,  true,  0.5f, 0, 0.2f, 0.f,  180, I::FragmentWood,  false, EMaterialCategory::Wood,  0.6f,
      180.f },

    // ID  9 — Ore_Iron
    // Density 7.9（純鐵）；ElecCond 1.0
    { P::Static, 7.9f, false, 0,   0,   E::Metal, true,  4.f,  2, 3.f,  1.f,  255, I::OreIronRaw,    false, EMaterialCategory::Ore,   1.1f,
      -1.f, M::Air, M::Air, 1.0f },

    // ID 10 — Ore_Gold
    // Density 19.3（純金）；ElecCond 0.8
    { P::Static, 19.3f,false, 0,   0,   E::Metal, true,  3.5f, 2, 2.5f, 0.5f, 255, I::OreGoldRaw,    false, EMaterialCategory::Ore,   1.1f,
      -1.f, M::Air, M::Air, 0.8f },

    // ID 11 — Fire（H-6：Opacity 166 + bIsTransparent；Godot MaterialRegistry.cs:20-21）
    // Density 0.001（近似無質量）；LuminanceLevel=13；GasUpward=1.5；GasHorizontal=0.8；DangerFlags=bit0
    { P::Gas,  0.001f, false, 0,   0,   E::Fire,  false, 0.f,  0, 0.f,  0.5f, 166, I::None,          true,  EMaterialCategory::None,  1.0f,
      -1.f, M::Air, M::Air, 0.f, 13,
      1.0f, 0.f, 1.5f, 0.8f, 0, M::Air,
      EC::None, 1.0f, 0.f, 0.f, 0.f, 1.0f, 0, 0b0001 },

    // ID 12 — Steam（H-6：Opacity 89 + bIsTransparent；Godot MaterialRegistry.cs:22-23）
    // Density 0.0006（水蒸氣）；GasUpward=2.0；GasHorizontal=0.6；GasLifetime=240 tick；ContactEffect=FogVision（碰到蒸氣附加視線遮蔽：霧，沸騰反應設定）
    { P::Gas, 0.0006f, false, 0,   0,   E::Water, false, 0.f,  0, 0.f,  0.f,   89, I::None,          true,  EMaterialCategory::None,  1.0f,
      -1.f, M::Air, M::Air, 0.f, 0,
      1.0f, 0.f, 2.0f, 0.6f, 240, M::Air, EC::FogVision },

    // ID 13 — Ash
    // Density 0.3（木灰）；無新欄位非預設值
    { P::Static, 0.3f, false, 0,   0,   E::None,  true,  0.3f, 0, 0.1f, 0.f,  255, I::FragmentAsh,   false, EMaterialCategory::None,  0.3f },

    // ID 14 — Ore_Coal（H-5：Hardness 1.5f）
    // Density 1.4；AutoIgn 400°C
    { P::Static, 1.4f, true,  180, 240, E::Earth, true,  1.5f, 1, 2.f,  0.5f, 255, I::OreCoal,       false, EMaterialCategory::Ore,   1.0f,
      400.f },

    // ID 15 — Ore_Copper
    // Density 8.9（純銅）；ElecCond 1.0
    { P::Static, 8.9f, false, 0,   0,   E::Metal, true,  3.5f, 1, 2.5f, 0.5f, 255, I::OreCopperRaw,  false, EMaterialCategory::Ore,   1.1f,
      -1.f, M::Air, M::Air, 1.0f },

    // ID 16 — Ore_MagicCrystal（H-5：RequiredToolTier=2）
    // Density 2.8；LuminanceLevel=8；Restitution=0.3（彈跳感）
    { P::Static, 2.8f, false, 0,   0,   E::Light, true,  4.5f, 2, 2.f,  3.f,  210, I::OreMagicCrystal,false,EMaterialCategory::Ore,  1.5f,
      -1.f, M::Air, M::Air, 0.f, 8,
      1.0f, 0.f, 1.0f, 1.0f, 0, M::Air,
      EC::None, 1.0f, 0.f, 0.f, 0.3f },

    // ID 17 — Fixture（不可塑形可放置物腳下占位 tile）
    { P::Empty,  0.f,  false, 0,   0,   E::None,  false, 0.f,  0, 0.f,  0.f,  255, I::None },

    // ID 18 — FallenLeaf（落葉 tile）
    // Density 0.2；AutoIgn 180°C
    { P::Static, 0.2f, true,  10,  30,  E::Wood,  true,  0.2f, 0, 0.1f, 0.f,  210, I::FallenLeaf,    false, EMaterialCategory::Wood,  0.6f,
      180.f },

    // ── 2026-12-25 新增（元素反應補完；數值【我補的，待確認】，見 docs/設定-元素作用與克制.md §七之二與 §九）──
    // ID 19 — Ice（冰）：Density 0.92；Melt→Water；Slippery 0.8（很滑）；Brittleness 1.6（易碎）；ElecCond 0.1
    { P::Static, 0.92f, false, 0,   0,   E::Ice,   true,  1.f,  0, 0.3f, 0.2f, 200, I::FragmentIce,   true,  EMaterialCategory::None,  1.6f,
      -1.f, M::Water, M::Air, 0.1f, 0,
      1.0f, 0.f, 1.0f, 1.0f, 0, M::Air,
      EC::None, 1.0f, 0.f, 0.8f, 0.05f },

    // ID 20 — Mist（霧氣）：Gas；Density 0.002；GasLifetime 255（CA_State 為 uint8，上限 255）；接觸＝FogVision
    { P::Gas,  0.002f, false, 0,   0,   E::Water, false, 0.f,  0, 0.f,  0.f,  120, I::None,          true,  EMaterialCategory::None,  1.0f,
      -1.f, M::Air, M::Air, 0.2f, 0,
      1.0f, 0.f, 0.3f, 1.2f, 255, M::Air, EC::FogVision },

    // ID 21 — Miasma（瘴氣）：Gas；Density 0.003；GasLifetime 190；接觸＝中毒；DangerFlags bit2（毒）
    { P::Gas,  0.003f, false, 0,   0,   E::Poison, false, 0.f, 0, 0.f,  0.f,  160, I::None,          true,  EMaterialCategory::None,  1.0f,
      -1.f, M::Air, M::Air, 0.f, 0,
      1.0f, 0.f, 0.2f, 0.8f, 190, M::Air, EC::Poison, 1.0f, 0.f, 0.f, 0.f, 1.0f, 0, 0b0100 },

    // ID 22 — Wood_Rotten（腐木）：Density 0.4；可燃 40~120；AutoIgn 200°C；破壞留灰
    { P::Static, 0.4f, true,  40,  120, E::Poison, true,  0.6f, 0, 0.2f, 0.f,  255, I::FragmentWood,  false, EMaterialCategory::Wood,  1.4f,
      200.f, M::Air, M::Air, 0.f, 0,
      1.0f, 0.f, 1.0f, 1.0f, 0, M::Ash },

    // ── 2026-12-25 地形材質與物品擴充（鎬力在 GetRequiredPickPower；數值【我補的，待確認】）──
    // ID 23 — Ore_Tin（錫礦）：Density 7.3；ElecCond 0.15
    { P::Static, 7.3f, false, 0, 0, E::Metal, true, 3.0f, 1, 2.f, 0.5f, 255, I::FragmentTin, false, EMaterialCategory::Ore, 1.1f, -1.f, M::Air, M::Air, 0.15f },
    // ID 24 — Ore_Lead（鉛礦）：Density 11.3；ElecCond 0.1
    { P::Static, 11.3f, false, 0, 0, E::Metal, true, 2.5f, 1, 2.5f, 0.5f, 255, I::FragmentLead, false, EMaterialCategory::Ore, 1.0f, -1.f, M::Air, M::Air, 0.1f },
    // ID 25 — Ore_Silver（銀礦）：Density 10.5；ElecCond 1.0（超載連得最遠）
    { P::Static, 10.5f, false, 0, 0, E::Metal, true, 3.0f, 2, 2.5f, 0.5f, 255, I::FragmentSilver, false, EMaterialCategory::Ore, 1.1f, -1.f, M::Air, M::Air, 1.0f },
    // ID 26 — Ore_Tungsten（鎢礦）：Density 19.3；抗爆 4
    { P::Static, 19.3f, false, 0, 0, E::Metal, true, 4.5f, 2, 4.f, 0.5f, 255, I::FragmentTungsten, false, EMaterialCategory::Ore, 0.9f, -1.f, M::Air, M::Air, 0.3f },
    // ID 27 — Ore_Platinum（鉑金礦）：Density 21.5
    { P::Static, 21.5f, false, 0, 0, E::Metal, true, 4.0f, 2, 3.f, 0.6f, 255, I::FragmentPlatinum, false, EMaterialCategory::Ore, 1.0f, -1.f, M::Air, M::Air, 0.2f },
    // ID 28 — Ore_Diamond（鑽石礦）：Density 3.5；硬度 5；絕緣
    { P::Static, 3.5f, false, 0, 0, E::Light, true, 5.0f, 3, 4.f, 0.6f, 255, I::FragmentDiamond, false, EMaterialCategory::Ore, 1.3f },
    // ID 29 — Ore_Sulfur（硫磺礦）：可燃（燃燒 120~240）、自燃 250°C、DangerFlags bit2（毒）
    { P::Static, 2.0f, true, 120, 240, E::Fire, true, 1.5f, 1, 1.f, 0.f, 255, I::FragmentSulfur, false, EMaterialCategory::Ore, 1.2f,
      250.f, M::Air, M::Air, 0.f, 0, 1.0f, 0.f, 1.0f, 1.0f, 0, M::Air, EC::None, 1.0f, 0.f, 0.f, 0.f, 1.0f, 0, 0b0100 },
    // ID 30 — Ore_Magnetite（磁鐵礦）：Density 5.2；磁性名單
    { P::Static, 5.2f, false, 0, 0, E::Metal, true, 3.5f, 2, 2.5f, 0.5f, 255, I::FragmentMagnetite, false, EMaterialCategory::Ore, 1.0f, -1.f, M::Air, M::Air, 0.4f },
    // ID 31 — Obsidian（黑曜石）：Density 2.6；硬度 4；抗爆 5；易碎 1.8
    { P::Static, 2.6f, false, 0, 0, E::Earth, true, 4.0f, 3, 5.f, 0.4f, 255, I::FragmentObsidian, false, EMaterialCategory::Stone, 1.8f },
    // ID 32 — Brick（燒磚）：Density 1.9；硬度 2；抗爆 1.5
    { P::Static, 1.9f, false, 0, 0, E::Earth, true, 2.0f, 1, 1.5f, 0.2f, 255, I::FragmentBrick, false, EMaterialCategory::Stone, 1.0f },
    // ID 33 — Sandstone（砂岩）：Density 2.2；硬度 1.5；破壞留沙
    { P::Static, 2.2f, false, 0, 0, E::Earth, true, 1.5f, 1, 1.f, 0.f, 255, I::FragmentSandstone, false, EMaterialCategory::Stone, 1.1f,
      -1.f, M::Air, M::Air, 0.f, 0, 1.0f, 0.f, 1.0f, 1.0f, 0, M::Sand },
    // ID 34 — Permafrost（永凍土）：Density 1.4；硬度 2.5；滑 0.1；火元素命中變乾泥（Melt）
    { P::Static, 1.4f, false, 0, 0, E::Ice, true, 2.5f, 1, 1.5f, 0.2f, 255, I::FragmentPermafrost, false, EMaterialCategory::Stone, 1.2f,
      -1.f, M::Dirt_Dry, M::Air, 0.f, 0, 1.0f, 0.f, 1.0f, 1.0f, 0, M::Air, EC::None, 1.0f, 0.f, 0.1f },
    // ID 35 — Ancient_Stone（古岩）：Density 3.0；硬度 4.5；抗爆 6；魔抗 0.8
    { P::Static, 3.0f, false, 0, 0, E::Earth, true, 4.5f, 3, 6.f, 0.8f, 255, I::FragmentAncientStone, false, EMaterialCategory::Stone, 0.9f },
    // ID 36 — Gravel（礫石）：粉末（受重力）；Density 6.5（CA 比例尺，同沙）；硬度 0.6
    { P::Powder, 6.5f, false, 0, 0, E::Earth, true, 0.6f, 0, 0.3f, 0.f, 255, I::FragmentGravel, false, EMaterialCategory::Soil, 0.5f },
    // ID 37 — Glass（玻璃塊）：Opacity 40；易碎 2.5；硬度 0.8；抗爆 0.3
    { P::Static, 2.5f, false, 0, 0, E::None, true, 0.8f, 0, 0.3f, 0.f, 40, I::FragmentGlass, true, EMaterialCategory::Stone, 2.5f },

    // ── 第二批（數值【我補的，待確認】）──
    // ID 38 — Snow（雪）：Density 0.3；火元素命中→Water；移速 0.8；滑 0.3
    { P::Static, 0.3f, false, 0, 0, E::Ice, true, 0.3f, 0, 0.2f, 0.f, 255, I::FragmentSnow, false, EMaterialCategory::Soil, 0.8f,
      -1.f, M::Water, M::Air, 0.f, 0, 1.0f, 0.f, 1.0f, 1.0f, 0, M::Air, EC::None, 0.8f, 0.f, 0.3f },
    // ID 39 — Red_Clay（紅土）：Density 1.8；火元素命中→Brick
    { P::Static, 1.8f, false, 0, 0, E::Earth, true, 1.0f, 0, 0.5f, 0.f, 255, I::FragmentRedClay, false, EMaterialCategory::Soil, 0.6f,
      -1.f, M::Brick },
    // ID 40 — Mud（泥，半流體）：Density 1.6（比水重，沉水）；流速 0.10、黏度 0.95；站上移速 0.5、黏滯 0.8；不可徒手挖（鐵桶撈）
    { P::Liquid, 1.6f, false, 0, 0, E::Earth, false, 0.f, 0, 0.f, 0.f, 255, I::None, false, EMaterialCategory::Soil, 1.0f,
      -1.f, M::Air, M::Air, 0.2f, 0, 0.10f, 0.95f, 1.0f, 1.0f, 0, M::Air, EC::None, 0.5f, 0.8f },
    // ID 41 — Moss（苔蘚）：可燃 20~60、自燃 190°C
    { P::Static, 0.5f, true, 20, 60, E::Wood, true, 0.3f, 0, 0.1f, 0.f, 255, I::FragmentMoss, false, EMaterialCategory::Soil, 0.8f, 190.f },
    // ID 42 — Glow_Fungus（螢光菌）：亮度 6
    { P::Static, 0.4f, false, 0, 0, E::Poison, true, 0.3f, 0, 0.1f, 0.f, 255, I::FragmentGlowFungus, false, EMaterialCategory::Soil, 0.8f,
      -1.f, M::Air, M::Air, 0.f, 6 },
    // ID 43 — Water_Still（靜水）：同水，但流速 0、黏度 0；FreezeToMaterial=Ice；Stickyness 0.3
    { P::Liquid, 1.0f, false, 0, 0, E::Water, false, 0.f, 0, 0.f, 0.2f, 140, I::None, true, EMaterialCategory::None, 1.0f,
      -1.f, M::Air, M::Ice, 0.8f, 0, 0.f, 0.f, 1.0f, 1.0f, 0, M::Air, EC::None, 1.0f, 0.3f },
    // ID 44 — Torch（火把格）：亮度 14；PlatformType=1（可穿越，只渲染不擋路）；遇水熄滅（TileWorld3D::UpdateStatic）
    { P::Static, 0.1f, false, 0, 0, E::Fire, true, 0.1f, 0, 0.f, 0.f, 255, I::None, false, EMaterialCategory::None, 1.0f,
      -1.f, M::Air, M::Air, 0.f, 14, 1.0f, 0.f, 1.0f, 1.0f, 0, M::Air, EC::None, 1.0f, 0.f, 0.f, 0.f, 1.0f, 1 },
    // ID 45 — Wood_Cherry（櫻花木）：同 Wood（Density 0.6；AutoIgn 250°C）
    { P::Static, 0.6f, true,  80,  200, E::Wood,  true,  1.5f, 0, 0.5f, 0.f,  255, I::FragmentWood,  false, EMaterialCategory::Wood,  0.7f,
      250.f, M::Air, M::Air, 0.01f },
    // ID 46 — Leaves_Cherry（櫻花葉）：同 Leaves
    { P::Static, 0.3f, true,  20,  60,  E::Wood,  true,  0.5f, 0, 0.2f, 0.f,  180, I::FragmentWood,  false, EMaterialCategory::Wood,  0.6f,
      180.f },
    // ── 洞窟結構材質（P4-5；數值【我補的，待確認】，見 docs/設定-生物群系與地形.md §六）──
    // ID 47 — Crystal（水晶）：Density 2.6；硬度 3.0；抗爆 1.0；亮度 8；半透明 120；易碎 1.8；導電 0.1；光元素
    { P::Static, 2.6f, false, 0, 0, E::Light, true, 3.0f, 1, 1.0f, 0.3f, 120, I::FragmentCrystal, true, EMaterialCategory::Stone, 1.8f,
      -1.f, M::Air, M::Air, 0.1f, 8 },
    // ID 48 — Cobweb（蛛網）：可穿越（PlatformType 1）；站上移速 0.3、黏滯 0.9；可燃 10～30、自燃 120°C
    { P::Static, 0.01f, true, 10, 30, E::None, true, 0.1f, 0, 0.f, 0.f, 200, I::None, true, EMaterialCategory::None, 1.0f,
      120.f, M::Air, M::Air, 0.f, 0, 1.0f, 0.f, 1.0f, 1.0f, 0, M::Air, EC::None, 0.3f, 0.9f, 0.f, 0.f, 1.0f, 1 },
    // ID 49 — Stalactite（鐘乳石）：Density 2.4；硬度 2.0；易碎 2.0；破壞留礫石
    { P::Static, 2.4f, false, 0, 0, E::Earth, true, 2.0f, 1, 1.0f, 0.f, 255, I::FragmentLimestone, false, EMaterialCategory::Stone, 2.0f,
      -1.f, M::Air, M::Air, 0.f, 0, 1.0f, 0.f, 1.0f, 1.0f, 0, M::Gravel },
    // ID 50 — Limestone（石灰岩）：Density 2.5；硬度 2.0
    { P::Static, 2.5f, false, 0, 0, E::Earth, true, 2.0f, 1, 1.0f, 0.f, 255, I::FragmentLimestone, false, EMaterialCategory::Stone, 1.1f },
    // ID 51 — Crystal_Lamp（魔晶燈）：【我補的，待確認】Density 2.6；硬度 2.0；抗爆 1.0；亮度 15（比水晶 8 亮、與火把 14 同級偏亮）；易碎 1.8；光元素；半透明 120；不碎成碎片（直接掉魔晶燈）
    { P::Static, 2.6f, false, 0, 0, E::Light, true, 2.0f, 0, 1.0f, 0.f, 120, I::None, false, EMaterialCategory::Stone, 1.8f,
      -1.f, M::Air, M::Air, 0.1f, 15 },
};

static constexpr uint8 GMatDataCount = (uint8)(sizeof(GMatData) / sizeof(GMatData[0]));

const FMaterialData& FMaterialRegistry::Get(EMaterialType Mat)
{
    uint8 ID = (uint8)Mat;
    if (ID >= GMatDataCount)
    {
        static const FMaterialData Fallback{};
        SC_EXIT(VoxelExit, "FMaterialRegistry::Get", "ID_GMatDataCount");
        return Fallback;
    }
    return GMatData[ID];
}

EPhysicsCategory FMaterialRegistry::GetPhysics(uint8 MaterialID)
{
    if (MaterialID >= GMatDataCount) { SC_EXIT(VoxelExit, "FMaterialRegistry::GetPhysics", "MaterialID_GMatDataCount"); return EPhysicsCategory::Empty; }
    return GMatData[MaterialID].Physics;
}

EMaterialCategory FMaterialRegistry::GetCategory(EMaterialType Mat)
{
    uint8 ID = (uint8)Mat;
    if (ID >= GMatDataCount) { SC_EXIT(VoxelExit, "FMaterialRegistry::GetCategory", "ID_GMatDataCount"); return EMaterialCategory::None; }
    return GMatData[ID].Category;
}

// ── 顯示顏色查找表（RGBA 0-1）────────────────────────────────────────────
static const FLinearColor GMatColors[] =
{
    FLinearColor(0.f,   0.f,   0.f,   0.f),    // 0: Air (transparent)
    FLinearColor(0.50f, 0.50f, 0.50f, 1.f),    // 1: Stone (grey)
    FLinearColor(0.50f, 0.30f, 0.10f, 1.f),    // 2: Dirt (brown)
    FLinearColor(0.20f, 0.70f, 0.20f, 1.f),    // 3: Grass (green)
    FLinearColor(0.80f, 0.70f, 0.30f, 1.f),    // 4: Sand (yellow)
    FLinearColor(0.10f, 0.40f, 0.90f, 0.78f),  // 5: Water (blue, semi-transparent)
    FLinearColor(1.00f, 0.30f, 0.10f, 0.86f),  // 6: Lava (orange-red)
    FLinearColor(0.40f, 0.20f, 0.05f, 1.f),    // 7: Wood (dark brown)
    FLinearColor(0.15f, 0.50f, 0.10f, 0.70f),  // 8: Leaves (green, semi-transparent)
    FLinearColor(0.60f, 0.40f, 0.30f, 1.f),    // 9: Ore_Iron (iron-tinted stone)
    FLinearColor(0.85f, 0.70f, 0.10f, 1.f),    // 10: Ore_Gold (gold)
    FLinearColor(1.00f, 0.50f, 0.10f, 0.59f),  // 11: Fire (orange, semi-transparent)
    FLinearColor(0.70f, 0.70f, 0.70f, 0.39f),  // 12: Steam (light grey, transparent)
    FLinearColor(0.30f, 0.30f, 0.30f, 1.f),    // 13: Ash (dark grey)
    FLinearColor(0.20f, 0.20f, 0.20f, 1.f),    // 14: Ore_Coal (very dark)
    FLinearColor(0.60f, 0.40f, 0.20f, 1.f),    // 15: Ore_Copper (copper)
    FLinearColor(0.60f, 0.40f, 1.00f, 0.82f),  // 16: Ore_MagicCrystal (purple)
    FLinearColor(0.40f, 0.40f, 0.45f, 1.f),    // 17: Fixture (slate grey，通常被 Actor mesh 蓋住看不到)
    FLinearColor(0.55f, 0.38f, 0.12f, 0.82f),  // 18: FallenLeaf (橘褐，半透明)
    FLinearColor(0.65f, 0.85f, 0.95f, 0.78f),  // 19: Ice (淡冰藍，半透明)
    FLinearColor(0.85f, 0.88f, 0.90f, 0.47f),  // 20: Mist (白灰，透明度 0.47)
    FLinearColor(0.45f, 0.65f, 0.35f, 0.63f),  // 21: Miasma (紫綠，透明度 0.63)
    FLinearColor(0.30f, 0.18f, 0.22f, 1.f),    // 22: Wood_Rotten (暗褐帶紫，不透明)
    FLinearColor(0.72f, 0.74f, 0.78f, 1.f),    // 23: Ore_Tin (銀灰)
    FLinearColor(0.35f, 0.38f, 0.48f, 1.f),    // 24: Ore_Lead (藍灰)
    FLinearColor(0.85f, 0.88f, 0.92f, 1.f),    // 25: Ore_Silver (亮銀)
    FLinearColor(0.28f, 0.30f, 0.34f, 1.f),    // 26: Ore_Tungsten (深灰)
    FLinearColor(0.80f, 0.85f, 0.90f, 1.f),    // 27: Ore_Platinum (冷白)
    FLinearColor(0.55f, 0.90f, 0.95f, 1.f),    // 28: Ore_Diamond (淡青)
    FLinearColor(0.90f, 0.85f, 0.25f, 1.f),    // 29: Ore_Sulfur (硫黃)
    FLinearColor(0.20f, 0.20f, 0.26f, 1.f),    // 30: Ore_Magnetite (黑藍)
    FLinearColor(0.08f, 0.06f, 0.12f, 1.f),    // 31: Obsidian (近黑紫)
    FLinearColor(0.65f, 0.28f, 0.20f, 1.f),    // 32: Brick (磚紅)
    FLinearColor(0.82f, 0.72f, 0.48f, 1.f),    // 33: Sandstone (沙黃)
    FLinearColor(0.55f, 0.60f, 0.62f, 1.f),    // 34: Permafrost (冷灰)
    FLinearColor(0.32f, 0.30f, 0.26f, 1.f),    // 35: Ancient_Stone (古黑褐)
    FLinearColor(0.55f, 0.53f, 0.50f, 1.f),    // 36: Gravel (碎灰)
    FLinearColor(0.80f, 0.92f, 0.95f, 0.40f),  // 37: Glass (淡青透明)
    FLinearColor(0.95f, 0.97f, 1.00f, 1.f),    // 38: Snow (白)
    FLinearColor(0.70f, 0.32f, 0.20f, 1.f),    // 39: Red_Clay (紅褐)
    FLinearColor(0.30f, 0.22f, 0.12f, 1.f),    // 40: Mud (深褐)
    FLinearColor(0.25f, 0.45f, 0.18f, 1.f),    // 41: Moss (暗綠)
    FLinearColor(0.35f, 0.85f, 0.65f, 1.f),    // 42: Glow_Fungus (螢光青綠)
    FLinearColor(0.10f, 0.40f, 0.90f, 0.78f),  // 43: Water_Still (同水)
    FLinearColor(1.00f, 0.70f, 0.20f, 1.f),    // 44: Torch (暖橘)
    FLinearColor(0.55f, 0.30f, 0.28f, 1.f),    // 45: Wood_Cherry (粉褐)
    FLinearColor(1.00f, 0.60f, 0.75f, 0.70f),  // 46: Leaves_Cherry (粉紅，半透明)
    FLinearColor(0.45f, 0.75f, 1.00f, 0.50f),  // 47: Crystal (淡藍水晶，半透明)
    FLinearColor(0.92f, 0.92f, 0.92f, 0.78f),  // 48: Cobweb (白，半透明)
    FLinearColor(0.62f, 0.58f, 0.50f, 1.f),    // 49: Stalactite (灰褐)
    FLinearColor(0.78f, 0.75f, 0.68f, 1.f),    // 50: Limestone (米灰)
    FLinearColor(0.80f, 0.70f, 1.00f, 0.80f),  // 51: Crystal_Lamp (淡紫白，微透)
};

FLinearColor FMaterialRegistry::GetColor(EMaterialType Mat, uint8 Variant)
{
    uint8 ID = (uint8)Mat;
    if (ID >= GMatDataCount) { SC_EXIT(VoxelExit, "FMaterialRegistry::GetColor", "ID_GMatDataCount"); return FLinearColor::White; }
    const FLinearColor& C = GMatColors[ID];

    // 對應 Godot MaterialRegistry.cs:83-92：v = (variant/255)*0.06 - 0.03，僅偏移 RGB，Alpha 不變
    const float V = (Variant / 255.f) * 0.06f - 0.03f;
    return FLinearColor(
        FMath::Clamp(C.R + V, 0.f, 1.f),
        FMath::Clamp(C.G + V, 0.f, 1.f),
        FMath::Clamp(C.B + V, 0.f, 1.f),
        C.A);
}

// ── 顯示名稱查找表（中文）────────────────────────────────────────────────
static const TCHAR* const GMatNames[] =
{
    TEXT("空氣"),     TEXT("圓石"),   TEXT("乾泥"),   TEXT("草地"),   TEXT("沙"),
    TEXT("水"),       TEXT("熔岩"),   TEXT("木頭"),   TEXT("樹葉"),   TEXT("鐵礦石"),
    TEXT("金礦石"),   TEXT("火焰"),   TEXT("蒸汽"),   TEXT("灰燼"),   TEXT("煤礦"),
    TEXT("銅礦石"),   TEXT("魔法水晶"), TEXT("固定物"), TEXT("落葉"),
    TEXT("冰"),       TEXT("霧氣"),   TEXT("瘴氣"),   TEXT("腐木"),
    TEXT("錫礦"),     TEXT("鉛礦"),   TEXT("銀礦"),   TEXT("鎢礦"),   TEXT("鉑金礦"),
    TEXT("鑽石礦"),   TEXT("硫磺礦"), TEXT("磁鐵礦"), TEXT("黑曜石"), TEXT("燒磚"),
    TEXT("砂岩"),     TEXT("永凍土"), TEXT("古岩"),   TEXT("礫石"),   TEXT("玻璃塊"),
    TEXT("雪"),       TEXT("紅土"),   TEXT("泥"),     TEXT("苔蘚"),   TEXT("螢光菌"),
    TEXT("靜水"),     TEXT("火把"),     TEXT("櫻花木"),   TEXT("櫻花葉"),
    TEXT("水晶"),     TEXT("蛛網"),   TEXT("鐘乳石"), TEXT("石灰岩"),
};

FText FMaterialRegistry::GetDisplayName(EMaterialType Mat)
{
    uint8 ID = (uint8)Mat;
    if (ID >= GMatDataCount) { SC_EXIT(VoxelExit, "FMaterialRegistry::GetDisplayName", "ID_GMatDataCount"); return FText::GetEmpty(); }
    return FText::FromString(GMatNames[ID]);
}

EItemId FMaterialRegistry::GetFragmentItem(EMaterialType Mat)
{
    uint8 ID = (uint8)Mat;
    if (ID >= GMatDataCount) { SC_EXIT(VoxelExit, "FMaterialRegistry::GetFragmentItem", "ID_GMatDataCount"); return EItemId::None; }
    return GMatData[ID].FragmentItem;
}

// ── 採集力需求（見 MaterialRegistry.h）──────────────────────────────────
float FMaterialRegistry::GetRequiredPickPower(EMaterialType Mat)
{
    switch (Mat)
    {
    case EMaterialType::Stone_Cobble:   return 0.20f;   // 圓石：木鎬（20%）恰好能挖，徒手不能
    case EMaterialType::Brick:          return 0.20f;
    case EMaterialType::Limestone:      return 0.20f;
    case EMaterialType::Stalactite:     return 0.20f;
    case EMaterialType::Crystal:        return 0.30f;
    case EMaterialType::Sandstone:      return 0.20f;
    case EMaterialType::Permafrost:     return 0.20f;
    case EMaterialType::Ancient_Stone:  return 0.60f;
    case EMaterialType::Ore_Sulfur:     return 0.10f;
    case EMaterialType::Ore_Copper:     return 0.30f;
    case EMaterialType::Ore_Tin:        return 0.30f;
    case EMaterialType::Ore_Iron:       return 0.40f;
    case EMaterialType::Ore_Lead:       return 0.40f;
    case EMaterialType::Ore_Magnetite:  return 0.45f;
    case EMaterialType::Ore_Silver:     return 0.50f;
    case EMaterialType::Ore_Tungsten:   return 0.50f;
    case EMaterialType::Ore_MagicCrystal: return 0.55f;
    case EMaterialType::Ore_Gold:       return 0.60f;
    case EMaterialType::Ore_Platinum:   return 0.60f;
    case EMaterialType::Obsidian:       return 0.70f;
    case EMaterialType::Ore_Diamond:    return 0.70f;
    default:                            return 0.f;     // 煤、土、沙、礫石、玻璃等：不設限
    }
}

float FMaterialRegistry::GetRequiredAxePower(EMaterialType /*Mat*/)
{
    return 0.f;   // 原木、樹葉、落葉、腐木：斧力 0%（徒手可砍樹，你決定）
}

bool FMaterialRegistry::IsSemiFluid(EMaterialType Mat)
{
    const FMaterialData& D = Get(Mat);
    return D.Physics == EPhysicsCategory::Liquid && D.LiquidViscosity >= 0.5f;
}

bool FMaterialRegistry::CanHarvest(EMaterialType Mat, float PickPower, float AxePower, float DrillPower)
{
    constexpr float Eps = 0.001f;
    switch (GetCategory(Mat))
    {
    case EMaterialCategory::Stone:
    case EMaterialCategory::Ore:
        return FMath::Max(PickPower, DrillPower) + Eps >= GetRequiredPickPower(Mat);
    case EMaterialCategory::Wood:
        return AxePower + Eps >= GetRequiredAxePower(Mat);
    default:
        return true;
    }
}

float FMaterialRegistry::GetBrittleness(EMaterialType Mat)
{
    uint8 ID = (uint8)Mat;
    if (ID >= GMatDataCount) { SC_EXIT(VoxelExit, "FMaterialRegistry::GetBrittleness", "ID_GMatDataCount"); return 1.0f; }
    return GMatData[ID].Brittleness;
}

// PHYS-1：EMaterialType → /Game/PhysicalMaterials/PM_{Name} 軟參照路徑
// 命名對應 generate_physical_materials.py 建立的資產名稱
// 液體/氣體材質保留路徑（PM 佔位），浮力仍由 APhysicalItemActor::Tick 處理
FSoftObjectPath FMaterialRegistry::GetPhysicalMaterialPath(EMaterialType Mat)
{
#define PHYS_MAT_PATH(Name) FSoftObjectPath(TEXT("/Game/PhysicalMaterials/" Name "." Name))
    switch (Mat)
    {
    case EMaterialType::Stone_Cobble:     return PHYS_MAT_PATH("PM_Stone_Cobble");
    case EMaterialType::Dirt_Dry:         return PHYS_MAT_PATH("PM_Dirt_Dry");
    case EMaterialType::Grass:            return PHYS_MAT_PATH("PM_Grass");
    case EMaterialType::Sand:             return PHYS_MAT_PATH("PM_Sand");
    case EMaterialType::Water:            return PHYS_MAT_PATH("PM_Water");
    case EMaterialType::Lava:             return PHYS_MAT_PATH("PM_Lava");
    case EMaterialType::Wood:             return PHYS_MAT_PATH("PM_Wood");
    case EMaterialType::Leaves:           return PHYS_MAT_PATH("PM_Leaves");
    case EMaterialType::Ore_Iron:         return PHYS_MAT_PATH("PM_Ore_Iron");
    case EMaterialType::Ore_Gold:         return PHYS_MAT_PATH("PM_Ore_Gold");
    case EMaterialType::Fire:             return PHYS_MAT_PATH("PM_Fire");
    case EMaterialType::Steam:            return PHYS_MAT_PATH("PM_Steam");
    case EMaterialType::Ash:              return PHYS_MAT_PATH("PM_Ash");
    case EMaterialType::Ore_Coal:         return PHYS_MAT_PATH("PM_Ore_Coal");
    case EMaterialType::Ore_Copper:       return PHYS_MAT_PATH("PM_Ore_Copper");
    case EMaterialType::Ore_MagicCrystal: return PHYS_MAT_PATH("PM_Ore_MagicCrystal");
    case EMaterialType::Fixture:          return PHYS_MAT_PATH("PM_Fixture");
    case EMaterialType::FallenLeaf:       return PHYS_MAT_PATH("PM_FallenLeaf");
    case EMaterialType::Ice:              return PHYS_MAT_PATH("PM_Ice");
    case EMaterialType::Mist:             return PHYS_MAT_PATH("PM_Mist");
    case EMaterialType::Miasma:           return PHYS_MAT_PATH("PM_Miasma");
    case EMaterialType::Wood_Rotten:      return PHYS_MAT_PATH("PM_Wood_Rotten");
    case EMaterialType::Ore_Tin:          return PHYS_MAT_PATH("PM_Ore_Tin");
    case EMaterialType::Ore_Lead:         return PHYS_MAT_PATH("PM_Ore_Lead");
    case EMaterialType::Ore_Silver:       return PHYS_MAT_PATH("PM_Ore_Silver");
    case EMaterialType::Ore_Tungsten:     return PHYS_MAT_PATH("PM_Ore_Tungsten");
    case EMaterialType::Ore_Platinum:     return PHYS_MAT_PATH("PM_Ore_Platinum");
    case EMaterialType::Ore_Diamond:      return PHYS_MAT_PATH("PM_Ore_Diamond");
    case EMaterialType::Ore_Sulfur:       return PHYS_MAT_PATH("PM_Ore_Sulfur");
    case EMaterialType::Ore_Magnetite:    return PHYS_MAT_PATH("PM_Ore_Magnetite");
    case EMaterialType::Obsidian:         return PHYS_MAT_PATH("PM_Obsidian");
    case EMaterialType::Brick:            return PHYS_MAT_PATH("PM_Brick");
    case EMaterialType::Sandstone:        return PHYS_MAT_PATH("PM_Sandstone");
    case EMaterialType::Permafrost:       return PHYS_MAT_PATH("PM_Permafrost");
    case EMaterialType::Ancient_Stone:    return PHYS_MAT_PATH("PM_Ancient_Stone");
    case EMaterialType::Gravel:           return PHYS_MAT_PATH("PM_Gravel");
    case EMaterialType::Glass:            return PHYS_MAT_PATH("PM_Glass");
    case EMaterialType::Snow:             return PHYS_MAT_PATH("PM_Snow");
    case EMaterialType::Red_Clay:         return PHYS_MAT_PATH("PM_Red_Clay");
    case EMaterialType::Mud:              return PHYS_MAT_PATH("PM_Mud");
    case EMaterialType::Moss:             return PHYS_MAT_PATH("PM_Moss");
    case EMaterialType::Glow_Fungus:      return PHYS_MAT_PATH("PM_Glow_Fungus");
    case EMaterialType::Water_Still:      return PHYS_MAT_PATH("PM_Water");
    case EMaterialType::Torch:            return PHYS_MAT_PATH("PM_Default");
    case EMaterialType::Wood_Cherry:      return PHYS_MAT_PATH("PM_Wood");
    case EMaterialType::Leaves_Cherry:    return PHYS_MAT_PATH("PM_Leaves");
    case EMaterialType::Crystal:          return PHYS_MAT_PATH("PM_Crystal");
    case EMaterialType::Cobweb:           return PHYS_MAT_PATH("PM_Default");
    case EMaterialType::Stalactite:       return PHYS_MAT_PATH("PM_Limestone");
    case EMaterialType::Limestone:        return PHYS_MAT_PATH("PM_Limestone");
    case EMaterialType::Crystal_Lamp:     return PHYS_MAT_PATH("PM_Crystal");
    default:                              return PHYS_MAT_PATH("PM_Default");
    }
#undef PHYS_MAT_PATH
}

// ── 預設掉落查找（對應 Godot MaterialData.DefaultDrops）─────────────────
TArray<FItemDrop> FMaterialRegistry::GetDefaultDrops(EMaterialType Mat)
{
    TArray<FItemDrop> Out;
    switch (Mat)
    {
    // 2026-06-23 修復：單格採掘（DestroyReason::Mining）對應 Godot MaterialRegistry.cs:26-50
    // 的 DefaultDrops，掉的是完整方塊（BlockXxx×1），不是碎片——FragmentXxx 只該由
    // SpawnFragments()（材質單位批次換算）產生，本表先前誤填成 Fragment 系列。
    case EMaterialType::Stone_Cobble:
        Out.Add(FItemDrop(EItemId::BlockStone, 1, 1));
        break;
    case EMaterialType::Dirt_Dry:
        Out.Add(FItemDrop(EItemId::BlockDirt, 1, 1));
        break;
    case EMaterialType::Grass:
        Out.Add(FItemDrop(EItemId::BlockDirt, 1, 1));
        break;
    case EMaterialType::Sand:
        Out.Add(FItemDrop(EItemId::BlockSand, 1, 1));
        break;
    case EMaterialType::Wood:
        // 樹幹掉落橡木原木（W-A，原為 BlockWood）
        Out.Add(FItemDrop(EItemId::OakLog, 1, 1));
        break;
    case EMaterialType::Crystal:    Out.Add(FItemDrop(EItemId::MaterialCrystal, 1, 2)); break;
    case EMaterialType::Cobweb:     Out.Add(FItemDrop(EItemId::MaterialSpiderSilk, 1, 1)); break;
    case EMaterialType::Stalactite: Out.Add(FItemDrop(EItemId::BlockLimestone, 1, 1)); break;
    case EMaterialType::Limestone:  Out.Add(FItemDrop(EItemId::BlockLimestone, 1, 1)); break;
    case EMaterialType::Crystal_Lamp: Out.Add(FItemDrop(EItemId::BlockCrystalLamp, 1, 1)); break;
    case EMaterialType::Wood_Cherry:
        Out.Add(FItemDrop(EItemId::OakLog, 1, 1));   // 櫻花木原木物品還沒建，先掉橡木原木
        break;
    case EMaterialType::Leaves_Cherry:
        Out.Add(FItemDrop(EItemId::FallenLeaf, 1, 2, 1.0f));
        break;
    case EMaterialType::Leaves:
        // 主掉落：落葉；機率掉落：橡木樹苗(5%)、橡木果實(10%)
        Out.Add(FItemDrop(EItemId::FallenLeaf,  1, 2, 1.0f));
        Out.Add(FItemDrop(EItemId::OakSapling,  1, 1, 0.05f));
        Out.Add(FItemDrop(EItemId::OakFruit,    1, 1, 0.10f));
        break;
    case EMaterialType::FallenLeaf:
        Out.Add(FItemDrop(EItemId::FallenLeaf, 1, 1));
        break;
    case EMaterialType::Ash:
        Out.Add(FItemDrop(EItemId::BlockAsh, 1, 1));
        break;
    case EMaterialType::Wood_Rotten:
        Out.Add(FItemDrop(EItemId::BlockAsh, 1, 1));   // 腐木採下來只剩灰（暫定）
        break;
    // 礦石數量對齊 Godot MaterialRegistry.cs:56-69（Coal/Copper/Iron 皆 1~2，原 UE5 誤填 1~3）
    case EMaterialType::Ore_Iron:
        Out.Add(FItemDrop(EItemId::OreIronRaw, 1, 2));
        break;
    case EMaterialType::Ore_Coal:
        Out.Add(FItemDrop(EItemId::OreCoal, 1, 2));
        break;
    case EMaterialType::Ore_Copper:
        Out.Add(FItemDrop(EItemId::OreCopperRaw, 1, 2));
        break;
    case EMaterialType::Ore_Gold:
        // Godot 沒有金礦（UE5 新增），沿用其他礦石同款 1~2 區間，無 Godot 數值可對照
        Out.Add(FItemDrop(EItemId::OreGoldRaw, 1, 2));
        break;
    case EMaterialType::Ore_MagicCrystal:
        // 對齊 Godot MaterialRegistry.cs:74（1~1，原 UE5 誤填 1~2）
        Out.Add(FItemDrop(EItemId::OreMagicCrystal, 1, 1));
        break;
    // 2026-12-25 擴充：礦物同其他礦 1~2；石類掉自身方塊；礫石 90% 礫石／10% 燧石（參考 MC，你已定）
    case EMaterialType::Ore_Tin:       Out.Add(FItemDrop(EItemId::OreTinRaw, 1, 2)); break;
    case EMaterialType::Ore_Lead:      Out.Add(FItemDrop(EItemId::OreLeadRaw, 1, 2)); break;
    case EMaterialType::Ore_Silver:    Out.Add(FItemDrop(EItemId::OreSilverRaw, 1, 2)); break;
    case EMaterialType::Ore_Tungsten:  Out.Add(FItemDrop(EItemId::OreTungstenRaw, 1, 2)); break;
    case EMaterialType::Ore_Platinum:  Out.Add(FItemDrop(EItemId::OrePlatinumRaw, 1, 2)); break;
    case EMaterialType::Ore_Diamond:   Out.Add(FItemDrop(EItemId::OreDiamond, 1, 1)); break;
    case EMaterialType::Ore_Sulfur:    Out.Add(FItemDrop(EItemId::OreSulfur, 1, 2)); break;
    case EMaterialType::Ore_Magnetite: Out.Add(FItemDrop(EItemId::OreMagnetite, 1, 2)); break;
    case EMaterialType::Obsidian:      Out.Add(FItemDrop(EItemId::BlockObsidian, 1, 1)); break;
    case EMaterialType::Brick:         Out.Add(FItemDrop(EItemId::BlockBrick, 1, 1)); break;
    case EMaterialType::Sandstone:     Out.Add(FItemDrop(EItemId::BlockSandstone, 1, 1)); break;
    case EMaterialType::Permafrost:    Out.Add(FItemDrop(EItemId::BlockPermafrost, 1, 1)); break;
    case EMaterialType::Ancient_Stone: Out.Add(FItemDrop(EItemId::BlockAncientStone, 1, 1)); break;
    case EMaterialType::Gravel:
        Out.Add(FItemDrop(EItemId::BlockGravel, 1, 1, 0.9f));
        Out.Add(FItemDrop(EItemId::MaterialFlint, 1, 1, 0.1f));
        break;
    case EMaterialType::Glass:         Out.Add(FItemDrop(EItemId::MaterialGlass, 1, 1)); break;
    case EMaterialType::Snow:          Out.Add(FItemDrop(EItemId::BlockSnow, 1, 1)); break;
    case EMaterialType::Ice:           Out.Add(FItemDrop(EItemId::BlockIce, 1, 1)); break;   // G6：冰原本挖不到
    case EMaterialType::Red_Clay:      Out.Add(FItemDrop(EItemId::BlockRedClay, 1, 1)); break;
    case EMaterialType::Moss:          Out.Add(FItemDrop(EItemId::BlockMoss, 1, 1)); break;
    case EMaterialType::Glow_Fungus:   Out.Add(FItemDrop(EItemId::BlockGlowFungus, 1, 1)); break;
    case EMaterialType::Torch:         Out.Add(FItemDrop(EItemId::ConsumableTorch, 1, 1)); break;
    default: break;
    }
    return Out;
}
