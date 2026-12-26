#include "StructureRegistry.h"

// 結構定義資料表（docs/設定-生物群系與地形.md §10-3、10-4、10-5；數字全是【我補的，待確認】）。
// ⚠ 世界觀相關的內容（城邦、哥布林據點、鬼族據點…）之後會大調整：只改這張表，不改規劃演算法。
// 條件的簡化（第一版，之後補）：
//  - 水晶洞窟「80 格內有魔晶礦脈」、蜘蛛洞穴「周圍有洞穴通道」、鬼族據點「近遠古地穴或戰場遺址」、岩漿湖「離核心 ≥ 80 格」、
//    礦脈大洞「礦脈密度高」、城邦「離水池／海 ≥ 40 格」：這些條件目前沒有可查的資料來源，先只看深度與群系。
//  - 2026-12-25 你決定「結構整體放大兩倍」：半徑、半高、占地、出生點距離、結構格與區域都 ×2（StructureScale::Linear）；世界高度同日改 512，高度不再截斷。
//  - 火山、浮空塔的「每塊群系恰好 1 座」先用「每區域 1 座」近似；海洋（FWorldNoise::WaterDepth）與浮空碎島（IsSkyZone/IsIsland）已存在，沉船與浮空塔要看它們。
TArray<FStructureDef> FStructureRegistry::BuildDefaultDefs()
{
    TArray<FStructureDef> Out;
    auto Cross = [](FName Other, int32 Cells) { FStructureCrossDistance X; X.OtherId = Other; X.Cells = Cells; return X; };
    auto Make = [&](const char* Id, const TCHAR* Name, int32 Priority, EStructureLayer Layer) -> FStructureDef&
    {
        FStructureDef D; D.Id = FName(Id); D.DisplayName = Name; D.Priority = Priority; D.Layer = Layer;
        return Out.Add_GetRef(MoveTemp(D));
    };
    const TArray<FName> ForestBiomes   = { "OakForest", "CherryForest", "Jungle" };
    const TArray<FName> CityBiomes     = { "Plain", "OakForest", "CherryForest", "Desert", "SnowField", "Badlands", "Steppe" };

    {   // 城邦（文明）：獨立城邦，OwnerFaction＝None
        FStructureDef& D = Make("CityState", TEXT("城邦"), 10, EStructureLayer::Surface);
        D.TemplateId = "CityState"; D.BiomeIds = CityBiomes;
        D.MaxHeightDelta = 12; D.RadiusMin = 240; D.RadiusMax = 400; D.HalfHeight = 48;
        D.RegionMin = 1; D.RegionMax = 3; D.MinEligibleForMin = 1; D.SpacingCells = 6; D.UnitProb = 0.4f;
        D.SpawnGuaranteeRadius = 1536; D.GuaranteeRelaxFactor = 3;     // 出生點 768 格內保證 1 座（找不到就放寬到 ≤ 18 格）
        D.SpawnProtectRadius = 460;                                   // 出生點不能落在城內（城最大半徑 200＋緩衝）
    }
    {   // 火山：灰燼高地
        FStructureDef& D = Make("Volcano", TEXT("火山"), 20, EStructureLayer::Surface);
        D.TemplateId = "Volcano"; D.BiomeIds = { "AshHighland" };
        D.RadiusMin = 160; D.RadiusMax = 260; D.HalfHeight = 120;
        D.RegionMin = 1; D.RegionMax = 1; D.MinEligibleForMin = 1; D.SpacingCells = 5; D.UnitProb = 1.f;
        D.SpawnProtectRadius = 512;
        D.CrossDistances = { Cross("CityState", 4) };
    }
    {   // 巨樹：橡木森林
        FStructureDef& D = Make("GiantTree", TEXT("巨樹"), 30, EStructureLayer::Surface);
        D.TemplateId = "GiantTree"; D.BiomeIds = { "OakForest" };
        D.RadiusMin = 80; D.RadiusMax = 120; D.HalfHeight = 120;
        D.RegionMin = 0; D.RegionMax = 2; D.SpacingCells = 5; D.UnitProb = 0.2f;
    }
    {   // 鬼族據點（世界觀相關）
        FStructureDef& D = Make("GhostStronghold", TEXT("鬼族據點"), 40, EStructureLayer::Underground);
        D.TemplateId = "GhostStronghold"; D.DepthMin = 0.60f; D.DepthMax = 0.90f;
        D.RadiusMin = 100; D.RadiusMax = 160; D.HalfHeight = 40;
        D.RegionMin = 1; D.RegionMax = 3; D.MinEligibleForMin = 3; D.SpacingCells = 4; D.UnitProb = 0.3f;
        D.SpawnProtectRadius = 512;
        D.CrossDistances = { Cross("CityState", 5), Cross("Volcano", 2) };
    }
    {   // 哥布林據點（世界觀相關）：礦坑層
        FStructureDef& D = Make("GoblinStronghold", TEXT("哥布林據點"), 50, EStructureLayer::Underground);
        D.TemplateId = "GoblinStronghold"; D.DepthMin = 0.25f; D.DepthMax = 0.55f;
        D.RadiusMin = 80; D.RadiusMax = 140; D.HalfHeight = 32;
        D.RegionMin = 2; D.RegionMax = 7; D.MinEligibleForMin = 2; D.SpacingCells = 3; D.UnitProb = 0.35f;
        D.SpawnGuaranteeRadius = 2048;                                  // 出生點 1024 格內保證 1 座（新手副本）
        D.CrossDistances = { Cross("CityState", 3), Cross("GhostStronghold", 3), Cross("Volcano", 2) };
    }
    {   // 沙漠神殿
        FStructureDef& D = Make("DesertTemple", TEXT("沙漠神殿"), 60, EStructureLayer::Surface);
        D.TemplateId = "DesertTemple"; D.BiomeIds = { "Desert" };
        D.MaxHeightDelta = 12; D.RadiusMin = 60; D.RadiusMax = 100; D.HalfHeight = 80;
        D.RegionMin = 0; D.RegionMax = 2; D.MinEligibleForMin = 4; D.SpacingCells = 5; D.UnitProb = 0.25f;
    }
    {   // 沉船：熱帶海洋、水深 ≥ 20 格的海床
        FStructureDef& D = Make("Shipwreck", TEXT("沉船"), 70, EStructureLayer::Seabed);
        D.TemplateId = "Shipwreck"; D.BiomeIds = { "Ocean" }; D.MinWaterDepth = 40;
        D.RadiusMin = 40; D.RadiusMax = 70; D.HalfHeight = 20;
        D.RegionMin = 0; D.RegionMax = 3; D.SpacingCells = 3; D.UnitProb = 0.2f;
    }
    {   // 浮空塔：站在浮空碎島頂（世界高度限制，塔高只做到 24）
        FStructureDef& D = Make("SkyTower", TEXT("浮空塔"), 80, EStructureLayer::Sky);
        D.TemplateId = "SkyTower"; D.BiomeIds = { "FloatingIsle" };
        D.RadiusMin = 24; D.RadiusMax = 30; D.HalfHeight = 48;
        D.RegionMin = 1; D.RegionMax = 1; D.SpacingCells = 4; D.UnitProb = 1.f;
    }
    {   // 冰窟：雪原下
        FStructureDef& D = Make("IceGrotto", TEXT("冰窟"), 90, EStructureLayer::Underground);
        D.TemplateId = "IceGrotto"; D.BiomeIds = { "SnowField" }; D.DepthMin = 0.30f; D.DepthMax = 0.50f;
        D.RadiusMin = 40; D.RadiusMax = 90; D.HalfHeight = 20;
        D.RegionMin = 1; D.RegionMax = 4; D.SpacingCells = 3; D.UnitProb = 0.3f;
    }
    {   // 礦脈大洞
        FStructureDef& D = Make("OreCavern", TEXT("礦脈大洞"), 100, EStructureLayer::Underground);
        D.TemplateId = "OreCavern"; D.DepthMin = 0.40f; D.DepthMax = 0.60f;
        D.RadiusMin = 80; D.RadiusMax = 140; D.HalfHeight = 30;
        D.RegionMin = 1; D.RegionMax = 4; D.SpacingCells = 4; D.UnitProb = 0.25f;
    }
    {   // 水晶洞窟
        FStructureDef& D = Make("CrystalCave", TEXT("水晶洞窟"), 110, EStructureLayer::Underground);
        D.TemplateId = "CrystalCave"; D.DepthMin = 0.65f; D.DepthMax = 0.75f;
        D.RadiusMin = 48; D.RadiusMax = 96; D.HalfHeight = 32;
        D.RegionMin = 2; D.RegionMax = 6; D.SpacingCells = 2; D.UnitProb = 0.25f;
        D.CrossDistances = { Cross("GhostStronghold", 1), Cross("GoblinStronghold", 1), Cross("Volcano", 2) };
    }
    {   // 蒼鬱洞窟：森林、叢林下
        FStructureDef& D = Make("VerdantCave", TEXT("蒼鬱洞窟"), 120, EStructureLayer::Underground);
        D.TemplateId = "VerdantCave"; D.BiomeIds = ForestBiomes; D.DepthMin = 0.30f; D.DepthMax = 0.55f;
        D.RadiusMin = 40; D.RadiusMax = 80; D.HalfHeight = 20;
        D.RegionMin = 2; D.RegionMax = 8; D.SpacingCells = 2; D.UnitProb = 0.35f;
        D.CrossDistances = { Cross("GhostStronghold", 1), Cross("GoblinStronghold", 1), Cross("Volcano", 2) };
    }
    {   // 蜘蛛洞穴
        FStructureDef& D = Make("SpiderNest", TEXT("蜘蛛洞穴"), 130, EStructureLayer::Underground);
        D.TemplateId = "SpiderNest"; D.DepthMin = 0.40f; D.DepthMax = 0.70f;
        D.RadiusMin = 56; D.RadiusMax = 110; D.HalfHeight = 24;
        D.RegionMin = 3; D.RegionMax = 10; D.SpacingCells = 2; D.UnitProb = 0.30f; D.SpawnProtectRadius = 512;
        D.CrossDistances = { Cross("GhostStronghold", 1), Cross("GoblinStronghold", 1), Cross("Volcano", 2) };
    }
    {   // 鐘乳石洞穴：草原、沙漠（石灰岩區的近似）
        FStructureDef& D = Make("StalactiteCave", TEXT("鐘乳石洞穴"), 140, EStructureLayer::Underground);
        D.TemplateId = "StalactiteCave"; D.BiomeIds = { "Plain", "Steppe", "Desert" }; D.DepthMin = 0.50f; D.DepthMax = 0.75f;
        D.RadiusMin = 64; D.RadiusMax = 120; D.HalfHeight = 48;
        D.RegionMin = 2; D.RegionMax = 6; D.SpacingCells = 2; D.UnitProb = 0.25f;
        D.CrossDistances = { Cross("GhostStronghold", 1), Cross("GoblinStronghold", 1), Cross("Volcano", 2) };
    }
    {   // 岩漿湖：深處
        FStructureDef& D = Make("LavaLake", TEXT("岩漿湖"), 150, EStructureLayer::Underground);
        D.TemplateId = "LavaLake"; D.DepthMin = 0.75f; D.DepthMax = 0.98f;
        D.RadiusMin = 40; D.RadiusMax = 120; D.HalfHeight = 24;
        D.RegionMin = 6; D.RegionMax = 20; D.SpacingCells = 1; D.UnitProb = 0.40f; D.SpawnProtectRadius = 512;
        D.CrossDistances = { Cross("GhostStronghold", 1), Cross("GoblinStronghold", 1), Cross("Volcano", 2) };
    }

    // 群系放大 2 倍、區域對齊（2026-12-25 已定）：每區域數量上下限 ×BiomeMul²（維持密度）、出生點保護／保證半徑 ×BiomeMul
    {
        const int32 Cnt = (int32)(StructureScale::BiomeMul * StructureScale::BiomeMul);
        for (FStructureDef& D : Out)
        {
            D.RegionMin *= Cnt; D.RegionMax *= Cnt;
            D.SpawnProtectRadius = (int32)(D.SpawnProtectRadius * StructureScale::BiomeMul);
            D.SpawnGuaranteeRadius = (int32)(D.SpawnGuaranteeRadius * StructureScale::BiomeMul);
        }
    }
    // 上面的尺寸是 Grain 16 的 tile 數（已含 ×2）；依 Grain 倍率縮放，任何尺度都隨 Grain 縮放（2026-12-25 已定）
    // 遠景方塊（世界觀相關，之後會調整）：只有地表／空中的大型結構畫；地下與海床的看不到，不畫
    auto Far = [&](const char* Id, EMaterialType M)
    {
        for (FStructureDef& D : Out) if (D.Id == FName(Id)) { D.bDrawInFarView = true; D.FarMat = M; }
    };
    Far("CityState", EMaterialType::Brick);
    Far("Volcano", EMaterialType::Obsidian);
    Far("GiantTree", EMaterialType::Leaves);
    Far("DesertTemple", EMaterialType::Sandstone);
    Far("SkyTower", EMaterialType::Limestone);

    if (WorldScale::GrainScale != 1.f)
    {
        const float G = WorldScale::GrainScale;
        auto S = [G](int32 V) { return (int32)(V * G + 0.5f); };
        for (FStructureDef& D : Out)
        {
            D.RadiusMin = S(D.RadiusMin); D.RadiusMax = S(D.RadiusMax); D.HalfHeight = S(D.HalfHeight);
            D.MaxHeightDelta = S(D.MaxHeightDelta); D.MinWaterDepth = S(D.MinWaterDepth);
            D.SpawnProtectRadius = S(D.SpawnProtectRadius); D.SpawnGuaranteeRadius = S(D.SpawnGuaranteeRadius);
        }
    }
    Out.StableSort([](const FStructureDef& A, const FStructureDef& B) { return A.Priority < B.Priority; });
    return Out;
}

const TArray<FStructureDef>& FStructureRegistry::GetAll()
{
    static const TArray<FStructureDef> Defs = BuildDefaultDefs();
    return Defs;
}

const FStructureDef* FStructureRegistry::Find(FName Id)
{
    for (const FStructureDef& D : GetAll()) if (D.Id == Id) return &D;
    return nullptr;
}
