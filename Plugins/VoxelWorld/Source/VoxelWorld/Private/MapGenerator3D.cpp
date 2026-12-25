#include "MapGenerator3D.h"
#include "TileWorld3D.h"
#include "Chunk3D.h"
#include "WorldScale.h"
#include "Tasks/Task.h"
#include "SurfaceWaterPool.h"
#include "BiomeRegistry.h"
#include "WorldNoise.h"
#include "StructurePlanner.h"
#include "StructureRegistry.h"
#include "StructureTemplate.h"
#include "StructureOccupation.h"
#include "MaterialRegistry.h"

THIRD_PARTY_INCLUDES_START
#include "FastNoiseLite.h"
THIRD_PARTY_INCLUDES_END

// ============================================================
// 構造 / 解構
// ============================================================

FMapGenerator3D::FMapGenerator3D()
    : ReadyQueue(MakeShared<TQueue<FPendingChunk, EQueueMode::Mpsc>>())
{
}
FMapGenerator3D::~FMapGenerator3D() = default;

void FMapGenerator3D::InitTerrainParams(int32 Width, int32 Height, int32 Depth, int32 Seed)
{
    WorldW    = Width;
    WorldH    = FMath::Max(Height, 16);
    WorldD    = Depth;
    WorldSeed = Seed;

    // 地表水池：Initialize 算佈局，Prepare 用 GetHeightAt 固定各池水面 Y
    // （對應 Godot MapGenerator3D.cs:104-113 InitTerrainParams 同步呼叫）
    WaterPool.Initialize(WorldSeed, WorldW, WorldH, WorldD);
    WaterPool.Prepare([this](int32 X, int32 Z) { return GetHeightAt(X, Z); });

    // 結構規劃器（出生點＝與 ComputeSpawnPoint 相同的 XZ）
    const FIntPoint SpawnXZ(WorldW > 0 ? WorldW / 2 : 0, WorldD > 0 ? WorldD / 2 : 0);
    StructurePlanner = MakeShared<FStructurePlanner>(FStructureRegistry::GetAll(), WorldSeed, WorldH, SpawnXZ);
    StructureStates = MakeShared<FStructureStateTable>();   // 換世界：舊世界的占領狀態不帶過來
}

void FMapGenerator3D::SetStructureSaveDir(const FString& WorldDir)
{
    if (!StructureStates) return;
    StructureStates->SetSavePath(WorldDir.IsEmpty() ? FString() : WorldDir / TEXT("structures.txt"));
    StructureStates->Load();
}

void FMapGenerator3D::ResetGenerationState()
{
    GeneratedChunks.Empty();
    InFlightChunks.Empty();
    // Replace queue instead of draining: any in-flight tasks holding the old shared ptr
    // will enqueue into the orphaned queue harmlessly; results won't be applied (E-2 fix)
    ReadyQueue = MakeShared<TQueue<FPendingChunk, EQueueMode::Mpsc>>();
}

// ============================================================
// 高度查詢（供 Spawn 計算 / 實體落地）
// ============================================================

int32 FMapGenerator3D::GetHeightAt(int32 WorldX, int32 WorldZ) const
{
    // 2026-12-25：改用共用的 FWorldNoise（以前這裡與 ComputeChunkData 各寫一份參數，漏同步出過 bug）
    return FWorldNoise(WorldSeed, WorldH).SurfaceY(WorldX, WorldZ);
}

// ============================================================
// 結構蓋章（docs/plan-biome-structure-generation.md P3-2）
// ============================================================
static void StampStructuresIntoChunk(const FStructurePlanner& Planner, const FStructureStateTable* States, FIntVector CC, int32 Seed, int32 WorldH, TArray<FTileCell>& Cells)
{
    constexpr int32 S = WorldScale::ChunkSize;
    const int32 X0 = CC.X * S, Y0 = CC.Y * S, Z0 = CC.Z * S;
    const TArray<FStructurePlacement> Near = Planner.PlacementsNear(X0 + S / 2, Z0 + S / 2, S + 24);
    for (const FStructurePlacement& P : Near)
    {
        const int32 DefIdx = Planner.FindDefIndex(P.DefId);
        if (DefIdx == INDEX_NONE) continue;
        const FStructureTemplate* Tmpl = FStructureTemplateRegistry::Find(Planner.GetDefs()[DefIdx].TemplateId);
        if (!Tmpl) continue;   // 還沒有模板的結構：只有規劃、不蓋章
        // 被占領的外觀（疊在原模板上）：狀態＝覆寫表或初始決定；只有「Occupied」才疊
        const FStructureTemplate* Overlay = nullptr;
        if (States)
        {
            if (const FOccupationRule* Rule = FOccupationRegistry::FindRule(P.DefId))
            {
                const FStructureState St = States->Get(Planner, P);
                if (St.State == StructureStateId::Occupied())
                    if (const FOccupierDef* Occ = FOccupationRegistry::FindOccupier(*Rule, St.Occupier))
                        Overlay = FStructureTemplateRegistry::Find(Occ->OverlayTemplateId);
            }
        }
        // 垂直與水平的快速排除（模板操作最遠到 Radius＋16、垂直 ±(HalfHeight＋1)）
        if (Y0 + S - 1 < P.Center.Y - P.HalfHeight - 1 || Y0 > P.Center.Y + P.HalfHeight + 1) continue;
        const int32 Margin = (int32)(16 * StructureScale::Linear) + 8;   // 模板操作最遠到 Radius＋門寬等絕對尺寸（×放大倍率）
        if (X0 + S - 1 < P.Center.X - P.Radius - Margin || X0 > P.Center.X + P.Radius + Margin) continue;
        if (Z0 + S - 1 < P.Center.Z - P.Radius - Margin || Z0 > P.Center.Z + P.Radius + Margin) continue;

        for (int32 lz = 0; lz < S; ++lz)
        for (int32 ly = 0; ly < S; ++ly)
        for (int32 lx = 0; lx < S; ++lx)
        {
            const int32 wy = Y0 + ly;
            if (wy >= WorldH - 1) continue;                       // 基岩層不動
            const int32 Idx = lz * S * S + ly * S + lx;
            const EMaterialType Orig = static_cast<EMaterialType>(Cells[Idx].MaterialID);
            if (!Tmpl->bOverwriteWater && FMaterialRegistry::IsWater(Orig)) continue;   // 預設不覆蓋水體（地表水池、海）；沉船等模板可允許
            EMaterialType Cur = Orig, NewMat = Orig;
            bool bChanged = false;
            if (EvalStructureCell(*Tmpl, P, X0 + lx, wy, Z0 + lz, Orig, (uint32)Seed, NewMat)) { Cur = NewMat; bChanged = true; }
            if (Overlay && EvalStructureCell(*Overlay, P, X0 + lx, wy, Z0 + lz, Cur, (uint32)Seed, NewMat)) { Cur = NewMat; bChanged = true; }
            if (bChanged) Cells[Idx].MaterialID = static_cast<uint8>(Cur);
        }
    }
}

// ============================================================
// 靜態地形計算（純函數，可在任意 thread 呼叫）
// ============================================================
// 座標約定：Y=0 為世界頂部（天空），Y 增大方向為向下
// SurfaceY：地表 tile（Grass）的 Y 值
//   Y < SurfaceY           → Air（地面以上）
//   Y == SurfaceY          → Grass
//   SurfaceY < Y <= +3     → Dirt
//   Y > SurfaceY + 3       → Stone（可被洞穴雕刻）
//   Y == WorldH - 1        → Stone（基岩，不可雕刻）

void FMapGenerator3D::ComputeChunkData(FIntVector CC, int32 Seed, int32 Height,
                                        const TArray<FSurfaceWaterPool::FPoolDesc>& WaterPools,
                                        TArray<FTileCell>& OutCells,
                                        const FStructurePlanner* Planner,
                                        const FStructureStateTable* States)
{
    // 2026-12-25：高度、溫度、濕度、品種噪聲全部走共用的 FWorldNoise（docs/plan-biome-structure-generation.md P1-2）
    const FWorldNoise Noise(Seed, Height, Planner ? Planner->GetSpawn() : FIntPoint(0, 0));

    // 地層厚度、斑塊大小用遊戲單位（2026-12-25：原本寫 tile 數，次表層 4 tile＝25 cm，是 Godot 沒有 Grain 時的數字）
    const int32 SubsurfaceThick = WorldScale::UnitsI(3.f);   // 次表層 3 單位厚
    const int32 PatchSize       = WorldScale::UnitsI(3.f);   // 沼澤泥／苔蘚斑塊 3×3 單位
    // 洞穴 noise（兩個偏移場：a²+b² < 門檻 → 細長蟲洞）；頻率以「每遊戲單位」定義，÷Grain 換成每 tile
    const float CaveUnitFreq = 1.f / static_cast<float>(WorldScale::GrainCurrent);
    FastNoiseLite CA, CB;
    CA.SetSeed(Seed ^ 0xDEAD1234);
    CA.SetFrequency(0.04f * CaveUnitFreq);
    CB.SetSeed(Seed ^ 0xBEEF5678);
    CB.SetFrequency(0.04f * CaveUnitFreq);

    // 寬洞穴 noise
    FastNoiseLite WN;
    WN.SetSeed(Seed ^ 0xCAFEBABE);
    WN.SetFrequency(0.02f * CaveUnitFreq);

    constexpr int32 S = WorldScale::ChunkSize;
    OutCells.SetNumZeroed(S * S * S);

    // BIO-2：預計算此 chunk 內每個 XZ 欄的群系（避免三維迴圈中重複查 noise）
    // BiomeGrid[lz * S + lx] → 群系指針（指向 FBiomeRegistry::Biomes 靜態陣列，生命週期安全）
    const FBiomeDef* BiomeGrid[WorldScale::ChunkSize * WorldScale::ChunkSize];
    // 每欄預先算好：自然地表（含海洋下沉的海床）、是否海洋、浮空碎島的頂與底（避免三維迴圈裡每格重算 noise）
    int32 ColSurf[WorldScale::ChunkSize * WorldScale::ChunkSize];
    bool  ColOcean[WorldScale::ChunkSize * WorldScale::ChunkSize];
    int32 ColIsleBottom[WorldScale::ChunkSize * WorldScale::ChunkSize];
    const int32 SeaLevel = Noise.SeaLevelY();
    const int32 IsleTop  = Noise.IslandTopY();
    for (int32 lz = 0; lz < S; ++lz)
    for (int32 lx = 0; lx < S; ++lx)
    {
        const int32 WXi = CC.X * S + lx, WZi = CC.Z * S + lz;
        const int32 Col = lz * S + lx;
        BiomeGrid[Col]   = &FBiomeRegistry::QueryAt(Noise, WXi, WZi);
        ColSurf[Col]     = Noise.SeabedY(WXi, WZi);
        ColOcean[Col]    = (BiomeGrid[Col] == &FBiomeRegistry::GetOcean());
        ColIsleBottom[Col] = Noise.IslandBottomY(WXi, WZi);
    }

    for (int32 lz = 0; lz < S; ++lz)
    for (int32 ly = 0; ly < S; ++ly)
    for (int32 lx = 0; lx < S; ++lx)
    {
        int32 wx = CC.X * S + lx;
        int32 wy = CC.Y * S + ly;
        int32 wz = CC.Z * S + lz;

        // 基岩保護
        if (wy >= Height - 1)
        {
            int32 Idx = lz*S*S + ly*S + lx;
            OutCells[Idx].MaterialID = (uint8)EMaterialType::Stone_Cobble;
            continue;
        }

        // G-10：地表高度公式在 FWorldNoise::SurfaceY（Godot MapGenerator3D.cs:247-249）；
        // 2026-12-25：海洋區的地表已含下沉（ColSurf），一欄只算一次
        const int32 Col = lz * S + lx;
        int32 SurfaceY = ColSurf[Col];
        const bool bOcean = ColOcean[Col];

        // 地表水池覆寫（FSurfaceWaterPool::QueryOverride，對應 Godot GetSurfaceOverride()，
        // 懶加載每個 tile 查詢，跟 SurfaceY 一樣每格都要算，所以不能用全域一次性 PlaceInWorld）
        int32 EffSurfaceY = SurfaceY;
        EMaterialType PoolMat = EMaterialType::Air;
        const bool bPoolHit = !bOcean && FSurfaceWaterPool::QueryOverride(WaterPools, wx, wz, SurfaceY, EffSurfaceY, PoolMat);
        const bool bIsWaterPool = bPoolHit && PoolMat == EMaterialType::Water;

        // BIO-2：查詢此 XZ 欄的群系（預計算陣列，O(1) 查表）
        const FBiomeDef& Biome = *BiomeGrid[Col];

        uint8 MatID = 0;  // Air
        if (wy < EffSurfaceY)
        {
            MatID = 0;  // 水池水面以上（或一般地表以上）開放空間
            if (bOcean && wy >= SeaLevel) MatID = (uint8)EMaterialType::Water_Still;      // 海面以下灌滿靜水
            // 浮空碎島：島的頂（固定）到底（越靠中心越厚）；上層草、2 格泥土、其餘圓石
            if (ColIsleBottom[Col] >= 0 && wy >= IsleTop && wy <= ColIsleBottom[Col])
            {
                const int32 Depth = wy - IsleTop;
                MatID = Depth == 0 ? (uint8)EMaterialType::Grass : (Depth <= WorldScale::UnitsI(2.f) ? (uint8)EMaterialType::Dirt_Dry : (uint8)EMaterialType::Stone_Cobble);
            }
        }
        else if (bIsWaterPool && wy < SurfaceY)
        {
            // 水位到原始自然地表之間：填水（水池真正看到水的範圍）
            MatID = (uint8)EMaterialType::Water_Still;   // 湖泊用靜水（流速 0；旁邊挖開或有流水碰到才醒）
        }
        else if (wy == EffSurfaceY)
        {
            // 水池命中時保持水池材質；否則用群系地表材質（沙漠→Sand，凍原→Stone_Cobble，etc.）
            MatID = bPoolHit ? (uint8)(PoolMat == EMaterialType::Water ? EMaterialType::Water_Still : PoolMat) : (uint8)Biome.SurfaceMat;
        }
        else if (wy > EffSurfaceY && wy <= EffSurfaceY + SubsurfaceThick)
        {
            MatID = (uint8)Biome.SubsurfaceMat;  // 次表材質（沙漠→Sand，溫帶→Dirt_Dry，etc.）
        }
        else if (wy > EffSurfaceY + SubsurfaceThick)
        {
            MatID = (uint8)EMaterialType::Stone_Cobble;  // 深層岩石，所有群系相同
        }
        // wy < EffSurfaceY → Air（保持 0，上面已處理）

        // ── 2026-12-25 新地形材質（機率與範圍是【我補的，待確認】；全部用座標雜湊，thread-safe）──
        {
            auto H3 = [&](uint32 Salt) { uint32 h = (uint32)(wx / PatchSize) * 73856093u ^ (uint32)(wz / PatchSize) * 19349663u ^ Salt ^ (uint32)Seed; h *= 2654435761u; return (h >> 8) & 0xFFFFu; };
            auto Hc = [&](uint32 Salt) { uint32 h = (uint32)wx * 73856093u ^ (uint32)wy * 19349663u ^ (uint32)wz * 83492791u ^ Salt ^ (uint32)Seed; h *= 2654435761u; return (h >> 8) & 0xFFFFu; };
            const bool bTundra  = Biome.BiomeId == FName("SnowField");
            const bool bSwamp   = Biome.BiomeId == FName("Swamp");
            const bool bHighland= Biome.BiomeId == FName("AshHighland");
            // 沼澤地表：約 20% 的 3×3 區塊是泥、15% 是苔蘚（泥是半流體，只在凹處留著，不會流開）
            if (bSwamp && !bPoolHit && wy == EffSurfaceY)
            {
                const uint32 r = H3(11u) % 100u;
                if (r < 20u) MatID = (uint8)EMaterialType::Mud;
                else if (r < 35u) MatID = (uint8)EMaterialType::Moss;
            }
            // 高地次表層約 15% 是礫石；湖底一半是礫石
            if (bHighland && MatID == (uint8)Biome.SubsurfaceMat && Hc(23u) % 100u < 15u) MatID = (uint8)EMaterialType::Gravel;
            if (bIsWaterPool && wy == SurfaceY && Hc(29u) % 100u < 50u) MatID = (uint8)EMaterialType::Gravel;
            // 積雪層：凍原地表上方 1～3 格（暫定，之後會改）
            if (bTundra && !bPoolHit && wy < EffSurfaceY && wy >= EffSurfaceY - WorldScale::UnitsI(3.f) && (EffSurfaceY - wy) <= WorldScale::UnitsI(1.f) + (int32)(H3(31u) % (uint32)(3 * WorldScale::UnitsI(1.f) - WorldScale::UnitsI(1.f) + 1)))
                MatID = (uint8)EMaterialType::Snow;
            // 最深處（底部 10%）是古岩（遠古深層地穴底層的近似；還沒有地穴結構）
            if (MatID == (uint8)EMaterialType::Stone_Cobble && wy >= (int32)(Height * 0.9f) && wy < Height - 1) MatID = (uint8)EMaterialType::Ancient_Stone;
            // 地下深處零星的螢光菌（嵌在石頭裡，洞穴雕刻露出來才看得到）
            if (MatID == (uint8)EMaterialType::Stone_Cobble && wy > SurfaceY + WorldScale::UnitsI(12.f) && Hc(37u) % 500u == 0u) MatID = (uint8)EMaterialType::Glow_Fungus;
        }

        // 洞穴雕刻（只雕刻地下石頭/泥土，保留地表 + 基岩 + 水池水體本身不被雕空）
        if (MatID != 0 && MatID != (uint8)EMaterialType::Water && MatID != (uint8)EMaterialType::Water_Still && wy > SurfaceY && wy < Height - 1)
        {
            float a = CA.GetNoise((float)wx, (float)wy, (float)wz);
            float b = CB.GetNoise((float)wx + 1000.f, (float)wy + 1000.f, (float)wz + 1000.f);
            float w = WN.GetNoise((float)wx, (float)wy * 0.5f, (float)wz);

            if (a*a + b*b < 0.02f || w > 0.75f)
                MatID = 0;  // 雕空
        }

        int32 Idx = lz*S*S + ly*S + lx;
        OutCells[Idx].MaterialID = MatID;

        // H-4：每格微小色差（Godot TileWorld3D.cs:461 cell.Variant = _rng.Next(256)）。
        // 背景 thread 平行生成多個 chunk，不能共用可變 RNG 狀態，改用座標決定性雜湊
        // （與 PlaceOreVeinsInChunk 同款 LCG 常數，純函數無副作用，thread-safe）。
        uint32 VH = (uint32)wx * 1664525u ^ (uint32)wy * 22695477u ^ (uint32)wz * 1013904223u ^ (uint32)Seed;
        VH = VH * 1664525u + 1013904223u;
        OutCells[Idx].Variant = (uint8)(VH >> 8);
    }

    EnsureWalkableCavesInChunk(OutCells);
    PlaceOreVeinsInChunk(OutCells, CC, Seed, Height);
    AddDecorInChunk(OutCells, CC, Seed);

    // 結構蓋章（最後一步；純座標函數，跨 chunk 接縫連續）
    if (Planner) StampStructuresIntoChunk(*Planner, States, CC, Seed, Height, OutCells);
}

// ============================================================
// 非同步 chunk 排程
// ============================================================

void FMapGenerator3D::EnsureChunksAround(FTileWorld3D& World,
                                           int32 cx, int32 cy, int32 cz,
                                           int32 Radius, int32 MaxPerCall)
{
    int32 Launched = 0;
    for (int32 dcx = -Radius; dcx <= Radius && Launched < MaxPerCall; ++dcx)
    for (int32 dcy = -Radius; dcy <= Radius && Launched < MaxPerCall; ++dcy)
    for (int32 dcz = -Radius; dcz <= Radius && Launched < MaxPerCall; ++dcz)
    {
        FIntVector CC(cx+dcx, cy+dcy, cz+dcz);
        if (GeneratedChunks.Contains(CC) || InFlightChunks.Contains(CC)) continue;

        // 不生成超出世界高度的 chunk
        if (WorldH > 0)
        {
            int32 ChunkTopY = CC.Y * WorldScale::ChunkSize;
            if (ChunkTopY >= WorldH || CC.Y < 0) continue;
        }

        InFlightChunks.Add(CC);
        ++Launched;

        int32 Seed   = WorldSeed;
        int32 Height = WorldH;
        // Capture by value: lambda holds a shared ref, queue stays alive even if
        // FMapGenerator3D is destroyed before this task finishes (E-2 fix, 2026-06-28)
        TSharedPtr<TQueue<FPendingChunk, EQueueMode::Mpsc>> Queue = ReadyQueue;
        // 拷貝水池佈局（POD 陣列）進閉包，背景 thread 只讀，thread-safe
        TArray<FSurfaceWaterPool::FPoolDesc> Pools = WaterPool.GetPools();
        TSharedPtr<FStructurePlanner> Planner = StructurePlanner;   // 共用規劃器（快取加鎖，thread-safe）
        TSharedPtr<FStructureStateTable> States = StructureStates;  // 結構狀態表（加鎖，thread-safe）

        UE::Tasks::Launch(UE_SOURCE_LOCATION,
            [CC, Seed, Height, Queue, Pools = MoveTemp(Pools), Planner, States]()
            {
                FPendingChunk P;
                P.Coord = CC;
                ComputeChunkData(CC, Seed, Height, Pools, P.Cells, Planner.Get(), States.Get());
                Queue->Enqueue(MoveTemp(P));
            });
    }
}

// ============================================================
// 主執行緒：套用已算完的 chunk
// ============================================================

// 樹木生成前向宣告（實作在下方）
static void PlantTreesForChunk(FTileWorld3D& World, FIntVector CC, int32 Seed, const FStructurePlanner* Planner);

void FMapGenerator3D::ApplyPendingChunks(FTileWorld3D& World, int32 MaxPerFrame)
{
    constexpr int32 S = WorldScale::ChunkSize;
    int32 Applied = 0;
    FPendingChunk Pending;
    while (Applied < MaxPerFrame && ReadyQueue->Dequeue(Pending))
    {
        FIntVector CC = Pending.Coord;
        InFlightChunks.Remove(CC);
        GeneratedChunks.Add(CC);

        FChunk3D* C = World.GetOrCreateChunk(CC);
        check(Pending.Cells.Num() == S*S*S);

        // 保護已種植的樹木 tile：若現有 tile 是 Wood/Leaves（由鄰居 chunk 的樹已寫入），
        // 跳過覆寫，避免後生成的地形把跨 chunk 的樹磨掉（決策 3）
        const uint8 WoodID   = (uint8)EMaterialType::Wood;
        const uint8 LeavesID = (uint8)EMaterialType::Leaves;
        const uint8 CherryWoodID   = (uint8)EMaterialType::Wood_Cherry;
        const uint8 CherryLeavesID = (uint8)EMaterialType::Leaves_Cherry;
        for (int32 i = 0; i < S*S*S; ++i)
        {
            uint8 ExistingMat = C->Cells[i].MaterialID;
            if (ExistingMat == WoodID || ExistingMat == LeavesID || ExistingMat == CherryWoodID || ExistingMat == CherryLeavesID) continue;
            C->Cells[i] = Pending.Cells[i];
        }

        // 標記整個 chunk 的 dirty AABB → 觸發 Mesh 重建
        C->MarkDirty(0,   0,   0  );
        C->MarkDirty(S-1, S-1, S-1);

        // 套用後立刻種樹（主執行緒，可跨 chunk 呼叫 SetTile）
        PlantTreesForChunk(World, CC, WorldSeed, StructurePlanner.Get());

        ++Applied;
    }
}

// ============================================================
// 出生點計算
// ============================================================

FSpawnData FMapGenerator3D::ComputeSpawnPoint(const FTileWorld3D& /*World*/) const
{
    FSpawnData Out;
    int32 SpawnX = WorldW > 0 ? WorldW / 2 : 0;
    int32 SpawnZ = WorldD > 0 ? WorldD / 2 : 0;
    int32 SY     = GetHeightAt(SpawnX, SpawnZ);
    Out.PlayerSpawn = FIntVector(SpawnX, SY - 1, SpawnZ);  // 站在地表正上方
    return Out;
}

// ============================================================
// 礦脈生成（per-chunk 確定性 BFS blob）
// ============================================================

void FMapGenerator3D::PlaceOreVeinsInChunk(TArray<FTileCell>& Cells,
                                             FIntVector CC, int32 Seed, int32 WorldH)
{
    constexpr int32 S   = WorldScale::ChunkSize;
    const    int32  WY0 = CC.Y * S;

    // LCG 偽隨機（per-chunk 確定性，不需 Random 物件）
    uint32 St = (uint32)(CC.X * 1664525u ^ CC.Y * 22695477u ^ CC.Z * 1013904223u ^ (uint32)Seed);
    auto RandF = [&]() -> float  { St = St * 1664525u + 1013904223u; return float(St & 0xFFFFu) / 65535.f; };
    auto RandN = [&](int32 N) -> int32 { return N > 0 ? (int32)((St = St * 1664525u + 1013904223u) % (uint32)N) : 0; };

    struct FVeinCfg { EMaterialType Mat; float YMinR; float YMaxR; int32 Blobs; int32 MaxSz; };
    const FVeinCfg Cfgs[] = {
        { EMaterialType::Ore_Coal,         0.28f, 0.62f, 2, 9 },
        { EMaterialType::Ore_Copper,       0.44f, 0.78f, 2, 6 },
        { EMaterialType::Ore_Iron,         0.58f, 0.90f, 1, 5 },
        { EMaterialType::Ore_MagicCrystal, 0.74f, 0.95f, 1, 3 },
        // 2026-12-25 新礦（深度帶與大小是【我補的，待確認】；越深越稀有、越難挖）
        { EMaterialType::Ore_Tin,          0.40f, 0.75f, 1, 5 },
        { EMaterialType::Ore_Lead,         0.50f, 0.85f, 1, 5 },
        { EMaterialType::Ore_Sulfur,       0.60f, 0.90f, 1, 4 },
        { EMaterialType::Ore_Magnetite,    0.55f, 0.88f, 1, 4 },
        { EMaterialType::Ore_Gold,         0.65f, 0.92f, 1, 3 },
        { EMaterialType::Ore_Silver,       0.62f, 0.92f, 1, 3 },
        { EMaterialType::Ore_Tungsten,     0.70f, 0.95f, 1, 3 },
        { EMaterialType::Ore_Platinum,     0.80f, 0.97f, 1, 2 },
        { EMaterialType::Ore_Diamond,      0.85f, 0.98f, 1, 2 },
    };
    static const int32 D6[6][3] = {{0,1,0},{0,-1,0},{1,0,0},{-1,0,0},{0,0,1},{0,0,-1}};

    for (const FVeinCfg& Cfg : Cfgs)
    {
        int32 LYMin = FMath::Max(0,   FMath::RoundToInt(WorldH * Cfg.YMinR) - WY0);
        int32 LYMax = FMath::Min(S-1, FMath::RoundToInt(WorldH * Cfg.YMaxR) - WY0);
        if (LYMin > LYMax) continue;

        for (int32 Blob = 0; Blob < Cfg.Blobs; ++Blob)
        {
            int32 lx = RandN(S), ly = LYMin + RandN(LYMax - LYMin + 1), lz = RandN(S);
            int32 SI = lz*S*S + ly*S + lx;
            if (Cells[SI].MaterialID != (uint8)EMaterialType::Stone_Cobble) continue;

            Cells[SI].MaterialID = (uint8)Cfg.Mat;
            int32 Placed = 1;
            TArray<int32> BfsQ;
            BfsQ.Reserve(Cfg.MaxSz);
            BfsQ.Add(SI);

            for (int32 Qi = 0; Qi < BfsQ.Num() && Placed < Cfg.MaxSz; ++Qi)
            {
                int32 I = BfsQ[Qi];
                int32 ix = I % S, iy = (I / S) % S, iz = I / (S * S);
                for (const auto& D : D6)
                {
                    if (Placed >= Cfg.MaxSz) break;
                    int32 nx = ix+D[0], ny = iy+D[1], nz = iz+D[2];
                    if ((uint32)nx>=(uint32)S||(uint32)ny>=(uint32)S||(uint32)nz>=(uint32)S) continue;
                    int32 NI = nz*S*S + ny*S + nx;
                    if (Cells[NI].MaterialID != (uint8)EMaterialType::Stone_Cobble) continue;
                    if (RandF() < 0.65f) { Cells[NI].MaterialID = (uint8)Cfg.Mat; BfsQ.Add(NI); ++Placed; }
                }
            }
        }
    }
}

// ============================================================
// 可行進洞穴保證（per-chunk，確保洞穴地板有 >= PlayerH 格淨空）
// ============================================================

void FMapGenerator3D::EnsureWalkableCavesInChunk(TArray<FTileCell>& Cells)
{
    constexpr int32 S        = WorldScale::ChunkSize;
    constexpr int32 MinClear = WorldScale::PlayerH;  // 2

    for (int32 lz = 0; lz < S; ++lz)
    for (int32 lx = 0; lx < S; ++lx)
    {
        for (int32 ly = 1; ly < S - 1; ++ly)
        {
            if (Cells[lz*S*S + ly*S + lx].MaterialID     != 0) continue;  // not air
            if (Cells[lz*S*S + (ly+1)*S + lx].MaterialID == 0) continue;  // below is air → not a floor

            // Count headroom upward (toward smaller ly)
            int32 Clear = 1;
            for (int32 up = ly - 1; up >= 0 && Cells[lz*S*S + up*S + lx].MaterialID == 0; --up)
                ++Clear;

            if (Clear < MinClear)
            {
                int32 TopAir = ly - (Clear - 1);
                int32 ToCarve = MinClear - Clear;
                for (int32 i = 1; i <= ToCarve; ++i)
                {
                    int32 ty = TopAir - i;
                    if (ty < 0) break;
                    Cells[lz*S*S + ty*S + lx].MaterialID = 0;
                }
            }
        }
    }
}

// ============================================================
// ============================================================
// 樹木生成（主執行緒，ApplyPendingChunks 後呼叫，可跨 chunk 寫入）
// 決策 3：ComputeChunkData 只算地形，樹木在此階段用 SetTile 跨 chunk 放置
// 決策 4：純 tile，樹幹間距 ≥ 6 tiles，BFS 天然以空氣隔斷——不需 ATreeActor
// ============================================================

static void PlantTreesForChunk(FTileWorld3D& World, FIntVector CC, int32 Seed, const FStructurePlanner* Planner)
{
    constexpr int32 S       = WorldScale::ChunkSize;
    // 樹的尺寸以遊戲單位定義（2026-12-25：原本寫 tile 數，樹幹 5～7 tile＝31～44 cm，是 Godot 沒有 Grain 時的數字）
    const int32 TrunkMin   = WorldScale::UnitsI(5.f);     // 樹幹最短高度（5 單位）
    const int32 TrunkMax   = WorldScale::UnitsI(7.f);     // 樹幹最長高度
    const int32 CrownR     = WorldScale::UnitsI(2.f);     // 樹冠半徑
    const int32 CrownH     = WorldScale::UnitsI(3.f);     // 樹冠高度（往上）
    const int32 TrunkR     = FMath::Max(0, WorldScale::UnitsI(0.25f) - 1);   // 樹幹半徑（0.25 單位；Grain 16＝3 tile 半徑、約 7 tile 粗）
    const int32 MinSpacing = WorldScale::UnitsI(6.f);     // 樹幹間距（6 單位，保證樹冠不相連）

    // BIO-3：群系 noise（共用 FWorldNoise，與地形生成同一份參數）
    const FWorldNoise TreeNoise(Seed, World.Height > 0 ? World.Height : WorldScale::DefaultWorldHeight, Planner ? Planner->GetSpawn() : FIntPoint(0, 0));

    auto FloorDiv = [](int32 A, int32 B) { return A >= 0 ? A / B : -((-A + B - 1) / B); };

    // 以 MinSpacing 為邊長的網格：每格最多一棵樹，位置在格內隨機（只由格座標＋種子決定，跟 chunk 無關）；
    // 位置落在這個 chunk 的 XZ 範圍內才由這個 chunk 種（間距大於 chunk 時，原本「每個 chunk 掃格點」的寫法會漏掉）
    const int32 X0 = CC.X * S, Z0 = CC.Z * S;
    for (int32 cz = FloorDiv(Z0, MinSpacing); cz <= FloorDiv(Z0 + S - 1, MinSpacing); ++cz)
    for (int32 cx = FloorDiv(X0, MinSpacing); cx <= FloorDiv(X0 + S - 1, MinSpacing); ++cx)
    {
        uint32 St = (uint32)(cx * 1013904223u ^ cz * 1664525u ^ (uint32)Seed ^ 0xF00Du);
        auto RandU = [&]() -> uint32 { St = St * 1664525u + 1013904223u; return St >> 8; };
        auto RandN = [&](int32 N) -> int32 { return N > 0 ? (int32)(RandU() % (uint32)N) : 0; };
        auto RandF = [&]() -> float { return float(RandU() & 0xFFFF) / 65535.f; };

        const int32 wx_tree = cx * MinSpacing + RandN(MinSpacing);
        const int32 wz_tree = cz * MinSpacing + RandN(MinSpacing);
        if (wx_tree < X0 || wx_tree >= X0 + S || wz_tree < Z0 || wz_tree >= Z0 + S) continue;

        // 地表結構（城邦、火山…）的占地內不種樹
        if (Planner && Planner->IsInsideSurfaceStructure(wx_tree, wz_tree, CrownR)) continue;
        const FBiomeDef& Biome_tree = FBiomeRegistry::QueryAt(TreeNoise, wx_tree, wz_tree);
        const float TreeProb = 0.20f * Biome_tree.TreeDensityMult;
        if (RandF() > TreeProb) continue;

        const int32 wx = wx_tree;
        const int32 wz = wz_tree;

        // 找地表（從 chunk 頂往下掃，找第一個 Grass tile）
        int32 SurfaceY = -1;
        int32 ChunkTopY    = CC.Y * S;
        int32 ChunkBottomY = ChunkTopY + S - 1;
        for (int32 wy = ChunkTopY; wy <= ChunkBottomY; ++wy)
        {
            if (World.GetTile(wx, wy, wz) == EMaterialType::Grass)
            {
                SurfaceY = wy;
                break;
            }
        }
        if (SurfaceY < 0) continue;  // 此 XZ 在此 chunk 沒有地表

        const int32 TrunkH = TrunkMin + RandN(TrunkMax - TrunkMin + 1);
        const int32 TreeTop = SurfaceY - TrunkH - CrownH;
        if (TreeTop < 0) continue;  // 超出世界頂部

        // 確認中心樹幹與樹冠範圍為 Air（避免插進已有的樹／洞穴頂板）
        bool bClear = true;
        for (int32 dy = 1; dy <= TrunkH + CrownH && bClear; ++dy)
            if (World.GetTile(wx, SurfaceY - dy, wz) != EMaterialType::Air) bClear = false;
        if (!bClear) continue;

        // 種樹幹（圓柱，半徑 TrunkR）
        for (int32 dy = 1; dy <= TrunkH; ++dy)
        for (int32 dz = -TrunkR; dz <= TrunkR; ++dz)
        for (int32 dx = -TrunkR; dx <= TrunkR; ++dx)
        {
            if (dx*dx + dz*dz > TrunkR*TrunkR + TrunkR) continue;
            World.SetTile(wx + dx, SurfaceY - dy, wz + dz, Biome_tree.TrunkMat);
        }

        // 種樹冠（CrownH 層；下面 2/3 半徑 CrownR，頂部 1/3 半徑減半；圓形裁切）
        const int32 CrownBase = SurfaceY - TrunkH;
        for (int32 cy = 0; cy < CrownH; ++cy)
        {
            const int32 R = (cy >= CrownH * 2 / 3) ? FMath::Max(1, CrownR / 2) : CrownR;
            const int32 wy = CrownBase - cy;
            for (int32 dz = -R; dz <= R; ++dz)
            for (int32 dx = -R; dx <= R; ++dx)
            {
                if (dx*dx + dz*dz > R*R) continue;
                if (World.GetTile(wx+dx, wy, wz+dz) == EMaterialType::Air)
                    World.SetTile(wx+dx, wy, wz+dz, Biome_tree.LeafMat);
            }
        }
    }
}

// ============================================================
// 裝飾（per-chunk 確定性：鐘乳石從天花板往下 + 小水坑在洞穴地板）
// ============================================================

void FMapGenerator3D::AddDecorInChunk(TArray<FTileCell>& Cells, FIntVector CC, int32 Seed)
{
    constexpr int32 S = WorldScale::ChunkSize;
    uint32 St = (uint32)(CC.X * 1013904223u ^ CC.Y * 1664525u ^ CC.Z * 22695477u ^ (uint32)Seed ^ 0xBEEFu);
    auto RandF = [&]() -> float  { St = St * 1664525u + 1013904223u; return float(St & 0xFFFFu) / 65535.f; };
    auto RandN = [&](int32 N) -> int32 { return N > 0 ? (int32)((St = St * 1664525u + 1013904223u) % (uint32)N) : 0; };

    // 鐘乳石：air tile，上方（ly-1）是 Stone → 往下（+Y）生長
    for (int32 lz = 0; lz < S; ++lz)
    for (int32 ly = 1; ly < S - 3; ++ly)
    for (int32 lx = 0; lx < S; ++lx)
    {
        if (Cells[lz*S*S + ly*S + lx].MaterialID     != 0)                       continue;
        if (Cells[lz*S*S + (ly-1)*S + lx].MaterialID != (uint8)EMaterialType::Stone_Cobble) continue;
        if (RandF() >= 0.04f) continue;

        int32 Len = 1 + RandN(3);
        for (int32 i = 0; i < Len; ++i)
        {
            int32 ty = ly + i;
            if (ty >= S) break;
            int32 TI = lz*S*S + ty*S + lx;
            if (Cells[TI].MaterialID != 0) break;
            Cells[TI].MaterialID = (uint8)EMaterialType::Stone_Cobble;
        }
    }

    // 小水坑：air tile，下方（ly+1）是 Stone → 在此 air 位置放 Water
    for (int32 lz = 1; lz < S-1; ++lz)
    for (int32 ly = 1; ly < S-1; ++ly)
    for (int32 lx = 1; lx < S-1; ++lx)
    {
        if (Cells[lz*S*S + ly*S + lx].MaterialID     != 0)                       continue;
        if (Cells[lz*S*S + (ly+1)*S + lx].MaterialID != (uint8)EMaterialType::Stone_Cobble) continue;
        if (RandF() >= 0.03f) continue;

        for (int32 dz = -1; dz <= 1; ++dz)
        for (int32 dx = -1; dx <= 1; ++dx)
        {
            int32 px = lx + dx, pz = lz + dz;
            if ((uint32)px >= (uint32)S || (uint32)pz >= (uint32)S) continue;
            int32 PIdx = pz*S*S + ly*S + px;
            if (Cells[PIdx].MaterialID == 0)
                Cells[PIdx].MaterialID = (uint8)EMaterialType::Water;
        }
    }
}

// ============================================================
// FloodFill3D（BFS 可達空格集合，主執行緒用）
// ============================================================

TSet<FIntVector> FMapGenerator3D::FloodFill3D(FTileWorld3D& World, FIntVector Start,
                                               FIntVector BMin, FIntVector BMax)
{
    TSet<FIntVector> Visited;
    if (World.GetTile(Start.X, Start.Y, Start.Z) != EMaterialType::Air) return Visited;

    TQueue<FIntVector> Queue;
    Queue.Enqueue(Start);
    Visited.Add(Start);

    static const FIntVector Dirs6[] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    while (!Queue.IsEmpty())
    {
        FIntVector Pos;
        Queue.Dequeue(Pos);
        for (const FIntVector& D : Dirs6)
        {
            FIntVector N = Pos + D;
            if (N.X < BMin.X || N.X > BMax.X ||
                N.Y < BMin.Y || N.Y > BMax.Y ||
                N.Z < BMin.Z || N.Z > BMax.Z) continue;
            if (World.GetTile(N.X, N.Y, N.Z) != EMaterialType::Air) continue;
            bool bAlreadyIn = false;
            Visited.Add(N, &bAlreadyIn);
            if (!bAlreadyIn) Queue.Enqueue(N);
        }
    }
    return Visited;
}

// ============================================================
// PostProcessRegion（連通性後處理，主執行緒，初始生成區全 Apply 後呼叫）
// ============================================================

void FMapGenerator3D::PostProcessRegion(FTileWorld3D& World,
                                         FIntVector ChunkMin, FIntVector ChunkMax)
{
    constexpr int32 S = WorldScale::ChunkSize;
    FIntVector WMin(ChunkMin.X * S, ChunkMin.Y * S, ChunkMin.Z * S);
    FIntVector WMax((ChunkMax.X+1) * S - 1, (ChunkMax.Y+1) * S - 1, (ChunkMax.Z+1) * S - 1);
    if (WorldW > 0) WMax.X = FMath::Min(WMax.X, WorldW - 1);
    if (WorldH > 0) WMax.Y = FMath::Min(WMax.Y, WorldH - 1);
    if (WorldD > 0) WMax.Z = FMath::Min(WMax.Z, WorldD - 1);

    int32 MidX = (WMin.X + WMax.X) / 2;
    int32 MidZ = (WMin.Z + WMax.Z) / 2;
    int32 SurfY = GetHeightAt(MidX, MidZ);

    // 找到一個確實是 Air 的出發點
    FIntVector Start(MidX, FMath::Max(WMin.Y, SurfY - 1), MidZ);
    while (Start.Y <= WMax.Y && World.GetTile(Start.X, Start.Y, Start.Z) != EMaterialType::Air)
        ++Start.Y;
    if (Start.Y > WMax.Y) return;

    TSet<FIntVector> Visited = FloodFill3D(World, Start, WMin, WMax);
    int32 CaveDeepY = WMin.Y + FMath::RoundToInt((WMax.Y - WMin.Y) * 0.35f);

    // 每隔 4 格掃描一列：若有孤立 Air，從地表打通垂直通道
    int32 XFrom = WMin.X + (WMax.X - WMin.X) / 4;
    int32 XTo   = WMin.X + (WMax.X - WMin.X) * 3 / 4;
    int32 ZFrom = WMin.Z + (WMax.Z - WMin.Z) / 4;
    int32 ZTo   = WMin.Z + (WMax.Z - WMin.Z) * 3 / 4;

    for (int32 x = XFrom; x <= XTo; x += 4)
    for (int32 z = ZFrom; z <= ZTo; z += 4)
    {
        int32 ColSurf = GetHeightAt(x, z);
        for (int32 y = CaveDeepY; y <= WMax.Y - 2; ++y)
        {
            if (World.GetTile(x, y, z) != EMaterialType::Air) continue;
            if (Visited.Contains(FIntVector(x, y, z))) continue;

            // 孤立洞穴：從地表 Y 向下打通通道
            for (int32 sy = FMath::Max(WMin.Y, ColSurf); sy <= y; ++sy)
                World.SetTile(x, sy, z, EMaterialType::Air);
            break;
        }
    }
    // 地表水池已改為 ComputeChunkData() 每格懶加載查詢（FSurfaceWaterPool::QueryOverride），
    // 不再需要在此額外呼叫 PlaceInWorld（UE5 沒有 Godot 的「初始條帶」獨立路徑，全部 chunk
    // 一律經由 ComputeChunkData 生成，PostProcessRegion 在此只負責連通性後處理）。
}
