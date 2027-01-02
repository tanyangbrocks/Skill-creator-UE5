#include "AForageEntity.h"
#include "DiagLog.h"
#include "CelestialFx.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "UDroppedItemManager.h"
#include "ForageDef.h"
#include "GridPos.h"
#include "WorldScale.h"
#include "Components/StaticMeshComponent.h"

AForageEntity::AForageEntity()
{
    PrimaryActorTick.bCanEverTick = true;
    MeshComp->SetCollisionProfileName(TEXT("OverlapAll"));

    // 佔位：雜草造型的草叢（有就用）；沒有專屬野莓叢模型（素材記錄表標「佔位」），之後換成 SM_Forage_BerryBush
    static ConstructorHelpers::FObjectFinder<UStaticMesh> BushFinder(TEXT("/Game/Decorations/SM_Weed_Grass.SM_Weed_Grass"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (BushFinder.Succeeded()) MeshComp->SetStaticMesh(BushFinder.Object);
    else if (SphereFinder.Succeeded()) MeshComp->SetStaticMesh(SphereFinder.Object);
    const float S = WorldScale::Units(0.7f) * WorldScale::TileSizeCm / 100.f;
    MeshComp->SetRelativeScale3D(FVector(S));
    MeshComp->SetRelativeLocation(FVector::ZeroVector);
}

void AForageEntity::ApplyRipeVisual()
{
    // 結果＝完整大小；空叢＝縮小到 40%（先用大小區分，之後換專屬模型與材質）
    const float S = WorldScale::Units(0.7f) * WorldScale::TileSizeCm / 100.f * (bRipe ? 1.f : 0.4f);
    MeshComp->SetRelativeScale3D(FVector(S));
}

void AForageEntity::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    const FForageDef* Def = FForageRegistry::Find(ForageId);
    AVoxelWorldActor* VW = CachedVoxelWorld.Get();
    if (VW)
        if (FTileWorld3D* TW = VW->GetTileWorld())
            if (Def && TW->GetTile(AnchorTile.X, AnchorTile.Y, AnchorTile.Z) != Def->GrowOn) { SC_EXIT(RuntimeExit, "AForageEntity::Tick", "Def_TW_GetTile_AnchorTile_X_AnchorTile_Y_AnchorTile_Z_De"); Destroy(); return; }

    if (!bRipe && Def)
    {
        RegrowTimer += DeltaTime;
        if (RegrowTimer >= Def->RespawnSeconds) { bRipe = true; RegrowTimer = 0.f; ApplyRipeVisual(); }
    }
}

void AForageEntity::Collect(APlayerController* Collector)
{
    const FForageDef* Def = FForageRegistry::Find(ForageId);
    if (!bRipe || !Def) { SC_EXIT(RuntimeExit, "AForageEntity::Collect", "bRipe_Def"); return; }
    FRandomStream ForageRng(FMath::Rand());
    if (UWorld* W = GetWorld())
        if (UDroppedItemManager* Mgr = W->GetSubsystem<UDroppedItemManager>())
            Mgr->SpawnDrop(Def->DropItem, CelestialFx::ScaleCount(FMath::RandRange(FMath::Max(1, Def->MinCount), FMath::Max(Def->MinCount, Def->MaxCount)), CelestialFx::Mul(this, TEXT("gather_drop")), ForageRng),
                           FGridPos(AnchorTile.X, AnchorTile.Y, AnchorTile.Z));
    bRipe = false; RegrowTimer = 0.f;
    ApplyRipeVisual();   // 不銷毀：留空叢，重生時間到再結果
}
