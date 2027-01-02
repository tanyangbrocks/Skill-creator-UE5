#include "AVoxelWorldActor.h"
#include "StutterNote.h"
#include "FarTerrainMesher.h"
#include "StructurePlanner.h"
#include "StructureDef.h"
#include "StructureTemplate.h"
#include "RenderCore.h"
#include "RHI.h"
#include "RHIStats.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "UnrealClient.h"
#include "HAL/FileManager.h"
#include "ShaderPipelineCache.h"
#include "Camera/CameraTypes.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Algo/Sort.h"
#include "Engine/StaticMesh.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include <algorithm>
#include "GreedyMesher.h"
#include "WorldNoise.h"
#include "BiomeRegistry.h"
#include "WorldScale.h"
#include "Chunk3D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/PlatformMisc.h"
#include "GenericPlatform/GenericPlatformDriver.h"
#include "GameFramework/Pawn.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TileMaterialRegistry.h"
#include "MaterialType.h"
#include "MaterialRegistry.h"
#include "DrawDebugHelpers.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "BiomeRegistry.h"
#include "UnrealClient.h"
#include "LandscapeProxy.h"
#include "Containers/Ticker.h"
#include "Mesh/RealtimeMeshPolyGroupUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "DiagLog.h"

// ============================================================
// 構造
// ============================================================

static TAutoConsoleVariable<int32> GNearViewUnits(TEXT("sc.NearViewUnits"), 0,
    TEXT("近圈地形視野半徑（格）。0＝用 AVoxelWorldActor::StreamViewUnits（預設 96）；有填就取兩者較小。畫面設定的預設檔會改它（低 64／中 80／高 不限制）"), ECVF_Default);

AVoxelWorldActor::AVoxelWorldActor()
{
    PrimaryActorTick.bCanEverTick = true;

    RMCComp = CreateDefaultSubobject<URealtimeMeshComponent>(TEXT("RMC"));
    SetRootComponent(RMCComp);

    // 自動載入 M_Voxel 材質（fallback）
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> MatFinder(
        TEXT("/Game/M_Voxel.M_Voxel"));
    if (MatFinder.Succeeded())
        VoxelMaterial = MatFinder.Object;

    // AR-B：自動載入 Tile 材質登記表（不存在時保持 null，BeginPlay 會 fallback 到 VoxelMaterial）
    static ConstructorHelpers::FObjectFinder<UTileMaterialRegistry> RegFinder(
        TEXT("/Game/Data/DA_TileMaterialRegistry.DA_TileMaterialRegistry"));
    if (RegFinder.Succeeded())
        TileMaterialRegistry = RegFinder.Object;

    // P-18: passthrough RMC（NoCollision，只渲染 PlatformType=1 材質）
    RMCPassthroughComp = CreateDefaultSubobject<URealtimeMeshComponent>(TEXT("RMCPassthrough"));
    RMCPassthroughComp->SetupAttachment(RMCComp);
    RMCPassthroughComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    // 採掘高亮：引擎內建 Cube mesh + 半透明材質（預設隱藏）
    HighlightMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HighlightMesh"));
    HighlightMesh->SetupAttachment(RMCComp);
    HighlightMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HighlightMesh->SetVisibility(false);
    HighlightMesh->SetCastShadow(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(
        TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (CubeFinder.Succeeded())
        HighlightMesh->SetStaticMesh(CubeFinder.Object);
}

// ============================================================
// Utilities
// ============================================================

AVoxelWorldActor* AVoxelWorldActor::FindInWorld(UWorld* World)
{
    if (!World) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::FindInWorld", false, "World", TEXT("")); return nullptr; }
    for (TActorIterator<AVoxelWorldActor> It(World); It; ++It)
        return *It;
    return nullptr;
}

// 準心框與進度色塊共用的顏色：青色（匹配最高、維持原本顏色）→ 橘色（匹配低）
static FColor MineProgressColor(float OrangeAmount)
{
    const float T = FMath::Clamp(OrangeAmount, 0.f, 1.f);
    return FColor(static_cast<uint8>(FMath::Lerp(0.f, 255.f, T)), static_cast<uint8>(FMath::Lerp(255.f, 140.f, T)), static_cast<uint8>(FMath::Lerp(255.f, 0.f, T)), 255);
}

void AVoxelWorldActor::ShowMiningProgress(const FIntVector& MinCell, const FIntVector& MaxCell, uint8 Kind, float Progress01, float OrangeAmount)
{
    UWorld* W = GetWorld();
    if (!W) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::ShowMiningProgress", false, "W", TEXT("")); return; }
    // 形狀涵蓋範圍的世界座標盒（含半個 tile 的邊）
    FBox B(ForceInit);
    B += WorldScale::TileToWorld(FGridPos(MinCell.X, MinCell.Y, MinCell.Z), TileWorld.Height);
    B += WorldScale::TileToWorld(FGridPos(MaxCell.X, MaxCell.Y, MaxCell.Z), TileWorld.Height);
    const FVector Margin(WorldScale::TileSizeCm * 0.5f);
    const FVector Center = B.GetCenter();
    const FVector Full = B.GetExtent() + Margin;
    const float P = FMath::Clamp(Progress01, 0.f, 1.f);
    const FVector Ext = FVector(FMath::Max(Full.X * P, WorldScale::TileSizeCm * 0.25f), FMath::Max(Full.Y * P, WorldScale::TileSizeCm * 0.25f), FMath::Max(Full.Z * P, WorldScale::TileSizeCm * 0.25f));
    const FColor Base = MineProgressColor(OrangeAmount);
    const FColor Fill(Base.R, Base.G, Base.B, 110);   // 半透明色塊
    const float Life = 0.05f;
    if (MineShapeDrawer) { SC_EXIT(VoxelExit, "AVoxelWorldActor::ShowMiningProgress", "MineShapeDrawer"); MineShapeDrawer(Kind, Center, Full, Base, P, false); return; }

    if (Kind == 2 || Kind == 3)   // 球／圓柱：用低面數網格畫半透明實心
    {
        TArray<FVector> V; TArray<int32> I;
        if (Kind == 2)
        {
            const int32 LatN = 8, LonN = 12;
            for (int32 la = 0; la <= LatN; ++la)
                for (int32 lo = 0; lo < LonN; ++lo)
                {
                    const float A = PI * la / LatN, Bq = 2.f * PI * lo / LonN;
                    V.Add(Center + FVector(Ext.X * FMath::Sin(A) * FMath::Cos(Bq), Ext.Y * FMath::Sin(A) * FMath::Sin(Bq), Ext.Z * FMath::Cos(A)));
                }
            for (int32 la = 0; la < LatN; ++la)
                for (int32 lo = 0; lo < LonN; ++lo)
                {
                    const int32 a = la * LonN + lo, b = la * LonN + (lo + 1) % LonN, c = (la + 1) * LonN + lo, d = (la + 1) * LonN + (lo + 1) % LonN;
                    I.Append({ a, b, c, b, d, c });
                }
        }
        else
        {
            const int32 N = 16;
            for (int32 k = 0; k < N; ++k)
            {
                const float A = 2.f * PI * k / N;
                V.Add(Center + FVector(Ext.X * FMath::Cos(A), Ext.Y * FMath::Sin(A), -Ext.Z));
                V.Add(Center + FVector(Ext.X * FMath::Cos(A), Ext.Y * FMath::Sin(A), Ext.Z));
            }
            const int32 BotC = V.Add(Center - FVector(0.f, 0.f, Ext.Z)), TopC = V.Add(Center + FVector(0.f, 0.f, Ext.Z));
            for (int32 k = 0; k < N; ++k)
            {
                const int32 n = (k + 1) % N, b0 = 2 * k, t0 = 2 * k + 1, b1 = 2 * n, t1 = 2 * n + 1;
                I.Append({ b0, b1, t0, b1, t1, t0, BotC, b1, b0, TopC, t0, t1 });
            }
        }
        DrawDebugMesh(W, V, I, Fill, false, Life, 0);
    }
    else
    {
        DrawDebugSolidBox(W, Center, Ext, FQuat::Identity, Fill, false, Life, 0);
        DrawDebugBox(W, Center, Ext, FQuat::Identity, Base, false, Life, 0, 1.5f);
    }
}

void AVoxelWorldActor::ShowHighlight(const TArray<FGridPos>& Tiles, bool bBlocked, float OrangeAmount)
{
    if (Tiles.Num() == 0) { SC_EXIT(VoxelExit, "AVoxelWorldActor::ShowHighlight", "Tiles_Num_0"); HideHighlight(); return; }
    if (!HighlightMesh) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::ShowHighlight", false, "HighlightMesh", TEXT("")); return; }

    // 2026-12-27 使用者要求：tile 大小的中心格提示不顯示，它的變色機制（青色＝可採、紅色＝力不夠）改套到「對齊格線的整個採掘範圍」外框上。
    // 以前外框只在範圍超過 1 個 tile 時才畫、且固定黃色；現在一律畫，顏色 青／紅。
    HighlightMesh->SetVisibility(false);

    FBox Bounds(ForceInit);
    for (const FGridPos& T : Tiles)
        Bounds += WorldScale::TileToWorld(T, TileWorld.Height);
    const FVector Margin(WorldScale::TileSizeCm * 0.5f);
    if (MineShapeDrawer) { SC_EXIT(VoxelExit, "AVoxelWorldActor::ShowHighlight", "MineShapeDrawer"); MineShapeDrawer(1, Bounds.GetCenter(), Bounds.GetExtent() + Margin, bBlocked ? FColor::Red : MineProgressColor(OrangeAmount), 1.f, true); return; }
    DrawDebugBox(GetWorld(), Bounds.GetCenter(), Bounds.GetExtent() + Margin,
                 FQuat::Identity, bBlocked ? FColor::Red : MineProgressColor(OrangeAmount), false, 0.05f, 0, 2.f);
}

void AVoxelWorldActor::HideHighlight()
{
    if (HighlightMesh)
        HighlightMesh->SetVisibility(false);
}

// Floor division correct for negative numerators.
static FORCEINLINE int32 FloorDivInt(int32 A, int32 B) { return A / B - ((A % B != 0) && ((A ^ B) < 0) ? 1 : 0); }
static int32 GApplyTotal = 0, GDirtyCandidates = 0;   // 診斷：累計套用數、最近一次髒塊候選數
static float GLastDelta = 0.f;   // 上一幀時間，給 TickLod 做自適應套用
static TFunction<void()> GStuckShotHook;   // StuckDiag 觸發自動截圖用
static int32 GJobN = 0; static double GJobBuildSum = 0, GJobBuildMax = 0, GJobLatSum = 0, GJobLatMax = 0;   // [JobStat] 累計
static int32 GLayerCullMode = 1;               // F10 深層網格隱藏模式（診斷／效能實驗）
static TSet<FIntVector> GHiddenLayerMCs;

// 基準／重現模式用：讓玩家不會死（從高處落下會摔死，死亡後畫面變暗且流程停住，2026-12-27 使用者指出）。
// VoxelWorld 不能依賴 Runtime 模組，所以用反射把角色的 CurrentHp 設成極大值（落地的一次性傷害也殺不死）。
static void BenchMakeInvincible(APawn* Pawn)
{
    if (!Pawn) { SC_DECISION_CHANGE(VoxelExit, "BenchMakeInvincible", false, "Pawn", TEXT("")); return; }
    // 血量設極大值會被角色的回血邏輯夾回最大值，擋不住落地傷害；改成限制下落速度（約 5 公尺/秒），落地傷害在安全閾值內
    if (ACharacter* Ch = Cast<ACharacter>(Pawn))
        if (UCharacterMovementComponent* Mv = Ch->GetCharacterMovement())
            if (Mv->Velocity.Z < -500.f) Mv->Velocity.Z = -500.f;
    if (FFloatProperty* P = FindFProperty<FFloatProperty>(Pawn->GetClass(), TEXT("CurrentHp")))
    {
        const float Cur = P->GetPropertyValue_InContainer(Pawn);
        if (Cur < 1.0e6f) P->SetPropertyValue_InContainer(Pawn, 1.0e9f);
    }
    else { static bool bWarned = false; if (!bWarned) { bWarned = true; SC_DIAG(Bench, Warn, TEXT("找不到 CurrentHp，玩家可能摔死（類別 %s）"), *Pawn->GetClass()->GetName()); } }
}
// 診斷開關（命令列參數，2026-12-26 查「打包版載入後 GPU 滿載卡住」用，一次打包可分次測）：
//   -NoLayerCull 關閉地下隱藏　-NoLightGate 發光格光源全亮（舊行為）　-NoEvict 不清遠處網格　-HideTerrain 啟動就隱藏地形　-LodOn 開遠景分級
static bool GFlagNoLayerCull = false, GFlagNoLightGate = false, GFlagNoEvict = false, GFlagHideTerrain = false, GFlagLodOn = false, GFlagNoOcclusion = false, GFlagNoShadow = false, GFlagsInit = false;       // 目前被隱藏 section 的網格

int32 AVoxelWorldActor::MegaFloorDiv(int32 a, int32 b)
{
    return a / b - (a % b != 0 && (a ^ b) < 0 ? 1 : 0);
}

// ============================================================
// BeginPlay
// ============================================================

void AVoxelWorldActor::BeginPlay()
{
    Super::BeginPlay();
    // 近裁切面：預設 10 cm，一格才約 16.7 cm，鏡頭一靠近方塊就被切掉看起來透明（這是指令，不是設定檔變數）
    if (GEngine) GEngine->Exec(GetWorld(), TEXT("r.SetNearClipPlane 1"));
    // 網格頂點用絕對座標，Actor 必須在原點；關卡裡這個 Actor 曾被放在 (-3140,32370,0)，
    // 導致整片地形畫在 32 公里外而看不見。
    SetActorTransform(FTransform::Identity);
    // 範本 Landscape 的隱藏原本只寫在 Tick 裡；開始畫面（GameFlowWidget）會暫停遊戲，暫停時 Actor 不 Tick，
    // Landscape 就一直畫著，內顯上整個開始畫面卡死（2026-12-26 實測 GPU 99%、Voxel Tick 沒跑）。
    // 改用核心 Ticker（暫停也會跑），每 0.5 秒隱藏一次。
    if (bHideTemplateLandscape)
    {
        TWeakObjectPtr<AVoxelWorldActor> WeakThis(this);
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis](float) -> bool
        {
            AVoxelWorldActor* A = WeakThis.Get();
            if (!A || !A->GetWorld()) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::BeginPlay", false, "A_A_GetWorld", TEXT("")); return false; }
            int32 Hidden = 0;
            for (TActorIterator<ALandscapeProxy> It(A->GetWorld()); It; ++It)
                if (!It->IsHidden() || (It->GetActorEnableCollision() && !FParse::Param(FCommandLine::Get(), TEXT("LandscapeCollision")))) { It->SetActorHiddenInGame(true); if (!FParse::Param(FCommandLine::Get(), TEXT("LandscapeCollision"))) It->SetActorEnableCollision(false); ++Hidden; }   // 範本 Landscape 看不見但仍有碰撞，會讓玩家站在看不見的地板上
            static bool bLogged = false;
            if (Hidden > 0 && !bLogged) { bLogged = true; SC_DIAG(LandscapeHide, Info, TEXT("暫停中也隱藏範本 Landscape：本次 %d 個"), Hidden); }
            return true;
        }), 0.5f);
    }
    // 不在此呼叫 InitializeWorldState()：placed actor 的 WorldSeed/WorldSaveDir 是
    // 編輯器 CDO 預設值（12345 / "World_0001"），真正的 seed/dir 由
    // ASkillCreatorGameMode::SpawnWorldAndMobs 呼叫 ReinitializeForWorld 設定。
    // 在此呼叫會讓 InitializeRealtimeMesh 被執行兩次（BeginPlay + ReinitializeForWorld），
    // 導致 RMC 元件狀態不確定。由 SpawnWorldAndMobs 統一負責首次初始化。
    //
    // BiomeRegistry 例外：必須在任何背景 chunk 生成（包含 PregenWorld 獨立路徑）
    // 之前初始化，且本身 idempotent（bInitialized guard），在此單獨呼叫安全。
    FBiomeRegistry::Initialize();
}

void AVoxelWorldActor::ReinitializeForWorld(int32 NewWorldSeed, const FString& NewWorldSaveDir)
{
    // 清空舊世界留在記憶體裡的狀態，避免新世界混用舊世界的 chunk/放置物件登記
    // （見 .h ReinitializeForWorld 註解：這是「Saved/Worlds 永遠都同一個」回報的根因）。
    TileWorld.ClearAllChunks();
    PlacedRegistry = FPlacedObjectRegistry();
    for (FVoxelMeshJob& J : MeshJobs) J.Fut.Wait();   // 等背景工作做完，避免舊世界的結果套進新世界
    MeshJobs.Empty();
    MCInFlight.Empty();
    CreatedMegaChunks.Empty();
    MCDrawStats.Empty();
    MCPolyGroups.Empty();
    MCCollisionOn.Empty();
    CreatedPassthroughChunks.Empty(); // P-18
    PrevActiveChunks.Empty();         // DECO-2: 清除 chunk 快照，避免換世界後誤廣播
    HideHighlight();
    ClearAllChunkLights(); // P-5: 清除舊世界所有發光格點光源

    WorldSeed    = NewWorldSeed;
    WorldSaveDir = NewWorldSaveDir;

    InitializeWorldState();
}

void AVoxelWorldActor::InitializeWorldState()
{
    // 根因修復（地形不可見）：GreedyMesher 輸出的頂點是「絕對世界座標」（Origin = MinTile*S 等），
    // 但 RMC 頂點是 actor 區域座標；MainMap 裡放置的 AVoxelWorldActor 位置不是原點
    // （實測 (-3140, 32370, 0)），整個 voxel 世界（渲染與 collision）被平移到玩家 324 公尺外，
    // 玩家腳下只剩地圖原本的 Landscape。這裡強制 actor 回到原點、無旋轉、單位縮放。
    SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
    SetActorScale3D(FVector::OneVector);

    bHoldingPlayer     = bHoldPlayerUntilTerrainReady;
    HoldPlayerStartSec = -1.0;

    // 關卡裡放置的 actor 可能序列化了舊的 256（Grain 16 時代的值）；世界高度現在由 WorldScale 決定
    if (WorldHeight == 256)
    {
        SC_DIAG(VoxelWorld, Info, TEXT("WorldHeight 256 → %d（Grain=%d）"), WorldScale::DefaultWorldHeight, WorldScale::GrainCurrent);
        WorldHeight = WorldScale::DefaultWorldHeight;
    }

    TileWorld.Width     = WorldWidth;
    TileWorld.Height    = WorldHeight;
    TileWorld.Depth     = WorldDepth;
    TileWorld.WorldSeed = WorldSeed;

    // M-7: absolute save directory (empty WorldSaveDir = disable disk I/O).
    const FString AbsWorldDir = WorldSaveDir.IsEmpty()
        ? FString()
        : FPaths::ProjectSavedDir() / TEXT("Worlds") / WorldSaveDir;

    SC_DIAG(VoxelWorld, Info, TEXT("InitializeWorldState: Seed=%d SaveDir=%s AbsDir=%s"),
        WorldSeed, *WorldSaveDir, *AbsWorldDir);
    Streaming.Init(WorldWidth, WorldHeight, WorldDepth, WorldSeed, AbsWorldDir);

    // D-3：將 TileWorld 的爆炸聚合事件轉發給外部訂閱者（UDroppedItemManager 等）
    TileWorld.OnExplodeComplete = [this](FIntVector Center, const TMap<EMaterialType, int32>& Map)
    {
        OnExplosionComplete.Broadcast(Center, Map);
    };

    // M-10 Phase 3：世界建立後初始化一次 GPU CA 模擬器（RHI 不可用時 IsAvailable()=false，
    // Tick() 會整段跳過 GPU 路徑，照舊全 CPU 模擬，不會出錯）。
    //
    // 2026-06-22 暫時停用：使用者實機 PIE 回報「遊戲嚴重延遲、卡頓」。追查後發現
    // TileWorld3D::TickGpuZone() 每個 tick 都會對整個 GPU zone（ZoneW×ZoneH×ZoneD =
    // 128×256×128 = 4,194,304 格）做一次完整 GetCell() 掃描＋打包＋GPU
    // Upload→Simulate→Download（含同步 FlushRenderingCommands() GPU stall），這是
    // Phase 0~3 單元測試只用 4×4×4 小 zone 測過、從未在真實 ZoneW/H/D 尺度量過效能的
    // 熱路徑——原計畫就是把效能驗證留到 Phase 4（見 docs/plan-m10-gpu-ca.md），但這次
    // 在 BeginPlay() 呼叫 InitGpu() 讓它在 Phase 4 驗證完成前就提前在正式環境跑了起來。
    // 先不呼叫 InitGpu()，讓 GpuSim.IsAvailable() 維持 false，Tick() 整段跳過 GPU 路徑、
    // 照舊全 CPU 模擬（跟 Phase 3 之前一樣安全），等 Phase 4 把 TickGpuZone() 改成不要
    // 每 tick 全量掃描（例如只在 zone 真的移動時重建、或分批次跑）後再重新啟用。
    // TileWorld.InitGpu();

    // AR-B 保險措施：Blueprint 子類可能將 TileMaterialRegistry 覆蓋為 null（若 BP 建立時
    // 尚未有此欄位、或 BeginPlay 前尚未熱重載），在此強制重載。
    if (!TileMaterialRegistry)
        TileMaterialRegistry = LoadObject<UTileMaterialRegistry>(nullptr,
            TEXT("/Game/Data/DA_TileMaterialRegistry.DA_TileMaterialRegistry"));

    // M-6 / AR-B RMC init.
    // 每個 EMaterialType 值對應一個 material slot（PolyGroup = MaterialID）。
    // Registry 未建立或某 slot 為 null 時，fallback 到 VoxelMaterial。
    RMCMesh = RMCComp->InitializeRealtimeMesh<URealtimeMeshSimple>();
    RMCPassthroughMesh = RMCPassthroughComp->InitializeRealtimeMesh<URealtimeMeshSimple>();

    // PHYS-2：為體素世界主碰撞 RMC 指定預設 Physical Material（PM_Stone_Cobble，R=0.30）。
    // 不做 per-tile PM（RMC 無 per-section 物理材質 API）；液體浮力由 APhysicalItemActor::Tick 處理。
    if (UPhysicalMaterial* VoxelDefaultPM = Cast<UPhysicalMaterial>(
            StaticLoadObject(UPhysicalMaterial::StaticClass(), nullptr,
                TEXT("/Game/PhysicalMaterials/PM_Stone_Cobble.PM_Stone_Cobble"))))
    {
        RMCComp->SetPhysMaterialOverride(VoxelDefaultPM);
    }
    const int32 MatCount = static_cast<int32>(EMaterialType::Count);
    for (int32 i = 0; i < MatCount; ++i)
    {
        UMaterialInterface* Mat = nullptr;
        if (TileMaterialRegistry)
            Mat = TileMaterialRegistry->GetSurface(static_cast<EMaterialType>(i));
        if (!Mat)
            Mat = VoxelMaterial;
        RMCMesh->SetupMaterialSlot(i, *FString::Printf(TEXT("TileMat_%d"), i), Mat);
        RMCPassthroughMesh->SetupMaterialSlot(i, *FString::Printf(TEXT("TileMat_%d"), i), Mat);
    }

    // 診斷：哪些材質槽不是不透明（半透明材質會讓格子看起來透明）、哪些是空的
    {
        int32 NullSlots = 0, NonOpaque = 0;
        FString NonOpaqueList;
        for (int32 i = 0; i < MatCount; ++i)
        {
            UMaterialInterface* M = TileMaterialRegistry ? TileMaterialRegistry->GetSurface(static_cast<EMaterialType>(i)) : nullptr;
            if (!M) { M = VoxelMaterial; ++NullSlots; }
            if (M && M->GetBlendMode() != BLEND_Opaque)
            {
                ++NonOpaque;
                NonOpaqueList += FString::Printf(TEXT("[%d]%s(blend=%d) "), i, *M->GetName(), (int32)M->GetBlendMode());
            }
        }
        SC_DIAG(MatDiag, Info, TEXT("材質槽=%d 退回預設材質=%d 非不透明=%d：%s"), MatCount, NullSlots, NonOpaque, *NonOpaqueList);
    }

    // BIO-4：群系表初始化（ComputeChunkData 在 background thread 呼叫 Query()，
    // 必須在任何 Streaming.Tick() 之前完成；Tick 有 bWorldStateInitialized guard 保證時序）
    FBiomeRegistry::Initialize();
    bWorldStateInitialized = true;
}

// ============================================================
// Tick
// ============================================================

void AVoxelWorldActor::Tick(float DeltaTime)
{
    if (!GFlagsInit)
    {
        GFlagsInit = true;
        GFlagNoLayerCull = FParse::Param(FCommandLine::Get(), TEXT("NoLayerCull"));
        GFlagNoLightGate = FParse::Param(FCommandLine::Get(), TEXT("NoLightGate"));
        GFlagNoEvict     = FParse::Param(FCommandLine::Get(), TEXT("NoEvict"));
        GFlagHideTerrain = FParse::Param(FCommandLine::Get(), TEXT("HideTerrain"));
        GFlagLodOn       = !FParse::Param(FCommandLine::Get(), TEXT("NoLod"));   // 2026-12-27 起預設開（基準測試 wp0～2 平均每幀 250～470ms → 88～107ms）；-NoLod 關閉。舊的「卡在第一幀」是殘留 llama-server 吃滿提交記憶體，非分級造成
        GFlagNoOcclusion = FParse::Param(FCommandLine::Get(), TEXT("NoOcclusion"));
        GFlagNoShadow    = FParse::Param(FCommandLine::Get(), TEXT("NoShadow"));
        {
            auto SetCV = [](const TCHAR* N, int32 V) { if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(N)) C->Set(V, ECVF_SetByConsole); };
            if (GFlagNoOcclusion) SetCV(TEXT("r.AllowOcclusionQueries"), 0);
            if (GFlagNoShadow) { SetCV(TEXT("r.ShadowQuality"), 0); }
            // 對照實驗旗標（Insights 顯示 TSR 約 9.7ms、體積雲 2.6ms、半透明光照體積 3ms／幀）
            if (FParse::Param(FCommandLine::Get(), TEXT("NoTSR")))      { SetCV(TEXT("r.AntiAliasingMethod"), 1); SC_DIAG(Flags, Info, TEXT("-NoTSR：抗鋸齒改 FXAA")); }
            if (FParse::Param(FCommandLine::Get(), TEXT("NoClouds")))   { SetCV(TEXT("r.VolumetricCloud"), 0); SC_DIAG(Flags, Info, TEXT("-NoClouds：關體積雲")); }
            if (FParse::Param(FCommandLine::Get(), TEXT("NoTransVol"))) { SetCV(TEXT("r.TranslucencyLightingVolume"), 0); SC_DIAG(Flags, Info, TEXT("-NoTransVol：關半透明光照體積")); }
            if (FParse::Param(FCommandLine::Get(), TEXT("NoAO")))       { SetCV(TEXT("r.AmbientOcclusionLevels"), 0); SetCV(TEXT("r.DistanceFieldAO"), 0); SC_DIAG(Flags, Info, TEXT("-NoAO：關環境遮蔽")); }
            {   // 硬體與驅動資訊（換機器比較時的依據）
                const FString Brand = FPlatformMisc::GetPrimaryGPUBrand();
                const FGPUDriverInfo DI = FPlatformMisc::GetGPUDriverInfo(Brand);
                const FPlatformMemoryConstants& MC = FPlatformMemory::GetConstants();
                FString TraceArg; FParse::Value(FCommandLine::Get(), TEXT("-trace="), TraceArg);
                SC_DIAG(HwDiag, Info, TEXT("顯示卡=「%s」驅動=%s（內部 %s，日期 %s）｜RHI=%s｜CPU=%s 核心=%d 執行緒=%d｜實體記憶體=%.1fGB 頁面=%dKB｜命令列 trace=%s LandscapeCollision=%d"),
                    *DI.DeviceDescription, *DI.UserDriverVersion, *DI.InternalDriverVersion, *DI.DriverDate, GDynamicRHI ? GDynamicRHI->GetName() : TEXT("?"),
                    *FPlatformMisc::GetCPUBrand(), FPlatformMisc::NumberOfCores(), FPlatformMisc::NumberOfCoresIncludingHyperthreads(),
                    MC.TotalPhysicalGB * 1.0, int32(MC.PageSize / 1024), TraceArg.IsEmpty() ? TEXT("無") : *TraceArg, FParse::Param(FCommandLine::Get(), TEXT("LandscapeCollision")) ? 1 : 0);
                FTextureMemoryStats TM; RHIGetTextureMemoryStats(TM);
                SC_DIAG(HwDiag, Info, TEXT("顯示記憶體：專用=%.0fMB 專用系統=%.0fMB 共用系統=%.0fMB 圖形總量=%.0fMB 貼圖池=%.0fMB"),
                    TM.DedicatedVideoMemory / 1048576.0, TM.DedicatedSystemMemory / 1048576.0, TM.SharedSystemMemory / 1048576.0, TM.TotalGraphicsMemory / 1048576.0, TM.TexturePoolSize / 1048576.0);
            }
            // 一次記下與效能有關的 CVar 實際值（資料與算繪對照）
            auto CVs = [](const TCHAR* N) -> FString { if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(N)) return C->GetString(); return TEXT("(無)"); };
            SC_DIAG(CfgDiag2, Info, TEXT("遮擋查詢=%s 陰影品質=%s 虛擬陰影=%s 全域光照=%s 反射=%s 抗鋸齒=%s 螢幕空間AO=%s 動態模糊=%s 景深=%s Nanite=%s HZB遮擋=%s Lumen/後處理品質=%s 視距比例=%s 材質品質=%s 貼圖池=%s 反射捕捉=%s｜旗標 NoOcclusion=%d NoShadow=%d"),
                *CVs(TEXT("r.AllowOcclusionQueries")), *CVs(TEXT("r.ShadowQuality")), *CVs(TEXT("r.Shadow.Virtual.Enable")), *CVs(TEXT("r.DynamicGlobalIlluminationMethod")),
                *CVs(TEXT("r.ReflectionMethod")), *CVs(TEXT("r.AntiAliasingMethod")), *CVs(TEXT("r.AmbientOcclusionLevels")), *CVs(TEXT("r.MotionBlurQuality")), *CVs(TEXT("r.DepthOfFieldQuality")),
                *CVs(TEXT("r.Nanite")), *CVs(TEXT("r.HZBOcclusion")), *CVs(TEXT("r.PostProcessAAQuality")), *CVs(TEXT("r.ViewDistanceScale")), *CVs(TEXT("r.MaterialQualityLevel")),
                *CVs(TEXT("r.Streaming.PoolSize")), *CVs(TEXT("r.ReflectionCaptureResolution")), GFlagNoOcclusion, GFlagNoShadow);
        }
        if (GFlagNoLayerCull) GLayerCullMode = 0;
        if (GFlagHideTerrain && RMCComp) { RMCComp->SetVisibility(false); if (RMCPassthroughComp) RMCPassthroughComp->SetVisibility(false); }
        SC_DIAG(Flags, Info, TEXT("命令列診斷開關：NoLayerCull=%d NoLightGate=%d NoEvict=%d HideTerrain=%d LodOn=%d（命令列=%s）"),
            GFlagNoLayerCull, GFlagNoLightGate, GFlagNoEvict, GFlagHideTerrain, GFlagLodOn, FCommandLine::Get());
    }
    Super::Tick(DeltaTime);
    GLastDelta = DeltaTime;
    if (!bWorldStateInitialized) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::Tick", false, "bWorldStateInitialized", TEXT("")); return; }

    // ── Player chunk coordinate (tile→chunk conversion) ────────
    FVector Loc = FVector::ZeroVector;
    if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
        if (APawn* P = PC->GetPawn())
            Loc = P->GetActorLocation();

    // 診斷：兩次診斷輸出之間，WASD／空白鍵有沒有被按過、角色最快跑過多快
    if (APlayerController* KPC = GetWorld()->GetFirstPlayerController())
    {
        // 效能實驗開關：F7 切換「地形投射陰影」（每個網格在每層陰影都要再畫一次，關掉可看影格間隔差多少）
        if (KPC->WasInputKeyJustPressed(EKeys::F7))
        {
            const bool bNew = !RMCComp->CastShadow;
            RMCComp->SetCastShadow(bNew);
            if (RMCPassthroughComp) RMCPassthroughComp->SetCastShadow(bNew);
            SC_DIAG(PerfToggle, Info, TEXT("F7 地形投射陰影=%s"), bNew ? TEXT("開") : TEXT("關"));
        }
        // F8：螢幕百分比 100→75→50 循環（判斷 GPU 是否被像素量拖慢）；F9：整個地形顯示／隱藏（量沒有地形時的基準影格時間）
        if (KPC->WasInputKeyJustPressed(EKeys::F8))
        {
            static int32 SPIdx = 0; static const float SPs[3] = { 100.f, 75.f, 50.f };
            SPIdx = (SPIdx + 1) % 3;
            if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))) V->Set(SPs[SPIdx], ECVF_SetByConsole);
            SC_DIAG(PerfToggle, Info, TEXT("F8 螢幕百分比=%.0f"), SPs[SPIdx]);
        }
        // F10：隱藏比玩家所在層深的網格（地下洞穴壁面在地表看不到，但引擎仍照畫）。0＝關、1＝隱藏深 2 層以上、2＝隱藏深 1 層以上
        if (KPC->WasInputKeyJustPressed(EKeys::F10))
        {
            GLayerCullMode = (GLayerCullMode + 1) % 2;
            SC_DIAG(PerfToggle, Info, TEXT("F10 深層網格隱藏模式=%d（0 關 / 1 深≥2層 / 2 深≥1層... 見 LayerStat）"), GLayerCullMode);
        }
        if (KPC->WasInputKeyJustPressed(EKeys::F9))
        {
            const bool bNew = !RMCComp->IsVisible();
            RMCComp->SetVisibility(bNew);
            if (RMCPassthroughComp) RMCPassthroughComp->SetVisibility(bNew);
            SC_DIAG(PerfToggle, Info, TEXT("F9 地形顯示=%s"), bNew ? TEXT("開") : TEXT("關"));
        }
        {
            static double LastSceneDiag = 0.0;
            const double SNow = FPlatformTime::Seconds();
            static double FirstSceneDiag = 0.0;   // 開場前 60 秒每 5 秒記一次（卡頓在剛進世界幾秒內就出現），之後每 15 秒
            if (FirstSceneDiag <= 0.0) FirstSceneDiag = SNow;
            if (SNow - LastSceneDiag > ((SNow - FirstSceneDiag) < 60.0 ? 5.0 : 15.0))
            {
                LastSceneDiag = SNow;
                TMap<FString, int32> ClassCount; TMap<FString, int64> ClassTris;
                int32 Lights = 0, ShadowLights = 0;
                TMap<FString, int32> SmcOwner;   // 可見 StaticMeshComponent 依「擁有者類別＋網格名」統計（穩定運行時 1031 個且隨時間增長，要查是誰）
                for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
                {
                    UPrimitiveComponent* PC2 = *It;
                    if (!PC2 || PC2->GetWorld() != GetWorld() || !PC2->IsRegistered() || !PC2->IsVisible()) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "PC2_PC2_GetWorld_GetWorld_PC2_IsRegistered_PC2_IsVisible"); continue; }
                    const FString CN = PC2->GetClass()->GetName();
                    ClassCount.FindOrAdd(CN) += 1;
                    if (const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(PC2))
                    {
                        SmcOwner.FindOrAdd(FString::Printf(TEXT("%s/%s"), PC2->GetOwner() ? *PC2->GetOwner()->GetClass()->GetName() : TEXT("無"), SMC->GetStaticMesh() ? *SMC->GetStaticMesh()->GetName() : TEXT("無網格"))) += 1;
                    }
                    if (const UStaticMeshComponent* SMC = Cast<UStaticMeshComponent>(PC2))
                        if (SMC->GetStaticMesh())
                        {
                            int64 T = SMC->GetStaticMesh()->GetNumTriangles(0);
                            if (const UInstancedStaticMeshComponent* IS = Cast<UInstancedStaticMeshComponent>(SMC)) T *= IS->GetInstanceCount();
                            ClassTris.FindOrAdd(CN) += T;
                        }
                }
                for (TObjectIterator<ULightComponent> It; It; ++It)
                    if (It->GetWorld() == GetWorld() && It->IsRegistered() && It->IsVisible()) { ++Lights; if (It->CastShadows) ++ShadowLights; }
                FString Out;
                ClassCount.ValueSort([](int32 A, int32 B) { return A > B; });
                int32 N = 0;
                for (const TPair<FString, int32>& KV : ClassCount)
                {
                    if (++N > 8) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "N_8"); break; }
                    const int64* Tr = ClassTris.Find(KV.Key);
                    Out += FString::Printf(TEXT("%s×%d(三角形%lld) "), *KV.Key, KV.Value, Tr ? *Tr : 0);
                }
                SC_DIAG(SceneDiag, Info, TEXT("可見圖元元件(前8類)：%s｜可見光源=%d 其中投影=%d"), *Out, Lights, ShadowLights);
                {
                    SmcOwner.ValueSort([](int32 A, int32 B) { return A > B; });
                    FString O2; int32 N2 = 0;
                    for (const TPair<FString, int32>& KV : SmcOwner) { if (++N2 > 6) break; O2 += FString::Printf(TEXT("%s×%d "), *KV.Key, KV.Value); }
                    SC_DIAG(SceneDiag, Info, TEXT("StaticMeshComponent 依擁有者／網格（前6）：%s"), *O2);
                }
            }
        }
        if (KPC->IsInputKeyDown(EKeys::W)) DiagKeyMask |= 1;
        if (KPC->IsInputKeyDown(EKeys::A)) DiagKeyMask |= 2;
        if (KPC->IsInputKeyDown(EKeys::S)) DiagKeyMask |= 4;
        if (KPC->IsInputKeyDown(EKeys::D)) DiagKeyMask |= 8;
        if (KPC->IsInputKeyDown(EKeys::SpaceBar)) DiagKeyMask |= 16;
        if (const ACharacter* KC = Cast<ACharacter>(KPC->GetPawn()))
            DiagMaxSpeed = FMath::Max(DiagMaxSpeed, KC->GetVelocity().Size());
    }
    // Actor location is in cm; one tile = TileSizeCm cm; one chunk = ChunkSize tiles.
    // UE5→voxel: X→X, Y→Z(depth), Z→-Y+WorldH(vertical inverted)
    const float ChunkSizeCm = WorldScale::TileSizeCm * static_cast<float>(WorldScale::ChunkSize);
    const int32 PCX = FMath::FloorToInt(Loc.X / ChunkSizeCm);
    const int32 PCZ = FMath::FloorToInt(Loc.Y / ChunkSizeCm);
    const float VoxelY = static_cast<float>(TileWorld.Height) - Loc.Z / WorldScale::TileSizeCm;
    const int32 PCY = FMath::FloorToInt(VoxelY / static_cast<float>(WorldScale::ChunkSize));
    // [AheadGuard]（2027-01-01，暫時保險）：前方約 0.7 秒的水平位置，若該網格「正在建構中」就把水平速度壓到上限，
    // 避免高速飛行衝進還沒有碰撞的區域而穿過地面（實測 1460cm/s 飛行掉到地下 43 tile）。只限「建構中」，建完或空氣區不會被卡住。
    {
        static double LastGuardLog = 0.0;
        if (APlayerController* GPC = GetWorld()->GetFirstPlayerController())
            if (ACharacter* GC = Cast<ACharacter>(GPC->GetPawn()))
            {
                const FVector Vel = GC->GetVelocity();
                const FVector HVel(Vel.X, Vel.Y, 0.0);
                const double HSpeed = HVel.Size();
                if (HSpeed > 700.0 && !bHoldingPlayer)
                {
                    const FVector Ahead = Loc + HVel * 0.7;
                    const int32 ACX = FMath::FloorToInt(Ahead.X / (WorldScale::TileSizeCm * WorldScale::ChunkSize));
                    const int32 ACZ = FMath::FloorToInt(Ahead.Y / (WorldScale::TileSizeCm * WorldScale::ChunkSize));
                    const FIntVector AMC(MegaFloorDiv(ACX, WorldScale::MegaChunkMult), MegaFloorDiv(PCY, WorldScale::MegaChunkMult), MegaFloorDiv(ACZ, WorldScale::MegaChunkMult));
                    if (MCInFlight.Contains(AMC) && !MCCollisionOn.Contains(AMC))
                    {
                        if (UCharacterMovementComponent* GM = GC->GetCharacterMovement())
                            GM->Velocity = FVector(Vel.X, Vel.Y, 0.0) * (700.0 / HSpeed) + FVector(0.0, 0.0, Vel.Z);
                        const double GN = FPlatformTime::Seconds();
                        if (GN - LastGuardLog > 2.0)
                        {
                            LastGuardLog = GN;
                            SC_DIAG(AheadGuard, Info, TEXT("前方網格(%d,%d,%d)建構中、碰撞未開，水平速度 %.0f 壓到 700 cm/s｜位置=(%.0f,%.0f,%.0f)"), AMC.X, AMC.Y, AMC.Z, HSpeed, Loc.X, Loc.Y, Loc.Z);
                        }
                    }
                }
            }
    }

    TRACE_CPUPROFILER_EVENT_MANUAL_START("VW_SurfaceCmp");
    // [SurfaceCmp]：噪聲算的地表（FWorldNoise.SurfaceY，遠景與地下隱藏都靠它）對照資料裡真正的第一個固體格。
    // 2026-12-26 實測玩家腳下資料地表 Y=86、噪聲地表 Y=60，差 26 tile；每 5 秒量玩家周圍 9 個點，看差多少、是否有規律。
    {
        static double LastCmp = 0.0;
        const double CNow = FPlatformTime::Seconds();
        if (CNow - LastCmp > 5.0)
        {
            LastCmp = CNow;
            const int32 PTX0 = FMath::FloorToInt(Loc.X / WorldScale::TileSizeCm), PTZ0 = FMath::FloorToInt(Loc.Y / WorldScale::TileSizeCm);
            const int32 Step = FMath::Max(1, FMath::RoundToInt(WorldScale::Units(6.f)));
            const FWorldNoise CmpNoise(WorldSeed, TileWorld.Height);   // 出生點用預設 (0,0)；若與實際生成器不同，差距會在這裡看出來
            FString Out; int32 N = 0, Diff = 0, Bad = 0; int32 MaxAbs = 0;
            for (int32 dx = -1; dx <= 1; ++dx) for (int32 dz = -1; dz <= 1; ++dz)
            {
                const int32 X = PTX0 + dx * Step, Z = PTZ0 + dz * Step;
                const int32 NoiseY = GetMapGenerator().GetHeightAt(X, Z);
                int32 DataY = -1;
                bool bLoaded = TileWorld.GetChunkAt(FIntVector(FloorDivInt(X, WorldScale::ChunkSize), 0, FloorDivInt(Z, WorldScale::ChunkSize))) != nullptr;
                if (bLoaded)
                    for (int32 y = 0; y < TileWorld.Height; ++y)
                    {
                        const uint8 M = TileWorld.GetCell(X, y, Z).MaterialID;
                        if (M != 0 && M != static_cast<uint8>(EMaterialType::Water) && M != static_cast<uint8>(EMaterialType::Water_Still) && M != static_cast<uint8>(EMaterialType::Leaves) && M != static_cast<uint8>(EMaterialType::Wood)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "M_0_M_static_cast_uint8_EMaterialType_Water_M_static_cas"); DataY = y; break; }
                    }
                if (DataY < 0) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "DataY_0"); ++Bad; Out += FString::Printf(TEXT("(%d,%d)噪%d/資料%s "), X, Z, NoiseY, bLoaded ? TEXT("無") : TEXT("未載入")); continue; }
                ++N; Diff += DataY - NoiseY; MaxAbs = FMath::Max(MaxAbs, FMath::Abs(DataY - NoiseY));
                Out += FString::Printf(TEXT("(%d,%d)噪%d/海床%d/海洋%.2f/浮島%d/資料%d/%s "), X, Z, NoiseY, CmpNoise.SeabedY(X, Z), CmpNoise.OceanFactor(X, Z),
                    CmpNoise.IsIsland(X, Z) ? 1 : 0, DataY, *FBiomeRegistry::QueryAt(CmpNoise, X, Z).BiomeId.ToString());
            }
            {   // 水池（湖）對照：資料地表比噪聲低，多半是水池碗狀凹地；列出玩家附近 6 個最近的水池
                const auto& Pools = GetMapGenerator().GetWaterPoolsForDiag();
                TArray<TPair<double, int32>> Ds;
                for (int32 i = 0; i < Pools.Num(); ++i) Ds.Add({ FMath::Sqrt(double(FMath::Square(int64(Pools[i].CX - PTX0)) + FMath::Square(int64(Pools[i].CZ - PTZ0)))), i });
                Ds.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
                FString PS;
                for (int32 k = 0; k < FMath::Min(6, Ds.Num()); ++k)
                {
                    const auto& P = Pools[Ds[k].Value];
                    PS += FString::Printf(TEXT("[中心(%d,%d)距%.0f 半徑%d 最深%d 水面Y%d%s] "), P.CX, P.CZ, Ds[k].Key, P.Radius, P.MaxDepth, P.WaterSurfaceY, Ds[k].Key < P.Radius ? TEXT(" ←玩家在池內") : TEXT(""));
                }
                SC_DIAG(PoolDiag, Info, TEXT("水池總數=%d；玩家附近：%s"), Pools.Num(), *PS);
            }
            SC_DIAG(SurfaceCmp, Info, TEXT("玩家tile=(%d,%d) 玩家Y=%.1f｜有效%d點 平均差(資料-噪聲)=%.1f 最大差=%d 無資料%d｜%s"),
                PTX0, PTZ0, VoxelY, N, N ? float(Diff) / N : 0.f, MaxAbs, Bad, *Out);
        }
    }

    TRACE_CPUPROFILER_EVENT_MANUAL_END();
    TRACE_CPUPROFILER_EVENT_MANUAL_START("VW_NearMesh");
    // [NearMesh]：玩家周圍 3×3×3 網格逐一列出狀態，並列出「有資料但沒網格」的網格（標明是空氣還是真的缺）。
    // 用來區分「畫面透明」是網格缺失、被地下隱藏、碰撞沒開，還是只是空氣。取樣檢查是否全空氣（每 4 格取 1）避免卡頓。
    auto DumpNearMesh = [&](const TCHAR* Tag)
    {
        const int32 MCSide = WorldScale::ChunkSize * WorldScale::MegaChunkMult;
        const int32 PTXn = FMath::FloorToInt(Loc.X / WorldScale::TileSizeCm), PTZn = FMath::FloorToInt(Loc.Y / WorldScale::TileSizeCm);
        const FIntVector PMC(MegaFloorDiv(PTXn, MCSide), MegaFloorDiv(FMath::FloorToInt(VoxelY), MCSide), MegaFloorDiv(PTZn, MCSide));
        auto IsAirOnly = [&](const FIntVector& M3, int32& OutChunks) -> bool   // 逐格完整掃描（不抽樣）
        {
            OutChunks = 0; bool bAir = true;
            for (int32 a = 0; a < WorldScale::MegaChunkMult; ++a) for (int32 b = 0; b < WorldScale::MegaChunkMult; ++b) for (int32 c = 0; c < WorldScale::MegaChunkMult; ++c)
                if (TileWorld.GetChunkAt(FIntVector(M3.X * WorldScale::MegaChunkMult + a, M3.Y * WorldScale::MegaChunkMult + b, M3.Z * WorldScale::MegaChunkMult + c))) ++OutChunks;
            if (OutChunks == 0) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::Tick", false, "OutChunks_0", TEXT("")); return false; }
            for (int32 x = 0; x < MCSide && bAir; ++x) for (int32 y = 0; y < MCSide && bAir; ++y) for (int32 z = 0; z < MCSide && bAir; ++z)
                if (TileWorld.GetCell(M3.X * MCSide + x, M3.Y * MCSide + y, M3.Z * MCSide + z).MaterialID != 0) bAir = false;
            return bAir;
        };
        FString Out; int32 NBuilt = 0, NHidden = 0, NNoTri = 0;
        for (int32 dy = -1; dy <= 1; ++dy) for (int32 dx = -1; dx <= 1; ++dx) for (int32 dz = -1; dz <= 1; ++dz)
        {
            const FIntVector M3 = PMC + FIntVector(dx, dy, dz);
            if (M3.Y < 0 || M3.Y >= FMath::DivideAndRoundUp(TileWorld.Height, MCSide)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "M3_Y_0_M3_Y_FMath_DivideAndRoundUp_TileWorld_Height_MCSi"); continue; }
            const bool bBuilt = CreatedMegaChunks.Contains(M3);
            const FMCDrawStat* DS = MCDrawStats.Find(M3);
            const bool bHid = GHiddenLayerMCs.Contains(M3);
            int32 Ch = 0; const bool bAir = !bBuilt ? IsAirOnly(M3, Ch) : false;
            int32 DirtyN = 0; for (int32 a = 0; a < WorldScale::MegaChunkMult; ++a) for (int32 b = 0; b < WorldScale::MegaChunkMult; ++b) for (int32 c = 0; c < WorldScale::MegaChunkMult; ++c)
                if (FChunk3D* CK = TileWorld.GetChunkAt(FIntVector(M3.X * WorldScale::MegaChunkMult + a, M3.Y * WorldScale::MegaChunkMult + b, M3.Z * WorldScale::MegaChunkMult + c))) if (CK->bMeshNeedsRebuild) ++DirtyN;
            if (bBuilt) { ++NBuilt; if (bHid) ++NHidden; if (DS && DS->SolidTris + DS->PassTris == 0) ++NNoTri; }
            Out += FString::Printf(TEXT("\n    (%d,%d,%d)%s 已建=%d 隱藏=%d 碰撞=%d 建構中=%d 髒chunk=%d 三角形=%d/%d 缺自身=%d 缺鄰居=%d %s"),
                M3.X, M3.Y, M3.Z, (dx == 0 && dy == 0 && dz == 0) ? TEXT("★玩家") : TEXT(""), bBuilt ? 1 : 0, bHid ? 1 : 0, MCCollisionOn.Contains(M3) ? 1 : 0, MCInFlight.Contains(M3) ? 1 : 0, DirtyN,
                DS ? DS->SolidTris : -1, DS ? DS->PassTris : -1, DS ? DS->MissingOwn : -1, DS ? DS->MissingNbr : -1,
                bBuilt ? TEXT("") : (Ch == 0 ? TEXT("【無資料】") : bAir ? TEXT("【全空氣，不需網格】") : TEXT("【有資料非空氣卻沒網格＝真的缺】")));
        }
        SC_DIAG(NearMesh, Info, TEXT("%s 玩家MC=(%d,%d,%d) 周圍已建=%d 其中隱藏=%d 三角形為0=%d%s"), Tag, PMC.X, PMC.Y, PMC.Z, NBuilt, NHidden, NNoTri, *Out);
    };
    {   // 每 6 秒一次；另外把「玩家周圍 48 格內有資料但沒網格」的網格列出（含是否全空氣）
        static double LastNear = 0.0;
        const double NNow = FPlatformTime::Seconds();
        if (NNow - LastNear > 6.0 && !Loc.IsNearlyZero())
        {
            LastNear = NNow;
            DumpNearMesh(TEXT("例行"));
            const int32 MCSide = WorldScale::ChunkSize * WorldScale::MegaChunkMult;
            const int32 RR = FMath::DivideAndRoundUp(48 * WorldScale::GrainCurrent, MCSide);
            const int32 CMX = MegaFloorDiv(FMath::FloorToInt(Loc.X / WorldScale::TileSizeCm), MCSide), CMZ = MegaFloorDiv(FMath::FloorToInt(Loc.Y / WorldScale::TileSizeCm), MCSide);
            FString Miss; int32 NMiss = 0, NAir = 0, NReal = 0; int32 CatN[4] = {0,0,0,0}, CatNear[4] = {0,0,0,0};   // 0建構中 1中圈LOD柱略過 2已標髒等排隊 3沒進隊列（無髒旗標也無工作）
            for (int32 dx = -RR; dx <= RR; ++dx) for (int32 dz = -RR; dz <= RR; ++dz)
            for (int32 my = 0; my < FMath::DivideAndRoundUp(TileWorld.Height, MCSide); ++my)
            {
                const FIntVector M3(CMX + dx, my, CMZ + dz);
                if (CreatedMegaChunks.Contains(M3)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "CreatedMegaChunks_Contains_M3"); continue; }
                int32 Ch = 0; bool bAir = true;
                for (int32 a = 0; a < WorldScale::MegaChunkMult; ++a) for (int32 b = 0; b < WorldScale::MegaChunkMult; ++b) for (int32 c = 0; c < WorldScale::MegaChunkMult; ++c)
                    if (TileWorld.GetChunkAt(FIntVector(M3.X * WorldScale::MegaChunkMult + a, M3.Y * WorldScale::MegaChunkMult + b, M3.Z * WorldScale::MegaChunkMult + c))) ++Ch;
                if (Ch == 0) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "Ch_0"); continue; }
                {   // 前 12 個逐格完整掃描，其餘每 4 格取樣（避免主執行緒卡頓）；空氣會很快在第一個非空氣格就結束，所以只有真的全空氣的才掃完
                    const int32 St = NMiss < 12 ? 1 : 4;
                    for (int32 x = 0; x < MCSide && bAir; x += St) for (int32 y = 0; y < MCSide && bAir; y += St) for (int32 z = 0; z < MCSide && bAir; z += St)
                        if (TileWorld.GetCell(M3.X * MCSide + x, M3.Y * MCSide + y, M3.Z * MCSide + z).MaterialID != 0) bAir = false;
                }
                ++NMiss; bAir ? ++NAir : ++NReal;
                if (!bAir)
                {
                    int32 DirtyC = 0;
                    for (int32 a = 0; a < WorldScale::MegaChunkMult; ++a) for (int32 b = 0; b < WorldScale::MegaChunkMult; ++b) for (int32 c = 0; c < WorldScale::MegaChunkMult; ++c)
                        if (FChunk3D* CK = TileWorld.GetChunkAt(FIntVector(M3.X * WorldScale::MegaChunkMult + a, M3.Y * WorldScale::MegaChunkMult + b, M3.Z * WorldScale::MegaChunkMult + c))) if (CK->bMeshNeedsRebuild) ++DirtyC;
                    const bool bL1 = LodColumnIsL1(FIntPoint(MegaFloorDiv(M3.X, 2), MegaFloorDiv(M3.Z, 2)));
                    const int32 Cat = MCInFlight.Contains(M3) ? 0 : (bL1 ? 1 : (DirtyC > 0 ? 2 : 3));
                    ++CatN[Cat]; if (FMath::Abs(dx) <= 2 && FMath::Abs(dz) <= 2) ++CatNear[Cat];
                }
                if (NMiss <= 40) Miss += FString::Printf(TEXT("(%d,%d,%d)%s%s "), M3.X, M3.Y, M3.Z, bAir ? TEXT("空氣") : TEXT("真缺"), MCInFlight.Contains(M3) ? TEXT("(建構中)") : TEXT(""));
            }
            SC_DIAG(MissingMC, Info, TEXT("玩家周圍 48 格內有資料但沒網格=%d：全空氣=%d、真的缺=%d｜%s"), NMiss, NAir, NReal, *Miss);
            SC_DIAG(MissingMC, Info, TEXT("真缺的原因分類（全範圍／玩家±2網格內）：建構中=%d/%d 中圈LOD柱略過=%d/%d 已標髒排隊中=%d/%d 沒進隊列=%d/%d"),
                CatN[0], CatNear[0], CatN[1], CatNear[1], CatN[2], CatNear[2], CatN[3], CatNear[3]);
            {   // [BoundsDiag]：整個地形共用一個 RMC 元件，記下它的邊界、可見性與最近一次被算繪的時間（驗證「整體被剔除／遮擋」假設）
                auto Bd = [&](const TCHAR* Nm, URealtimeMeshComponent* C)
                {
                    if (!C) { SC_DIAG(BoundsDiag, Info, TEXT("%s 元件不存在"), Nm); return; }
                    const double Ago = GetWorld()->GetTimeSeconds() - C->GetLastRenderTime();
                    SC_DIAG(BoundsDiag, Info, TEXT("%s 邊界中心=(%.0f,%.0f,%.0f) 半長=(%.0f,%.0f,%.0f) 可見=%d 已註冊=%d 算繪狀態=%d 當遮擋物=%d 投影=%d 距上次被算繪=%.2fs 玩家=(%.0f,%.0f,%.0f)"),
                        Nm, C->Bounds.Origin.X, C->Bounds.Origin.Y, C->Bounds.Origin.Z, C->Bounds.BoxExtent.X, C->Bounds.BoxExtent.Y, C->Bounds.BoxExtent.Z,
                        C->IsVisible() ? 1 : 0, C->IsRegistered() ? 1 : 0, C->IsRenderStateCreated() ? 1 : 0, C->bUseAsOccluder ? 1 : 0, C->CastShadow ? 1 : 0, Ago, Loc.X, Loc.Y, Loc.Z);
                };
                Bd(TEXT("地形RMC"), RMCComp); Bd(TEXT("穿越格RMC"), RMCPassthroughComp);
            }
        }
    }
    TRACE_CPUPROFILER_EVENT_MANUAL_END();
    TRACE_CPUPROFILER_EVENT_MANUAL_START("VW_GpuProfile");
    // [GpuProfile]：進遊戲穩定後自動執行 ProfileGPU（引擎內建的 GPU 階段耗時表，會寫進 log），共 3 次、每次間隔 60 秒，
    // 並記下當下的遠景分級開關、影格時間，用來對照「哪個階段最吃 GPU」（陰影、基底繪製、光源、後處理、遮擋查詢…）
    {
        static double ReadySince = 0.0, LastProf = 0.0; static int32 ProfN = 0;
        if (!bHoldingPlayer && !Loc.IsNearlyZero())
        {
            const double GNow = FPlatformTime::Seconds();
            if (ReadySince == 0.0) ReadySince = GNow;
            if (ProfN < 3 && GNow - ReadySince > 25.0 && GNow - LastProf > 60.0 && GEngine)
            {
                LastProf = GNow; ++ProfN;
                SC_DIAG(GpuProfile, Info, TEXT("第 %d 次 ProfileGPU：影格間隔=%.1fms GPU=%.1fms 算繪執行緒=%.1fms 繪製呼叫=%d 三角形=%d 旗標 NoOcclusion=%d NoShadow=%d HideTerrain=%d（以下為引擎輸出）"),
                    ProfN, DeltaTime * 1000.f, FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()), FPlatformTime::ToMilliseconds(GRenderThreadTime),
                    (int32)GNumDrawCallsRHI[0], (int32)GNumPrimitivesDrawnRHI[0], GFlagNoOcclusion, GFlagNoShadow, GFlagHideTerrain);
                GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
            }
        }
    }
    TRACE_CPUPROFILER_EVENT_MANUAL_END();
    TRACE_CPUPROFILER_EVENT_MANUAL_START("VW_Mark");
    // [Mark]：標記鍵（反斜線 \）。覺得卡頓、透明、被卡住時按一下：記下位置、視角、影格、周圍網格，並自動截圖存到 Saved/Screenshots。
    TRACE_CPUPROFILER_EVENT_MANUAL_END();
    TRACE_CPUPROFILER_EVENT_MANUAL_START("VW_ViewDiag");
    // [ViewDiag]：每 5 秒記相機位置、旋轉、視野角與玩家速度（視角朝哪就有數字）。
    {
        static int32 ShotN = 0;
        auto TakeShot = [&](const TCHAR* Why)
        {
            if (!GEngine) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::Tick", false, "GEngine", TEXT("")); return; }
            ++ShotN;
            const FString ShotPath = FPaths::ProjectSavedDir() / TEXT("DiagShots") / FString::Printf(TEXT("mark_%s_%02d.png"), *FDateTime::Now().ToString(TEXT("%H%M%S")), ShotN);
            FScreenshotRequest::RequestScreenshot(ShotPath, false, false);   // 2026-12-27：HighResShot 在打包版不會存檔，改用遊戲本來就能存檔的這個
            SC_DIAG(Shot, Info, TEXT("第 %d 張自動截圖（原因：%s）；檔案：%s"), ShotN, Why, *FPaths::ConvertRelativePathToFull(ShotPath));
        };
        FVector CamLoc = Loc; FRotator CamRot = FRotator::ZeroRotator; float Fov = 0.f, Speed = 0.f;
        if (APlayerController* VPC = GetWorld()->GetFirstPlayerController())
        {
            VPC->GetPlayerViewPoint(CamLoc, CamRot);
            Fov = VPC->PlayerCameraManager ? VPC->PlayerCameraManager->GetFOVAngle() : 0.f;
            if (APawn* VP = VPC->GetPawn()) Speed = VP->GetVelocity().Size();
            if (VPC->WasInputKeyJustPressed(EKeys::Backslash))
            {
                SC_DIAG(Mark, Info, TEXT("使用者標記：玩家=(%.0f,%.0f,%.0f) 玩家Y=%.1f 相機=(%.0f,%.0f,%.0f) 朝向 俯仰=%.1f 偏航=%.1f 視野=%.0f 速度=%.0f 影格=%.1fms 暫停=%d 持有玩家=%d"),
                    Loc.X, Loc.Y, Loc.Z, VoxelY, CamLoc.X, CamLoc.Y, CamLoc.Z, CamRot.Pitch, CamRot.Yaw, Fov, Speed, DeltaTime * 1000.0, VPC->IsPaused() ? 1 : 0, bHoldingPlayer ? 1 : 0);
                DumpNearMesh(TEXT("使用者標記"));
                TakeShot(TEXT("標記鍵"));
            }
        }
        static double LastView = 0.0; const double VNow = FPlatformTime::Seconds();
        if (VNow - LastView > 5.0 && !Loc.IsNearlyZero())
        {
            LastView = VNow;
            SC_DIAG(ViewDiag, Info, TEXT("相機=(%.0f,%.0f,%.0f) 俯仰=%.1f 偏航=%.1f 視野=%.0f 玩家速度=%.0f 玩家Y=%.1f"), CamLoc.X, CamLoc.Y, CamLoc.Z, CamRot.Pitch, CamRot.Yaw, Fov, Speed, VoxelY);
        }
        // 卡住時自動截圖（最多 3 張，由下面 StuckDiag 觸發）
        GStuckShotHook = [TakeShot]() mutable { static int32 N = 0; if (N < 3) { ++N; TakeShot(TEXT("位移卡住")); } };
    }
    TRACE_CPUPROFILER_EVENT_MANUAL_END();
    TRACE_CPUPROFILER_EVENT_MANUAL_START("VW_Bench");
    // [Bench]：基準模式（命令列 -Benchmark，可加 -BenchLabel=名稱）。固定路線：出生點暖機後依序傳送到 5 個路徑點，
    // 各自「落地等待 + 量測」，記錄影格分布（平均／P50／P95／P99／最長）、繪製數、GPU／算繪執行緒耗時，截圖，輸出 CSV，最後自動關閉遊戲。
    {
        static int32 BState = -1;   // -1 未判斷、-2 未啟用、0 出生點暖機、1..5 路徑點、99 結束
        static double BStageT0 = 0.0, BStartT = 0.0; static bool BTeleported = false, BShot = false;
        static TArray<float> BFrames; static FString BLabel; static FVector BSpawn = FVector::ZeroVector;
        static TArray<FString> BCsv;
        static double BLastWall = 0.0;
        if (BState == -1)
        {
            BState = FParse::Param(FCommandLine::Get(), TEXT("Benchmark")) ? 0 : -2;
            FParse::Value(FCommandLine::Get(), TEXT("-BenchLabel="), BLabel);
            if (BLabel.IsEmpty()) BLabel = TEXT("default");
        }
        APlayerController* BPC = (BState >= 0 && BState < 99) ? GetWorld()->GetFirstPlayerController() : nullptr;
        APawn* BPawn = BPC ? BPC->GetPawn() : nullptr;
        if (BPawn && !Loc.IsNearlyZero())
        {
            const double Now = FPlatformTime::Seconds();
            BenchMakeInvincible(BPawn);
            if (BStageT0 == 0.0) { BStageT0 = BStartT = Now; BSpawn = FVector(833.0, -1533.0, 2282.0); SC_DIAG(Bench, Info, TEXT("開始 標籤=%s 出生點=(%.0f,%.0f,%.0f)"), *BLabel, Loc.X, Loc.Y, Loc.Z); }
            static const FVector2D Off[6] = { {0,0}, {6000,0}, {6000,6000}, {-6000,6000}, {-6000,-6000}, {0,-9000} };
            const double SettleS = (BState == 0) ? 25.0 : 14.0, MeasureS = 10.0;
            const double Dt = Now - BStageT0;
            const double BLastWallPrev = BLastWall; BLastWall = Now; (void)BLastWallPrev;
            if (!BTeleported)
            {
                BTeleported = true;
                BPawn->SetActorLocation(FVector(BSpawn.X + Off[BState].X, BSpawn.Y + Off[BState].Y, 5800.0), false, nullptr, ETeleportType::TeleportPhysics);
                SC_DIAG(Bench, Info, TEXT("路徑點 %d：傳送到 (%.0f,%.0f)（高於出生點 3500cm 落下）"), BState, BSpawn.X + Off[BState].X, BSpawn.Y + Off[BState].Y);
            }
            // 掉出世界（地形還沒載入、碰撞還沒到就落下）：拉回高處重新落下
            if (BTeleported && Dt > 1.0 && Loc.Z < 1000.0)
            {
                BPawn->SetActorLocation(FVector(BSpawn.X + Off[BState].X, BSpawn.Y + Off[BState].Y, 5800.0), false, nullptr, ETeleportType::TeleportPhysics);
                SC_DIAG(Bench, Info, TEXT("路徑點 %d：玩家掉到 Z=%.0f，拉回高處重落"), BState, Loc.Z);
            }
            // 整體保險：超過 480 秒就收尾輸出已有的資料並關閉
            if (Now - BStartT > 480.0 && BState < 99)
            {
                const FString Dir = FPaths::ProjectSavedDir() / TEXT("Bench"); IFileManager::Get().MakeDirectory(*Dir, true);
                FFileHelper::SaveStringToFile(TEXT("waypoint,frame_ms\n") + FString::Join(BCsv, TEXT("\n")), *(Dir / FString::Printf(TEXT("bench_%s.csv"), *BLabel)));
                SC_DIAG(Bench, Warn, TEXT("逾時 480 秒，提前結束（標籤=%s，做到路徑點 %d）"), *BLabel, BState);
                BState = 99; FPlatformMisc::RequestExit(false);
            }
            if (BState >= 0) BPC->SetControlRotation(FRotator(-8.0, 45.0 * BState, 0.0));   // 固定視角：每個路徑點朝不同方向，各階段可重現
            if (Dt > SettleS)
            {
                BFrames.Add(float((Now - BLastWallPrev) * 1000.0));   // 牆鐘時間（DeltaTime 被引擎夾在 33.3ms，不能用）
                if (!BShot && Dt > SettleS + MeasureS - 0.5)
                {
                    BShot = true;
                    const FString BP = FPaths::ProjectSavedDir() / TEXT("DiagShots") / FString::Printf(TEXT("bench_%s_wp%d.png"), *BLabel, BState);
                    FScreenshotRequest::RequestScreenshot(BP, false, false);
                    SC_DIAG(Bench, Info, TEXT("截圖 %s 玩家=(%.0f,%.0f,%.0f)"), *BP, Loc.X, Loc.Y, Loc.Z);
                    {   // 自動標記：等同按下 \ 鍵（記位置、視角、周圍網格、排隊分類，並附玩家血量；血量被設成極大值，扣掉的量＝落地傷害）
                        FVector CL = Loc; FRotator CR = FRotator::ZeroRotator; BPC->GetPlayerViewPoint(CL, CR);
                        float Hp = -1.f; if (FFloatProperty* HP = FindFProperty<FFloatProperty>(BPawn->GetClass(), TEXT("CurrentHp"))) Hp = HP->GetPropertyValue_InContainer(BPawn);
                        SC_DIAG(Mark, Info, TEXT("自動標記（基準 路徑點%d）：玩家=(%.0f,%.0f,%.0f) 玩家Y=%.1f 相機=(%.0f,%.0f,%.0f) 俯仰=%.1f 偏航=%.1f 血量=%.0f（1e9 起算，扣得越多落地傷害越大）速度=%.0f 影格=%.1fms 已建MC=%d 工作中=%d 隱藏層MC=%d"),
                            BState, Loc.X, Loc.Y, Loc.Z, VoxelY, CL.X, CL.Y, CL.Z, CR.Pitch, CR.Yaw, Hp, BPawn->GetVelocity().Size(), DeltaTime * 1000.0, CreatedMegaChunks.Num(), MCInFlight.Num(), GHiddenLayerMCs.Num());
                        DumpNearMesh(TEXT("基準自動標記"));
                    }
                }
            }
            if (Dt > SettleS + MeasureS)
            {
                TArray<float> Sorted = BFrames; Sorted.Sort();
                const int32 N = Sorted.Num(); double Sum = 0; for (float F : Sorted) Sum += F;
                auto Pct = [&](double P) { return N ? Sorted[FMath::Clamp(int32(N * P), 0, N - 1)] : 0.f; };
                SC_DIAG(Bench, Info, TEXT("結果 標籤=%s 路徑點=%d 影格=%d 平均=%.1fms(%.1ffps) P50=%.1f P95=%.1f P99=%.1f 最長=%.1f｜GPU=%.1fms 算繪執行緒=%.1fms 繪製=%d 三角形=%d｜玩家=(%.0f,%.0f,%.0f)"),
                    *BLabel, BState, N, N ? Sum / N : 0.0, Sum > 0 ? 1000.0 * N / Sum : 0.0, Pct(0.5), Pct(0.95), Pct(0.99), N ? Sorted.Last() : 0.f,
                    FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()), FPlatformTime::ToMilliseconds(GRenderThreadTime),
                    (int32)GNumDrawCallsRHI[0], (int32)GNumPrimitivesDrawnRHI[0], Loc.X, Loc.Y, Loc.Z);
                for (float F : BFrames) BCsv.Add(FString::Printf(TEXT("%d,%.2f"), BState, F));
                BFrames.Reset(); BTeleported = false; BShot = false; BStageT0 = Now;
                if (BState >= 5)
                {
                    const FString Dir = FPaths::ProjectSavedDir() / TEXT("Bench");
                    IFileManager::Get().MakeDirectory(*Dir, true);
                    const FString CsvPath = Dir / FString::Printf(TEXT("bench_%s.csv"), *BLabel);
                    FFileHelper::SaveStringToFile(TEXT("waypoint,frame_ms\n") + FString::Join(BCsv, TEXT("\n")), *CsvPath);
                    SC_DIAG(Bench, Info, TEXT("完成 標籤=%s 總耗時=%.0f 秒；逐幀 CSV=%s；即將關閉遊戲"), *BLabel, Now - BStartT, *CsvPath);
                    BState = 99;
                    FPlatformMisc::RequestExit(false);
                }
                else ++BState;
            }
        }
    }
    TRACE_CPUPROFILER_EVENT_MANUAL_END();
    TRACE_CPUPROFILER_EVENT_MANUAL_START("VW_Repro");
    // [Repro]：重現模式（命令列 -Repro -RepoPos=x,y,z -RepoRot=俯仰,偏航,0 -BenchLabel=條件名）。
    // 傳送到指定位置（Z 加 300 落下）、固定視角，等 30 秒地形載入後每 5 秒截圖一張共 3 張，記下當下診斷，50 秒後關閉。
    {
        static int32 RState = -1; static double RT0 = 0.0; static int32 RShots = 0; static FVector RPos; static FRotator RRot; static FString RLabel;
        if (RState == -1)
        {
            RState = FParse::Param(FCommandLine::Get(), TEXT("Repro")) ? 0 : -2;
            FString PS, RS; FParse::Value(FCommandLine::Get(), TEXT("-RepoPos="), PS); FParse::Value(FCommandLine::Get(), TEXT("-RepoRot="), RS);
            FParse::Value(FCommandLine::Get(), TEXT("-BenchLabel="), RLabel); if (RLabel.IsEmpty()) RLabel = TEXT("repro");
            TArray<FString> P, R; PS.ParseIntoArray(P, TEXT(",")); RS.ParseIntoArray(R, TEXT(","));
            RPos = P.Num() >= 3 ? FVector(FCString::Atod(*P[0]), FCString::Atod(*P[1]), FCString::Atod(*P[2])) : FVector(833.0, -1533.0, 2282.0);
            RRot = R.Num() >= 2 ? FRotator(FCString::Atod(*R[0]), FCString::Atod(*R[1]), 0.0) : FRotator(-8.0, 0.0, 0.0);
        }
        APlayerController* RPC = (RState >= 0 && RState < 9) ? GetWorld()->GetFirstPlayerController() : nullptr;
        APawn* RPawn = RPC ? RPC->GetPawn() : nullptr;
        if (RPawn && !Loc.IsNearlyZero())
        {
            const double Now = FPlatformTime::Seconds();
            if (RState == 0)
            {
                RT0 = Now; RState = 1;
                RPawn->SetActorLocation(RPos + FVector(0, 0, 300.0), false, nullptr, ETeleportType::TeleportPhysics);
                SC_DIAG(Repro, Info, TEXT("開始 標籤=%s 位置=(%.0f,%.0f,%.0f) 視角=(%.1f,%.1f)"), *RLabel, RPos.X, RPos.Y, RPos.Z, RRot.Pitch, RRot.Yaw);
            }
            BenchMakeInvincible(RPawn);
            RPC->SetControlRotation(RRot);
            const double Dt = Now - RT0;
            if (Dt > 2.0 && Loc.Z < RPos.Z - 2000.0) { RPawn->SetActorLocation(RPos + FVector(0, 0, 300.0), false, nullptr, ETeleportType::TeleportPhysics); SC_DIAG(Repro, Info, TEXT("玩家掉到 Z=%.0f，拉回"), Loc.Z); }
            if (RShots < 3 && Dt > 30.0 + 5.0 * RShots)
            {
                ++RShots;
                const FString RP = FPaths::ProjectSavedDir() / TEXT("DiagShots") / FString::Printf(TEXT("repro_%s_%d.png"), *RLabel, RShots);
                FScreenshotRequest::RequestScreenshot(RP, false, false);
                SC_DIAG(Repro, Info, TEXT("截圖 %s 玩家=(%.0f,%.0f,%.0f) 已建MC=%d 工作中=%d 隱藏層MC=%d"), *RP, Loc.X, Loc.Y, Loc.Z, CreatedMegaChunks.Num(), MCInFlight.Num(), GHiddenLayerMCs.Num());
                DumpNearMesh(TEXT("重現"));
            }
            if (Dt > 50.0) { SC_DIAG(Repro, Info, TEXT("完成，關閉遊戲")); RState = 9; FPlatformMisc::RequestExit(false); }
        }
    }
    TRACE_CPUPROFILER_EVENT_MANUAL_END();
    TRACE_CPUPROFILER_EVENT_MANUAL_START("VW_StuckDiag");
    // [StuckDiag]：玩家位置 3 秒內幾乎不動（不管有沒有按鍵）時，列出腳下與周圍所有碰撞物（誰擋住、是哪個元件、是不是隱形的）
    {
        static FVector StuckRef = FVector::ZeroVector; static double StuckSince = 0.0, LastStuckLog = 0.0;
        const double SNow = FPlatformTime::Seconds();
        if (FVector::Dist(Loc, StuckRef) > 20.0) { StuckRef = Loc; StuckSince = SNow; }
        else if (SNow - StuckSince > 3.0 && SNow - LastStuckLog > 6.0 && !Loc.IsNearlyZero())
        {
            LastStuckLog = SNow;
            FCollisionQueryParams QP(SCENE_QUERY_STAT(StuckDiag), false);
            if (APlayerController* SPC = GetWorld()->GetFirstPlayerController()) if (APawn* SP = SPC->GetPawn()) QP.AddIgnoredActor(SP);
            auto Dump = [&](const TCHAR* Tag, const FVector& From, const FVector& To)
            {
                TArray<FHitResult> Hits;
                GetWorld()->LineTraceMultiByChannel(Hits, From, To, ECC_Visibility, QP);
                FString Out;
                for (const FHitResult& H : Hits)
                    Out += FString::Printf(TEXT("[Z=%.0f %s/%s 碰撞=%d 隱藏=%d] "), H.ImpactPoint.Z, *GetNameSafe(H.GetActor()), *GetNameSafe(H.GetComponent() ? H.GetComponent()->GetClass() : nullptr),
                        H.GetComponent() ? (int32)H.GetComponent()->GetCollisionEnabled() : -1, H.GetActor() ? (int32)H.GetActor()->IsHidden() : -1);
                SC_DIAG(StuckDiag, Info, TEXT("%s：%s"), Tag, Out.IsEmpty() ? TEXT("無") : *Out);
            };
            DumpNearMesh(TEXT("卡住時"));
            if (GStuckShotHook) GStuckShotHook();
            SC_DIAG(StuckDiag, Info, TEXT("玩家 3 秒內位移<20cm 位置=(%.0f,%.0f,%.0f) 玩家Y=%.1f"), Loc.X, Loc.Y, Loc.Z, VoxelY);
            Dump(TEXT("正下方(向下 600cm 內所有物件)"), Loc + FVector(0, 0, 100), Loc - FVector(0, 0, 600));
            Dump(TEXT("正上方(向上 600cm)"), Loc, Loc + FVector(0, 0, 600));
            for (int32 d = 0; d < 4; ++d)
            {
                const FVector Dir = FVector(d == 0 ? 1 : d == 1 ? -1 : 0, d == 2 ? 1 : d == 3 ? -1 : 0, 0) * 300.0;
                Dump(d == 0 ? TEXT("+X 300cm") : d == 1 ? TEXT("-X 300cm") : d == 2 ? TEXT("+Y 300cm") : TEXT("-Y 300cm"), Loc, Loc + Dir);
            }
        }
    }
    TRACE_CPUPROFILER_EVENT_MANUAL_END();
    TRACE_CPUPROFILER_EVENT_MANUAL_START("VW_Diag2");
    // ── 未來問題預留的診斷（2026-12-26）：影格分佈、單幀卡頓、掉落、記憶體、建網格耗時 ──
    {
        const double DNow = FPlatformTime::Seconds();
        // [FrameHist]：每 10 秒一行，看卡頓是平均慢還是偶爾尖峰
        static double HistStart = 0.0, HistMax = 0.0, HistSum = 0.0; static int32 HistN = 0, HistB[5] = {0,0,0,0,0};
        if (HistStart == 0.0) HistStart = DNow;
        const double DMs = DeltaTime * 1000.0;
        ++HistN; HistSum += DMs; HistMax = FMath::Max(HistMax, DMs);
        ++HistB[DMs < 33.4 ? 0 : DMs < 50.0 ? 1 : DMs < 100.0 ? 2 : DMs < 200.0 ? 3 : 4];
        if (DNow - HistStart > 10.0)
        {
            SC_DIAG(FrameHist, Info, TEXT("近10秒 %d 幀 平均%.1fms 最長%.1fms｜<33ms:%d <50ms:%d <100ms:%d <200ms:%d ≥200ms:%d"), HistN, HistN ? HistSum / HistN : 0.0, HistMax, HistB[0], HistB[1], HistB[2], HistB[3], HistB[4]);
            HistStart = DNow; HistMax = HistSum = 0.0; HistN = 0; for (int32& B : HistB) B = 0;
        }
        // [Hitch]：單幀超過 150ms 時記當下的工作量（每秒最多一行）
        static double LastHitch = 0.0;
        if (DMs > 150.0 && DNow - LastHitch > 1.0)
        {
            LastHitch = DNow;
            SC_DIAG(HitchEngine, Info, TEXT("遊戲執行緒=%.1f 算繪執行緒=%.1f GPU=%.1f ms｜近圈套用上限=%d 本幀前套用累計=%d｜近圈待處理髒塊候選=%d"),
                FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),
                DeltaTime > 0.10f ? 1 : DeltaTime > 0.05f ? 2 : 4, GApplyTotal, GDirtyCandidates);
            SC_DIAG(Hitch, Info, TEXT("單幀 %.0fms｜背景工作=%d 建構中MC=%d 已建MC=%d 活動chunk=%d 玩家MC=(%d,%d,%d) 持有玩家=%d"),
                DMs, MeshJobs.Num(), MCInFlight.Num(), CreatedMegaChunks.Num(), TileWorld.GetActiveChunks().Num(), LastPlayerMC.X, LastPlayerMC.Y, LastPlayerMC.Z, bHoldingPlayer ? 1 : 0);
        }
        // [FallDiag]：玩家下墜速度過快（掉進洞或穿過地面）
        static double LastZ = 0.0; static bool bHaveZ = false; static double LastFall = 0.0;
        if (bHaveZ && DeltaTime > 0.f)
        {
            const double VZ = (Loc.Z - LastZ) / DeltaTime;
            if (VZ < -1500.0 && DNow - LastFall > 1.0)
            {
                LastFall = DNow;
                const FIntVector FMC(MegaFloorDiv(PCX, WorldScale::MegaChunkMult), MegaFloorDiv(PCY, WorldScale::MegaChunkMult), MegaFloorDiv(PCZ, WorldScale::MegaChunkMult));
                SC_DIAG(FallDiag, Info, TEXT("下墜速度=%.0fcm/s 位置=(%.0f,%.0f,%.0f) 玩家Y=%.1f｜所在MC(%d,%d,%d) 已建=%d 碰撞開=%d 建構中=%d｜持有玩家=%d"),
                    VZ, Loc.X, Loc.Y, Loc.Z, VoxelY, FMC.X, FMC.Y, FMC.Z, CreatedMegaChunks.Contains(FMC) ? 1 : 0, MCCollisionOn.Contains(FMC) ? 1 : 0, MCInFlight.Contains(FMC) ? 1 : 0, bHoldingPlayer ? 1 : 0);
            }
        }
        LastZ = Loc.Z; bHaveZ = true;
        // [PsoDiag]：管線狀態與著色器預編譯進度（新材質第一次出現時的卡頓；每 5 秒，或單幀 >150ms 時同時記）
        static double LastPso = 0.0;
        if (DNow - LastPso > 5.0 || (DMs > 150.0 && DNow - LastPso > 1.0))
        {
            LastPso = DNow;
            auto CVi = [](const TCHAR* N) -> FString { if (IConsoleVariable* C = IConsoleManager::Get().FindConsoleVariable(N)) return C->GetString(); return TEXT("-"); };
            SC_DIAG(PsoDiag, Info, TEXT("管線快取預編譯剩餘=%u｜r.PSOPrecaching=%s r.ShaderPipelineCache.Enabled=%s r.PSOPrecache.ThreadPool.Size=%s｜單幀=%.0fms"),
                FShaderPipelineCache::NumPrecompilesRemaining(),
                *CVi(TEXT("r.PSOPrecaching")), *CVi(TEXT("r.ShaderPipelineCache.Enabled")), *CVi(TEXT("r.PSOPrecache.ThreadPool.Size")), DMs);
        }
        // [CommitDiag]：系統「可提交記憶體」餘量（Windows 的 AvailableVirtual＝提交上限減已提交；耗盡時就會「分頁檔太小」崩潰），每 3 秒；低於 4GB 時每秒
        {
            static double LastCommit = 0.0; const double CN = FPlatformTime::Seconds();
            const FPlatformMemoryStats CS = FPlatformMemory::GetStats();
            const double HeadGB = CS.AvailableVirtual / 1073741824.0;
            if (CN - LastCommit > (HeadGB < 4.0 ? 1.0 : 3.0))
            {
                LastCommit = CN;
                SC_DIAG(CommitDiag, Info, TEXT("提交餘量=%.2fGB 可用實體=%.2fGB｜本程式 實體=%.0fMB 虛擬=%.0fMB%s"), HeadGB, CS.AvailablePhysical / 1073741824.0,
                    CS.UsedPhysical / 1048576.0, CS.UsedVirtual / 1048576.0, HeadGB < 2.0 ? TEXT("｜⚠提交餘量不足") : TEXT(""));
            }
        }
        // [MemDiag]／[JobStat]：每 15 秒
        static double LastMem = 0.0;
        if (DNow - LastMem > 15.0)
        {
            LastMem = DNow;
            const FPlatformMemoryStats MS = FPlatformMemory::GetStats();
            SC_DIAG(MemDiag, Info, TEXT("實體記憶體使用=%.0fMB（峰值%.0fMB）虛擬=%.0fMB｜活動chunk=%d 已建MC=%d 穿透MC=%d 碰撞MC=%d 背景工作=%d"),
                MS.UsedPhysical / 1048576.0, MS.PeakUsedPhysical / 1048576.0, MS.UsedVirtual / 1048576.0,
                TileWorld.GetActiveChunks().Num(), CreatedMegaChunks.Num(), CreatedPassthroughChunks.Num(), MCCollisionOn.Num(), MeshJobs.Num());
            if (GJobN > 0)
                SC_DIAG(JobStat, Info, TEXT("近15秒套用 %d 個網格：背景建構 平均%.1fms 最長%.1fms｜派工→套用延遲 平均%.0fms 最長%.0fms"),
                    GJobN, GJobBuildSum / GJobN, GJobBuildMax, GJobLatSum / GJobN, GJobLatMax);
            GJobN = 0; GJobBuildSum = GJobBuildMax = GJobLatSum = GJobLatMax = 0.0;
        }
    }

    // 地形碰撞就緒前凍結玩家：從世界頂端往下打 RMC 自己的碰撞，打得到＝玩家腳下的 mesh 已建好
    if (bHoldingPlayer && RMCComp)
    {
        if (APlayerController* HPC = GetWorld()->GetFirstPlayerController())
            if (ACharacter* HC = Cast<ACharacter>(HPC->GetPawn()))
            {
                const double HNow = GetWorld()->GetTimeSeconds();
                if (HoldPlayerStartSec < 0.0) HoldPlayerStartSec = HNow;
                ShowLoadingOverlay();
                UCharacterMovementComponent* CM = HC->GetCharacterMovement();
                if (CM && CM->MovementMode != MOVE_None) CM->SetMovementMode(MOVE_None);

                // RMC 元件自己的 LineTraceComponent 打不到（實測一直 hit=0），改用世界射線：
                // 從世界頂端往下 multi trace，找屬於本 actor 的命中點（會跳過範本 Landscape 等其他東西）
                FHitResult H;
                FCollisionQueryParams HQ(SCENE_QUERY_STAT(VoxelHold), true);
                const float TopZ = static_cast<float>(WorldHeight) * WorldScale::TileSizeCm + 100.f;
                TArray<FHitResult> Hits;
                GetWorld()->LineTraceMultiByChannel(Hits, FVector(Loc.X, Loc.Y, TopZ), FVector(Loc.X, Loc.Y, -100.f), ECC_Visibility, HQ);
                bool bTraceHit = false;
                for (const FHitResult& Candidate : Hits)
                    if (Candidate.GetActor() == this) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "Candidate_GetActor_this"); H = Candidate; bTraceHit = true; break; }

                // 玩家所在那一整條垂直柱的 chunk 都要已生成、且網格都建完、背景也沒有還在建的，才算就緒；
                // 否則只建好下半層就放行，玩家會被抬到下半層地表，之後上半層載入，玩家就卡在地形裡（2026-12-25 實測）
                bool bColumnOk = true;
                {
                    const int32 ColChunks = FMath::DivideAndRoundUp(WorldHeight, WorldScale::ChunkSize);
                    for (int32 cy = 0; cy < ColChunks && bColumnOk; ++cy)
                    {
                        const FChunk3D* ColChunk = TileWorld.GetChunkAt(FIntVector(PCX, cy, PCZ));
                        if (!ColChunk) bColumnOk = false;
                    }
                    // 2027-01-02：原本要求「柱上沒有任何待重建旗標、也沒有背景工作」。玩家腳邊的 CA／更新會不斷把同一柱重新標髒
                    // （實測 [HoldDiag] 玩家柱 cy3 一直「待重建」、inFlight 0↔3 反覆，等 95 秒以上仍 columnOk=0，載入進度 33/36↔36/36 來回跳）。
                    // 改成：柱上每一層的大區塊都「已套用過網格」就放行；之後的重建由背景處理，舊網格與碰撞仍在，不會漏空。
                    const int32 PMX = MegaFloorDiv(PCX, WorldScale::MegaChunkMult);
                    const int32 PMZ = MegaFloorDiv(PCZ, WorldScale::MegaChunkMult);
                    const int32 ColMCLayers = FMath::DivideAndRoundUp(TileWorld.Height, WorldScale::ChunkSize * WorldScale::MegaChunkMult);
                    for (int32 my = 0; my < ColMCLayers && bColumnOk; ++my)
                        if (!CreatedMegaChunks.Contains(FIntVector(PMX, my, PMZ))) bColumnOk = false;
                }

                // 不靠碰撞射線也能知道腳下地表：直接讀地形資料。
                // 在空氣裡 → 往下找第一個實心格；在實心裡（出生點算在地表格內）→ 往上爬到第一個空氣格。
                // （出生點的 Y 是地表那一格，腳底會插進地表約 1 格；碰撞射線逾時沒抬人時，玩家就埋在地形碰撞裡動不了）
                auto IsAirLike = [](EMaterialType M) {
                    return M == EMaterialType::Air || M == EMaterialType::Fire || M == EMaterialType::Steam
                        || M == EMaterialType::Mist || M == EMaterialType::Miasma || M == EMaterialType::Fixture;
                };
                float DataGroundTopZ = -1.f;
                {
                    const int32 TX = FMath::FloorToInt(Loc.X / WorldScale::TileSizeCm);
                    const int32 TZ = FMath::FloorToInt(Loc.Y / WorldScale::TileSizeCm);
                    const int32 StartY = FMath::Clamp(FMath::FloorToInt(VoxelY), 0, TileWorld.Height - 1);
                    int32 GY = -1;
                    if (IsAirLike(TileWorld.GetTile(TX, StartY, TZ)))
                    {
                        for (int32 y = StartY + 1; y < TileWorld.Height; ++y)
                            if (!IsAirLike(TileWorld.GetTile(TX, y, TZ))) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "IsAirLike_TileWorld_GetTile_TX_y_TZ"); GY = y; break; }
                    }
                    else
                    {
                        for (int32 y = StartY - 1; y >= 0; --y)
                            if (IsAirLike(TileWorld.GetTile(TX, y, TZ))) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "IsAirLike_TileWorld_GetTile_TX_y_TZ"); GY = y + 1; break; }
                    }
                    if (GY >= 0) DataGroundTopZ = static_cast<float>(TileWorld.Height - GY) * WorldScale::TileSizeCm;
                }

                // 玩家周圍 LoadUnits 格（含垂直全層）的網格都建好、背景也沒在建，才放人（不然進去只看到腳下一小塊，其餘幾分鐘後才長出來）
                int32 AreaDone = 0, AreaTotal = 0;
                {
                    constexpr int32 LoadUnits = 8;   // 2027-01-01：24→8。實測 24 格＝196 個大區塊要等 2 分鐘以上（算繪執行緒每幀 1～2 秒），玩家所在柱 8 秒內就已就緒；其餘由串流繼續補，高速飛行由 [AheadGuard] 限速
                    const int32 MCSideTiles = WorldScale::ChunkSize * WorldScale::MegaChunkMult;
                    const int32 R  = FMath::DivideAndRoundUp(LoadUnits * WorldScale::GrainCurrent, MCSideTiles);
                    const int32 MX = MegaFloorDiv(PCX, WorldScale::MegaChunkMult);
                    const int32 MZ = MegaFloorDiv(PCZ, WorldScale::MegaChunkMult);
                    const int32 MCLayerCount = FMath::DivideAndRoundUp(TileWorld.Height, MCSideTiles);
                    for (int32 dx = -R; dx <= R; ++dx)
                    for (int32 dz = -R; dz <= R; ++dz)
                    for (int32 my = 0; my < MCLayerCount; ++my)
                    {
                        const FIntVector MC3(MX + dx, my, MZ + dz);
                        ++AreaTotal;
                        if (CreatedMegaChunks.Contains(MC3) && !MCInFlight.Contains(MC3)) ++AreaDone;
                    }
                }
                // 2027-01-02：載入進度只增不減（背景重建會讓已建區塊暫時算「建構中」，進度條就從 36/36 倒退成 33/36）；一旦湊齊就鎖定
                static double LatchKey = -2.0; static int32 LatchDone = 0; static bool bLatchedOk = false;
                if (LatchKey != HoldPlayerStartSec) { LatchKey = HoldPlayerStartSec; LatchDone = 0; bLatchedOk = false; }
                LatchDone = FMath::Max(LatchDone, AreaDone);
                if (AreaDone >= AreaTotal) bLatchedOk = true;
                AreaDone = FMath::Min(LatchDone, AreaTotal);
                const bool bAreaOk = bLatchedOk;
                const double HeldSec = HNow - HoldPlayerStartSec;
                const bool bTraceReady = bTraceHit && bColumnOk && bAreaOk;
                // 2027-01-02：重生時資料就緒後只等 2.5 秒就放人，碰撞還沒烘好（射線命中=0），玩家穿過地面一路掉到世界底（log：Z=2350→102、落地速度 38 格/秒），
				// 重生兩次都掉到世界底。改成資料就緒後最多等 10 秒給碰撞烘焙；射線一命中（bTraceReady）仍會立刻放人，等待時間不影響正常進場。
				const bool bDataReady  = bColumnOk && bAreaOk && DataGroundTopZ >= 0.f && HeldSec > 10.0;
                const bool bReady      = bTraceReady || bDataReady;
                const bool bTimeout    = HeldSec > FMath::Max(HoldPlayerTimeoutSec, 150.f);
                static double LastHoldLog = 0.0;
                if (LoadingTextBlock.IsValid())
                    LoadingTextBlock->SetText(FText::FromString(FString::Printf(
                        TEXT("載入地形中…\n周圍地形 %d / %d・已等待 %.0f 秒"), AreaDone, AreaTotal, HeldSec)));
                if (HNow - LastHoldLog > 5.0)
                {
                    LastHoldLog = HNow;
                    // 2026-12-27 診斷：玩家所在垂直柱每一層 chunk 的狀態（沒資料／待重建／正常），以及周圍還缺哪些大區塊。
                    // 回報「進遊戲在 195/196 卡很久」：columnOk 一直是 0，要知道是哪一層、哪個原因。
                    {
                        FString ColStr;
                        const int32 ColChunksD = FMath::DivideAndRoundUp(WorldHeight, WorldScale::ChunkSize);
                        for (int32 cy = 0; cy < ColChunksD; ++cy)
                        {
                            const FChunk3D* CC = TileWorld.GetChunkAt(FIntVector(PCX, cy, PCZ));
                            ColStr += FString::Printf(TEXT("[cy%d:%s]"), cy, !CC ? TEXT("無資料") : CC->bMeshNeedsRebuild ? TEXT("待重建") : TEXT("正常"));
                        }
                        const int32 PMXd = MegaFloorDiv(PCX, WorldScale::MegaChunkMult), PMZd = MegaFloorDiv(PCZ, WorldScale::MegaChunkMult);
                        FString InFl;
                        for (const FIntVector& F : MCInFlight) if (F.X == PMXd && F.Z == PMZd) InFl += FString::Printf(TEXT("(%d,%d,%d)"), F.X, F.Y, F.Z);
                        SC_DIAG(HoldDiag, Info, TEXT("玩家柱 chunk(X=%d,Z=%d) %s｜柱上背景工作中的大區塊=%s｜周圍大區塊 %d/%d｜玩家所在大區塊=(%d,%d)"),
                            PCX, PCZ, *ColStr, InFl.IsEmpty() ? TEXT("無") : *InFl, AreaDone, AreaTotal, PMXd, PMZd);
                    }
                    SC_DIAG(HoldDiag, Info, TEXT("等待 %.1fs traceHits=%d traceMine=%d columnOk=%d dataGroundZ=%.1f MCs=%d inFlight=%d"),
                        HeldSec, Hits.Num(), bTraceHit ? 1 : 0, bColumnOk ? 1 : 0, DataGroundTopZ, CreatedMegaChunks.Num(), MCInFlight.Num());
                }
                if (bReady || bTimeout)
                {
                    // 一律依資料算出的地表抬高（不依賴碰撞射線）；射線有命中時取兩者較高者
                    const float HalfH = HC->GetSimpleCollisionHalfHeight();
                    float GroundZ = DataGroundTopZ;
                    if (bTraceHit) GroundZ = FMath::Max(GroundZ, static_cast<float>(H.ImpactPoint.Z));
                    if (GroundZ >= 0.f && Loc.Z < GroundZ + HalfH + 10.f)
                        HC->SetActorLocation(FVector(Loc.X, Loc.Y, GroundZ + HalfH + 10.f));
                    SC_DIAG(VoxelWorld, Info, TEXT("解除玩家凍結：%s（等了 %.1f 秒，MCs=%d，資料地表Z=%.1f，射線命中=%d）"),
                        bTraceReady ? TEXT("腳下地形碰撞就緒") : (bDataReady ? TEXT("地形資料就緒") : TEXT("逾時")),
                        HeldSec, CreatedMegaChunks.Num(), DataGroundTopZ, bTraceHit ? 1 : 0);
                    if (CM) CM->SetMovementMode(MOVE_Falling);
                    bHoldingPlayer = false;
                    HideLoadingOverlay();
                    StutterNote::Milestone(TEXT("解除玩家凍結"));
                }
            }
    }

    // [HitchDiag] 單幀超過 250ms 的「卡頓幀」：記下是哪個執行緒慢、當時的網格工作量與記憶體，用來分辨
    // 算繪執行緒（網格上傳、PSO、貼圖串流）還是遊戲執行緒。2026-12-27 加（log 顯示卡頓幀算繪執行緒 610ms、遊戲執行緒 26ms）。
    // 每 2 秒最多一筆，避免連續慢幀洗版。
    {
        static double LastHitchLog = 0.0;
        const double HNow = FPlatformTime::Seconds();
        if (DeltaTime > 0.25f && HNow - LastHitchLog > 2.0 && !CreatedMegaChunks.IsEmpty())
        {
            LastHitchLog = HNow;
            const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();
            int32 TotalMeshComps = 0, HiddenMeshComps = 0;
            for (const TPair<FIntVector, FMCDrawStat>& KV : MCDrawStats) { (void)KV; ++TotalMeshComps; }
            SC_DIAG(HitchDiag, Warn, TEXT("卡頓幀 影格間隔=%.0fms｜上一幀引擎計時 遊戲執行緒=%.1f 算繪執行緒=%.1f GPU=%.1f｜背景網格工作=%d 已建大區塊=%d 繪製統計大區塊=%d 隱藏深層=%d｜活動chunk=%d｜PSO 預編譯剩餘=%u｜可用實體記憶體=%.0fMB 已用實體=%.0fMB 已用虛擬=%.0fMB｜幀序號=%llu"),
                DeltaTime * 1000.f,
                FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime),
                FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),
                MeshJobs.Num(), CreatedMegaChunks.Num(), TotalMeshComps, GHiddenLayerMCs.Num(),
                TileWorld.GetActiveChunks().Num(),
                FShaderPipelineCache::NumPrecompilesRemaining(),
                Mem.AvailablePhysical / 1048576.0, Mem.UsedPhysical / 1048576.0, Mem.UsedVirtual / 1048576.0,
                (uint64)GFrameCounter);
            (void)HiddenMeshComps;
        }
    }

    // 診斷（地形不可見調查）：每 3 秒記錄玩家腳下實際踩的是什麼、RMC 邊界與可見性。
    {
        static double LastDiagTime = 0.0;
        const double Now = GetWorld()->GetTimeSeconds();
        if (Now - LastDiagTime > 3.0 && !CreatedMegaChunks.IsEmpty())
        {
            LastDiagTime = Now;
            // 主執行緒各段平均耗時（毫秒/幀）：找出為什麼只有幾 FPS
            if (PerfFrames > 0)
            {
                SC_DIAG(PerfDiag, Info, TEXT("平均每幀 ms：Streaming.Tick=%.1f 其餘串流/DECO=%.1f 套用網格=%.1f 掃描派工=%.1f 碰撞更新=%.1f（%d 幀，活動 chunk=%d，背景工作=%d）"),
                    PerfAcc[0] * 1000.0 / PerfFrames, PerfAcc[1] * 1000.0 / PerfFrames, PerfAcc[2] * 1000.0 / PerfFrames,
                    PerfAcc[3] * 1000.0 / PerfFrames, PerfAcc[4] * 1000.0 / PerfFrames, PerfFrames,
                    TileWorld.GetActiveChunks().Num(), MeshJobs.Num());
                SC_DIAG(PerfDiag, Info, TEXT("引擎計時 ms：遊戲執行緒=%.1f 算繪執行緒=%.1f GPU=%.1f（影格間隔=%.1f）"),
                    FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime),
                    FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()), DeltaTime * 1000.f);
                {
                    int64 SS = 0, PS = 0, ST = 0, PT = 0, SV = 0, PV = 0;
                    for (const TPair<FIntVector, FMCDrawStat>& KV : MCDrawStats)
                    {
                        SS += KV.Value.SolidSections; PS += KV.Value.PassSections;
                        ST += KV.Value.SolidTris;     PT += KV.Value.PassTris;
                        SV += KV.Value.SolidVerts;    PV += KV.Value.PassVerts;
                    }
                    const int32 NMC = MCDrawStats.Num();
                    // 網格完整性：外露面格數與合併後覆蓋格數不一致＝建網格有漏面；建構當下缺 chunk 的網格數
                    int32 Mismatch = 0, WithMissOwn = 0, WithMissNbr = 0; int64 SumExp = 0, SumCov = 0; FString MismatchEx;
                    for (const TPair<FIntVector, FMCDrawStat>& KV : MCDrawStats)
                    {
                        SumExp += KV.Value.Exposed; SumCov += KV.Value.QuadCells;
                        if (KV.Value.Exposed != KV.Value.QuadCells) { if (++Mismatch <= 3) MismatchEx += FString::Printf(TEXT("(%d,%d,%d)外露%d/覆蓋%d "), KV.Key.X, KV.Key.Y, KV.Key.Z, KV.Value.Exposed, KV.Value.QuadCells); }
                        if (KV.Value.MissingOwn > 0) ++WithMissOwn;
                        if (KV.Value.MissingNbr > 0) ++WithMissNbr;
                    }
                    int32 NeverBuilt = 0;   // 玩家周圍 48 格內：資料已載入但還沒有網格
                    {
                        const int32 MCSide = WorldScale::ChunkSize * WorldScale::MegaChunkMult;
                        const int32 RR = FMath::DivideAndRoundUp(48 * WorldScale::GrainCurrent, MCSide);
                        const int32 CMX = MegaFloorDiv(PCX, WorldScale::MegaChunkMult), CMZ = MegaFloorDiv(PCZ, WorldScale::MegaChunkMult);
                        for (int32 dx = -RR; dx <= RR; ++dx) for (int32 dz = -RR; dz <= RR; ++dz)
                        for (int32 my = 0; my < FMath::DivideAndRoundUp(TileWorld.Height, MCSide); ++my)
                        {
                            const FIntVector M3(CMX + dx, my, CMZ + dz);
                            if (CreatedMegaChunks.Contains(M3)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "CreatedMegaChunks_Contains_M3"); continue; }
                            bool bAnyData = false;
                            for (int32 a = 0; a < WorldScale::MegaChunkMult && !bAnyData; ++a)
                            for (int32 b = 0; b < WorldScale::MegaChunkMult && !bAnyData; ++b)
                            for (int32 c = 0; c < WorldScale::MegaChunkMult && !bAnyData; ++c)
                                if (TileWorld.GetChunkAt(FIntVector(M3.X * WorldScale::MegaChunkMult + a, M3.Y * WorldScale::MegaChunkMult + b, M3.Z * WorldScale::MegaChunkMult + c))) bAnyData = true;
                            if (bAnyData) ++NeverBuilt;
                        }
                    }
                    SC_DIAG(MeshAudit, Info, TEXT("外露面格合計=%lld 網格覆蓋格合計=%lld 不一致網格=%d %s｜建構當下缺自身chunk的網格=%d 缺鄰居chunk的網格=%d｜玩家周圍48格內「有資料但沒網格」=%d 建構中=%d"),
                        SumExp, SumCov, Mismatch, *MismatchEx, WithMissOwn, WithMissNbr, NeverBuilt, MCInFlight.Num());
                    SC_DIAG(DrawStat, Info, TEXT("網格=%d 實心分段=%lld 穿透分段=%lld（平均每網格 %.1f 段）三角形：實心=%lld 穿透=%lld 頂點：實心=%lld 穿透=%lld"),
                        NMC, SS, PS, NMC > 0 ? double(SS + PS) / NMC : 0.0, ST, PT, SV, PV);
                    SC_DIAG(DrawStat, Info, TEXT("引擎實測（上一影格）：繪製呼叫=%d 繪製圖元(三角形)=%d"),
                        GNumDrawCallsRHI[0], GNumPrimitivesDrawnRHI[0]);
                    {   // 依垂直層統計（Y 向下增大；0＝最上層）：看地下層佔多少三角形與分段
                        TMap<int32, TTuple<int32, int64, int64>> ByLayer;   // 網格數、三角形、分段
                        for (const TPair<FIntVector, FMCDrawStat>& KV : MCDrawStats)
                        {
                            auto& E = ByLayer.FindOrAdd(KV.Key.Y);
                            E.Get<0>() += 1;
                            E.Get<1>() += (int64)KV.Value.SolidTris + KV.Value.PassTris;
                            E.Get<2>() += (int64)KV.Value.SolidSections + KV.Value.PassSections;
                        }
                        ByLayer.KeyStableSort([](int32 A, int32 B) { return A < B; });
                        FString LS;
                        for (const TPair<int32, TTuple<int32, int64, int64>>& KV : ByLayer)
                            LS += FString::Printf(TEXT("層%d:網格%d 三角形%lld 分段%lld｜"), KV.Key, KV.Value.Get<0>(), KV.Value.Get<1>(), KV.Value.Get<2>());
                        SC_DIAG(LayerStat, Info, TEXT("玩家所在層=%d｜%s｜隱藏深層網格=%d（F10 模式=%d）"), FMath::FloorToInt(float(PCY) / WorldScale::MegaChunkMult), *LS, GHiddenLayerMCs.Num(), GLayerCullMode);
                    }
                }
                for (double& A : PerfAcc) A = 0.0;
                PerfFrames = 0;
            }
            // 輸入／移動診斷：角色不能動、面板開不了時用來判斷是誰擋住
            if (APlayerController* DPC = GetWorld()->GetFirstPlayerController())
            {
                const ACharacter* DC = Cast<ACharacter>(DPC->GetPawn());
                const UCharacterMovementComponent* DCM = DC ? DC->GetCharacterMovement() : nullptr;
                SC_DIAG(InputDiag, Info, TEXT("Pawn=%s MoveMode=%d Holding=%d InputIgnoreMove=%d CursorShown=%d Paused=%d"),
                    DC ? *DC->GetName() : TEXT("null"), DCM ? (int32)DCM->MovementMode.GetValue() : -1,
                    bHoldingPlayer ? 1 : 0, DPC->IsMoveInputIgnored() ? 1 : 0, DPC->bShowMouseCursor ? 1 : 0,
                    UGameplayStatics::IsGamePaused(GetWorld()) ? 1 : 0);
                // 輸入到移動這條路上每一段：按鍵有沒有到、移動輸入向量、速度上限、實際速度、位置
                if (DC && DCM)
                {
                    SC_DIAG(InputDiag2, Info, TEXT("Loc=%s Vel=%s MaxWalk=%.1f JumpZ=%.1f Gravity=%.2f LastInput=%s KeysPressedSince=%d(W1 A2 S4 D8 Space16) MaxSpeedSince=%.1f KeyW=%d KeyA=%d KeyS=%d KeyD=%d KeySpace=%d CanJump=%d Floor=%d"),
                        *DC->GetActorLocation().ToCompactString(), *DCM->Velocity.ToCompactString(),
                        DCM->MaxWalkSpeed, DCM->JumpZVelocity, DCM->GravityScale,
                        *DC->GetLastMovementInputVector().ToCompactString(), DiagKeyMask, DiagMaxSpeed,
                        DPC->IsInputKeyDown(EKeys::W) ? 1 : 0, DPC->IsInputKeyDown(EKeys::A) ? 1 : 0,
                        DPC->IsInputKeyDown(EKeys::S) ? 1 : 0, DPC->IsInputKeyDown(EKeys::D) ? 1 : 0,
                        DPC->IsInputKeyDown(EKeys::SpaceBar) ? 1 : 0, DC->CanJump() ? 1 : 0,
                        DCM->CurrentFloor.bBlockingHit ? 1 : 0);
                    DiagKeyMask = 0; DiagMaxSpeed = 0.f;
                }
            }
            // 腳下格子資料：從腳下往下 8 格，列出材質代號；再列出腳下 3x3 範圍的地表最高格 Y，
            // 用來分辨「資料本身是空的（生成問題）」還是「資料是實心但畫不出來（算繪問題）」
            {
                const int32 CTX = FMath::FloorToInt(Loc.X / WorldScale::TileSizeCm);
                const int32 CTZ = FMath::FloorToInt(Loc.Y / WorldScale::TileSizeCm);
                const int32 CVY = FMath::Clamp(FMath::FloorToInt(TileWorld.Height - Loc.Z / WorldScale::TileSizeCm), 0, TileWorld.Height - 1);
                FString Col;
                for (int32 y = FMath::Max(CVY - 2, 0); y < FMath::Min(CVY + 8, TileWorld.Height); ++y)
                    Col += FString::Printf(TEXT("%d "), static_cast<int32>(TileWorld.GetTile(CTX, y, CTZ)));
                FString Around;
                for (int32 dz = -1; dz <= 1; ++dz)
                for (int32 dx = -1; dx <= 1; ++dx)
                {
                    int32 Top = -1;
                    for (int32 y = 0; y < TileWorld.Height; ++y)
                        if (TileWorld.GetTile(CTX + dx, y, CTZ + dz) != EMaterialType::Air) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "TileWorld_GetTile_CTX_dx_y_CTZ_dz_EMaterialType_Air"); Top = y; break; }
                    Around += FString::Printf(TEXT("%d "), Top);
                }
                {
                    auto CV = [](const TCHAR* Name) -> FString {
                        if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::Tick", false, "IConsoleVariable_V_IConsoleManager_Get_FindConsoleVariab", TEXT("")); return V->GetString(); }
                        return TEXT("無");
                    };
                    SC_DIAG(CfgDiag, Info, TEXT("近裁切面=%.2f CSM層數=%s 陰影距離倍率=%s 螢幕百分比=%s 解析度比例=%s AO=%s"),
                        GNearClippingPlane, *CV(TEXT("r.Shadow.CSM.MaxCascades")), *CV(TEXT("r.Shadow.DistanceScale")),
                        *CV(TEXT("r.ScreenPercentage")), *CV(TEXT("r.SecondaryScreenPercentage.GameViewport")),
                        *CV(TEXT("r.AmbientOcclusionLevels")));
                    const FIntVector PMC(MegaFloorDiv(CTX, WorldScale::ChunkSize * WorldScale::MegaChunkMult),
                                         MegaFloorDiv(CVY, WorldScale::ChunkSize * WorldScale::MegaChunkMult),
                                         MegaFloorDiv(CTZ, WorldScale::ChunkSize * WorldScale::MegaChunkMult));
                    const FMCDrawStat* PS = MCDrawStats.Find(PMC);
                    SC_DIAG(ColumnDiag, Info, TEXT("玩家所在網格(%d,%d,%d)：已建=%d 建構中=%d 碰撞開=%d 分段=%d/%d 三角形=%d/%d"),
                        PMC.X, PMC.Y, PMC.Z, CreatedMegaChunks.Contains(PMC) ? 1 : 0, MCInFlight.Contains(PMC) ? 1 : 0,
                        MCCollisionOn.Contains(PMC) ? 1 : 0, PS ? PS->SolidSections : -1, PS ? PS->PassSections : -1,
                        PS ? PS->SolidTris : -1, PS ? PS->PassTris : -1);
                }
                SC_DIAG(ColumnDiag, Info, TEXT("腳下格(%d,%d) 玩家所在Y=%d；Y=%d起往下材質代號：%s｜周圍3x3地表Y：%s"),
                    CTX, CTZ, CVY, FMath::Max(CVY - 2, 0), *Col, *Around);
            }
            FHitResult Hit;
            FCollisionQueryParams QP(SCENE_QUERY_STAT(VoxelDiag), false);
            const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Loc + FVector(0, 0, 200.f), Loc - FVector(0, 0, 20000.f), ECC_Visibility, QP);
            const FBoxSphereBounds B = RMCComp->Bounds;
            SC_DIAG(VoxelDiag, Info, TEXT("PawnZ=%.1f ActorLoc=%s DownTrace hit=%d Z=%.1f Actor=%s Comp=%s | RMC visible=%d hiddenInGame=%d Bounds.Origin=%s Extent=%s | MCs=%d"),
                Loc.Z, *GetActorLocation().ToString(), bHit ? 1 : 0, bHit ? Hit.ImpactPoint.Z : 0.f,
                bHit && Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("-"),
                bHit && Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("-"),
                RMCComp->IsVisible() ? 1 : 0, RMCComp->bHiddenInGame ? 1 : 0,
                *B.Origin.ToString(), *B.BoxExtent.ToString(), CreatedMegaChunks.Num());
            FHitResult VHit;
            // 只打 RMC 本身，確認 voxel mesh 實際位置
            RMCComp->LineTraceComponent(VHit, Loc + FVector(0, 0, 200.f), Loc - FVector(0, 0, 20000.f), QP);
            SC_DIAG(VoxelDiag, Info, TEXT("RMC-only trace: hit=%d Z=%.1f"), VHit.bBlockingHit ? 1 : 0, VHit.bBlockingHit ? VHit.ImpactPoint.Z : 0.f);
        }
    }

    // 診斷：自動截圖（讓 AI 不需接管畫面也能看到進世界後的畫面）。輸出：<Saved>/DiagShots/*.png
    // 不移動玩家（先前傳送到 Z=2500 會被存檔，下次出生在空中）。
    // 時序（從第 8 個 MegaChunk 建好起算）：+6s、+25s、+45s 各截一張原樣圖；+45s 那張前先把鏡頭壓向下 30 度。
    {
        static double T0 = -1.0;
        static int32 Phase = 0;
        const double Now = GetWorld()->GetTimeSeconds();
        if (T0 < 0.0 && CreatedMegaChunks.Num() >= 30) T0 = Now;
        if (T0 >= 0.0 && Phase < 4)
        {
            const double Dt = Now - T0;
            APlayerController* DPC = GetWorld()->GetFirstPlayerController();
            auto Shot = [&](const TCHAR* Name)
            {
                const FString Dir = FPaths::ProjectSavedDir() / TEXT("DiagShots");
                FScreenshotRequest::RequestScreenshot(Dir / Name, false, false);
                SC_DIAG(VoxelDiag, Info, TEXT("screenshot %s PawnLoc=%s MCs=%d"), Name, *Loc.ToString(), CreatedMegaChunks.Num());
            };
            if      (Phase == 0 && Dt > 15.0) { Shot(TEXT("shotA_15s.png")); Phase = 1; }
            else if (Phase == 1 && Dt > 45.0) { Shot(TEXT("shotB_45s.png")); Phase = 2; }
            else if (Phase == 2 && Dt > 74.0) { if (DPC) DPC->SetControlRotation(FRotator(-30.f, DPC->GetControlRotation().Yaw, 0.f)); Phase = 3; }
            else if (Phase == 3 && Dt > 75.0) { Shot(TEXT("shotC_75s_lookdown.png")); Phase = 4; }
        }
    }

    // 隱藏範本 Landscape：World Partition 的 LandscapeStreamingProxy 會隨玩家移動動態生成，所以每 60 幀掃一次
    if (bHideTemplateLandscape && (GFrameCounter % 60) == 0)
    {
        for (TActorIterator<ALandscapeProxy> It(GetWorld()); It; ++It)
            if (!It->IsHidden() || (It->GetActorEnableCollision() && !FParse::Param(FCommandLine::Get(), TEXT("LandscapeCollision")))) { It->SetActorHiddenInGame(true); if (!FParse::Param(FCommandLine::Get(), TEXT("LandscapeCollision"))) It->SetActorEnableCollision(false); }
    }

    TRACE_CPUPROFILER_EVENT_MANUAL_END();
    TRACE_CPUPROFILER_EVENT_MANUAL_START("VW_Stream");
    // ── M-7: stream (disk-load or generate) + CA sim ──────────
    // 視野 = StreamViewUnits 個遊戲單位（格），換算成 chunk 水平半徑（隨 Grain 縮放）。
    // 垂直方向整根載入（世界只有 WorldHeight/ChunkSize 層）。目標 96~128 格。
    // 近圈半徑可由畫面設定縮小（sc.NearViewUnits，0＝用 StreamViewUnits）：近圈的網格數與三角形數約與半徑平方成正比，
    // 弱顯示卡的低畫質預設檔設 64 格（96→64 約剩 44%）；縮小後近圈外緣由中圈、遠圈接手
    const int32 EffViewUnits = (GNearViewUnits.GetValueOnGameThread() > 0) ? FMath::Min(StreamViewUnits, GNearViewUnits.GetValueOnGameThread()) : StreamViewUnits;
    const int32 StreamRadiusH = FMath::CeilToInt(
        static_cast<float>(EffViewUnits * WorldScale::GrainCurrent) / WorldScale::ChunkSize);
    { static int32 GLastEff = -1; if (GLastEff != EffViewUnits) { GLastEff = EffViewUnits; SC_DIAG(NearView, Info, TEXT("近圈視野半徑=%d 格（StreamViewUnits=%d，sc.NearViewUnits=%d）→ 水平 %d 個 chunk"), EffViewUnits, StreamViewUnits, GNearViewUnits.GetValueOnGameThread(), StreamRadiusH); } }
    const double PT0 = FPlatformTime::Seconds();
    { TRACE_CPUPROFILER_EVENT_SCOPE_STR("VWS_StreamingTick"); Streaming.Tick(TileWorld, PCX, PCY, PCZ, StreamRadiusH, /*CARadius=*/2, DeltaTime); }
    PerfAcc[0] += FPlatformTime::Seconds() - PT0;
    // 每 30 幀清一次遠處網格。保留半徑＝資料保留半徑（StreamRadiusH+4 個 chunk）換算成 Mega-Chunk 再多 1：
    // 資料還在時網格不拆（回頭不用重建），資料被清掉後網格才拆，回來時 chunk 重新載入會標髒並重建。
    if ((GFrameCounter % 30) == 0)
    {
        const int32 KeepMC = FMath::DivideAndRoundUp(StreamRadiusH + 4, WorldScale::MegaChunkMult) + 1;
        if (!GFlagNoEvict) { TRACE_CPUPROFILER_EVENT_SCOPE_STR("VWS_EvictMeshes"); EvictFarMeshes(MegaFloorDiv(PCX, WorldScale::MegaChunkMult), MegaFloorDiv(PCZ, WorldScale::MegaChunkMult), KeepMC); }

        TRACE_CPUPROFILER_EVENT_MANUAL_START("VWS_LayerCull");
        // 地下網格剔除：整個網格都在「該處最深地表」以下超過 N 格＝純地下洞穴，從地表看不到卻照畫。
        // 玩家在地表時隱藏這些網格（只切 section 可見性，網格與碰撞資料不動，隨時可恢復）；
        // 玩家進入地下（腳下低於地表）時，只顯示水平 4 個 Mega-Chunk、垂直 ±1 層內的地下網格。F10 開關對照（0＝全部顯示）。
        {
            const int32 Side = WorldScale::ChunkSize * WorldScale::MegaChunkMult;
            const int32 MarginTiles = FMath::RoundToInt(WorldScale::Units(4.f));            // 地表以下留 4 格，洞口附近看得到
            const int32 PlayerTX = FMath::FloorToInt(Loc.X / WorldScale::TileSizeCm);
            const int32 PlayerTZ = FMath::FloorToInt(Loc.Y / WorldScale::TileSizeCm);
            const int32 PlayerSurf = GetMapGenerator().GetHeightAt(PlayerTX, PlayerTZ);
            const bool bPlayerUnderground = VoxelY > PlayerSurf + WorldScale::Units(1.f);
            const int32 PlayerLayer = FMath::FloorToInt(float(PCY) / WorldScale::MegaChunkMult);
            const int32 PMX = MegaFloorDiv(PCX, WorldScale::MegaChunkMult), PMZ = MegaFloorDiv(PCZ, WorldScale::MegaChunkMult);
            static TMap<FIntPoint, int32> DeepSurfCache;   // (MC.X, MC.Z) → 該網格水平範圍內最深的地表 Y
            int32 Changed = 0, Deep = 0;
            for (const TPair<FIntVector, TArray<int32>>& KV : MCPolyGroups)
            {
                int32* Cached = DeepSurfCache.Find(FIntPoint(KV.Key.X, KV.Key.Z));
                if (!Cached)
                {
                    int32 Deepest = 0;
                    for (int32 a = 0; a < 5; ++a) for (int32 b = 0; b < 5; ++b)
                        Deepest = FMath::Max(Deepest, GetMapGenerator().GetHeightAt(KV.Key.X * Side + a * (Side - 1) / 4, KV.Key.Z * Side + b * (Side - 1) / 4));
                    Cached = &DeepSurfCache.Add(FIntPoint(KV.Key.X, KV.Key.Z), Deepest);
                }
                const bool bPureUnderground = (KV.Key.Y * Side) > (*Cached + MarginTiles);   // 網格頂面都在最深地表＋留白以下
                if (bPureUnderground) ++Deep;
                bool bWantHidden = false;
                if (GLayerCullMode != 0 && bPureUnderground)
                {
                    if (!bPlayerUnderground)
                    {
                        // 2026-12-27 使用者回報：在地表往下挖幾格會出現藍色（洞壁露出被隱藏的網格，後面是天空）。
                        // 玩家腳下附近（水平 ±1 個 Mega-Chunk＝±8 格，往下 0～2 層＝最深 24 格）的地下網格不隱藏，
                        // 這樣挖洞時洞壁與洞底都有網格。其餘遠處的純地下網格照舊隱藏。（推測的成因；待實測。）
                        const bool bNearHole = FMath::Abs(KV.Key.X - PMX) <= 1 && FMath::Abs(KV.Key.Z - PMZ) <= 1
                                            && (KV.Key.Y - PlayerLayer) >= 0 && (KV.Key.Y - PlayerLayer) <= 2;
                        bWantHidden = !bNearHole;
                    }
                    else bWantHidden = FMath::Max(FMath::Abs(KV.Key.X - PMX), FMath::Abs(KV.Key.Z - PMZ)) > 4 || FMath::Abs(KV.Key.Y - PlayerLayer) > 1;
                }
                const bool bIsHidden = GHiddenLayerMCs.Contains(KV.Key);
                if (bWantHidden == bIsHidden) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "bWantHidden_bIsHidden"); continue; }
                const FRealtimeMeshBufferSetKey GK = FRealtimeMeshBufferSetKey::Create(0, FName(*FString::Printf(TEXT("MC_%d_%d_%d"), KV.Key.X, KV.Key.Y, KV.Key.Z)));
                for (const int32 PG : KV.Value)
                    RMCMesh->SetSectionVisibility(FRealtimeMeshSectionKey::CreateForPolyGroup(GK, PG), !bWantHidden, FRealtimeMeshManagedCompletionCallback());
                if (bWantHidden) GHiddenLayerMCs.Add(KV.Key); else GHiddenLayerMCs.Remove(KV.Key);
                ++Changed;
            }
            static double LastCullDiag = 0.0;
            const double CNow = FPlatformTime::Seconds();
            if (Changed > 0 || CNow - LastCullDiag > 5.0)
            {
                LastCullDiag = CNow;
                SC_DIAG(LayerCull, Info, TEXT("模式=%d 玩家在地下=%d（玩家Y=%.0f 地表Y=%d 留白=%d）純地下網格=%d 目前隱藏=%d 本輪切換=%d 網格總數=%d 玩家層=%d"),
                    GLayerCullMode, bPlayerUnderground ? 1 : 0, VoxelY, PlayerSurf, MarginTiles, Deep, GHiddenLayerMCs.Num(), Changed, MCPolyGroups.Num(), PlayerLayer);
            }
        }

        TRACE_CPUPROFILER_EVENT_MANUAL_END();
        TRACE_CPUPROFILER_EVENT_MANUAL_START("VWS_LightGate");
        // 光源只讓玩家附近的亮起（原本全視野的發光格都開著，穩定後多達 1000 多盞）；遠的關閉可見性，引擎就不會把它放進場景
        const int32 LightMC = 2;   // 距離玩家幾個 Mega-Chunk 內才亮
        const int32 PMX = MegaFloorDiv(PCX, WorldScale::MegaChunkMult), PMZ = MegaFloorDiv(PCZ, WorldScale::MegaChunkMult);
        int32 LTotal = 0, LOn = 0, LToggled = 0, MaxPerMC = 0;
        // 2027-01-02：log 顯示穩定運行時可見光源 1237～1649 盞（Intel 內顯上，光源格注入與算繪執行緒提交都吃重，
        // 算繪執行緒平均 225ms）。只看 X/Z 距離會把玩家上下好幾層的地下發光格全開。改成：範圍內再依 3D 距離只留最近 MaxLit 盞，
        // 其餘關閉可見性（可用 -MaxLights=N 調整，0＝不限）。
        static const int32 MaxLit = []{ int32 V = 64; FParse::Value(FCommandLine::Get(), TEXT("-MaxLights="), V); return V; }();
        TArray<TPair<float, UPointLightComponent*>> Cand;
        for (TPair<FIntVector, TArray<UPointLightComponent*>>& KV : MCLightMap)
        {
            const bool bWant = GFlagNoLightGate || FMath::Max(FMath::Abs(KV.Key.X - PMX), FMath::Abs(KV.Key.Z - PMZ)) <= LightMC;
            MaxPerMC = FMath::Max(MaxPerMC, KV.Value.Num());
            for (UPointLightComponent* L : KV.Value)
            {
                if (!L) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "L"); continue; }
                ++LTotal;
                if (bWant) Cand.Emplace((float)FVector::DistSquared(L->GetComponentLocation(), Loc), L);
                else if (L->IsVisible()) { L->SetVisibility(false); ++LToggled; }
            }
        }
        if (MaxLit > 0 && Cand.Num() > MaxLit)
        {
            Algo::Sort(Cand, [](const TPair<float, UPointLightComponent*>& A, const TPair<float, UPointLightComponent*>& B) { return A.Key < B.Key; });
        }
        for (int32 i = 0; i < Cand.Num(); ++i)
        {
            const bool bOn = (MaxLit <= 0 || i < MaxLit);
            UPointLightComponent* L = Cand[i].Value;
            if (L->IsVisible() != bOn) { L->SetVisibility(bOn); ++LToggled; }
            if (bOn) ++LOn;
        }
        static double LastLightDiag = 0.0;
        const double LNow = FPlatformTime::Seconds();
        if (LNow - LastLightDiag > 5.0)
        {
            LastLightDiag = LNow;
            int32 ALand = 0, AHidden = 0, LandComps = 0, LandRendered = 0;
            for (TActorIterator<ALandscapeProxy> It(GetWorld()); It; ++It)
            {
                ++ALand; if (It->IsHidden()) ++AHidden;
                TInlineComponentArray<UPrimitiveComponent*> Comps; It->GetComponents(Comps);
                for (UPrimitiveComponent* C : Comps) { ++LandComps; if (C->IsRenderStateCreated() && C->IsVisible() && !It->IsHidden()) ++LandRendered; }
            }
            SC_DIAG(LightDiag, Info, TEXT("發光格光源總數=%d 亮著=%d（距離≤%d MC）本輪切換=%d 單一MC最多=%d｜Landscape actor=%d 已隱藏=%d 元件=%d 實際會繪製=%d"),
                LTotal, LOn, LightMC, LToggled, MaxPerMC, ALand, AHidden, LandComps, LandRendered);
        }
        TRACE_CPUPROFILER_EVENT_MANUAL_END();   // VWS_LightGate
    }
    // 每 128 幀執行一次（每幀跑 EvictFarChunks O(N) 太浪費；128 幀≈2s@60fps）
    if ((GFrameCounter & 0x7F) == 0)
    { TRACE_CPUPROFILER_EVENT_SCOPE_STR("VWS_SaveAndEvict"); Streaming.SaveAndEvict(TileWorld, PCX, PCY, PCZ, /*KeepRadius=*/StreamRadiusH + 4); }

    const double PT1 = FPlatformTime::Seconds();
    TRACE_CPUPROFILER_EVENT_MANUAL_START("VWS_DecoDiff");
    // DECO-2：偵測新增/淘汰 chunk，廣播裝飾系統用的 delegate
    // Set diff O(N)，N = active chunk 數（StreamRadius=2 → 最多 5³=125 個），開銷可接受
    if (OnChunkApplied.IsBound() || OnChunkEvicted.IsBound())
    {
        TSet<FIntVector> CurrentKeys;
        const TMap<FIntVector, FChunk3D*>& Active = TileWorld.GetActiveChunks();
        CurrentKeys.Reserve(Active.Num());
        for (const auto& Pair : Active)
            CurrentKeys.Add(Pair.Key);

        for (const FIntVector& CC : CurrentKeys)
            if (!PrevActiveChunks.Contains(CC))
                OnChunkApplied.Broadcast(CC);

        for (const FIntVector& CC : PrevActiveChunks)
            if (!CurrentKeys.Contains(CC))
                OnChunkEvicted.Broadcast(CC);

        PrevActiveChunks = MoveTemp(CurrentKeys);
    }

    TRACE_CPUPROFILER_EVENT_MANUAL_END();   // VWS_DecoDiff
    TRACE_CPUPROFILER_EVENT_MANUAL_END();   // VW_Stream
    TRACE_CPUPROFILER_EVENT_SCOPE_STR("VW_RebuildAndLod");
    // ── M-6: rebuild dirty mega-chunks ─────────────────────────
    if (!RMCMesh) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::Tick", false, "RMCMesh", TEXT("")); return; }

    TickLod(FMath::FloorToInt(Loc.X / WorldScale::TileSizeCm), FMath::FloorToInt(Loc.Y / WorldScale::TileSizeCm), StreamRadiusH);

    PerfAcc[1] += FPlatformTime::Seconds() - PT1;   // DECO diff + SaveAndEvict 之後到這裡
    const double PT2 = FPlatformTime::Seconds();
    // 收回背景建好的網格（每幀最多套用 4 個，套用要建 RMC 緩衝與光源）
    const bool bFast = bHoldingPlayer;   // 載入畫面蓋著時，把每幀預算放寬，盡快建完周圍地形
    // 自適應：算繪執行緒吃緊（上一幀 >100ms）時每幀只套 1 個，>50ms 套 2 個，避免新網格一次灌爆算繪執行緒造成 400ms 卡頓
    // 實驗用命令列覆寫：-ApplyCap=N 固定每幀套用數；-MaxJobs=M 固定同時背景工作數（不給則維持原行為）
    static const int32 CmdApplyCap = []{ int32 V = 0; FParse::Value(FCommandLine::Get(), TEXT("-ApplyCap="), V); return V; }();
    static const int32 CmdMaxJobs  = []{ int32 V = 0; FParse::Value(FCommandLine::Get(), TEXT("-MaxJobs="), V); return V; }();
    const int32 ApplyCap = CmdApplyCap > 0 ? CmdApplyCap : (bFast ? 16 : (DeltaTime > 0.10f ? 1 : DeltaTime > 0.05f ? 2 : 4));
    // 2026-12-27：玩家附近（±1 大區塊）剛挖開／放置後的重建要優先：
    // 先前所有完成的網格不分遠近、依陣列順序每幀只套 1～4 個，幀率低時玩家挖開後要等好幾秒才補上側面，
    // 看起來「旁邊的面是透明的」（JobStat 派工→套用延遲最長 8.8 秒）。近處的不佔每幀名額，最多額外套 3 個。
    {
        const int32 NMX = MegaFloorDiv(PCX, WorldScale::MegaChunkMult), NMY = MegaFloorDiv(PCY, WorldScale::MegaChunkMult), NMZ = MegaFloorDiv(PCZ, WorldScale::MegaChunkMult);
        int32 NearApplied = 0;
        for (int32 i = 0; i < MeshJobs.Num() && NearApplied < 3; )
        {
            const FIntVector& MC = MeshJobs[i].MC;
            const bool bNear = FMath::Abs(MC.X - NMX) <= 1 && FMath::Abs(MC.Y - NMY) <= 1 && FMath::Abs(MC.Z - NMZ) <= 1;
            if (bNear && MeshJobs[i].Fut.IsReady())
            {
                FVoxelMeshJobResult Res = MeshJobs[i].Fut.Get();
                const FIntVector DoneMC = MeshJobs[i].MC;
                MeshJobs.RemoveAtSwap(i);
                MCInFlight.Remove(DoneMC);
                ApplyMegaChunkMesh(DoneMC, MoveTemp(Res));
                ++NearApplied; ++GApplyTotal;
            }
            else ++i;
        }
    }
    // 時間預算（2027-01-01，log：進世界初期單幀算繪執行緒 721 ms）：只看個數不看每個網格大小，幾個大網格同一幀套用就爆。
    // 非載入畫面時，本幀套用超過 4 ms 就停（至少套 1 個，不會餓死），剩下的下一幀接著套
    const double ApplyDeadline = FPlatformTime::Seconds() + (bFast ? 1.0 : 0.004);
    for (int32 i = 0, Applied = 0; i < MeshJobs.Num() && Applied < ApplyCap && (Applied == 0 || FPlatformTime::Seconds() < ApplyDeadline); )
    {
        if (MeshJobs[i].Fut.IsReady())
        {
            FVoxelMeshJobResult Res = MeshJobs[i].Fut.Get();
            const FIntVector DoneMC = MeshJobs[i].MC;
            MeshJobs.RemoveAtSwap(i);
            MCInFlight.Remove(DoneMC);
            ApplyMegaChunkMesh(DoneMC, MoveTemp(Res));
            ++Applied; ++GApplyTotal;
        }
        else ++i;
    }

    PerfAcc[2] += FPlatformTime::Seconds() - PT2;   // 套用背景結果（RMC 緩衝、光源）
    const double PT3 = FPlatformTime::Seconds();
    TSet<FIntVector> DirtyMegaChunks;
    // 掃描全部活動 chunk 找髒旗標，穩態每幀約 3.5ms（1.5 萬個 chunk），改成 3 幀掃一次（載入畫面時每幀掃）
    const bool bScanDirty = bFast || (GFrameCounter % 3) == 0;
    for (const auto& Pair : TileWorld.GetActiveChunks())
    {
        if (!bScanDirty) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "bScanDirty"); break; }
        if (Pair.Value && Pair.Value->bMeshNeedsRebuild)
        {
            const FIntVector& CC = Pair.Key;
            if (LodColumnIsL1(FIntPoint(MegaFloorDiv(MegaFloorDiv(CC.X, WorldScale::MegaChunkMult), 2), MegaFloorDiv(MegaFloorDiv(CC.Z, WorldScale::MegaChunkMult), 2))))
            {
                Pair.Value->bMeshNeedsRebuild = false;   // 中圈柱狀範圍由粗網格負責，不建近圈網格
                SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "LodColumnIsL1_FIntPoint_MegaFloorDiv_MegaFloorDiv_CC_X_W");
                continue;
            }
            DirtyMegaChunks.Add(FIntVector(
                MegaFloorDiv(CC.X, WorldScale::MegaChunkMult),
                MegaFloorDiv(CC.Y, WorldScale::MegaChunkMult),
                MegaFloorDiv(CC.Z, WorldScale::MegaChunkMult)));
        }
    }

    // 排序：最接近玩家的 MegaChunk 優先重建（地表 > 天空/地下）。
    // 原本 TSet 迭代順序不定，天空 chunk（純空氣）常比地表更早被重建，造成玩家看到黑畫面 7 秒。
    const int32 PlayerMCX = MegaFloorDiv(PCX, WorldScale::MegaChunkMult);
    const int32 PlayerMCY = MegaFloorDiv(PCY, WorldScale::MegaChunkMult);
    const int32 PlayerMCZ = MegaFloorDiv(PCZ, WorldScale::MegaChunkMult);
    LastPlayerMC = FIntVector(PlayerMCX, PlayerMCY, PlayerMCZ);
    TArray<FIntVector> SortedDirty = DirtyMegaChunks.Array();
    GDirtyCandidates = SortedDirty.Num();
    {
        // 視野拉大後髒塊可達數千，每幀全排序太貴；只把最近的 32 個挑出來排序即可（本幀最多也只建這麼多）
        auto Dist = [&](const FIntVector& A) {
            return FMath::Abs(A.X - PlayerMCX) + FMath::Abs(A.Y - PlayerMCY) + FMath::Abs(A.Z - PlayerMCZ);
        };
        constexpr int32 KeepNearest = 32;
        if (SortedDirty.Num() > KeepNearest)
        {
            std::nth_element(SortedDirty.GetData(), SortedDirty.GetData() + KeepNearest, SortedDirty.GetData() + SortedDirty.Num(),
                [&](const FIntVector& A, const FIntVector& B) { return Dist(A) < Dist(B); });
            SortedDirty.SetNum(KeepNearest, EAllowShrinking::No);
        }
        SortedDirty.Sort([&](const FIntVector& A, const FIntVector& B) { return Dist(A) < Dist(B); });
    }

    // Bug-4 修復：每個 MegaChunk 最短 0.5s 才能重建一次，防止 chunk 持續生成觸發連鎖重建。
    // 2026-12-25：改依時間預算（每幀約 6ms，至少建 1 個、最多 8 個）。原本「每幀 2 個」是給 64³ 大網格訂的，
    // 網格縮小後 14000 個要排 10 分鐘以上。
    const double NowSec = FPlatformTime::Seconds();
    const double FrameBudgetEnd = NowSec + (bFast ? 0.030 : 0.006);
    int32 RebuiltThisFrame = 0;
    for (const FIntVector& MC : SortedDirty)
    {
        if (MCInFlight.Contains(MC)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "MCInFlight_Contains_MC"); continue; }
        {
            // 同時最多 8 個背景工作（載入時 16）；玩家附近（±1 大區塊）的重建可多佔 3 個名額，不被遠處串流擠到後面
            const int32 JobCap = CmdMaxJobs > 0 ? CmdMaxJobs : (bFast ? 16 : 8);
            const bool bNearMC = FMath::Abs(MC.X - PlayerMCX) <= 1 && FMath::Abs(MC.Y - PlayerMCY) <= 1 && FMath::Abs(MC.Z - PlayerMCZ) <= 1;
            if (MeshJobs.Num() >= JobCap + (bNearMC ? 3 : 0)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "MeshJobs_Num_JobCap_bNearMC_3_0"); break; }
        }
        if (const double* Last = MCLastRebuildTime.Find(MC))
            if (NowSec - *Last < 0.5) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "NowSec_Last_0_5"); continue; }
        MCLastRebuildTime.FindOrAdd(MC) = NowSec;
        RebuildMegaChunk(MC);
        ++RebuiltThisFrame;
        if (RebuiltThisFrame >= (bFast ? 24 : 8) || FPlatformTime::Seconds() >= FrameBudgetEnd) { SC_EXIT(VoxelExit, "AVoxelWorldActor::Tick", "RebuiltThisFrame_bFast_24_8_FPlatformTime_Seconds_FrameB"); break; }
    }

    PerfAcc[3] += FPlatformTime::Seconds() - PT3;   // 掃髒塊 + 排序 + 派工（含主執行緒複製快照）
    const double PT4 = FPlatformTime::Seconds();
    UpdateNearCollision();
    PerfAcc[4] += FPlatformTime::Seconds() - PT4;
    ++PerfFrames;

    // W-E：草地回復
    TickGrassRegrowth(DeltaTime);
}

// ============================================================
// W-E：草地回復系統
// ============================================================

void AVoxelWorldActor::NotifyDirtExposed(FIntVector TilePos)
{
    // 呼叫時機：挖掉 Grass tile（露出 Dirt_Dry）或放置後又挖走
    // 加入回復佇列（如果同位置已有 entry 則重置計時）
    for (FRegrowthEntry& E : GrassRegrowthQueue)
    {
        if (E.Pos == TilePos) { SC_EXIT(VoxelExit, "AVoxelWorldActor::NotifyDirtExposed", "E_Pos_TilePos"); E.TimeLeft = 180.f; return; }
    }
    GrassRegrowthQueue.Add({ TilePos, 180.f });
}

void AVoxelWorldActor::TickGrassRegrowth(float DeltaTime)
{
    for (int32 i = GrassRegrowthQueue.Num() - 1; i >= 0; --i)
    {
        FRegrowthEntry& E = GrassRegrowthQueue[i];
        E.TimeLeft -= DeltaTime;
        if (E.TimeLeft > 0.f) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickGrassRegrowth", "E_TimeLeft_0_f"); continue; }

        const FIntVector& P = E.Pos;
        // 條件：目前是 Dirt_Dry，且正上方（Y-1，UE5 Y增大=向下）是 Air
        if (TileWorld.GetTile(P.X, P.Y, P.Z) == EMaterialType::Dirt_Dry &&
            TileWorld.GetTile(P.X, P.Y - 1, P.Z) == EMaterialType::Air)
        {
            TileWorld.SetTile(P.X, P.Y, P.Z, EMaterialType::Grass);
        }

        GrassRegrowthQueue.RemoveAtSwap(i);
    }
}

// ============================================================
// TriggerVoxelDestruction（V-4）
// ============================================================

void AVoxelWorldActor::TriggerVoxelDestruction(FIntVector BoundsMin, FIntVector BoundsMax,
                                                EDestroyReason Reason, float Intensity, FVector SlashDir)
{
    TMap<EMaterialType, int32> DestroyedByMat;
    for (int X = BoundsMin.X; X <= BoundsMax.X; ++X)
    for (int Y = BoundsMin.Y; Y <= BoundsMax.Y; ++Y)
    for (int Z = BoundsMin.Z; Z <= BoundsMax.Z; ++Z)
    {
        EMaterialType Mat = TileWorld.GetTile(X, Y, Z);
        if (Mat == EMaterialType::Air) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TriggerVoxelDestruction", "Mat_EMaterialType_Air"); continue; }
        TileWorld.SetTile(X, Y, Z, EMaterialType::Air);
        DestroyedByMat.FindOrAdd(Mat)++;
    }

    const FIntVector Center = (BoundsMin + BoundsMax) / 2;
    OnVoxelDestructionComplete.Broadcast(Center, DestroyedByMat, Reason, Intensity, SlashDir);
}

void AVoxelWorldActor::TriggerVoxelDestructionTiles(const TArray<FIntVector>& Tiles,
                                                     EDestroyReason Reason, float Intensity, FVector SlashDir)
{
    if (Tiles.Num() == 0) return;
    TMap<EMaterialType, int32> DestroyedByMat;
    FIntVector Lo(INT32_MAX, INT32_MAX, INT32_MAX), Hi(INT32_MIN, INT32_MIN, INT32_MIN);
    for (const FIntVector& T : Tiles)
    {
        Lo = FIntVector(FMath::Min(Lo.X, T.X), FMath::Min(Lo.Y, T.Y), FMath::Min(Lo.Z, T.Z));
        Hi = FIntVector(FMath::Max(Hi.X, T.X), FMath::Max(Hi.Y, T.Y), FMath::Max(Hi.Z, T.Z));
        const EMaterialType Mat = TileWorld.GetTile(T.X, T.Y, T.Z);
        if (Mat == EMaterialType::Air) continue;
        TileWorld.SetTile(T.X, T.Y, T.Z, EMaterialType::Air);
        DestroyedByMat.FindOrAdd(Mat)++;
    }
    OnVoxelDestructionComplete.Broadcast((Lo + Hi) / 2, DestroyedByMat, Reason, Intensity, SlashDir);
}

void AVoxelWorldActor::BroadcastEstimatedDestruction(FIntVector Center, const TMap<EMaterialType, int32>& CountsByMat,
                                                      EDestroyReason Reason, float Intensity, FVector SlashDir)
{
    if (CountsByMat.Num() == 0) return;
    OnVoxelDestructionComplete.Broadcast(Center, CountsByMat, Reason, Intensity, SlashDir);
}

// ============================================================
// 載入畫面（凍結玩家期間蓋一層全螢幕，避免看著半成品地形空等）
// ============================================================

static TSharedPtr<SWidget> GLoadingTextLayer;   // 進度文字另放一層（z 22000，高於大轉場 21000，否則轉場遮住文字；黑底仍在 10000 層）

void AVoxelWorldActor::ShowLoadingOverlay()
{
    if (LoadingOverlay.IsValid() || !GEngine || !GEngine->GameViewport) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::ShowLoadingOverlay", false, "LoadingOverlay_IsValid_GEngine_GEngine_GameViewport", TEXT("")); return; }
    SAssignNew(LoadingTextBlock, STextBlock)
        .Text(FText::FromString(TEXT("載入地形中…")))
        .ColorAndOpacity(FLinearColor::White)
        .Justification(ETextJustify::Center)
        .Font(FCoreStyle::GetDefaultFontStyle("Regular", 28));
    LoadingOverlay = SNew(SBorder)
        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 1.f))
        .Visibility(EVisibility::HitTestInvisible);   // 不攔截輸入，卡住也不會鎖死視窗
    GEngine->GameViewport->AddViewportWidgetContent(LoadingOverlay.ToSharedRef(), 10000);
    GLoadingTextLayer = SNew(SBorder)
        .BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Bottom)
        .Padding(FMargin(0.f, 0.f, 0.f, 80.f))
        .Visibility(EVisibility::HitTestInvisible)
        [
            LoadingTextBlock.ToSharedRef()
        ];
    GEngine->GameViewport->AddViewportWidgetContent(GLoadingTextLayer.ToSharedRef(), 22000);
}

void AVoxelWorldActor::HideLoadingOverlay()
{
    if (LoadingOverlay.IsValid() && GEngine && GEngine->GameViewport)
        GEngine->GameViewport->RemoveViewportWidgetContent(LoadingOverlay.ToSharedRef());
    LoadingOverlay.Reset();
    if (GLoadingTextLayer.IsValid() && GEngine && GEngine->GameViewport)
        GEngine->GameViewport->RemoveViewportWidgetContent(GLoadingTextLayer.ToSharedRef());
    GLoadingTextLayer.Reset();
    LoadingTextBlock.Reset();
}

// ============================================================
// 遠處網格移除
// ============================================================

// ============================================================
// 遠景分級（Distant Horizons 類，docs/plan-lod-terrain.md）
//   L0 近圈：完整解析度，每個 Mega-Chunk 一個網格（既有流程）
//   L1 中圈：2×2 個 Mega-Chunk 柱併成一個「超級網格」，每 2×2×2 tile 併成一格，只取到地表以下留白，沒有洞穴
//   L2 遠圈：不讀 tile 資料，用噪聲算地表高度的階梯方塊（FFarTerrainMesher），每 192 tile 一塊
// ============================================================
namespace
{
    // 四個分級常數改成「以格為單位的設計值」再換成 tile（docs/審查-距離單位.md §20.1），隨 Grain 縮放。
    // Grain 6 算出來與舊的寫死值完全相同（2／192／8／4），所以現有視覺與效能不變；Grain 改變時才會跟著變。
    // 設計值：中圈每 1/3 格併一格；遠圈每 4/3 格一格、每塊約 32 格見方、整體下沉 2/3 格。
    constexpr int32 LodDivisorNear(int32 Size, int32 Target)   // ≤ Target 的最大因數（中圈步長必須整除 chunk 邊長）
    {
        for (int32 D = Target; D > 1; --D) if (Size % D == 0) return D;
        return 1;
    }
    constexpr int32 LodMax1(int32 V) { return V > 1 ? V : 1; }
    constexpr int32 LodStepL1   = LodDivisorNear(WorldScale::ChunkSize, LodMax1((WorldScale::GrainCurrent + 1) / 3));   // 中圈：每幾個 tile 併成一格（Grain 6＝2）
    constexpr int32 LodFarStep  = LodMax1((WorldScale::GrainCurrent * 4 + 1) / 3);                                       // 遠圈：每幾個 tile 一格（Grain 6＝8）
    constexpr int32 LodFarPatch = LodFarStep * LodMax1((32 * WorldScale::GrainCurrent + LodFarStep / 2) / LodFarStep);   // 遠圈：每塊邊長（tile），必須是 LodFarStep 的整數倍（Grain 6＝192）
    constexpr int32 LodFarDrop  = LodMax1((WorldScale::GrainCurrent * 2 + 1) / 3);                                       // 遠圈整體往下沉的 tile 數（避免與中圈共面閃爍；Grain 6＝4）
    static_assert(WorldScale::ChunkSize % LodStepL1 == 0, "中圈步長必須整除 chunk 邊長");
    static_assert(LodFarPatch % LodFarStep == 0, "遠圈每塊邊長必須是步長的整數倍");
    constexpr float LodEnterUnits = 52.f;     // 柱距玩家超過幾格改用中圈（進入）
    constexpr float LodLeaveUnits = 44.f;     // 小於幾格改回近圈（離開，與進入差 8 格形成遲滯）
    constexpr float LodFarOuterMaxUnits = 192.f; // 遠圈最遠距離上限（格）；實際值由 CVar sc.FarViewUnits 決定（畫面設定的預設檔會改它）
    static TAutoConsoleVariable<float> CVarFarViewUnits(TEXT("sc.FarViewUnits"), LodFarOuterMaxUnits,
        TEXT("遠景分級的最遠距離（格），100～192。畫面設定的低／中／高預設檔會寫入。"), ECVF_Default);

    struct FLodMeshResult
    {
        RealtimeMesh::FRealtimeMeshStreamSet Set;
        int32 Tris = 0, Verts = 0, Sections = 0;
        double BuildMs = 0.0;
    };
    struct FLodJob { FIntPoint Key; TFuture<FLodMeshResult> Fut; };
    struct FLodStat { int32 Tris = 0, Verts = 0, Sections = 0; };
    struct FLodState
    {
        TWeakObjectPtr<AVoxelWorldActor> Owner;
        TWeakObjectPtr<URealtimeMeshComponent> L1Comp, FarComp;
        TWeakObjectPtr<URealtimeMeshSimple> L1Mesh, FarMesh;
        TSet<FIntPoint> ZoneL1;                  // 目前走中圈的柱（2×2 Mega-Chunk）
        TSet<FIntPoint> L1Built, L1Dirty, L1Inflight, L1Returning;
        TMap<FIntPoint, double> L1Last;
        TMap<FIntPoint, FLodStat> L1Stat;
        TArray<FLodJob> L1Jobs;
        TSet<FIntPoint> FarBuilt, FarInflight;
        TSet<FIntPoint> FarRedo;                 // 已建好但結構精確快取剛完成，要重建的遠景補丁
        // 結構精確快取（B）：同時最多 1 個背景工作（算力預算＝1 條執行緒），完成後重建覆蓋到的補丁
        TSharedPtr<FFarStructCache> StructCache = MakeShared<FFarStructCache>();
        TSet<FName> StructTried;
        TFuture<TSharedPtr<FFarStructShape>> StructFut;
        bool bStructBusy = false;
        FStructurePlacement StructP;
        double StructStart = 0.0, StructChunkMs = 0.0, LastFarDiag = 0.0;
        int32 StructChunks = 0, StructDone = 0;
        TMap<FIntPoint, FLodStat> FarStat;
        TArray<FIntPoint> FarWanted;
        TArray<FLodJob> FarJobs;
        double L1BuildMsMax = 0.0, FarBuildMsMax = 0.0, L1CaptureMsMax = 0.0;
        int32 ToL1 = 0, ToL0 = 0, L1Applied = 0, FarApplied = 0;
        double LastLog = 0.0, LastSeamLog = 0.0;
        bool bEnabled = GFlagLodOn;   // 預設開（-NoLod 關）；F12 可切換
    };
    TUniquePtr<FLodState> GLod;

    FORCEINLINE int32 LodFloorDiv(int32 A, int32 B) { return A / B - ((A % B != 0) && ((A ^ B) < 0) ? 1 : 0); }
}

bool AVoxelWorldActor::LodColumnIsL1(const FIntPoint& SC)
{
    // 柱走中圈時，柱內 chunk 的變動（載入完成、編輯）改成通知中圈網格重建
    if (GLod.IsValid() && GLod->Owner.Get() == this && GLod->ZoneL1.Contains(SC)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::LodColumnIsL1", "GLod_IsValid_GLod_Owner_Get_this_GLod_ZoneL1_Contains_SC"); GLod->L1Dirty.Add(SC); return true; }
    return false;
}

void AVoxelWorldActor::TickLod(int32 PTX, int32 PTZ, int32 StreamRadiusH)
{
    const float LodFarOuterUnits = FMath::Clamp(CVarFarViewUnits.GetValueOnGameThread(), 100.f, LodFarOuterMaxUnits);
    TRACE_CPUPROFILER_EVENT_SCOPE_STR("VW_TickLod");
    using namespace RealtimeMesh;
    if (!RMCMesh) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::TickLod", false, "RMCMesh", TEXT("")); return; }
    if (!GLod.IsValid() || GLod->Owner.Get() != this) { GLod = MakeUnique<FLodState>(); GLod->Owner = this; }
    FLodState& L = *GLod;
    const int32 G = WorldScale::GrainCurrent;
    constexpr int32 CS = WorldScale::ChunkSize;
    constexpr int32 Side = WorldScale::ChunkSize * WorldScale::MegaChunkMult;   // 一個 Mega-Chunk 的邊長（tile）
    constexpr int32 SCSide = Side * 2;                                          // 超級柱邊長（tile）
    const double Now = FPlatformTime::Seconds();

    // F12：分級開關（F1～F10 都有人用，F11 是引擎的全螢幕切換）（對照用）。關閉＝所有柱回到近圈、遠圈全部移除
    if (APlayerController* KPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
        if (KPC->WasInputKeyJustPressed(EKeys::F12))
        {
            L.bEnabled = !L.bEnabled;
            SC_DIAG(LodSwitch, Info, TEXT("F12 遠景分級=%s"), L.bEnabled ? TEXT("開") : TEXT("關"));
        }

    // ── 建立中圈／遠圈的 RMC 元件（不改 UCLASS 標頭，執行時建立） ──────────────────
    auto MakeComp = [&](const TCHAR* Name, TWeakObjectPtr<URealtimeMeshComponent>& OutComp, TWeakObjectPtr<URealtimeMeshSimple>& OutMesh)
    {
        URealtimeMeshComponent* C = NewObject<URealtimeMeshComponent>(this, Name);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetGenerateOverlapEvents(false);
        C->SetCastShadow(false);            // 遠處不投影：省掉每層陰影的重畫
        C->RegisterComponent();
        C->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
        URealtimeMeshSimple* M = C->InitializeRealtimeMesh<URealtimeMeshSimple>();
        const int32 MatCount = static_cast<int32>(EMaterialType::Count);
        for (int32 i = 0; i < MatCount; ++i)
        {
            UMaterialInterface* Mat = TileMaterialRegistry ? TileMaterialRegistry->GetSurface(static_cast<EMaterialType>(i)) : nullptr;
            if (!Mat) Mat = VoxelMaterial;
            M->SetupMaterialSlot(i, *FString::Printf(TEXT("TileMat_%d"), i), Mat);
        }
        OutComp = C; OutMesh = M;
    };
    if (!L.L1Comp.IsValid())  MakeComp(TEXT("RMCLodMid"), L.L1Comp, L.L1Mesh);
    if (!L.FarComp.IsValid()) MakeComp(TEXT("RMCLodFar"), L.FarComp, L.FarMesh);
    URealtimeMeshSimple* L1M = L.L1Mesh.Get();
    URealtimeMeshSimple* FarM = L.FarMesh.Get();
    if (!L1M || !FarM) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::TickLod", false, "L1M_FarM", TEXT("")); return; }

    auto SCKey = [](const TCHAR* Prefix, const FIntPoint& P) { return FRealtimeMeshBufferSetKey::Create(0, FName(*FString::Printf(TEXT("%s_%d_%d"), Prefix, P.X, P.Y))); };
    auto SetStat = [](const FRealtimeMeshStreamSet& Set, FLodStat& St)
    {
        if (const FRealtimeMeshStream* T = Set.Find(FRealtimeMeshStreams::Triangles)) St.Tris = T->Num();
        if (const FRealtimeMeshStream* V = Set.Find(FRealtimeMeshStreams::Position))  St.Verts = V->Num();
        if (const TOptional<TMap<int32, FRealtimeMeshStreamRange>> Rg = RealtimeMeshAlgo::GetStreamRangesFromPolyGroups(Set)) St.Sections = Rg.GetValue().Num();
    };

    // 每個 polygroup 要指到對應的材質槽（同近圈的做法）；不設的話全部用槽 0
    auto GetPGs = [](const FRealtimeMeshStreamSet& Set) -> TArray<int32>
    {
        TArray<int32> Out;
        if (const TOptional<TMap<int32, FRealtimeMeshStreamRange>> Rg = RealtimeMeshAlgo::GetStreamRangesFromPolyGroups(Set))
            Rg.GetValue().GetKeys(Out);
        return Out;
    };
    auto CfgSections = [](URealtimeMeshSimple* Mesh, const FRealtimeMeshBufferSetKey& Key, const TArray<int32>& PGs)
    {
        for (const int32 PG : PGs)
            Mesh->UpdateSectionConfig(FRealtimeMeshSectionKey::CreateForPolyGroup(Key, PG), FRealtimeMeshSectionConfig(PG), false);
    };

    // ── 套用背景算好的中圈網格 ───────────────────────────────────────────────────
    for (int32 i = 0, Applied = 0; i < L.L1Jobs.Num() && Applied < (bHoldingPlayer ? 6 : (GLastDelta > 0.10f ? 1 : 2)); )
    {
        if (!L.L1Jobs[i].Fut.IsReady()) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "L_L1Jobs_i_Fut_IsReady"); ++i; continue; }
        FLodMeshResult R = L.L1Jobs[i].Fut.Get();
        const FIntPoint SC = L.L1Jobs[i].Key;
        L.L1Jobs.RemoveAtSwap(i);
        L.L1Inflight.Remove(SC);
        ++Applied; ++L.L1Applied;
        L.L1BuildMsMax = FMath::Max(L.L1BuildMsMax, R.BuildMs);
        FLodStat St; SetStat(R.Set, St);
        if (St.Tris == 0)
        {
            if (L.L1Built.Contains(SC)) { L1M->RemoveBufferSet(SCKey(TEXT("SC"), SC), FRealtimeMeshManagedCompletionCallback()); L.L1Built.Remove(SC); }
            L.L1Stat.Remove(SC);
        }
        else
        {
            const TArray<int32> PGs = GetPGs(R.Set);
            if (L.L1Built.Contains(SC)) L1M->UpdateBufferSet(SCKey(TEXT("SC"), SC), MoveTemp(R.Set));
            else { L1M->CreateBufferSet(SCKey(TEXT("SC"), SC), MoveTemp(R.Set)); L.L1Built.Add(SC); }
            CfgSections(L1M, SCKey(TEXT("SC"), SC), PGs);
            L.L1Stat.Add(SC, St);
        }
        // 這根柱已走中圈：把它底下的近圈網格全部移除（中圈網格已經蓋住同一塊地）
        if (L.ZoneL1.Contains(SC))
        {
            TArray<FIntVector> Mine;
            for (const FIntVector& MC : CreatedMegaChunks)
                if (LodFloorDiv(MC.X, 2) == SC.X && LodFloorDiv(MC.Z, 2) == SC.Y && !MCInFlight.Contains(MC)) Mine.Add(MC);
            for (const FIntVector& MC : Mine) RemoveMegaChunkMesh(MC);
        }
    }

    // ── 派發中圈建構（主執行緒複製資料約數毫秒；背景合併成粗網格） ───────────────
    {
        int32 Dispatched = 0;
        const int32 Budget = bHoldingPlayer ? 3 : 1;
        while (Dispatched < Budget)
        {
            FIntPoint Best(INT32_MAX, INT32_MAX); int32 BestD = INT32_MAX;
            for (const FIntPoint& SC : L.L1Dirty)
            {
                if (L.L1Inflight.Contains(SC) || !L.ZoneL1.Contains(SC)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "L_L1Inflight_Contains_SC_L_ZoneL1_Contains_SC"); continue; }
                if (const double* Last = L.L1Last.Find(SC)) if (Now - *Last < 0.5) continue;
                const int32 D = FMath::Max(FMath::Abs(SC.X * SCSide + SCSide / 2 - PTX), FMath::Abs(SC.Y * SCSide + SCSide / 2 - PTZ));
                if (D < BestD) { BestD = D; Best = SC; }
            }
            if (BestD == INT32_MAX) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "BestD_INT32_MAX"); break; }
            L.L1Dirty.Remove(Best);
            L.L1Last.Add(Best, Now);
            // 深度：該柱範圍內最深的地表＋留白；地下洞穴整個不納入中圈網格（從遠處看不到）
            int32 Deepest = 0;
            for (int32 a = 0; a < 5; ++a) for (int32 b = 0; b < 5; ++b)
                Deepest = FMath::Max(Deepest, GetMapGenerator().GetHeightAt(Best.X * SCSide + a * (SCSide - 1) / 4, Best.Y * SCSide + b * (SCSide - 1) / 4));
            const int32 MarginTiles = FMath::RoundToInt(WorldScale::Units(4.f));
            int32 DimY = FMath::Min(TileWorld.Height, ((Deepest + MarginTiles + LodStepL1 - 1) / LodStepL1) * LodStepL1);
            DimY = FMath::Max(DimY, LodStepL1);
            const double C0 = FPlatformTime::Seconds();
            FGreedyMeshInput In = FGreedyMesher::CaptureRegion(TileWorld, FIntVector(Best.X * SCSide, 0, Best.Y * SCSide), FIntVector(SCSide, DimY, SCSide), LodStepL1,
                FIntVector(Best.X * 2, 0, Best.Y * 2));
            L.L1CaptureMsMax = FMath::Max(L.L1CaptureMsMax, (FPlatformTime::Seconds() - C0) * 1000.0);
            L.L1Inflight.Add(Best);
            FLodJob Job; Job.Key = Best;
            Job.Fut = Async(EAsyncExecution::ThreadPool, [In = MoveTemp(In)]() -> FLodMeshResult
            {
                const double T0 = FPlatformTime::Seconds();
                FLodMeshResult R;
                FGreedyMeshStats St;
                R.Set = FGreedyMesher::BuildFromInput(In, EGreedyMeshFilter::SolidOnly, &St);
                R.BuildMs = (FPlatformTime::Seconds() - T0) * 1000.0;
                return R;
            });
            L.L1Jobs.Add(MoveTemp(Job));
            ++Dispatched;
        }
    }

    // ── 套用遠圈 ─────────────────────────────────────────────────────────────────
    for (int32 i = 0, Applied = 0; i < L.FarJobs.Num() && Applied < (bHoldingPlayer ? 6 : (GLastDelta > 0.10f ? 1 : 2)); )
    {
        if (!L.FarJobs[i].Fut.IsReady()) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "L_FarJobs_i_Fut_IsReady"); ++i; continue; }
        FLodMeshResult R = L.FarJobs[i].Fut.Get();
        const FIntPoint P = L.FarJobs[i].Key;
        L.FarJobs.RemoveAtSwap(i);
        L.FarInflight.Remove(P);
        ++Applied; ++L.FarApplied;
        L.FarBuildMsMax = FMath::Max(L.FarBuildMsMax, R.BuildMs);
        FLodStat St; SetStat(R.Set, St);
        if (St.Tris > 0 && L.bEnabled)
        {
            const TArray<int32> PGs = GetPGs(R.Set);
            if (L.FarBuilt.Contains(P)) FarM->UpdateBufferSet(SCKey(TEXT("FAR"), P), MoveTemp(R.Set));
            else { FarM->CreateBufferSet(SCKey(TEXT("FAR"), P), MoveTemp(R.Set)); L.FarBuilt.Add(P); }
            CfgSections(FarM, SCKey(TEXT("FAR"), P), PGs);
            L.FarStat.Add(P, St);
        }
    }
    // ── 結構精確快取（B）完成：存進快取並讓覆蓋到的遠景補丁重建 ──────────────────────
    if (L.bStructBusy && L.StructFut.IsReady())
    {
        TSharedPtr<FFarStructShape> Shape = L.StructFut.Get();
        L.bStructBusy = false;
        if (Shape.IsValid())
        {
            const int32 Reach = L.StructP.Radius + (int32)(16 * StructureScale::Linear) + 8;
            int32 Marked = 0;
            for (int32 px = LodFloorDiv(L.StructP.Center.X - Reach, LodFarPatch); px <= LodFloorDiv(L.StructP.Center.X + Reach, LodFarPatch); ++px)
            for (int32 pz = LodFloorDiv(L.StructP.Center.Z - Reach, LodFarPatch); pz <= LodFloorDiv(L.StructP.Center.Z + Reach, LodFarPatch); ++pz)
                if (L.FarBuilt.Contains(FIntPoint(px, pz))) { L.FarRedo.Add(FIntPoint(px, pz)); ++Marked; }
            const int32 NCells = Shape->Cells.Num();
            L.StructCache->Add(L.StructP.StructureId, Shape);
            ++L.StructDone;
            SC_DIAG(FarDiag, Info, TEXT("精確快取完成 結構=%s 覆蓋格=%d chunk=%d(-1＝讀磁碟) chunk合計=%.0fms 實際耗時=%.1fs 重建補丁=%d 已快取結構=%d"),
                *L.StructP.StructureId.ToString(), NCells, L.StructChunks, L.StructChunkMs, Now - L.StructStart, Marked, L.StructCache->Num());
        }
    }

    // 派發遠圈建構（由近到遠）
    {
        int32 Dispatched = 0;
        const int32 Budget = bHoldingPlayer ? 4 : 2;
        const int32 Seed = WorldSeed, WH = TileWorld.Height;
        const FStructurePlanner* Planner = GetMapGenerator().GetStructurePlanner();
        const TSharedPtr<FFarStructCache> SCache = L.StructCache;
        while (Dispatched < Budget && L.FarWanted.Num() > 0)
        {
            const FIntPoint P = L.FarWanted[0];
            L.FarWanted.RemoveAt(0, 1, EAllowShrinking::No);
            if ((L.FarBuilt.Contains(P) && !L.FarRedo.Contains(P)) || L.FarInflight.Contains(P)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "L_FarBuilt_Contains_P_L_FarRedo_Contains_P_L_FarInflight"); continue; }
            L.FarRedo.Remove(P);
            L.FarInflight.Add(P);
            FLodJob Job; Job.Key = P;
            Job.Fut = Async(EAsyncExecution::ThreadPool, [Seed, WH, P, Planner, SCache]() -> FLodMeshResult
            {
                const double T0 = FPlatformTime::Seconds();
                FLodMeshResult R;
                R.Set = FFarTerrainMesher::BuildPatch(Seed, WH, P.X, P.Y, LodFarPatch, LodFarStep, LodFarDrop, nullptr, Planner, SCache.Get());
                R.BuildMs = (FPlatformTime::Seconds() - T0) * 1000.0;
                return R;
            });
            L.FarJobs.Add(MoveTemp(Job));
            ++Dispatched;
        }
    }

    // ── 每 30 幀：柱的分區判定、遠圈需求清單、淘汰、統計 ───────────────────────────
    if ((GFrameCounter % 30) != 0) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::TickLod", false, "GFrameCounter_30_0", TEXT("")); return; }

    {
        TSet<FIntPoint> Cands;
        for (const FIntVector& MC : CreatedMegaChunks) Cands.Add(FIntPoint(LodFloorDiv(MC.X, 2), LodFloorDiv(MC.Z, 2)));
        for (const FIntPoint& SC : L.ZoneL1) Cands.Add(SC);
        for (const FIntPoint& SC : L.L1Built) Cands.Add(SC);
        const int32 EvictTiles = (StreamRadiusH + 6) * CS;
        int32 SwitchedL1 = 0, SwitchedL0 = 0, EvictedL1 = 0;
        for (const FIntPoint& SC : Cands)
        {
            const int32 DTiles = FMath::Max(FMath::Abs(SC.X * SCSide + SCSide / 2 - PTX), FMath::Abs(SC.Y * SCSide + SCSide / 2 - PTZ));
            const float DUnits = (float)DTiles / (float)G;
            const bool bIsL1 = L.ZoneL1.Contains(SC);
            // 超出資料保留範圍：移除中圈網格，狀態清掉（之後玩家回來時 chunk 重新載入會先建近圈網格，再被判定為中圈）
            if (DTiles > EvictTiles + SCSide)
            {
                if (L.L1Built.Contains(SC)) { L1M->RemoveBufferSet(SCKey(TEXT("SC"), SC), FRealtimeMeshManagedCompletionCallback()); L.L1Built.Remove(SC); }
                L.L1Stat.Remove(SC); L.L1Dirty.Remove(SC); L.L1Returning.Remove(SC); L.ZoneL1.Remove(SC);
                ++EvictedL1;
                SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "DTiles_EvictTiles_SCSide");
                continue;
            }
            if (!L.bEnabled)
            {
                if (bIsL1) { L.ZoneL1.Remove(SC); L.L1Returning.Add(SC); ++SwitchedL0; }
            }
            else if (!bIsL1 && DUnits > LodEnterUnits)
            {
                L.ZoneL1.Add(SC); L.L1Dirty.Add(SC); L.L1Returning.Remove(SC); ++SwitchedL1;
            }
            else if (bIsL1 && DUnits < LodLeaveUnits)
            {
                L.ZoneL1.Remove(SC); L.L1Returning.Add(SC); ++SwitchedL0;
            }
            else continue;
            if (!L.ZoneL1.Contains(SC) && L.L1Returning.Contains(SC))
            {
                // 回到近圈：把這根柱所有已載入的 chunk 標髒，讓近圈網格重建
                const int32 Mult = WorldScale::MegaChunkMult;
                for (int32 cx = SC.X * 2 * Mult; cx < (SC.X * 2 + 2) * Mult; ++cx)
                for (int32 cz = SC.Y * 2 * Mult; cz < (SC.Y * 2 + 2) * Mult; ++cz)
                for (int32 cy = 0; cy * CS < TileWorld.Height; ++cy)
                    if (FChunk3D* Ch = TileWorld.GetChunkAt(FIntVector(cx, cy, cz))) Ch->FlagMeshRebuild();
            }
        }
        // 接縫（階段 2）：中圈柱已建好時，底下殘留的近圈網格（背景工作晚到的）一併移除，避免兩層疊畫
        int32 Stale = 0;
        {
            TArray<FIntVector> Kill;
            for (const FIntVector& MC : CreatedMegaChunks)
            {
                const FIntPoint SC(LodFloorDiv(MC.X, 2), LodFloorDiv(MC.Z, 2));
                if (L.ZoneL1.Contains(SC) && L.L1Built.Contains(SC) && !MCInFlight.Contains(MC)) Kill.Add(MC);
            }
            for (const FIntVector& MC : Kill) RemoveMegaChunkMesh(MC);
            Stale = Kill.Num();
        }
        // 接縫統計：中圈柱各邊鄰接近圈或外側；高度差由中圈外牆（一路往下到地表以下）與遠圈下沉蓋住
        if (Now - L.LastSeamLog > 5.0)
        {
            L.LastSeamLog = Now;
            int32 EdgeL0 = 0, EdgeFar = 0;
            for (const FIntPoint& SC : L.ZoneL1)
            {
                const FIntPoint Nb[4] = { FIntPoint(SC.X+1,SC.Y), FIntPoint(SC.X-1,SC.Y), FIntPoint(SC.X,SC.Y+1), FIntPoint(SC.X,SC.Y-1) };
                for (const FIntPoint& N : Nb)
                {
                    if (L.ZoneL1.Contains(N)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "L_ZoneL1_Contains_N"); continue; }
                    bool bHasL0 = false;
                    for (int32 a = 0; a < 2 && !bHasL0; ++a) for (int32 b = 0; b < 2 && !bHasL0; ++b)
                        for (int32 y = 0; y < 8 && !bHasL0; ++y)
                            bHasL0 = CreatedMegaChunks.Contains(FIntVector(N.X * 2 + a, y, N.Y * 2 + b));
                    if (bHasL0) ++EdgeL0; else ++EdgeFar;
                }
            }
            SC_DIAG(LodSeam, Info, TEXT("中圈柱邊界：鄰近圈=%d 邊、鄰遠圈或外側=%d 邊；本輪清掉殘留近圈網格 %d 個；遠圈下沉=%d tile"), EdgeL0, EdgeFar, Stale, LodFarDrop);
        }
        L.ToL1 += SwitchedL1; L.ToL0 += SwitchedL0;
        if (SwitchedL1 || SwitchedL0 || EvictedL1)
            SC_DIAG(LodSwitch, Info, TEXT("本輪：近圈→中圈 %d 根柱、中圈→近圈 %d 根柱、淘汰中圈 %d 根（進入>%.0f格 離開<%.0f格；玩家tile=(%d,%d)）"),
                SwitchedL1, SwitchedL0, EvictedL1, LodEnterUnits, LodLeaveUnits, PTX, PTZ);

        // 已回到近圈的柱：等近圈網格重建完（沒有髒 chunk、沒有進行中的工作）才移除中圈網格，避免中間露出空洞
        for (const FIntPoint& SC : TArray<FIntPoint>(L.L1Returning.Array()))
        {
            bool bBusy = false;
            for (const FIntVector& MC : MCInFlight) if (LodFloorDiv(MC.X, 2) == SC.X && LodFloorDiv(MC.Z, 2) == SC.Y) { bBusy = true; break; }
            if (!bBusy)
            {
                const int32 Mult = WorldScale::MegaChunkMult;
                for (int32 cx = SC.X * 2 * Mult; cx < (SC.X * 2 + 2) * Mult && !bBusy; ++cx)
                for (int32 cz = SC.Y * 2 * Mult; cz < (SC.Y * 2 + 2) * Mult && !bBusy; ++cz)
                for (int32 cy = 0; cy * CS < TileWorld.Height && !bBusy; ++cy)
                    if (FChunk3D* Ch = TileWorld.GetChunkAt(FIntVector(cx, cy, cz))) if (Ch->bMeshNeedsRebuild) bBusy = true;
            }
            if (bBusy) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "bBusy"); continue; }
            if (L.L1Built.Contains(SC)) { L1M->RemoveBufferSet(SCKey(TEXT("SC"), SC), FRealtimeMeshManagedCompletionCallback()); L.L1Built.Remove(SC); }
            L.L1Stat.Remove(SC); L.L1Dirty.Remove(SC); L.L1Returning.Remove(SC);
        }
    }

    // ── 結構精確快取（B）：挑最近、還沒算過的結構，同時最多 1 個背景工作；＋玩家端 [FarDiag] 診斷（3 秒節流）──
    if (const FStructurePlanner* SPlanner = GetMapGenerator().GetStructurePlanner())
    {
        const int32 RoutT = (int32)(LodFarOuterUnits * G);
        const bool bDiag = (Now - L.LastFarDiag) > 3.0;
        if ((!L.bStructBusy && L.bEnabled) || bDiag)
        {
            TArray<FStructurePlacement> Ps = SPlanner->PlacementsNear(PTX, PTZ, RoutT);
            auto HDist = [&](const FStructurePlacement& P) { const double DX = (double)P.Center.X - PTX, DZ = (double)P.Center.Z - PTZ; return FMath::Sqrt(DX * DX + DZ * DZ); };
            Ps.Sort([&](const FStructurePlacement& A, const FStructurePlacement& B) { return HDist(A) - A.Radius < HDist(B) - B.Radius; });
            if (!L.bStructBusy && L.bEnabled)
                for (const FStructurePlacement& P : Ps)
                {
                    const int32 DI = SPlanner->FindDefIndex(P.DefId);
                    if (DI < 0) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "DI_0"); continue; }
                    const FStructureDef& Def = SPlanner->GetDefs()[DI];
                    if (!Def.bDrawInFarView || (Def.Layer != EStructureLayer::Surface && Def.Layer != EStructureLayer::Sky)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "Def_bDrawInFarView_Def_Layer_EStructureLayer_Surface_Def"); continue; }
                    if (L.StructTried.Contains(P.StructureId) || L.StructCache->Find(P.StructureId).IsValid()) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "L_StructTried_Contains_P_StructureId_L_StructCache_Find_"); continue; }
                    L.StructTried.Add(P.StructureId);
                    L.StructP = P; L.bStructBusy = true; L.StructStart = Now; L.StructChunks = 0; L.StructChunkMs = 0.0;
                    const int32 Seed2 = WorldSeed, WH2 = TileWorld.Height;
                    TArray<FSurfaceWaterPool::FPoolDesc> Pools = GetMapGenerator().GetWaterPoolsForDiag();
                    const FStructureStateTable* States = GetMapGenerator().GetStructureStates();
                    double* PMs = &L.StructChunkMs; int32* PCh = &L.StructChunks;   // 工作完成前 GLod 不會被換掉（換掉時 Future 於解構時等待）
                    L.StructFut = Async(EAsyncExecution::ThreadPool, [P, Seed2, WH2, Pools = MoveTemp(Pools), SPlanner, States, PMs, PCh]() -> TSharedPtr<FFarStructShape>
                    {
                        return FFarStructCache::GenerateExact(P, Seed2, WH2, LodFarStep, Pools, SPlanner, States, PMs, PCh);
                    });
                    break;
                }
            if (bDiag)
            {
                L.LastFarDiag = Now;
                SC_DIAG(FarDiag, Info, TEXT("全域 Grain=%d 下沉=%d tile 補丁=%d tile 取樣間距=%d tile(%.2f格) 近圈資料半徑 Rin=%d tile(%.1f格) 遠圈最遠=%.0f格 換級進入/離開=%.0f/%.0f格 玩家=(%d,%d)tile (%.1f,%.1f)格 已快取結構=%d 背景工作=%s 完成數=%d 附近結構數=%d"),
                    G, LodFarDrop, LodFarPatch, LodFarStep, (float)LodFarStep / G, StreamRadiusH * CS, (float)StreamRadiusH * CS / G, LodFarOuterUnits, LodEnterUnits, LodLeaveUnits,
                    PTX, PTZ, (float)PTX / G, (float)PTZ / G, L.StructCache->Num(), L.bStructBusy ? *L.StructP.StructureId.ToString() : TEXT("閒置"), L.StructDone, Ps.Num());
                int32 Shown = 0;
                for (const FStructurePlacement& P : Ps)
                {
                    if (Shown++ >= 6) { SC_EXIT(VoxelExit, "AVoxelWorldActor::TickLod", "Shown_6"); break; }
                    const int32 DI = SPlanner->FindDefIndex(P.DefId);
                    const FStructureDef* Def = DI >= 0 ? &SPlanner->GetDefs()[DI] : nullptr;
                    SC_DIAG(FarDiag, Info, TEXT("附近結構 %s 定義=%s 水平距離=%.1f格 半徑=%.1f格 半高=%.1f格 中心Y=%d tile 畫遠景=%d 精確快取=%d 在近圈資料範圍內=%d"),
                        *P.StructureId.ToString(), *P.DefId.ToString(), HDist(P) / G, (float)P.Radius / G, (float)P.HalfHeight / G, P.Center.Y,
                        Def ? (int32)Def->bDrawInFarView : -1, (int32)L.StructCache->Find(P.StructureId).IsValid(), (int32)(HDist(P) - P.Radius < (double)StreamRadiusH * CS));
                }
            }
        }
    }

    // 遠圈需求清單
    {
        const int32 Rin  = StreamRadiusH * CS;                 // 資料載入半徑（tile）
        const int32 Rout = (int32)(LodFarOuterUnits * G);
        TArray<TPair<int32, FIntPoint>> Want;
        const int32 PMin = LodFloorDiv(PTX - Rout - LodFarPatch, LodFarPatch), PMax = LodFloorDiv(PTX + Rout + LodFarPatch, LodFarPatch);
        const int32 QMin = LodFloorDiv(PTZ - Rout - LodFarPatch, LodFarPatch), QMax = LodFloorDiv(PTZ + Rout + LodFarPatch, LodFarPatch);
        for (int32 px = PMin; px <= PMax; ++px)
        for (int32 pz = QMin; pz <= QMax; ++pz)
        {
            const int32 Dc = FMath::Max(FMath::Abs(px * LodFarPatch + LodFarPatch / 2 - PTX), FMath::Abs(pz * LodFarPatch + LodFarPatch / 2 - PTZ));
            const bool bWanted = L.bEnabled && (Dc + LodFarPatch / 2 > Rin) && (Dc - LodFarPatch / 2 <= Rout);
            const FIntPoint P(px, pz);
            if (bWanted && (!L.FarBuilt.Contains(P) || L.FarRedo.Contains(P)) && !L.FarInflight.Contains(P)) Want.Emplace(Dc, P);
        }
        Want.Sort([](const TPair<int32, FIntPoint>& A, const TPair<int32, FIntPoint>& B) { return A.Key < B.Key; });
        L.FarWanted.Reset();
        for (const TPair<int32, FIntPoint>& W : Want) L.FarWanted.Add(W.Value);
        // 淘汰太遠的遠圈網格
        TArray<FIntPoint> Drop;
        for (const FIntPoint& P : L.FarBuilt)
        {
            const int32 Dc = FMath::Max(FMath::Abs(P.X * LodFarPatch + LodFarPatch / 2 - PTX), FMath::Abs(P.Y * LodFarPatch + LodFarPatch / 2 - PTZ));
            if (!L.bEnabled || Dc - LodFarPatch / 2 > Rout + LodFarPatch) Drop.Add(P);
        }
        for (const FIntPoint& P : Drop) { FarM->RemoveBufferSet(SCKey(TEXT("FAR"), P), FRealtimeMeshManagedCompletionCallback()); L.FarBuilt.Remove(P); L.FarStat.Remove(P); }
    }

    // 統計（每 5 秒）
    if (Now - L.LastLog > 5.0)
    {
        L.LastLog = Now;
        int64 T1 = 0, V1 = 0, S1 = 0, TF = 0, VF = 0, SF = 0;
        for (const TPair<FIntPoint, FLodStat>& KV : L.L1Stat)  { T1 += KV.Value.Tris; V1 += KV.Value.Verts; S1 += KV.Value.Sections; }
        for (const TPair<FIntPoint, FLodStat>& KV : L.FarStat) { TF += KV.Value.Tris; VF += KV.Value.Verts; SF += KV.Value.Sections; }
        int64 T0 = 0, S0 = 0; int32 N0 = 0;
        for (const TPair<FIntVector, FMCDrawStat>& KV : MCDrawStats) { T0 += (int64)KV.Value.SolidTris + KV.Value.PassTris; S0 += (int64)KV.Value.SolidSections + KV.Value.PassSections; ++N0; }
        SC_DIAG(LodStat, Info, TEXT("分級=%s｜近圈：網格%d 三角形%lld 分段%lld｜中圈：柱%d(已建%d 待建%d 進行中%d 回近圈等待%d) 三角形%lld 頂點%lld 分段%lld｜遠圈：塊%d(待建%d 進行中%d) 三角形%lld 頂點%lld 分段%lld"),
            L.bEnabled ? TEXT("開") : TEXT("關"), N0, T0, S0,
            L.ZoneL1.Num(), L.L1Built.Num(), L.L1Dirty.Num(), L.L1Inflight.Num(), L.L1Returning.Num(), T1, V1, S1,
            L.FarBuilt.Num(), L.FarWanted.Num(), L.FarInflight.Num(), TF, VF, SF);
        SC_DIAG(LodStat, Info, TEXT("累計：近→中 %d 次、中→近 %d 次、中圈套用 %d 次、遠圈套用 %d 次｜最長耗時(ms)：中圈複製資料(主執行緒)=%.1f 中圈背景建構=%.1f 遠圈背景建構=%.1f｜三級合計 網格≈%d 分段≈%lld 三角形≈%lld"),
            L.ToL1, L.ToL0, L.L1Applied, L.FarApplied, L.L1CaptureMsMax, L.L1BuildMsMax, L.FarBuildMsMax,
            N0 + L.L1Built.Num() + L.FarBuilt.Num(), S0 + S1 + SF, T0 + T1 + TF);
    }
}

void AVoxelWorldActor::RemoveMegaChunkMesh(const FIntVector& MC)
{
    using namespace RealtimeMesh;
    const FRealtimeMeshBufferSetKey GroupKey = FRealtimeMeshBufferSetKey::Create(0, FName(*FString::Printf(TEXT("MC_%d_%d_%d"), MC.X, MC.Y, MC.Z)));
    RMCMesh->RemoveBufferSet(GroupKey, FRealtimeMeshManagedCompletionCallback());
    if (CreatedPassthroughChunks.Contains(MC))
    {
        const FRealtimeMeshBufferSetKey PTKey = FRealtimeMeshBufferSetKey::Create(0, FName(*FString::Printf(TEXT("PT_%d_%d_%d"), MC.X, MC.Y, MC.Z)));
        RMCPassthroughMesh->RemoveBufferSet(PTKey, FRealtimeMeshManagedCompletionCallback());
        CreatedPassthroughChunks.Remove(MC);
    }
    CreatedMegaChunks.Remove(MC);
    MCPolyGroups.Remove(MC);
    MCCollisionOn.Remove(MC);
    MCDrawStats.Remove(MC);
    GHiddenLayerMCs.Remove(MC);
    ClearChunkLights(MC);
}

void AVoxelWorldActor::EvictFarMeshes(int32 PlayerMX, int32 PlayerMZ, int32 KeepMC)
{
    using namespace RealtimeMesh;
    TArray<FIntVector> Far;
    for (const FIntVector& MC : CreatedMegaChunks)
    {
        if (MCInFlight.Contains(MC)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::EvictFarMeshes", "MCInFlight_Contains_MC"); continue; }
        if (FMath::Max(FMath::Abs(MC.X - PlayerMX), FMath::Abs(MC.Z - PlayerMZ)) > KeepMC)
            Far.Add(MC);
    }
    constexpr int32 MaxPerPass = 96;
    int32 Removed = 0;
    for (const FIntVector& MC : Far)
    {
        if (Removed++ >= MaxPerPass) { SC_EXIT(VoxelExit, "AVoxelWorldActor::EvictFarMeshes", "Removed_MaxPerPass"); break; }
        RemoveMegaChunkMesh(MC);
    }
    if (Removed > 0)
        SC_DIAG(EvictDiag, Info, TEXT("移除遠處網格 %d 個（待移除共 %d，保留半徑=%d MC，剩餘網格=%d）"),
            FMath::Min(Removed, MaxPerPass), Far.Num(), KeepMC, CreatedMegaChunks.Num());
}

// ============================================================
// 碰撞只開在玩家附近
// ============================================================

bool AVoxelWorldActor::IsMCNearPlayer(const FIntVector& MC, int32 Extra) const
{
    // 24 格內：horizontal 與 vertical 一律以 mega-chunk 為單位取整
    const int32 R = FMath::CeilToInt(static_cast<float>(24 * WorldScale::GrainCurrent) /
                                     (WorldScale::ChunkSize * WorldScale::MegaChunkMult)) + Extra;
    return FMath::Abs(MC.X - LastPlayerMC.X) <= R
        && FMath::Abs(MC.Y - LastPlayerMC.Y) <= R
        && FMath::Abs(MC.Z - LastPlayerMC.Z) <= R;
}

void AVoxelWorldActor::UpdateNearCollision()
{
    TRACE_CPUPROFILER_EVENT_SCOPE_STR("VW_NearCollision");
    if (!RMCMesh || (GFrameCounter % 6) != 0) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::UpdateNearCollision", false, "RMCMesh_GFrameCounter_6_0", TEXT("")); return; }
    using namespace RealtimeMesh;
    int32 Budget = 8;

    auto Apply = [&](const FIntVector& MC, bool bCollision)
    {
        const TArray<int32>* PGs = MCPolyGroups.Find(MC);
        if (!PGs) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::UpdateNearCollision", false, "PGs", TEXT("")); return; }
        const FName MCName(*FString::Printf(TEXT("MC_%d_%d_%d"), MC.X, MC.Y, MC.Z));
        const FRealtimeMeshBufferSetKey GroupKey = FRealtimeMeshBufferSetKey::Create(0, MCName);
        for (const int32 PG : *PGs)
            RMCMesh->UpdateSectionConfig(FRealtimeMeshSectionKey::CreateForPolyGroup(GroupKey, PG),
                FRealtimeMeshSectionConfig(PG), bCollision);
    };

    // 補開：玩家附近、已建好但還沒有碰撞的網格
    const int32 R = FMath::CeilToInt(static_cast<float>(24 * WorldScale::GrainCurrent) /
                                     (WorldScale::ChunkSize * WorldScale::MegaChunkMult));
    for (int32 dx = -R; dx <= R && Budget > 0; ++dx)
    for (int32 dy = -R; dy <= R && Budget > 0; ++dy)
    for (int32 dz = -R; dz <= R && Budget > 0; ++dz)
    {
        const FIntVector MC(LastPlayerMC.X + dx, LastPlayerMC.Y + dy, LastPlayerMC.Z + dz);
        if (!CreatedMegaChunks.Contains(MC) || MCCollisionOn.Contains(MC)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::UpdateNearCollision", "CreatedMegaChunks_Contains_MC_MCCollisionOn_Contains_MC"); continue; }
        Apply(MC, true);
        MCCollisionOn.Add(MC);
        --Budget;
    }

    // 關掉：離開範圍（多留 1 格緩衝，避免邊界來回切換）
    if (Budget > 0)
    {
        TArray<FIntVector> ToOff;
        for (const FIntVector& MC : MCCollisionOn)
            if (!IsMCNearPlayer(MC, 1)) { SC_EXIT(VoxelExit, "AVoxelWorldActor::UpdateNearCollision", "IsMCNearPlayer_MC_1"); ToOff.Add(MC); if (ToOff.Num() >= Budget) break; }
        for (const FIntVector& MC : ToOff) { Apply(MC, false); MCCollisionOn.Remove(MC); }
    }
}

// ============================================================
// RebuildMegaChunk
// ============================================================

// 主執行緒只複製周圍 tile 的快照（數毫秒），建網格丟到背景執行緒；結果回來由 ApplyMegaChunkMesh 套用。
// （原本整個建網格在主執行緒，一塊 48³ 約 150ms，視野內上千塊 → 2～5 FPS，玩家一直被凍結等不到地形）
void AVoxelWorldActor::RebuildMegaChunk(FIntVector MC)
{
    TRACE_CPUPROFILER_EVENT_SCOPE_STR("VW_RebuildMC");
    FGreedyMeshInput In = FGreedyMesher::Capture(TileWorld, MC);

    // 快照已取：先清髒旗標；之後這些 chunk 再被改動會重新設成 true，屆時會再派一次
    const int32 MinCX = MC.X * WorldScale::MegaChunkMult;
    const int32 MinCY = MC.Y * WorldScale::MegaChunkMult;
    const int32 MinCZ = MC.Z * WorldScale::MegaChunkMult;
    for (int32 cx = MinCX; cx < MinCX + WorldScale::MegaChunkMult; ++cx)
    for (int32 cy = MinCY; cy < MinCY + WorldScale::MegaChunkMult; ++cy)
    for (int32 cz = MinCZ; cz < MinCZ + WorldScale::MegaChunkMult; ++cz)
        if (FChunk3D* Chunk = TileWorld.GetChunkAt(FIntVector(cx, cy, cz))) Chunk->bMeshNeedsRebuild = false;

    MCInFlight.Add(MC);
    FVoxelMeshJob Job;
    Job.MC  = MC;
    const double DispatchT = FPlatformTime::Seconds();
    Job.Fut = Async(EAsyncExecution::ThreadPool, [In = MoveTemp(In), DispatchT]() -> FVoxelMeshJobResult
    {
        const double B0 = FPlatformTime::Seconds();
        FVoxelMeshJobResult Out;
        Out.DispatchTime = DispatchT;
        FGreedyMeshStats SS, PS;
        Out.Solid = FGreedyMesher::BuildFromInput(In, EGreedyMeshFilter::SolidOnly, &SS);
        Out.Pass  = FGreedyMesher::BuildFromInput(In, EGreedyMeshFilter::PassthroughOnly, &PS);
        Out.SolidExposed = SS.Exposed; Out.SolidQuadCells = SS.QuadCells;
        Out.PassExposed  = PS.Exposed; Out.PassQuadCells  = PS.QuadCells;
        Out.MissingOwn = In.MissingOwnChunks; Out.MissingNbr = In.MissingNbrChunks;
        Out.BuildMs = (FPlatformTime::Seconds() - B0) * 1000.0;
        return Out;
    });
    MeshJobs.Add(MoveTemp(Job));
}

void AVoxelWorldActor::ApplyMegaChunkMesh(FIntVector MC, FVoxelMeshJobResult&& Result)
{
    TRACE_CPUPROFILER_EVENT_SCOPE_STR("VW_ApplyMesh");
    {   // 診斷：建網格耗時與「派工→套用」延遲
        const double Lat = (FPlatformTime::Seconds() - Result.DispatchTime) * 1000.0;
        ++GJobN; GJobBuildSum += Result.BuildMs; GJobBuildMax = FMath::Max(GJobBuildMax, Result.BuildMs);
        GJobLatSum += Lat; GJobLatMax = FMath::Max(GJobLatMax, Lat);
    }
    using namespace RealtimeMesh;

    FMCDrawStat DStat;
    {
        auto CountSet = [](const FRealtimeMeshStreamSet& Set, int32& Tris, int32& Verts, int32& Sections)
        {
            if (const FRealtimeMeshStream* T = Set.Find(FRealtimeMeshStreams::Triangles)) Tris = T->Num();
            if (const FRealtimeMeshStream* V = Set.Find(FRealtimeMeshStreams::Position))  Verts = V->Num();
            if (const TOptional<TMap<int32, FRealtimeMeshStreamRange>> Rg = RealtimeMeshAlgo::GetStreamRangesFromPolyGroups(Set))
                Sections = Rg.GetValue().Num();
        };
        CountSet(Result.Solid, DStat.SolidTris, DStat.SolidVerts, DStat.SolidSections);
        CountSet(Result.Pass,  DStat.PassTris,  DStat.PassVerts,  DStat.PassSections);
        DStat.Exposed   = Result.SolidExposed + Result.PassExposed;
        DStat.QuadCells = Result.SolidQuadCells + Result.PassQuadCells;
        DStat.MissingOwn = Result.MissingOwn; DStat.MissingNbr = Result.MissingNbr;
        MCDrawStats.Add(MC, DStat);
    }
    FRealtimeMeshStreamSet StreamSet = MoveTemp(Result.Solid);

    const FName MCName(*FString::Printf(TEXT("MC_%d_%d_%d"), MC.X, MC.Y, MC.Z));
    const FRealtimeMeshBufferSetKey GroupKey =
        FRealtimeMeshBufferSetKey::Create(0, MCName);

    // 先記下這個網格用到哪些 PolyGroup（＝材質），建好後逐一把 section 的碰撞打開
    // （RMC 的 section 預設不建碰撞；沒開的話世界射線與角色都穿過地形——2026-12-25 實測 60 秒後逾時才發現）
    TArray<int32> PolyGroupsUsed;
    if (const TOptional<TMap<int32, FRealtimeMeshStreamRange>> Ranges = RealtimeMeshAlgo::GetStreamRangesFromPolyGroups(StreamSet))
        Ranges.GetValue().GetKeys(PolyGroupsUsed);

    if (CreatedMegaChunks.Contains(MC))
        RMCMesh->UpdateBufferSet(GroupKey, MoveTemp(StreamSet));
    else
    {
        RMCMesh->CreateBufferSet(GroupKey, MoveTemp(StreamSet));
        CreatedMegaChunks.Add(MC);
    }
    // 碰撞只對玩家附近的網格建立（烘焙碰撞很貴，視野 96 格全開會讓腳下碰撞排隊排很久）；
    // 遠處的之後由 UpdateNearCollision() 在玩家靠近時補開。
    MCPolyGroups.Add(MC, PolyGroupsUsed);
    GHiddenLayerMCs.Remove(MC);   // 重建後 section 預設可見，隱藏狀態交給下一輪重新判定
    const bool bNearNow = IsMCNearPlayer(MC);
    for (const int32 PG : PolyGroupsUsed)
        RMCMesh->UpdateSectionConfig(FRealtimeMeshSectionKey::CreateForPolyGroup(GroupKey, PG),
            FRealtimeMeshSectionConfig(PG), /*bShouldCreateCollision=*/bNearNow);
    if (bNearNow) MCCollisionOn.Add(MC); else MCCollisionOn.Remove(MC);

    // P-18: 同步更新可穿越格視覺網格（PlatformType=1，無碰撞）
    {
        using namespace RealtimeMesh;
        FRealtimeMeshStreamSet PassSet = MoveTemp(Result.Pass);
        const FName PTName = FName(*FString::Printf(TEXT("PT_%d_%d_%d"), MC.X, MC.Y, MC.Z));
        const FRealtimeMeshBufferSetKey PTKey = FRealtimeMeshBufferSetKey::Create(0, PTName);
        if (CreatedPassthroughChunks.Contains(MC))
            RMCPassthroughMesh->UpdateBufferSet(PTKey, MoveTemp(PassSet));
        else
        {
            RMCPassthroughMesh->CreateBufferSet(PTKey, MoveTemp(PassSet));
            CreatedPassthroughChunks.Add(MC);
        }
    }

    // P-5: 同步更新此 MegaChunk 的發光格點光源
    RebuildChunkLights(MC);
}

// ============================================================
// P-5: 發光格點光源管理
// ============================================================

// 每 16³ tile 子區域最多一個 UPointLightComponent，強度/半徑由 max(LuminanceLevel) 決定。
// 顏色依材質 NativeElement 分流（Fire→暖橙，Light→冷藍，其餘→暖白）。
// 不投射動態陰影（避免 voxel 世界中大量光源的 shadow map overhead）。
void AVoxelWorldActor::RebuildChunkLights(FIntVector MC)
{
    TRACE_CPUPROFILER_EVENT_SCOPE_STR("VW_Lights");
    ClearChunkLights(MC);

    const int32 Side     = WorldScale::ChunkSize * WorldScale::MegaChunkMult; // 64
    const int32 CellSize = Side / 4;                                           // 16
    const int32 T0X = MC.X * Side, T0Y = MC.Y * Side, T0Z = MC.Z * Side;

    struct FLightCell
    {
        double SumX = 0, SumY = 0, SumZ = 0;
        uint8  MaxLum = 0;
        int32  Count  = 0;
        ESkillElementType Element = ESkillElementType::None;
    };
    TMap<uint32, FLightCell> Cells; // key = cx*16 + cy*4 + cz (max 64 cells)

    for (int32 tx = T0X; tx < T0X + Side; ++tx)
    for (int32 ty = T0Y; ty < T0Y + Side; ++ty)
    for (int32 tz = T0Z; tz < T0Z + Side; ++tz)
    {
        const EMaterialType Mat = TileWorld.GetTile(tx, ty, tz);
        if (Mat == EMaterialType::Air) { SC_EXIT(VoxelExit, "AVoxelWorldActor::RebuildChunkLights", "Mat_EMaterialType_Air"); continue; }
        const FMaterialData& D = FMaterialRegistry::Get(Mat);
        const uint8 Lum = TileWorld.GetEffectiveLuminance(tx, ty, tz, D);   // 含臨時覆蓋
        if (Lum == 0) { SC_EXIT(VoxelExit, "AVoxelWorldActor::RebuildChunkLights", "Lum_0"); continue; }

        const uint32 Key =
            uint32((tx - T0X) / CellSize) * 16 +
            uint32((ty - T0Y) / CellSize) * 4  +
            uint32((tz - T0Z) / CellSize);

        FLightCell& Cell = Cells.FindOrAdd(Key);
        Cell.SumX += tx; Cell.SumY += ty; Cell.SumZ += tz;
        if (Lum > Cell.MaxLum)
        {
            Cell.MaxLum  = Lum;
            Cell.Element = D.NativeElement;
        }
        ++Cell.Count;
    }

    if (Cells.IsEmpty()) { SC_DECISION_CHANGE(VoxelExit, "AVoxelWorldActor::RebuildChunkLights", false, "Cells_IsEmpty", TEXT("")); return; }

    TArray<UPointLightComponent*>& Lights = MCLightMap.FindOrAdd(MC);

    for (auto& KV : Cells)
    {
        const FLightCell& Cell = KV.Value;
        const double Inv = 1.0 / Cell.Count;
        const FVector WorldPos = WorldScale::TileToWorld(
            (int32)FMath::RoundToInt(Cell.SumX * Inv),
            (int32)FMath::RoundToInt(Cell.SumY * Inv),
            (int32)FMath::RoundToInt(Cell.SumZ * Inv),
            WorldHeight);

        UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
        // 2027-01-02：先設為不可見再註冊。光源門檻檢查（VWS_LightGate）才決定誰亮；
        // 以前預設可見，地形串流新增的光源會在下一次門檻檢查前全部暫時亮著（[SceneDiag] 可見光源一度 1382 盞，而 [LightDiag] 亮著只有 64）
        Light->SetVisibility(false);
        Light->RegisterComponent();
        Light->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
        Light->SetWorldLocation(WorldPos);

        const float NormLum = Cell.MaxLum / 15.f;
        Light->SetIntensity(NormLum * 5000.f);
        Light->SetAttenuationRadius(NormLum * WorldScale::GeCm(1.25f));   // 亮度滿＝1.25 格（原 20 tile，隨 Grain 變）
        Light->SetCastShadows(false);

        FLinearColor LightColor;
        switch (Cell.Element)
        {
            case ESkillElementType::Fire:  LightColor = FLinearColor(1.f, 0.35f, 0.05f); break;
            case ESkillElementType::Light: LightColor = FLinearColor(0.5f, 0.6f,  1.f);  break;
            default:                       LightColor = FLinearColor(1.f, 0.85f, 0.6f);  break;
        }
        Light->SetLightColor(LightColor);

        Lights.Add(Light);
    }
}

void AVoxelWorldActor::ClearChunkLights(FIntVector MC)
{
    if (TArray<UPointLightComponent*>* Old = MCLightMap.Find(MC))
    {
        for (UPointLightComponent* L : *Old)
            if (IsValid(L)) L->DestroyComponent();
        Old->Reset();
    }
}

void AVoxelWorldActor::ClearAllChunkLights()
{
    for (auto& KV : MCLightMap)
        for (UPointLightComponent* L : KV.Value)
            if (IsValid(L)) L->DestroyComponent();
    MCLightMap.Empty();
}
