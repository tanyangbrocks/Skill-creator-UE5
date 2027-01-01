#pragma once
#include "CoreMinimal.h"
#include "Chunk3D.h"
#include "MaterialRegistry.h"
#include "CaGpuSimulator.h"
#include "WorldTypes.h"
#include "HAL/ThreadSafeBool.h"
#include "Async/Future.h"

struct FRaycastResult3D
{
    FIntVector HitCell    = FIntVector(0, 0, 0);
    FIntVector FaceNormal = FIntVector(0, 0, 0);
    float      Distance   = 0.f;
    bool       bHit       = false;
};

// 純 C++ CA 世界容器（不繼承 UObject，背景 task 傳值安全）
// 座標約定：Y=0 為世界頂部，Y 增大方向為重力方向（向下）
// M-6 渲染：掃描 GetActiveChunks()，處理 bMeshNeedsRebuild
// 材質臨時屬性覆蓋（2026-12-25；元素反應用，例如亮度臨時 +5、硬度臨時 −50%、導電度臨時 1.0）
// 以「格」為單位，到期自動還原（FTileWorld3D::Tick 檢查）；格的材質被換掉（SetTile）時覆蓋一併清除。
// 預設值＝不覆蓋。同一格再次套用時：Delta 相加、Mul 相乘、Set 後者蓋前者、到期取較晚者。
struct FTileOverride
{
    int32 LuminanceDelta = 0;     // 亮度增減（結果夾在 0~15）；注意空氣格不參與光源計算
    float HardnessMul    = 1.f;   // 硬度倍率
    float HardnessSet    = -1.f;  // ≥0 ＝直接指定硬度（優先於倍率）
    float BrittlenessMul = 1.f;   // 脆性倍率（目前只有 FTileWorld3D 查詢，掉落物碎片尚未接）
    float ConductivitySet = -1.f; // ≥0 ＝直接指定導電度
    int32 ContactSet     = -1;    // ≥0 ＝指定接觸效果（EContactEffect 的數值）
    int32 OpacitySet     = -1;    // ≥0 ＝指定不透明度（0～255；墨染）。目前只有 GetEffectiveMaterialData 讀得到，視線與渲染尚未接
    double ExpireAt      = 0.0;   // FPlatformTime::Seconds() 的到期時間
};

class VOXELWORLD_API FTileWorld3D
{
public:
    FTileWorld3D();
    ~FTileWorld3D();

    // 世界尺寸（0 = 無限懶載入 chunk）
    int32 Width  = 0;
    int32 Height = 0;
    int32 Depth  = 0;
    int32 WorldSeed = 12345;

    // --- 實體佔用（CA 不能移入已佔用格） ---
    void ClearOccupied();
    void SetOccupied(int32 x, int32 y, int32 z);

    // --- Tile 存取 ---
    bool          InBounds(int32 x, int32 y, int32 z) const;
    FTileCell     GetCell(int32 x, int32 y, int32 z) const;
    EMaterialType GetTile(int32 x, int32 y, int32 z) const;
    void          SetTile(int32 x, int32 y, int32 z, EMaterialType Mat, uint8 CA_StateInit = 0);
    void          SetFire(int32 x, int32 y, int32 z);  // 僅在 Air 上放置 Fire + 隨機 CA_State

    // --- CA 模擬（每幀呼叫） ---
    // SimRadius=-1 → 模擬全部 dirty chunk
    void Tick(int32 ActiveCX = 0, int32 ActiveCY = 0, int32 ActiveCZ = 0, int32 SimRadius = -1);
    // 固定頻率的 CA 步進（WorldScale::CaStepsPerSecond）：依經過時間累積，一次呼叫跑 0～CaMaxStepsPerFrame 步 Tick。
    // DeltaTime ≤ 0 → 直接跑 1 步（預生成等不經過遊戲幀的呼叫端）。
    void TickCa(float DeltaTime, int32 ActiveCX = 0, int32 ActiveCY = 0, int32 ActiveCZ = 0, int32 SimRadius = -1);

    // --- GPU CA（M-10）---
    // 初始化 GPU 模擬器；在世界建立後呼叫一次
    void InitGpu();
    // 移動 GPU 模擬區中心到玩家所在格（每幀或玩家跨 chunk 時呼叫）
    void UpdateGpuOrigin(int32 wx, int32 wy, int32 wz);
    // 是否在目前 GPU 模擬區範圍內
    bool InGpuZone(int32 x, int32 y, int32 z) const;
    // 將 GPU readback 的一格寫入世界（由 FCaGpuSimulator::Download 回呼）。
    // PackedCell 是 CaCellPacking::Pack() 格式（不是純 MaterialID byte——Phase 2 改了
    // FCaGpuSimulator::Download 的回呼簽名，這裡跟著改，原本的 uint8 版本不夠用）。
    void SetCellFromGpu(int32 x, int32 y, int32 z, uint32 PackedCell);

    // --- Gameplay ---
    // 摧毀格（設為 Air），並觸發 OnTileDestroyed 回呼（掉落物 / 特效使用）
    void             DestroyTile(int32 x, int32 y, int32 z, EDestroyReason Reason = EDestroyReason::Mining);
    // Strength＜0＝舊行為（不看材質抗爆）；Strength≥0＝門檻語意：某格的有效強度 ＝ Strength × (1 − 0.5 × 距離÷半徑)，
    // 要 ≥ 該材質的 BlastResistance 才會被破壞（2026-12-25；docs/設定-現象.md 抗爆）。
    // OutDestroyed 不為空時：把被破壞的 tile（座標＋原材質）回報給呼叫端，且**不**觸發 OnExplodeComplete
    // （呼叫端自己負責分塊與生成碎塊；地形破裂計畫 plan-terrain-fracture.md T2）
    void             Explode(int32 cx, int32 cy, int32 cz, int32 Radius, float Chance = 1.f, float Strength = -1.f,
                             TArray<TPair<FIntVector, EMaterialType>>* OutDestroyed = nullptr);

    // --- 材質臨時屬性覆蓋（2026-12-25）---
    // 對單一格套用臨時覆蓋，DurationSec 秒後自動還原。
    void ApplyTileOverride(int32 x, int32 y, int32 z, const FTileOverride& Override, float DurationSec);
    // 對以 (cx,cy,cz) 為中心、半徑 Radius 格（球形）內、符合 Filter 的非空氣格套用；Filter 為空＝全部非空氣格。回傳套用的格數。
    int32 ApplyTileOverrideSphere(int32 cx, int32 cy, int32 cz, int32 Radius, const FTileOverride& Override,
                                  float DurationSec, TFunction<bool(EMaterialType)> Filter = nullptr);
    bool HasTileOverride(int32 x, int32 y, int32 z) const { return TileOverrides.Contains(FIntVector(x, y, z)); }
    // 取已套用覆蓋的材質資料（沒有覆蓋＝原樣）
    FMaterialData GetEffectiveMaterialData(int32 x, int32 y, int32 z) const;
    // 常用單項（熱路徑用；沒有任何覆蓋時直接回傳 Base 的值，不複製資料）
    uint8 GetEffectiveLuminance(int32 x, int32 y, int32 z, const FMaterialData& Base) const;
    float GetEffectiveConductivity(int32 x, int32 y, int32 z, const FMaterialData& Base) const;
    float GetEffectiveHardness(int32 x, int32 y, int32 z, const FMaterialData& Base) const;
    // 脆性（碎片系統）：DestroyTile 時若該格有「脆性倍率」覆蓋，記錄下來；碎片生成時用 ConsumeBrittlenessMul(材質) 取走
    // 這一批被破壞的同材質格的平均倍率（沒有紀錄回傳 1）並清除紀錄。
    float ConsumeBrittlenessMul(EMaterialType Mat);

    // tile 摧毀事件（由 AVoxelWorldActor / SkillCreatorRuntime 從外部綁定）
    TFunction<void(int32 x, int32 y, int32 z, EMaterialType OldMat, EDestroyReason Reason)> OnTileDestroyed;
    // 爆炸聚合事件：Explode() 結束後一次回報各材質摧毀 tile 總數（docs/plan-debris-fragment.md §D-2）
    TFunction<void(FIntVector Center, const TMap<EMaterialType, int32>& DestroyedByMat)> OnExplodeComplete;
    FRaycastResult3D Raycast(FVector Start, FVector Dir, float MaxDist) const;
    TArray<FTileCell> SnapshotRegion(FIntVector Min, FIntVector Max) const;
    void              RestoreRegion(FIntVector Min, FIntVector Max, const TArray<FTileCell>& Snapshot);
    // 法術命中後元素 CA 效果：沸騰→Steam / 流沙→Sand / 燃燒→IgniteMaterial（M-5）
    void              ApplyElementalImpact(int32 x, int32 y, int32 z, ESkillElementType ImpactElement);

    // --- 天氣（2027-01-01，docs/plan-天氣系統.md）：下雨時每秒熄滅「暴露在天空下」的火的機率（0＝沒下雨）。由 UWeatherSubsystem 寫入 ---
    float RainExtinguishPerSecond = 0.f;
    // 這格頭頂到世界頂端全是空氣（沒有屋頂、樹冠、岩層）
    bool  IsSkyExposed(int32 x, int32 y, int32 z) const;

    // --- 高度估算（從 y=0 往下找第一個非 Air 格的 Y 值；若全為 Air 返回 Height-1）---
    int32 HeightEstimator(int32 x, int32 z) const;

    // --- 確保 (x,y,z) 所在 chunk 存在記憶體中（若未載入則建立空 chunk，防止 GetCell 誤回傳 Air）---
    FChunk3D* EnsureChunkAt(int32 x, int32 y, int32 z);

    // --- CA 鄰居骯髒標記（公開版：由世界座標換算 chunk 後呼叫 MarkNeighborsDirty）---
    void MarkNeighborsCaDirty(int32 x, int32 y, int32 z);

    // 將 PendingNeighborDirty 批次沖洗至 DirtyChunks（Tick 末尾自動呼叫，外部亦可手動呼叫）
    void FlushNeighborDirty();

    // --- Chunk 管理 ---
    FChunk3D*  GetOrCreateChunk(FIntVector ChunkCoord);
    FChunk3D*  GetChunkAt(FIntVector ChunkCoord) const;
    bool       TryLoadChunk(int32 cx, int32 cy, int32 cz, const FString& WorldDir);
    // 非同步載入用：背景執行緒只讀檔、驗證表頭、取出方塊資料（無狀態、執行緒安全）；主執行緒再用 ApplyLoadedChunk 套進世界。
    static bool ReadChunkFileCells(int32 cx, int32 cy, int32 cz, const FString& WorldDir, TArray<uint8>& OutCells);
    bool       ApplyLoadedChunk(int32 cx, int32 cy, int32 cz, const TArray<uint8>& Cells);
    void       SaveChunk(int32 cx, int32 cy, int32 cz, const FString& WorldDir);
    void       SaveDirtyChunks(const FString& WorldDir);
    // 週期自動存檔用：在遊戲執行緒只複製資料，檔案寫入交給背景執行緒（避免數秒～數十秒的凍結）。
    // 上一批還沒寫完就直接略過這次（下次再存）。結束遊戲、卸載世界用同步的 SaveDirtyChunks。
    void       SaveDirtyChunksAsync(const FString& WorldDir);
    void       WaitForAsyncSave();
    bool       IsAsyncSaving() const { return bAsyncSaving; }
private:
    FThreadSafeBool bAsyncSaving = false;
    TFuture<void>   AsyncSaveFuture;
public:
    TArray<FIntVector> EvictFarChunks(int32 cx, int32 cy, int32 cz, int32 KeepRadius, const FString& WorldDir);

    // 2026-06-23：切換到不同世界時呼叫（AVoxelWorldActor::ReinitializeForWorld）——刪除
    // 全部已載入 chunk（in-memory），不寫回磁碟（呼叫端決定要不要先存舊世界）。沿用
    // 解構子同款清理邏輯，供 destructor 跟這個方法共用。
    void ClearAllChunks();

    // M-6 渲染器唯讀存取
    const TMap<FIntVector, FChunk3D*>& GetActiveChunks() const { return Chunks; }

private:
    FCaGpuSimulator             GpuSim;

    struct FCaReactionWrite { int32 X, Y, Z; EMaterialType Mat; };

    TMap<FIntVector, FChunk3D*> Chunks;
    TSet<FIntVector>                        DirtyChunks;
    TMap<FIntVector, FTileOverride>         TileOverrides;   // 臨時屬性覆蓋（遊戲執行緒專用）
    TMap<EMaterialType, TPair<float, int32>> DestroyedBrittleness;   // 材質 → (被破壞格的脆性倍率總和, 格數)
    void PruneTileOverrides();
    TSet<FIntVector>                        PendingNeighborDirty;
    TSet<FIntVector>                        OccupiedCells;
    TArray<FCaReactionWrite>                CaReactionQueue;
    FRandomStream                            Rng;
    int32                                   Frame = 0;
    float                                   CaTimeAccum = 0.f;   // TickCa 的時間累積（秒）

    // --- 座標轉換 ---
    static int32      FloorDiv(int32 a, int32 b);
    static int32      PosMod(int32 a, int32 b);
    static FIntVector WorldToChunk(int32 x, int32 y, int32 z);
    static FIntVector WorldToLocal(int32 x, int32 y, int32 z);

    // --- 內部存取 ---
    void WriteCell(int32 x, int32 y, int32 z, const FTileCell& Cell);
    bool IsUpdated(int32 x, int32 y, int32 z) const;
    void MarkUpdated(int32 x, int32 y, int32 z);
    bool IsOccupied(int32 x, int32 y, int32 z) const;
    // bFlagNeighborMesh：true 時相鄰 chunk 的「網格」也標記重建（只給 SetTile＝玩家／遊戲邏輯的明確改動用）；
    // CA 模擬內部寫入（WriteCell）不要標，否則水流等持續變動會讓邊界網格不停重建（2026-12-27 載入畫面卡住的原因推測）。
    void MarkNeighborsDirty(FIntVector CC, int32 lx, int32 ly, int32 lz, bool bFlagNeighborMesh = false);

    // --- GPU CA（M-10 Phase 3）：每幀對目前 GPU zone 做一次完整 Upload→Simulate→Download ---
    void TickGpuZone();

    // --- CA 物理 ---
    bool TryMove(int32 fx, int32 fy, int32 fz, int32 tx, int32 ty, int32 tz);
    void UpdatePowder(int32 x, int32 y, int32 z);
    void UpdateLiquid(int32 x, int32 y, int32 z);
    void UpdateGas(int32 x, int32 y, int32 z);
    void UpdateStatic(int32 x, int32 y, int32 z);
    void CheckElementalCaReactions(int32 x, int32 y, int32 z); // 每幀 UpdateLiquid 末尾呼叫

    // --- 火焰輔助 ---
public:
    void IgniteMaterial(int32 x, int32 y, int32 z);   // 角色法術命中也要呼叫（ASkillCreatorCharacter）
private:
    void ExtinguishFire(int32 x, int32 y, int32 z);
    void TryIgniteAround(int32 x, int32 y, int32 z, float Chance);
    bool HasAdjacentMaterial(int32 x, int32 y, int32 z, EMaterialType Mat) const;
    bool HasAdjacentWater(int32 x, int32 y, int32 z) const;                 // 鄰格有 Water 或 Water_Still
    void WakeStillWaterAround(int32 x, int32 y, int32 z);                   // 把鄰格的靜水喚醒成流動水（不遞迴）

    // --- 元素傳播（Phase 2） ---
    // P-4：Thunder 感電傳播，BFS 沿 ElectricalConductivity > Threshold 的格子擴散
    void PropagateThunder(int32 x, int32 y, int32 z, float Threshold = 0.3f, int32 MaxSteps = 20);
};
