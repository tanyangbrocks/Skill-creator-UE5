#include "UDroppedItemManager.h"
#include "DiagLog.h"
#include "CelestialFx.h"
#include "ADroppedItemActor.h"
#include "ADebrisActor.h"
#include "ASkillCreatorCharacter.h"
#include "MaterialRegistry.h"
#include "ItemDrop.h"
#include "WorldScale.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "Engine/World.h"

void UDroppedItemManager::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(&InWorld))
    {
        VW->OnExplosionComplete.AddUObject(this, &UDroppedItemManager::HandleExplodeComplete);
        VW->OnVoxelDestructionComplete.AddUObject(this, &UDroppedItemManager::HandleVoxelDestruction);
    }
}

void UDroppedItemManager::HandleExplodeComplete(FIntVector Center,
                                                 const FMaterialCountMap& DestroyedByMat)
{
    FDebrisParams P;
    P.Reason    = EDestroyReason::Explosion;
    P.Intensity = 1.f;
    P.Direction = FVector::ZeroVector;
    for (const auto& [Mat, Count] : DestroyedByMat)
        SpawnDebris(Center, Mat, Count, P);
}

void UDroppedItemManager::HandleVoxelDestruction(FIntVector Center,
                                                  const FMaterialCountMap& DestroyedByMat,
                                                  EDestroyReason Reason, float Intensity, FVector SlashDir)
{
    FDebrisParams P;
    P.Reason    = Reason;
    P.Intensity = Intensity;
    P.Direction = SlashDir;
    for (const auto& [Mat, Count] : DestroyedByMat)
        SpawnDebris(Center, Mat, Count, P);
}

ADroppedItemActor* UDroppedItemManager::SpawnDrop(EItemId ItemId, int32 Count, FGridPos WorldPos)
{
    UWorld* W = GetWorld();
    if (!W || ItemId == EItemId::None || Count <= 0) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnDrop", false, "W_ItemId_EItemId_None_Count_0", TEXT("")); return nullptr; }

    int32 WorldH = WorldScale::DefaultWorldHeight;
    if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W))
        WorldH = VW->WorldHeight;
    const FVector Location = WorldScale::TileToWorld(WorldPos, WorldH);

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    ADroppedItemActor* Drop = W->SpawnActor<ADroppedItemActor>(Location, FRotator::ZeroRotator, Params);
    if (!Drop) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnDrop", false, "Drop", TEXT("")); return nullptr; }

    Drop->Init(ItemId, Count);
    Drop->OnPickedUp = [this](ADroppedItemActor* D){ OnDropPickedUp(D); };
    // J-12：注入世界參照供重力 Tick 使用
    Drop->CachedVoxelWorld = AVoxelWorldActor::FindInWorld(W);
    ActiveDrops.Add(Drop);
    return Drop;
}

TArray<FItemStack> UDroppedItemManager::TryPickupAll(ASkillCreatorCharacter* Player)
{
    TArray<FItemStack> Picked;
    if (!Player) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::TryPickupAll", false, "Player", TEXT("")); return Picked; }

    const FVector PPos = Player->GetActorLocation();

    // 靜態掉落物
    for (int32 i = ActiveDrops.Num() - 1; i >= 0; --i)
    {
        ADroppedItemActor* Drop = ActiveDrops[i];
        if (!IsValid(Drop)) { SC_EXIT(ItemExit, "UDroppedItemManager::TryPickupAll", "IsValid_Drop"); ActiveDrops.RemoveAt(i); continue; }
        if (Drop->CanPickup(PPos))
        {
            Picked.Add(FItemStack(Drop->ItemId, Drop->Count));
            ActiveDrops.RemoveAt(i);
            Drop->Destroy();
        }
    }

    // 物理碎塊
    for (int32 i = ActiveDebris.Num() - 1; i >= 0; --i)
    {
        ADebrisActor* D = ActiveDebris[i];
        if (!IsValid(D)) { SC_EXIT(ItemExit, "UDroppedItemManager::TryPickupAll", "IsValid_D"); ActiveDebris.RemoveAt(i); continue; }
        if (D->CanPickup(PPos))
        {
            if (D->FragmentCount > 0 && D->FragmentItemId != EItemId::None)
                Picked.Add(FItemStack(D->FragmentItemId, D->FragmentCount));
            ActiveDebris.RemoveAt(i);
            D->Destroy();
        }
    }

    return Picked;
}

void UDroppedItemManager::Clear()
{
    for (ADroppedItemActor* Drop : ActiveDrops)
        if (IsValid(Drop)) Drop->Destroy();
    ActiveDrops.Empty();

    for (ADebrisActor* D : ActiveDebris)
        if (IsValid(D)) D->Destroy();
    ActiveDebris.Empty();
}

void UDroppedItemManager::SpawnForReason(int32 x, int32 y, int32 z,
                                          EMaterialType OldMat, EDestroyReason Reason)
{
    switch (Reason)
    {
    case EDestroyReason::Explosion:
    case EDestroyReason::ShapeMining:
        // Explosion：由 OnExplodeComplete 聚合後呼叫 SpawnDebris，per-tile 跳過
        // ShapeMining：由呼叫端批次處理
        return;

    case EDestroyReason::Slash:
    case EDestroyReason::Crush:
    {
        // 走 SpawnDebris；單 tile (count=1) 低於 threshold=13，通常不產碎塊
        // 移除舊有的錯誤行為（slash 不應給方塊掉落）
        FDebrisParams P;
        P.Reason    = Reason;
        P.Intensity = 1.f;
        SpawnDebris(FIntVector(x, y, z), OldMat, 1, P);
        return;
    }

    case EDestroyReason::Mining:
        break;  // 走下方材質預設掉落表
    }

    FRandomStream Rng;
    Rng.Initialize(FMath::Rand());
    const FGridPos Pos(x, y, z);
    for (const FItemDrop& D : FMaterialRegistry::GetDefaultDrops(OldMat))
        if (D.ItemId != EItemId::None && Rng.FRand() <= D.Chance)
            SpawnDrop(D.ItemId, CelestialFx::ScaleCount(Rng.RandRange(D.MinCount, D.MaxCount), Reason == EDestroyReason::Mining ? CelestialFx::Mul(this, TEXT("gather_drop")) : 1.f, Rng), Pos);   // 星恩：豐饒祝福（採礦也算採集）
}

void UDroppedItemManager::SpawnDebris(FIntVector Center, EMaterialType Mat,
                                       int32 TileCount, const FDebrisParams& Params)
{
    // 碎片公式：docs/plan-debris-fragment.md §四
    // 1 材質單位＝邊長 1 格的立方體（2026-12-29 你決定以格為單位，其它不變；Grain 6＝216 tile，隨 Grain 縮放）。
    // 舊定義是 11/16 格（Grain 16 的 11³＝1331 tile，Godot 時代以半徑 5 挖掘範圍為基準）
    const float UnitSide       = WorldScale::Units(1.f);
    const float TilesPerUnit   = UnitSide * UnitSide * UnitSide;
    const float ThresholdTiles = TilesPerUnit * 0.01f;   // 1%

    // 臨時脆性覆蓋（脆裂等反應）：先取走這批被破壞格的平均倍率（即使碎塊量不夠也要清掉紀錄）
    float BrittlenessMul = 1.f;
    if (UWorld* BW = GetWorld())
        if (AVoxelWorldActor* BVW = AVoxelWorldActor::FindInWorld(BW))
            if (FTileWorld3D* BTW = BVW->GetTileWorld())
                BrittlenessMul = BTW->ConsumeBrittlenessMul(Mat);

    if (TileCount < ThresholdTiles) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnDebris", false, "TileCount_ThresholdTiles", TEXT("")); return; }

    EItemId FragId = FMaterialRegistry::GetFragmentItem(Mat);
    if (FragId == EItemId::None) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnDebris", false, "FragId_EItemId_None", TEXT("")); return; }

    const float Brittleness = FMaterialRegistry::GetBrittleness(Mat) * BrittlenessMul;
    const float Units       = (float)TileCount / TilesPerUnit;

    float BaseRate   = 0.f;
    float AngleFactor = 1.f;
    switch (Params.Reason)
    {
    case EDestroyReason::Mining:
    case EDestroyReason::ShapeMining:
        BaseRate = 100.f;
        break;
    case EDestroyReason::Explosion:
        BaseRate = FMath::RandRange(20.f, 80.f);
        break;
    case EDestroyReason::Slash:
        BaseRate = FMath::RandRange(30.f, 70.f);
        if (!Params.Direction.IsNearlyZero())
        {
            // 垂直入射（CosAngle≈1）→ 切乾淨=0.7；斜角（CosAngle≈0）→ 碎更多=1.3
            const float CosAngle = FMath::Abs(
                FVector::DotProduct(Params.Direction.GetSafeNormal(), FVector::UpVector));
            AngleFactor = FMath::Lerp(1.3f, 0.7f, CosAngle);
        }
        break;
    case EDestroyReason::Crush:
        BaseRate = FMath::RandRange(50.f, 100.f);
        break;
    }

    const int32 Count = FMath::RoundToInt(Units * BaseRate * Params.Intensity * Brittleness * AngleFactor);
    if (Count <= 0) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnDebris", false, "Count_0", TEXT("")); return; }

    UWorld* W = GetWorld();
    if (!W) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnDebris", false, "W", TEXT("")); return; }

    int32 WorldH = WorldScale::DefaultWorldHeight;
    if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W))
        WorldH = VW->WorldHeight;

    const FVector WorldPos = WorldScale::TileToWorld(FGridPos(Center.X, Center.Y, Center.Z), WorldH);

    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    ADebrisActor* Debris = W->SpawnActor<ADebrisActor>(WorldPos, FRotator::ZeroRotator, SpawnParams);
    if (!Debris) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnDebris", false, "Debris", TEXT("")); return; }

    Debris->Init(FragId, Count);

    // 衝量方向：有明確方向（斬擊/碾壓）→ 反彈帶上揚；無方向（爆炸）→ 隨機外擴
    FVector ImpulseDir;
    if (!Params.Direction.IsNearlyZero())
        ImpulseDir = (-Params.Direction + FVector(0.f, 0.f, 0.5f)).GetSafeNormal();
    else
        ImpulseDir = FVector(FMath::RandRange(-1.f, 1.f),
                             FMath::RandRange(-1.f, 1.f),
                             FMath::RandRange(0.3f, 1.f)).GetSafeNormal();

    Debris->LaunchImpulse(ImpulseDir * (400.f * Params.Intensity));

    ActiveDebris.Add(Debris);
}

bool UDroppedItemManager::SpawnFragmentDebris(const TerrainFracture::FFragment& F, const TerrainFracture::FFormDef& Form,
                                              const TerrainFracture::FImpact& Impact, float BrittlenessMul)
{
    // 碎片公式（docs/plan-debris-fragment.md §四；材質單位＝1 格，其它不變）：每塊各自套用，亂數與四捨五入保留
    const float UnitSide     = WorldScale::Units(1.f);
    const float TilesPerUnit = UnitSide * UnitSide * UnitSide;
    const int32 TileCount    = F.Tiles.Num();
    if (TileCount < TilesPerUnit * 0.01f) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnFragmentDebris", false, "TileCount_TilesPerUnit_0_01f", TEXT("")); return false; }

    const EItemId FragId = FMaterialRegistry::GetFragmentItem(F.Mat);
    if (FragId == EItemId::None) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnFragmentDebris", false, "FragId_EItemId_None", TEXT("")); return false; }

    float AngleFactor = 1.f;
    if (Form.Id == TerrainFracture::FFormRegistry::Slash() && !Impact.Direction.IsNearlyZero())
    {
        // 垂直入射（沿豎直方向）→ 切乾淨 0.7；斜角 → 碎更多 1.3（與舊斬擊公式一致；上＝-Y）
        const float CosAngle = FMath::Abs(FVector::DotProduct(Impact.Direction.GetSafeNormal(), FVector(0.f, -1.f, 0.f)));
        AngleFactor = FMath::Lerp(1.3f, 0.7f, CosAngle);
    }
    const float Brittleness = FMaterialRegistry::GetBrittleness(F.Mat) * BrittlenessMul;
    const float BaseRate    = FMath::RandRange(Form.BaseRateMin, Form.BaseRateMax);
    const int32 Count = FMath::RoundToInt((float(TileCount) / TilesPerUnit) * BaseRate * Brittleness * AngleFactor);
    if (Count <= 0) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnFragmentDebris", false, "Count_0", TEXT("")); return false; }

    UWorld* W = GetWorld();
    if (!W) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnFragmentDebris", false, "W", TEXT("")); return false; }
    int32 WorldH = WorldScale::DefaultWorldHeight;
    if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W)) WorldH = VW->WorldHeight;

    // 全場上限：超過時最舊的先消失
    while (ActiveDebris.Num() >= MaxActiveDebris)
    {
        if (IsValid(ActiveDebris[0])) ActiveDebris[0]->Destroy();
        ActiveDebris.RemoveAt(0);
    }

    FActorSpawnParameters SP;
    SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FVector Pos = WorldScale::TileToWorld(F.Centroid.X, F.Centroid.Y, F.Centroid.Z, WorldH);
    ADebrisActor* Debris = W->SpawnActor<ADebrisActor>(Pos, FRotator::ZeroRotator, SP);
    if (!Debris) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnFragmentDebris", false, "Debris", TEXT("")); return false; }
    Debris->Init(FragId, Count);
    Debris->SetNewFaceInfo(F.NewFaceCount, TileCount);   // 新裂面外觀（plan §九）

    // 速度：格/秒（tile 座標軸，Y 向下）→ UE 世界 cm/s（X→X、Z→Y、-Y→Z）
    const FVector V = F.Velocity;
    Debris->LaunchImpulse(FVector(V.X, V.Z, -V.Y) * WorldScale::GeCm(1.f));
    ActiveDebris.Add(Debris);
    return true;
}

void UDroppedItemManager::OnDropPickedUp(ADroppedItemActor* Drop)
{
    ActiveDrops.Remove(Drop);
}

void UDroppedItemManager::SpawnFragments(FGridPos Center, EMaterialType Mat,
                                          int32 TileCount, EDestroyReason Reason)
{
    // J-11（舊介面）：生成靜態 Fragment 掉落物（無物理飛行），保留相容
    EItemId FragId = FMaterialRegistry::GetFragmentItem(Mat);
    if (FragId == EItemId::None) { SC_DECISION_CHANGE(ItemExit, "UDroppedItemManager::SpawnFragments", false, "FragId_EItemId_None", TEXT("")); return; }

    const float Units = (float)TileCount / 1331.f;  // 1 unit = 11³ = 1331 tiles
    int32 Count = 0;
    if (Reason == EDestroyReason::Mining || Reason == EDestroyReason::ShapeMining)
        Count = FMath::RoundToInt(Units * 100.f);
    else if (Reason == EDestroyReason::Explosion)
        Count = FMath::RoundToInt(Units * FMath::RandRange(20.f, 80.f));

    if (Count > 0)
        SpawnDrop(FragId, Count, Center);
}
