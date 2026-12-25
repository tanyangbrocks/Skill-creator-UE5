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
    constexpr int32 ChunkSize          = 16;      // chunk 邊長（tile）
    constexpr int32 MegaChunkMult      = 4;       // Mega-Chunk = 4×4×4 chunks = 64³ tiles
    // ⚠️ GrainCurrent 必須在 PlayerW/PlayerH/TileSizeCm 之前宣告（constexpr 前向引用限制）
    // 對應 Godot WorldScale.cs Grain=16：1 遊戲單位 = 16 tile。
    // 改此值 → Rebuild → 玩家體型/TileSize/採掘範圍/形狀半徑全部自動跟進。
    constexpr int32 GrainCurrent       = 16;     // 目前 Grain（對應 Godot WorldScale.cs Grain=16）
    constexpr int32 GrainTarget        = 64;      // 長期目標（M-10 GPU CA 後）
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
    constexpr int32 DefaultWorldHeight = 32 * GrainCurrent;   // 垂直上限 32 遊戲單位（Grain 16＝512 tile）；AVoxelWorldActor::WorldHeight 預設值
    // 體素精細度閾值：物件最短邊長 / TileSizeCm 需達到此值才在 Auto 模式下走 Route A
    // 見 plan-voxelization.md §十六
    constexpr int32 MinFidelityTiles  = 8;

    // ── 衍生常數：玩家碰撞膠囊 ────────────────────────────────────────
    // 半徑比 tile 略窄（×0.45）使玩家能緊貼牆壁移動而不卡住
    constexpr float CapsuleRadius      = TileSizeCm * PlayerW * 0.45f;
    constexpr float CapsuleHalfHeight  = TileSizeCm * PlayerH * 0.5f;

    // ── 衍生常數：鏡頭彈簧臂 ──────────────────────────────────────────
    constexpr float CameraArmLength    = TileSizeCm * 20.f;  // 20 tile 距離
    constexpr float CameraArmZOffset   = TileSizeCm * 1.5f;  // 臂根向上 1.5 tile

    // ── 全域重力倍率（1.0=正常；0.5=月球；2.0=重力異常區）────────────────
    // APhysicalItemActor::PhysicsTick 讀取此值。
    // 未來 per-region 版本：AVoxelWorldActor 持有 TArray<FGravityZone>。
    inline float GlobalGravityScale = 1.0f;

    // ── 衍生常數：移動 ────────────────────────────────────────────────
    // WalkSpeed：以「遊戲單位/s」表示（1 遊戲單位 = GrainCurrent tiles = 100 cm）。
    // TileSizeCm * GrainCurrent = 100 cm（恆等式），故 4 遊戲單位/s = 400 cm/s（不隨 Grain 改變）。
    constexpr float WalkSpeedCm        = TileSizeCm * static_cast<float>(GrainCurrent) * 4.f;  // ≡ 400 cm/s
    // 跳躍與重力（2026-12-25 改成與 Grain 無關：以公分／遊戲單位定義，Grain 變了跳高與落速不變）：
    //   有效重力 g ＝ 204.1667 cm/s²（＝2.0417 遊戲單位/s²，＝原本 Grain 16 的 980×6.25/30）、跳高 0.1875 單位（18.75 cm，＝原本 3 tile）、
    //   JumpZVelocity ＝ √(2·g·h) ＝ 87.5 cm/s。⚠️ 這組數字本身疑似寫錯（沿用 Godot 還沒有 Grain 時的 tile 數字：跳 3 tile、重力 30 tile/s²，
    //   Grain 加入後沒重新縮放）；設計文件寫正常跳高 1.25 格。數字沒改是因為墜落／撞擊傷害校準綁在重力上，見 docs/審查-距離單位.md §十一。
    constexpr float GravityCmPerSec2   = 980.f * 6.25f / 30.f;                // 204.1667 cm/s²
    constexpr float JumpHeightUnits    = 3.f / 16.f;                            // 0.1875 遊戲單位
    constexpr float JumpZVelocityCm    = 87.5f;                                 // √(2 × 204.1667 × 18.75)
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
