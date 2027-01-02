#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "TileWorld3D.h"
#include "ChunkStreamingManager.h"
#include "RealtimeMeshComponent.h"
#include "RealtimeMeshSimple.h"
#include "GridPos.h"
#include "WorldScale.h"
#include "TileMaterialRegistry.h"
#include "PlacedObjectRegistry.h"
#include "MaterialType.h"
#include "Async/Async.h"
#include "GreedyMesher.h"
#include "AVoxelWorldActor.generated.h"

// TMap 含逗號無法直接放入 DECLARE_MULTICAST_DELEGATE 宏，先 typedef
typedef TMap<EMaterialType, int32> FMaterialCountMap;

// D-3：爆炸聚合事件，SkillCreatorRuntime 訂閱後呼叫 SpawnDebris
// 避免 VoxelWorld 直接依賴 SkillCreatorRuntime（循環依賴）
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnExplosionCompleteDelegate,
    FIntVector, const FMaterialCountMap&);

// V-4：Route B 體素注入後的銷毀事件（含完整毀壞參數，供 SpawnDebris 使用）
DECLARE_MULTICAST_DELEGATE_FiveParams(FOnVoxelDestructionCompleteDelegate,
    FIntVector, const FMaterialCountMap&, EDestroyReason, float, FVector);

// DECO-2：chunk 生成/淘汰通知（UDecorationSubsystem 訂閱後管理 ISMC 裝飾）
DECLARE_MULTICAST_DELEGATE_OneParam(FOnChunkAppliedDelegate, FIntVector);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnChunkEvictedDelegate, FIntVector);

// UE Actor wrapper for FTileWorld3D + RMC rendering.
// M-6: Greedy-mesh RMC rendering per Mega-Chunk.
// M-7: ChunkStreamingManager handles disk-load-first + save-on-eviction.
//      Set WorldSaveDir in Editor; save/load is triggered via FFlowSaveSystem.
// 背景建網格的結果／工作
struct FVoxelMeshJobResult
{
    int32 SolidExposed = 0, SolidQuadCells = 0, PassExposed = 0, PassQuadCells = 0;
    int32 MissingOwn = 0, MissingNbr = 0;
    double BuildMs = 0.0;        // 背景建網格耗時（診斷）
    double DispatchTime = 0.0;   // 派工時間（診斷：算派工到套用的延遲）
    RealtimeMesh::FRealtimeMeshStreamSet Solid;
    RealtimeMesh::FRealtimeMeshStreamSet Pass;
};
// 每個網格的繪製量（診斷用）：分段數＝材質種類數，每段至少一次繪製呼叫
struct FMCDrawStat
{
    int32 SolidSections = 0, PassSections = 0;
    int32 SolidTris = 0, PassTris = 0;
    int32 SolidVerts = 0, PassVerts = 0;
    int32 Exposed = 0, QuadCells = 0;          // 外露面數 vs 網格覆蓋格數（應相等）
    int32 MissingOwn = 0, MissingNbr = 0;      // 建網格當下缺幾個 chunk
};
struct FVoxelMeshJob
{
    FIntVector MC = FIntVector::ZeroValue;
    TFuture<FVoxelMeshJobResult> Fut;
};

UCLASS()
class VOXELWORLD_API AVoxelWorldActor : public AActor
{
    GENERATED_BODY()
public:
    AVoxelWorldActor();

    /** 重生用：重新凍結玩家，沿用開局的「等腳下地形載完才放行」流程（Tick 內的 bHoldingPlayer 邏輯）。 */
    void HoldPlayerUntilTerrainReady() { bHoldingPlayer = true; HoldPlayerStartSec = -1.0; }

    /** 腳下地形已就緒（玩家凍結已解除）。給大轉場等「世界首個穩定畫面」判斷用；開局凍結流程見 Tick 的 bHoldingPlayer。 */
    bool IsTerrainReady() const { return !bHoldingPlayer; }

    // ── World settings ─────────────────────────────────────────────
    UPROPERTY(EditAnywhere, Category="VoxelWorld")
    int32 WorldSeed = 12345;

    UPROPERTY(EditAnywhere, Category="VoxelWorld")
    int32 WorldWidth  = 0;   // 0 = infinite lazy chunks

    UPROPERTY(EditAnywhere, Category="VoxelWorld")
    int32 WorldHeight = WorldScale::DefaultWorldHeight;

    UPROPERTY(EditAnywhere, Category="VoxelWorld")
    int32 WorldDepth  = 0;

    // 水平視野（遊戲單位＝格，隨 Grain 換算成 chunk 數）。目標 96~128。
    UPROPERTY(EditAnywhere, Category="VoxelWorld")
    int32 StreamViewUnits = 96;

    // 把範本地圖自帶的 Landscape（遠處的格子地面與山）隱藏，只顯示體素世界。碰撞保留當作掉出世界的保險。
    UPROPERTY(EditAnywhere, Category="VoxelWorld")
    bool bHideTemplateLandscape = true;

    // 進世界時玩家出生在地表上方，但地形的碰撞要等 mesh 建好才有：不先固定住，玩家會穿過去、
    // 落到範本 Landscape 上（人在地形裡面）。true 時凍結玩家直到腳下有 voxel 碰撞（最多 HoldPlayerTimeoutSec 秒）。
    UPROPERTY(EditAnywhere, Category="VoxelWorld")
    bool bHoldPlayerUntilTerrainReady = true;

    UPROPERTY(EditAnywhere, Category="VoxelWorld")
    float HoldPlayerTimeoutSec = 60.f;

    // Relative path under {ProjectSaved}/Worlds/ for chunk + meta files.
    // Empty = not yet assigned by GameMode (disk I/O disabled until SpawnWorldAndMobs sets this).
    UPROPERTY(EditAnywhere, Category="VoxelWorld")
    FString WorldSaveDir = TEXT("");

    // ── Rendering (M-6) ───────────────────────────────────────────
    // Fallback：無 Registry 或 Registry 缺某材質時使用
    UPROPERTY(EditAnywhere, Category="VoxelWorld|Rendering")
    TObjectPtr<UMaterialInterface> VoxelMaterial;

    // AR-B：每種 EMaterialType 對應獨立材質
    // 自動從 /Game/Data/DA_TileMaterialRegistry 載入；為 null 時全 fallback 到 VoxelMaterial
    UPROPERTY(EditAnywhere, Category="VoxelWorld|Rendering")
    TObjectPtr<UTileMaterialRegistry> TileMaterialRegistry;

    UPROPERTY(VisibleAnywhere, Category="VoxelWorld|Rendering")
    TObjectPtr<URealtimeMeshComponent> RMCComp;

    // P-18: 可穿越格（PlatformType=1）獨立渲染組件，碰撞完全關閉
    UPROPERTY(VisibleAnywhere, Category="VoxelWorld|Rendering")
    TObjectPtr<URealtimeMeshComponent> RMCPassthroughComp;

    // ── Accessors ─────────────────────────────────────────────────
    FTileWorld3D* GetTileWorld() { return &TileWorld; }

    // CreateWorld 首次進入時的出生點地形預生成用（GameMode::StartGameplayWithWorld）
    FMapGenerator3D& GetMapGenerator() { return Streaming.GetMapGenerator(); }

    // K-5：玩家放置物件登記（完美移除分流用，ASkillCreatorCharacter::OnMine/OnPlace）
    FPlacedObjectRegistry& GetPlacedRegistry() { return PlacedRegistry; }

    static AVoxelWorldActor* FindInWorld(UWorld* World);

    // D-3：爆炸聚合事件（SkillCreatorRuntime 的 UDroppedItemManager 在 OnWorldBeginPlay 訂閱）
    FOnExplosionCompleteDelegate OnExplosionComplete;

    // V-4：Route B 體素注入後銷毀事件（UDroppedItemManager 在 OnWorldBeginPlay 訂閱）
    FOnVoxelDestructionCompleteDelegate OnVoxelDestructionComplete;

    // DECO-2：chunk 事件（UDecorationSubsystem 在 OnWorldBeginPlay 訂閱）
    FOnChunkAppliedDelegate OnChunkApplied;
    FOnChunkEvictedDelegate OnChunkEvicted;

    // V-4：體素注入後的 tile 銷毀（由 ADestructibleMeshActor::TriggerDestruction 呼叫）
    void TriggerVoxelDestruction(FIntVector BoundsMin, FIntVector BoundsMax,
                                 EDestroyReason Reason, float Intensity, FVector SlashDir);

    // 2027-01-03：只清「指定的格子」（注入時實際寫入的那些），不掃包圍盒，所以不會挖到周圍地形。
    // Center 取這些格子的包圍盒中心；Tiles 內若有格子已被改成空氣或別的材質，仍只清非空氣者。
    void TriggerVoxelDestructionTiles(const TArray<FIntVector>& Tiles,
                                      EDestroyReason Reason, float Intensity, FVector SlashDir);

    // 2027-01-03：不在 tile 世界裡的東西（地表裝飾等）被毀時，用估算的材質與格數走同一條碎片管線。
    void BroadcastEstimatedDestruction(FIntVector Center, const TMap<EMaterialType, int32>& CountsByMat,
                                       EDestroyReason Reason, float Intensity, FVector SlashDir);

    // 2026-06-23 修復：AVoxelWorldActor 是動態 SpawnActor 出來的單一實例（不是隨關卡重載），
    // 在同一個遊戲進程內換到第二個世界時（從選單回去再建一個新世界），原本的程式碼完全
    // 沒有任何地方更新這個既存 Actor 的 WorldSeed/WorldSaveDir，BeginPlay() 的初始化也只在
    // 第一次 Spawn 時跑過一次——導致玩家後續創建的任何「新世界」其實全部還是用第一個世界的
    // seed + 存檔目錄在跑（ASkillCreatorGameMode::SpawnWorldAndMobs 的 `if (!VW)` 判斷讓
    // 既存 Actor 完全沒被重新設定），這正是「Saved/Worlds 永遠都同一個」回報的根因。
    // 換世界時呼叫這個函式：清空舊世界的記憶體狀態（chunk/已渲染網格/已放置物件/串流快取），
    // 重新套用新的 Seed/SaveDir 並重跑一次等同 BeginPlay() 的初始化。
    void ReinitializeForWorld(int32 NewWorldSeed, const FString& NewWorldSaveDir);

    // ── 採掘高亮 ──────────────────────────────────────────────────
    // 2026-06-23 修正：原本只能顯示「準心對準的單一格」，但實際一次採掘會摧毀整個形狀
    // 範圍（預設 Cube 半徑 5 = 11×11×11 = 1331 格，對應 Godot Main.cs:71-72「1 material
    // unit」設計），單格高亮跟真正會被挖掉的範圍完全不成比例。改成傳入整個 tile 陣列：
    // Tiles[0] 視為準心瞄準的中心格（沿用原本的單格 Cube mesh + 青色線框），其餘元素用來
    // 算一個外接框（黃色線框）概括整次採掘的影響範圍。不逐格畫線框（形狀範圍大時會變成
    // 密密麻麻看不出輪廓，Godot 用 SurfaceTool 逐格面剔除才能畫出乾淨外框，這裡用 bounding
    // box 近似——Cube 形狀時這就是精確邊界，Sphere/Cylinder 等圓形形狀則是寬鬆外接框，
    // 仍能讓玩家掌握大致影響範圍，避免引入額外的程序網格生成複雜度）。
    // 傳空陣列＝隱藏。
    // bBlocked＝手上的採集力不夠（鎬力／斧力／鑽力），線框畫紅色（2026-12-25）
    void ShowHighlight(const TArray<FGridPos>& Tiles, bool bBlocked = false, float OrangeAmount = 0.f);
    // 採掘進度色塊（2027-01-02）：從形狀中心往外擴散；Kind＝Mining::ShapeKind（0 單格 1 立方 2 球 3 圓柱 4 平面）；Orange 0～1＝青→橘
    void ShowMiningProgress(const FIntVector& MinCell, const FIntVector& MaxCell, uint8 Kind, float Progress01, float OrangeAmount);
    void HideHighlight();
    /** 採掘框／進度色塊的畫法注入點（VoxelWorld 不能依賴 Runtime 的特效播放器）。有設就用它畫，沒設退回 DrawDebug 線框。
     *  Kind＝Mining::ShapeKind（1 立方 2 球 3 圓柱）；bFrame＝true 畫外框、false 畫進度色塊；Progress 0～1；座標為世界公分 */
    TFunction<void(uint8 Kind, const FVector& Center, const FVector& Extent, const FColor& Color, float Progress, bool bFrame)> MineShapeDrawer;

    // ── AActor ────────────────────────────────────────────────────
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;

    // W-E：草地回復查詢（供 OnTileDestroyed 或挖掘後呼叫）
    void NotifyDirtExposed(FIntVector TilePos);

private:
    FTileWorld3D           TileWorld;
    FChunkStreamingManager Streaming;
    FPlacedObjectRegistry  PlacedRegistry;

    UPROPERTY() TObjectPtr<UStaticMeshComponent> HighlightMesh;

    TObjectPtr<URealtimeMeshSimple> RMCMesh;

    // 玩家凍結狀態（見 bHoldPlayerUntilTerrainReady）
    bool   bHoldingPlayer     = false;
    double HoldPlayerStartSec = -1.0;
    TSet<FIntVector> CreatedMegaChunks;
    TMap<FIntVector, TArray<int32>> MCPolyGroups;   // 各網格用到的 PolyGroup（開關碰撞用）
    TSet<FIntVector> MCCollisionOn;                  // 目前已開碰撞的網格
    FIntVector LastPlayerMC = FIntVector::ZeroValue;
    bool IsMCNearPlayer(const FIntVector& MC, int32 Extra = 0) const;
    void UpdateNearCollision();
    // 載入畫面
    TSharedPtr<class SWidget>    LoadingOverlay;
    TSharedPtr<class STextBlock> LoadingTextBlock;
    void ShowLoadingOverlay();
    void HideLoadingOverlay();
    // 主執行緒分段耗時（診斷）
    double PerfAcc[5] = {0, 0, 0, 0, 0};
    int32  PerfFrames = 0;
    TMap<FIntVector, FMCDrawStat> MCDrawStats;
    int32  DiagKeyMask = 0;
    float  DiagMaxSpeed = 0.f;

    // P-18: passthrough mesh state
    TObjectPtr<URealtimeMeshSimple> RMCPassthroughMesh;
    TSet<FIntVector> CreatedPassthroughChunks;

    // DECO-2：上幀 active chunk 快照，用 set diff 偵測新增/淘汰 chunk 並廣播 delegate
    TSet<FIntVector> PrevActiveChunks;

    void RebuildMegaChunk(FIntVector MegaChunkCoord);
    void ApplyMegaChunkMesh(FIntVector MC, FVoxelMeshJobResult&& Result);
    TArray<FVoxelMeshJob> MeshJobs;
    TSet<FIntVector> MCInFlight;
    static int32 MegaFloorDiv(int32 a, int32 b);

    // BeginPlay() 跟 ReinitializeForWorld() 共用的初始化邏輯（TileWorld 尺寸/Seed、
    // ChunkStreamingManager::Init、material slot 設定），抽出來避免兩處各自維護一份。
    void InitializeWorldState();

    // W-E：草地回復系統（Dirt_Dry + Air above → 180 秒後回復為 Grass）
    struct FRegrowthEntry { FIntVector Pos; float TimeLeft; };
    TArray<FRegrowthEntry> GrassRegrowthQueue;
    void TickGrassRegrowth(float DeltaTime);

    // P-5：發光格點光源管理（per-MegaChunk，每 16³ tile 區域最多一個光源）
    TMap<FIntVector, TArray<UPointLightComponent*>> MCLightMap;
    void RebuildChunkLights(FIntVector MegaChunkCoord);
    // 玩家走遠後移除遠處網格（原本只增不減：網格數與繪製呼叫數隨走動無限成長）
    void EvictFarMeshes(int32 PlayerMX, int32 PlayerMZ, int32 KeepMC);
    // 移除單一網格（實心＋穿透）及其附屬資料；遠景分級把近圈網格換成中圈網格時用
    void RemoveMegaChunkMesh(const FIntVector& MC);
    // 遠景分級（中圈粗網格＋遠圈高度圖）：每幀呼叫。玩家位置單位為世界 tile
    void TickLod(int32 PlayerTX, int32 PlayerTZ, int32 StreamRadiusH);
    bool LodColumnIsL1(const FIntPoint& SC);
    void ClearChunkLights(FIntVector MegaChunkCoord);
    void ClearAllChunkLights();

    // Bug-4 修復：防止同一 MegaChunk 連續重建（記錄上次重建時間，最短間距 0.5s）
    TMap<FIntVector, double> MCLastRebuildTime;

    // 防止 BeginPlay（預設 Seed/Dir）與 ReinitializeForWorld 雙重初始化 RMC mesh。
    // true = InitializeWorldState 已呼叫完畢，Tick/Streaming 才開始運作。
    bool bWorldStateInitialized = false;
};
