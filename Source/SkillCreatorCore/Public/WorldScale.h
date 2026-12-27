#pragma once
#include "CoreMinimal.h"
#include "GridPos.h"

// ══════════════════════════════════════════════════════════════════════════
//  WorldScale — 世界尺度單一真相
//
//  ⚠️  規則：所有與 tile 大小有關的數值都必須在此推導，不得在其他地方硬寫。
//      改 TileSizeCm → Rebuild → 玩家/敵人/鏡頭/採掘全部自動跟進。
//
//  座標系對照：
//      Voxel  X = 水平（東）   Y = 從天頂向下（0=天頂, WorldH=地底）  Z = 深度（南）
//      UE5    X = 水平（東）   Y = 深度（南）                          Z = 向上
//
//  換算：
//      UE5 → Voxel：WorldToTile(FVector, WorldH)
//      Voxel → UE5：TileToWorld(X, Y, Z, WorldH)
// ══════════════════════════════════════════════════════════════════════════
namespace WorldScale
{
    // ── 基礎常數（唯一需要手動調整的地方）────────────────────────────────
    // ⚠️ GrainCurrent 必須在 PlayerW/PlayerH/TileSizeCm 之前宣告（constexpr 前向引用限制）
    // 對應 Godot WorldScale.cs Grain=16：1 遊戲單位 = 16 tile。
    // 改此值 → Rebuild → 玩家體型/TileSize/採掘範圍/形狀半徑全部自動跟進。
    constexpr int32 GrainCurrent       = 6;      // 目前 Grain（一遊戲單位的單邊 tile 數；2026-12-25 由 16 縮到 6，為了拉大視野）
    constexpr int32 GrainRef           = 16;     // 噪聲頻率／地形尺度的設計基準 Grain（Godot 原版）
    // 地形噪聲是以「每 tile 週期」設計的（基準 Grain=16），換 Grain 時頻率要乘此倍率，
    // 才能讓同一個種子在不同 Grain 下地形的遊戲單位尺度一致。
    constexpr float FreqScale          = static_cast<float>(GrainRef) / static_cast<float>(GrainCurrent);
    constexpr int32 GrainTarget        = 64;      // 長期目標（M-10 GPU CA 後）
    // chunk 邊長＝ChunkUnits 格（2026-12-25 使用者決定：chunk 要包含整數個格、跟著 Grain 走；K＝ChunkUnits＝4，依電腦端筆記
    // docs/note-chunk-k4-from-desktop.md：K＝1 的 chunk 太多〔視野 96 格約 70 萬個〕，K＝16 單塊太大）。
    // Grain 6＝24 tile、Grain 16＝64 tile（26 萬格、約 1.3 MB）、Grain 64 單塊 1680 萬格太大，要先做稀疏儲存／LOD。
    // ⚠️ 換 Grain 或 K，舊存檔（chunk 檔頭記錄 Grain 與 K）會被拒收並重新生成。
    constexpr int32 ChunkUnits         = 4;
    constexpr int32 ChunkSize          = ChunkUnits * GrainCurrent;
    constexpr int32 MegaChunkMult      = 2;       // Mega-Chunk ＝ 2×2×2 個 chunk（渲染網格 48³ tile；mega＝1 時視野 96 格要 1.4 萬個網格，繪製與重建都太多）
    constexpr int32 PlayerW            = GrainCurrent;          // 玩家寬度（tile）= 1 遊戲單位
    constexpr int32 PlayerH            = GrainCurrent * 2;      // 玩家高度（tile）= 2 遊戲單位 = 200cm @ Grain=16
    constexpr float TileSizeCm         = 100.f / static_cast<float>(GrainCurrent);  // 每 tile 邊長（cm）= 1m / Grain
    // ── 單位換算（2026-12-25 使用者定案：Grain＝遊戲單位；距離、範圍、半徑、速度、尺度一律以 Grain 為依據）──
    // 設計文件的「格」＝遊戲單位（1 m）。程式寫距離一律用 Units(設計數字)，得到 tile 數；只有逐格 CA、體素化閾值等
    // 極少數情況才直接寫 tile，並在註解說明。GrainScale＝相對 Grain 16 的倍率（Grain 16 時為 1），用於「在 Grain 16
    // 寫成 tile 數的生成常數」（結構、噪聲頻率…）跟著 Grain 縮放。
    constexpr float GrainScale = static_cast<float>(GrainCurrent) / 16.f;
    constexpr float Units(float GameUnits)  { return GameUnits * static_cast<float>(GrainCurrent); }
    constexpr int32 UnitsI(float GameUnits) { return static_cast<int32>(GameUnits * static_cast<float>(GrainCurrent) + 0.5f); }
    // ── CA 物理步進（2026-12-25 使用者決定：CA 物理速度固定為格/秒）──────────────────────────
    // 每個 CA 步每格移動 1 tile，所以速度＝步進頻率 ÷ Grain。以前每幀走一步（60 fps、Grain 16＝3.75 格/秒），速度隨幀率與
    // Grain 變。現在固定步進頻率＝60 × GrainScale（Grain 16＝60 Hz＝3.75 格/秒；Grain 6＝22.5 Hz；Grain 64＝240 Hz）：
    // 速度恆為 3.75 格/秒（水流、落沙、氣體上升、火勢蔓延的前進速度都是），與幀率、Grain 無關。
    // 計時用 FTileWorld3D::TickCa（累加器，單幀最多補 CaMaxStepsPerFrame 步，落後太多就放慢而不是卡死）。
    constexpr float CaStepsPerSecond   = 60.f * (static_cast<float>(GrainCurrent) / 16.f);
    constexpr int32 CaMaxStepsPerFrame = 4;
    // 以「Grain 16、60 Hz 步」計的壽命（火焰、氣體倒數）→ 目前步進頻率下的步數，維持秒數不變（uint8 上限 255）
    constexpr int32 CaTicks(float StepsAt16)
    {
        const int32 N = static_cast<int32>(StepsAt16 * (static_cast<float>(GrainCurrent) / 16.f) + 0.5f);
        return N < 1 ? 1 : (N > 255 ? 255 : N);
    }
    constexpr int32 DefaultWorldHeight = 32 * GrainCurrent;   // 32 格＝8 個 chunk 層（ChunkUnits＝4）   // 垂直上限 32 遊戲單位（Grain 16＝512 tile）；AVoxelWorldActor::WorldHeight 預設值
    static_assert(DefaultWorldHeight % ChunkSize == 0, "世界高度必須是 chunk 邊長的整數倍");
    // 體素精細度閾值：物件最短邊長 / TileSizeCm 需達到此值才在 Auto 模式下走 Route A
    // 見 plan-voxelization.md §十六
    constexpr int32 MinFidelityTiles  = 8;

    // ── 衍生常數：玩家碰撞膠囊 ────────────────────────────────────────
    // 半徑比 tile 略窄（×0.45）使玩家能緊貼牆壁移動而不卡住
    constexpr float CapsuleRadius      = TileSizeCm * PlayerW * 0.45f;
    constexpr float CapsuleHalfHeight  = TileSizeCm * PlayerH * 0.5f;

    // ── 衍生常數：鏡頭彈簧臂 ──────────────────────────────────────────
    // 2026-12-25：原本 20 tile／1.5 tile（Grain 16＝125／9.4 cm，Grain 6＝333／25 cm，隨 Grain 變）；改成以格定義、與 Grain 無關。
    // 【我補的，待確認】3 格（300 cm）、臂根上移 0.25 格（25 cm）
    constexpr float CameraArmLength    = 3.f * 100.f;
    constexpr float CameraArmZOffset   = 0.25f * 100.f;
    // 格→公分（1 格＝100 cm，與 Grain 無關）
    constexpr float GeCm(float Ge) { return Ge * 100.f; }

    // ── 全域重力倍率（1.0=正常；0.5=月球；2.0=重力異常區）────────────────
    // APhysicalItemActor::PhysicsTick 讀取此值。
    // 未來 per-region 版本：AVoxelWorldActor 持有 TArray<FGravityZone>。
    inline float GlobalGravityScale = 1.0f;

    // ── 衍生常數：移動 ────────────────────────────────────────────────
    // WalkSpeed：以「遊戲單位/s」表示（1 遊戲單位 = GrainCurrent tiles = 100 cm）。
    // TileSizeCm * GrainCurrent = 100 cm（恆等式），故 4 遊戲單位/s = 400 cm/s（不隨 Grain 改變）。
    constexpr float WalkSpeedCm        = TileSizeCm * static_cast<float>(GrainCurrent) * 4.f;  // ≡ 400 cm/s
    // 跳躍與重力（2026-12-25 使用者決定：正常跳高 1.25 格；與 Grain 無關，以遊戲單位／公分定義）：
    //   跳高 1.25 遊戲單位（設計文件 plan-material-physics P-17）、有效重力 30 單位/s²（＝Godot 的 30，原本被當成 30 tile/s²，Grain 加入後沒重新縮放）、
    //   起跳速度 ＝ √(2·g·h) ＝ √(2×3000×125) ＝ 866.025 cm/s，滯空約 1.2 秒。
    //   重力變強後，墜落傷害另用 ImpactDamage::FallDamage（常數依重力比例換算，墜落高度對傷害的關係不變）。
    constexpr float GravityCmPerSec2   = 3000.f;                               // 30 遊戲單位/s²
    constexpr float JumpHeightUnits    = 1.25f;                                // 遊戲單位
    constexpr float JumpZVelocityCm    = 866.025f;
    // 二段跳（2026-12-27）：在空中給 JumpZVelocity × 此倍率的向上速度；最高點 ≈ 一段跳最高點 + 一段跳高 × 倍率²（在一段跳頂點再跳時最高）
    constexpr float DoubleJumpVelocityMult = 0.9f;
    constexpr float DoubleJumpApexUnits    = JumpHeightUnits * (1.f + DoubleJumpVelocityMult * DoubleJumpVelocityMult);   // 約 2.26 格                             // √(2 × 3000 × 125)
    // 舊重力（Grain 16 時 980×6.25/30＝204.17 cm/s²）：墜落傷害常數是用它校準的
    constexpr float LegacyGravityCmPerSec2 = 980.f * 6.25f / 30.f;
    // GravityScale（相對 UE 世界重力 980 cm/s²）
    constexpr float GravityScaleMult   = GravityCmPerSec2 / 980.f;

    // ── 衍生常數：採掘 / 放置（對應 Godot PlayerController.cs MiningRange / Main.cs _shapeRadius）─
    // Godot: MiningRange => BodyH * 6f（PlayerController.cs:42）；BodyH 預設 = WorldScale.PlayerH。
    // UE5 用自己的 PlayerH（tile 高度）重新推導，不照抄 Godot 的 32/6 數字。
    constexpr int32 MiningRangeTiles   = PlayerH * 6;                          // ~6× 玩家高度（tile）
    // Godot: _shapeRadius = WorldScale.PlayerH/6（Main.cs:72），下限 1。
    constexpr int32 DefaultShapeRadius = (PlayerH / 6 > 0) ? (PlayerH / 6) : 1; // 預設形狀半徑（tile）

    // ── 互動距離（docs/plan-item-crafting-system.md §五，規格沒給具體數字，
    // 暫定 MiningRangeTiles 的一半，避免穿牆互動）─────────────────────────
    constexpr int32 InteractRangeTiles = MiningRangeTiles / 2;

    // ── 座標轉換：Voxel → UE5 FVector ────────────────────────────────
    inline FVector TileToWorld(int32 VoxX, int32 VoxY, int32 VoxZ,
                                int32 WorldH = DefaultWorldHeight)
    {
        return FVector(
            static_cast<float>(VoxX)          * TileSizeCm,  // voxX  → UE5 X
            static_cast<float>(VoxZ)          * TileSizeCm,  // voxZ  → UE5 Y
            static_cast<float>(WorldH - VoxY) * TileSizeCm   // voxY  → UE5 Z（反轉）
        );
    }

    inline FVector TileToWorld(const FGridPos& P, int32 WorldH = DefaultWorldHeight)
    {
        return TileToWorld(P.X, P.Y, P.Z, WorldH);
    }

    // ── 座標轉換：UE5 FVector → Voxel FGridPos（整數，用於 gameplay 查格）──
    inline FGridPos WorldToTile(const FVector& UELoc, int32 WorldH = DefaultWorldHeight)
    {
        const float InvS = 1.f / TileSizeCm;
        return FGridPos(
            FMath::RoundToInt(UELoc.X * InvS),
            FMath::RoundToInt(static_cast<float>(WorldH) - UELoc.Z * InvS),
            FMath::RoundToInt(UELoc.Y * InvS)
        );
    }

    // ── 座標轉換：UE5 FVector → Voxel FVector（浮點，用於射線/插值）────
    inline FVector WorldToTileF(const FVector& UELoc, int32 WorldH = DefaultWorldHeight)
    {
        const float InvS = 1.f / TileSizeCm;
        return FVector(
            UELoc.X * InvS,
            static_cast<float>(WorldH) - UELoc.Z * InvS,
            UELoc.Y * InvS
        );
    }

    // ── 方向向量轉換：UE5 方向 → Voxel 方向（不乘尺度，只轉軸）────────
    inline FVector DirToVoxel(const FVector& UEDir)
    {
        return FVector(UEDir.X, -UEDir.Z, UEDir.Y);
    }
}
