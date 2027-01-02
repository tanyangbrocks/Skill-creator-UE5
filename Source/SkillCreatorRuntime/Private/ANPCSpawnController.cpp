#include "ANPCSpawnController.h"
#include "ANPCCharacter.h"
#include "AVoxelWorldActor.h"
#include "WorldScale.h"
#include "MaterialType.h"
#include "EngineUtils.h"
#include "Math/UnrealMathUtility.h"
#include "MapGenerator3D.h"
#include "HAL/PlatformProcess.h"
#include "UNPCIdentityGeneratorSubsystem.h"
#include "DiagLog.h"

ANPCSpawnController::ANPCSpawnController()
{
    PrimaryActorTick.bCanEverTick = true;
}

void ANPCSpawnController::BeginPlay()
{
    Super::BeginPlay();
    CachedVoxelWorld = AVoxelWorldActor::FindInWorld(GetWorld());

    if (NPCTable.IsEmpty())
        PopulateDefaultTable();
    TopUpPool();   // 開始在背景預先生成身分（M-NPC-7）
}

void ANPCSpawnController::PopulateDefaultTable()
{
    // 規格目前只有「游蕩詩人」一個已實作的子類（docs/plan-base-npc-system.md §六）
    FNPCTableEntry Bard;
    Bard.SubtypeId = TEXT("WanderingBard");
    Bard.Weight    = 1.f;
    NPCTable.Add(Bard);
}

void ANPCSpawnController::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    if (!CachedVoxelWorld) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::Tick", false, "CachedVoxelWorld", TEXT("")); return; }
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->GetPawn()) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::Tick", false, "PC_PC_GetPawn", TEXT("")); return; }

    const FVector PawnLoc = PC->GetPawn()->GetActorLocation();
    const int32 WorldH = CachedVoxelWorld->WorldHeight;
    const FGridPos PlayerPos = WorldScale::WorldToTile(PawnLoc, WorldH);

    HandleDespawns(PlayerPos, DeltaTime);

    SpawnTimer -= DeltaTime * FMath::Max(0.01f, SpawnRateMultiplier);
    if (SpawnTimer > 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::Tick", false, "SpawnTimer_0_f", TEXT("")); return; }
    SpawnTimer = BaseInterval / FMath::Max(0.01f, SpawnRateMultiplier);

    if (SpawnedNPCs.Num() >= MaxActiveNPCs) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::Tick", false, "SpawnedNPCs_Num_MaxActiveNPCs", TEXT("")); return; }

    const FNPCTableEntry* Entry = PickEntry();
    if (!Entry) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::Tick", false, "Entry", TEXT("")); return; }

    FGridPos SpawnPos;
    if (!TryFindSpawnPos(PlayerPos, SpawnPos)) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::Tick", false, "TryFindSpawnPos_PlayerPos_SpawnPos", TEXT("")); return; }

    const FVector WorldLoc = WorldScale::TileToWorld(SpawnPos, WorldH);
    ANPCCharacter* NPC = GetWorld()->SpawnActor<ANPCCharacter>(ANPCCharacter::StaticClass(), FTransform(WorldLoc));
    if (!NPC) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::Tick", false, "NPC", TEXT("")); return; }

    NPC->CachedVoxelWorld = CachedVoxelWorld;
    NPC->GridPosition = NPC->SpawnGridPos = SpawnPos;

    // 優先領預先生成好的身分（同子類）；沒有就現場生成（舊做法）
    FName NewNPCId; FName UseSubtype = Entry->SubtypeId;
    const int32 PoolIdx = ReadyPool.IndexOfByPredicate([&](const FPooledId& P){ return P.SubtypeId == Entry->SubtypeId; });
    if (PoolIdx != INDEX_NONE)
    {
        NewNPCId = ReadyPool[PoolIdx].Id;
        ReadyPool.RemoveAt(PoolIdx);
    }
    else
        NewNPCId = FName(*FString::Printf(TEXT("NPC_%d"), NextNPCSerial++));
    NPC->InitializeIdentity(NewNPCId, UseSubtype);

    SpawnedNPCs.Add(NPC);
    TopUpPool();
}

// 背景依序預先生成身分：一次只生一個（LLM 一次一個請求），生完放進池、再補下一個
void ANPCSpawnController::TopUpPool()
{
    if (bPoolGenerating || ReadyPool.Num() >= PoolTarget || NPCTable.IsEmpty()) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::TopUpPool", false, "bPoolGenerating_ReadyPool_Num_PoolTarget_NPCTable_IsEmpt", TEXT("")); return; }
    UNPCIdentityGeneratorSubsystem* Gen = UNPCIdentityGeneratorSubsystem::Get(this);
    if (!Gen) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::TopUpPool", false, "Gen", TEXT("")); return; }

    // 依權重挑下一個要備的子類
    const FNPCTableEntry* Entry = PickEntry();
    if (!Entry) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::TopUpPool", false, "Entry", TEXT("")); return; }

    const FName Id(*FString::Printf(TEXT("Batch_%s_%d"), *Entry->SubtypeId.ToString(), NextPoolSerial++));
    const FName Subtype = Entry->SubtypeId;
    bPoolGenerating = true;

    TWeakObjectPtr<ANPCSpawnController> Weak(this);
    FOnIdentityReady OnReady;
    OnReady.BindLambda([Weak, Id, Subtype](const FNPCIdentity&)
    {
        if (ANPCSpawnController* Self = Weak.Get())
        {
            Self->ReadyPool.Add({Id, Subtype});
            Self->bPoolGenerating = false;
            Self->TopUpPool();   // 繼續補到目標數
        }
    });
    Gen->LoadOrGenerate(Id, Subtype, OnReady);
}

void ANPCSpawnController::HandleDespawns(const FGridPos& PlayerPos, float DeltaTime)
{
    for (int32 i = SpawnedNPCs.Num() - 1; i >= 0; --i)
    {
        ANPCCharacter* NPC = SpawnedNPCs[i];
        if (!IsValid(NPC) || !NPC->IsAlive())
        {
            SpawnedNPCs.RemoveAt(i);
            SC_EXIT(AiExit, "ANPCSpawnController::HandleDespawns", "IsValid_NPC_NPC_IsAlive");
            continue;
        }

        const float D = HorizDist(NPC->GetPosition(), PlayerPos);
        const bool bHardDespawn = D > DespawnHardDist;
        const bool bSoftDespawn = !bHardDespawn && D > DespawnSoftDist
                               && FMath::FRand() < SoftDespawnRate * DeltaTime;

        if (bHardDespawn || bSoftDespawn)
        {
            NPC->Destroy();
            SpawnedNPCs.RemoveAt(i);
        }
    }
}

const FNPCTableEntry* ANPCSpawnController::PickEntry() const
{
    float Total = 0.f;
    for (const FNPCTableEntry& E : NPCTable) Total += E.Weight;
    if (Total <= 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::PickEntry", false, "Total_0_f", TEXT("")); return nullptr; }

    float Roll = FMath::FRand() * Total;
    for (const FNPCTableEntry& E : NPCTable)
    {
        Roll -= E.Weight;
        if (Roll <= 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::PickEntry", false, "Roll_0_f", TEXT("")); return &E; }
    }
    return NPCTable.Num() > 0 ? &NPCTable.Last() : nullptr;
}

bool ANPCSpawnController::TryFindSpawnPos(const FGridPos& Player, FGridPos& OutPos) const
{
    if (!CachedVoxelWorld) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::TryFindSpawnPos", false, "CachedVoxelWorld", TEXT("")); return false; }
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) { SC_DECISION_CHANGE(AiExit, "ANPCSpawnController::TryFindSpawnPos", false, "TW", TEXT("")); return false; }

    const int32 W = TW->Width, H = TW->Height, D = TW->Depth;

    for (int32 Attempt = 0; Attempt < SpawnTriesPerAttempt; ++Attempt)
    {
        const float Angle = FMath::FRand() * 2.f * PI;
        const int32 HDist = MinSpawnDist + FMath::RandRange(0, MaxSpawnDist - MinSpawnDist);
        // 無限世界 Width/Depth＝0：Clamp(x, 1, -2) 上下限顛倒，會讓所有 NPC 都落在 tile(1,1)（疊在一起）。只在有邊界時才夾
        int32 TX = Player.X + FMath::RoundToInt(FMath::Cos(Angle) * HDist);
        int32 TZ = Player.Z + FMath::RoundToInt(FMath::Sin(Angle) * HDist);
        if (W > 0) TX = FMath::Clamp(TX, 1, W - 2);
        if (D > 0) TZ = FMath::Clamp(TZ, 1, D - 2);

        // 與已存在的 NPC 至少隔 MinNpcSeparation 格，不要擠在同一處
        {
            bool bTooClose = false;
            for (const ANPCCharacter* Other : SpawnedNPCs)
            {
                if (!IsValid(Other)) { SC_EXIT(AiExit, "ANPCSpawnController::TryFindSpawnPos", "IsValid_Other"); continue; }
                if (HorizDist(Other->GetPosition(), FGridPos(TX, 0, TZ)) < MinNpcSeparation) { SC_EXIT(AiExit, "ANPCSpawnController::TryFindSpawnPos", "HorizDist_Other_GetPosition_FGridPos_TX_0_TZ_MinNpcSepar"); bTooClose = true; break; }
            }
            if (bTooClose) { SC_EXIT(AiExit, "ANPCSpawnController::TryFindSpawnPos", "bTooClose"); continue; }
        }

        // 同 AMobSpawnController::TryFindSpawnPos 的 chunk 載入修復（2026-06-22）：
        // 用 FMapGenerator3D::GetHeightAt() 純函數算地表高度，不依賴 chunk 是否已 streaming 載入。
        const int32 SurfaceY = CachedVoxelWorld->GetMapGenerator().GetHeightAt(TX, TZ);
        if (SurfaceY <= 0 || SurfaceY >= H - 1) { SC_EXIT(AiExit, "ANPCSpawnController::TryFindSpawnPos", "SurfaceY_0_SurfaceY_H_1"); continue; }

        FMapGenerator3D& Gen = CachedVoxelWorld->GetMapGenerator();
        const int32 CCX = FMath::FloorToInt(static_cast<float>(TX) / WorldScale::ChunkSize);
        const int32 CCY = FMath::FloorToInt(static_cast<float>(SurfaceY - 1) / WorldScale::ChunkSize);
        const int32 CCZ = FMath::FloorToInt(static_cast<float>(TZ) / WorldScale::ChunkSize);
        if (!Gen.IsChunkGenerated(FIntVector(CCX, CCY, CCZ)))
        {
            Gen.EnsureChunksAround(*TW, CCX, CCY, CCZ, /*Radius=*/0, /*MaxPerCall=*/1);
            int32 WaitGuard = 0;
            while (Gen.HasPendingChunks() && WaitGuard++ < 200)
            {
                FPlatformProcess::Sleep(0.005f);
                Gen.ApplyPendingChunks(*TW, /*MaxPerFrame=*/999);
            }
        }

        const int32 TY = SurfaceY - 1;
        if (TW->GetTile(TX, TY, TZ) == EMaterialType::Air
         && TW->GetTile(TX, SurfaceY, TZ) != EMaterialType::Air)
        {
            OutPos = FGridPos(TX, TY, TZ);
            SC_DIAG(NPCSpawnDiag, Info, TEXT("找到生成點 tile=(%d,%d,%d) 離玩家 %.1f 格 已有 NPC %d 個（第 %d 次嘗試）"),
                TX, TY, TZ, HorizDist(Player, OutPos) / (float)WorldScale::GrainCurrent, SpawnedNPCs.Num(), Attempt + 1);
            return true;
        }
    }
    return false;
}

float ANPCSpawnController::HorizDist(const FGridPos& A, const FGridPos& B)
{
    const float DX = (float)(A.X - B.X), DZ = (float)(A.Z - B.Z);
    return FMath::Sqrt(DX * DX + DZ * DZ);
}
