#include "UPlantSubsystem.h"
#include "DiagLog.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialType.h"
#include "UDroppedItemManager.h"
#include "ForageDef.h"
#include "ItemId.h"
#include "GridPos.h"
#include "WorldScale.h"
#include "CelestialFx.h"
#include "EngineUtils.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogPlants, Log, All);

const FName UPlantSubsystem::KindWeed(TEXT("Weed"));

AVoxelWorldActor* UPlantSubsystem::GetVoxelWorld()
{
    if (CachedVWA.IsValid()) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::GetVoxelWorld", false, "CachedVWA_IsValid", TEXT("")); return CachedVWA.Get(); }
    if (UWorld* W = GetWorld())
        for (TActorIterator<AVoxelWorldActor> It(W); It; ++It) { CachedVWA = *It; break; }
    return CachedVWA.Get();
}

UInstancedStaticMeshComponent* UPlantSubsystem::GetISM()
{
    if (IsValid(ISM)) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::GetISM", false, "IsValid_ISM", TEXT("")); return ISM; }
    AVoxelWorldActor* VWA = GetVoxelWorld();
    if (!VWA) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::GetISM", false, "VWA", TEXT("")); return nullptr; }

    // 雜草造型（與裝飾共用）；沒有就用引擎 Plane 佔位。野莓叢目前也用同一個造型（素材記錄表標「佔位」），只是縮放不同
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Decorations/SM_Weed_Grass.SM_Weed_Grass"));
    if (!Mesh) Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (!Mesh) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::GetISM", false, "Mesh", TEXT("")); return nullptr; }

    ISM = NewObject<UInstancedStaticMeshComponent>(VWA, TEXT("PlantISM"));
    ISM->SetStaticMesh(Mesh);
    ISM->SetMobility(EComponentMobility::Movable);
    ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ISM->SetCastShadow(false);
    ISM->bAffectDistanceFieldLighting = false;
    ISM->RegisterComponent();
    ISM->AttachToComponent(VWA->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
    VWA->AddInstanceComponent(ISM);
    return ISM;
}

float UPlantSubsystem::ScaleFor(const FPlant& P) const
{
    if (P.Kind == KindWeed) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::ScaleFor", false, "P_Kind_KindWeed", TEXT("")); return WorldScale::Units(0.5f) * WorldScale::TileSizeCm / 100.f; }
    // 採集植物：結果＝完整大小；空叢＝縮到 40%（與舊 AForageEntity 相同）
    return WorldScale::Units(0.7f) * WorldScale::TileSizeCm / 100.f * (P.bRipe ? 1.f : 0.4f);
}

void UPlantSubsystem::ApplyTransform(int32 Slot)
{
    UInstancedStaticMeshComponent* C = GetISM();
    if (!C || !Plants.IsValidIndex(Slot)) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::ApplyTransform", false, "C_Plants_IsValidIndex_Slot", TEXT("")); return; }
    const FPlant& P = Plants[Slot];
    const FVector Scale = P.bAlive ? FVector(ScaleFor(P)) : FVector(0.0001f);
    C->UpdateInstanceTransform(Slot, FTransform(FRotator::ZeroRotator, P.Loc, Scale), /*bWorldSpace*/true, /*bMarkRenderStateDirty*/true, /*bTeleport*/true);
}

bool UPlantSubsystem::AddPlant(FName Kind, const FIntVector& Tile, const FVector& Loc)
{
    if (TileToSlot.Contains(Tile)) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::AddPlant", false, "TileToSlot_Contains_Tile", TEXT("")); return false; }
    UInstancedStaticMeshComponent* C = GetISM();
    if (!C) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::AddPlant", false, "C", TEXT("")); return false; }

    int32 Slot;
    if (FreeSlots.Num() > 0)
    {
        Slot = FreeSlots.Pop(EAllowShrinking::No);
    }
    else
    {
        FPlant Tmp; Tmp.Kind = Kind;
        Slot = C->AddInstance(FTransform(FRotator::ZeroRotator, Loc, FVector(ScaleFor(Tmp))), /*bWorldSpace*/true);
        if (Slot < 0) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::AddPlant", false, "Slot_0", TEXT("")); return false; }
        if (Plants.Num() <= Slot) Plants.SetNum(Slot + 1);
    }
    FPlant& P = Plants[Slot];
    const int32 NewGen = P.Gen + 1;
    P = FPlant();
    P.bAlive = true; P.Gen = NewGen; P.Kind = Kind; P.Tile = Tile; P.Loc = Loc; P.bRipe = true;
    TileToSlot.Add(Tile, Slot);
    ApplyTransform(Slot);
    return true;
}

void UPlantSubsystem::RemoveSlot(int32 Slot)
{
    if (!Plants.IsValidIndex(Slot) || !Plants[Slot].bAlive) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::RemoveSlot", false, "Plants_IsValidIndex_Slot_Plants_Slot_bAlive", TEXT("")); return; }
    TileToSlot.Remove(Plants[Slot].Tile);
    Plants[Slot].bAlive = false;
    FreeSlots.Add(Slot);
    ApplyTransform(Slot);
}

int32 UPlantSubsystem::PruneWeedsFar(const FVector& Center, float RadiusCm)
{
    const float R2 = FMath::Square(RadiusCm);
    int32 N = 0;
    for (int32 i = 0; i < Plants.Num(); ++i)
        if (Plants[i].bAlive && Plants[i].Kind == KindWeed && FVector::DistSquared2D(Plants[i].Loc, Center) > R2) { RemoveSlot(i); ++N; }
    return N;
}

bool UPlantSubsystem::FindNearestCollectible(const FVector& From, float RangeCm, FPlantRef& Out, float& OutDistCm) const
{
    float Best = FMath::Square(RangeCm);
    int32 BestSlot = -1;
    for (int32 i = 0; i < Plants.Num(); ++i)
    {
        const FPlant& P = Plants[i];
        if (!P.bAlive || !P.bRipe) { SC_EXIT(ItemExit, "UPlantSubsystem::FindNearestCollectible", "P_bAlive_P_bRipe"); continue; }
        const float D2 = FVector::DistSquared(From, P.Loc);
        if (D2 <= Best) { Best = D2; BestSlot = i; }
    }
    if (BestSlot < 0) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::FindNearestCollectible", false, "BestSlot_0", TEXT("")); return false; }
    Out.Slot = BestSlot; Out.Gen = Plants[BestSlot].Gen; OutDistCm = FMath::Sqrt(Best);
    return true;
}

bool UPlantSubsystem::FindAlongRay(const FVector& Origin, const FVector& Dir, float RangeCm, float AimRadiusCm, FPlantRef& Out, float& OutAlongCm) const
{
    float BestT = RangeCm;
    int32 BestSlot = -1;
    const float R2 = FMath::Square(AimRadiusCm);
    for (int32 i = 0; i < Plants.Num(); ++i)
    {
        const FPlant& P = Plants[i];
        if (!P.bAlive || !P.bRipe) { SC_EXIT(ItemExit, "UPlantSubsystem::FindAlongRay", "P_bAlive_P_bRipe"); continue; }
        const FVector V = P.Loc - Origin;
        const float T = FVector::DotProduct(V, Dir);
        if (T < 0.f || T > BestT) { SC_EXIT(ItemExit, "UPlantSubsystem::FindAlongRay", "T_0_f_T_BestT"); continue; }
        if (V.SizeSquared() - T * T > R2) { SC_EXIT(ItemExit, "UPlantSubsystem::FindAlongRay", "V_SizeSquared_T_T_R2"); continue; }
        BestT = T; BestSlot = i;
    }
    if (BestSlot < 0) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::FindAlongRay", false, "BestSlot_0", TEXT("")); return false; }
    Out.Slot = BestSlot; Out.Gen = Plants[BestSlot].Gen; OutAlongCm = BestT;
    return true;
}

bool UPlantSubsystem::IsAlive(const FPlantRef& R) const
{
    return Plants.IsValidIndex(R.Slot) && Plants[R.Slot].bAlive && Plants[R.Slot].Gen == R.Gen && Plants[R.Slot].bRipe;
}

void UPlantSubsystem::Collect(const FPlantRef& R, APlayerController* Collector)
{
    if (!IsAlive(R)) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::Collect", false, "IsAlive_R", TEXT("")); return; }
    FPlant& P = Plants[R.Slot];
    UWorld* W = GetWorld();
    UDroppedItemManager* Mgr = W ? W->GetSubsystem<UDroppedItemManager>() : nullptr;
    const FGridPos Pos(P.Tile.X, P.Tile.Y, P.Tile.Z);

    if (P.Kind == KindWeed)
    {
        if (Mgr) Mgr->SpawnDrop(EItemId::Weed, 1, Pos);
        RemoveSlot(R.Slot);   // 雜草：採完消失
        SC_EXIT(ItemExit, "UPlantSubsystem::Collect", "P_Kind_KindWeed");
        return;
    }
    const FForageDef* Def = FForageRegistry::Find(P.Kind);
    if (!Def) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::Collect", false, "Def", TEXT("")); return; }
    FRandomStream Rng(FMath::Rand());
    if (Mgr)
        Mgr->SpawnDrop(Def->DropItem,
                       CelestialFx::ScaleCount(FMath::RandRange(FMath::Max(1, Def->MinCount), FMath::Max(Def->MinCount, Def->MaxCount)), CelestialFx::Mul(this, TEXT("gather_drop")), Rng),
                       Pos);
    P.bRipe = false; P.RegrowTimer = 0.f;   // 不消失：留空叢，重生時間到再結果
    ApplyTransform(R.Slot);
}

void UPlantSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    SweepAccum += DeltaTime;
    if (SweepAccum < 1.f) { SC_DECISION_CHANGE(ItemExit, "UPlantSubsystem::Tick", false, "SweepAccum_1_f", TEXT("")); return; }
    const float Dt = SweepAccum;
    SweepAccum = 0.f;

    AVoxelWorldActor* VW = GetVoxelWorld();
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    for (int32 i = 0; i < Plants.Num(); ++i)
    {
        FPlant& P = Plants[i];
        if (!P.bAlive) { SC_EXIT(ItemExit, "UPlantSubsystem::Tick", "P_bAlive"); continue; }
        const FForageDef* Def = (P.Kind == KindWeed) ? nullptr : FForageRegistry::Find(P.Kind);
        // 腳下地表不再是該植物要的材質（被挖走、被覆蓋）就消失；查不到資料的採集植物也清掉
        if (P.Kind != KindWeed && !Def) { SC_EXIT(ItemExit, "UPlantSubsystem::Tick", "P_Kind_KindWeed_Def"); RemoveSlot(i); continue; }
        if (TW)
        {
            const EMaterialType Need = Def ? Def->GrowOn : EMaterialType::Grass;
            if (TW->GetTile(P.Tile.X, P.Tile.Y, P.Tile.Z) != Need) { SC_EXIT(ItemExit, "UPlantSubsystem::Tick", "TW_GetTile_P_Tile_X_P_Tile_Y_P_Tile_Z_Need"); RemoveSlot(i); continue; }
        }
        if (Def && !P.bRipe)
        {
            P.RegrowTimer += Dt;
            if (P.RegrowTimer >= Def->RespawnSeconds) { P.bRipe = true; P.RegrowTimer = 0.f; ApplyTransform(i); }
        }
    }
}

void UPlantSubsystem::Deinitialize()
{
    Plants.Reset(); FreeSlots.Reset(); TileToSlot.Reset(); ISM = nullptr;
    Super::Deinitialize();
}
