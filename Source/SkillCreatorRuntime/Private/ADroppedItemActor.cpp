#include "ADroppedItemActor.h"
#include "APhysicalItemActor.h"
#include "Components/StaticMeshComponent.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialType.h"
#include "WorldScale.h"
#include "ItemRegistry.h"
#include "UGameAssetRegistry.h"
#include "Engine/StaticMesh.h"
#include "UObject/Class.h"
#include "DiagLog.h"

ADroppedItemActor::ADroppedItemActor()
{
    PrimaryActorTick.bCanEverTick = true;

    MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    RootComponent = MeshComp;
    MeshComp->SetMobility(EComponentMobility::Movable);   // 會下落、要能移動
    MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ADroppedItemActor::Init(EItemId InId, int32 InCount)
{
    ItemId = InId;
    Count  = FMath::Max(1, InCount);
    Age    = 0.f;

    // 掉落物顯示該物品「實體物品」模型的縮小版（2026-12-27）：模型與實體物品共用同一個查找
    constexpr float DropScaleVsPhysical = 0.6f;   // 【我補的】掉落物是實體物品的 60% 大小
    bool bBasicShape = false;
    UStaticMesh* Mesh = APhysicalItemActor::ResolveItemDisplayMesh(InId, bBasicShape);
    if (Mesh)
    {
        MeshComp->SetStaticMesh(Mesh);
        const float Base = bBasicShape ? (6.25f * 1.5f / 100.f) : 1.f;   // 與 APhysicalItemActor::Init 相同的基準
        MeshComp->SetRelativeScale3D(FVector(Base * DropScaleVsPhysical));
    }
    // 2026-12-27 診斷（我們這邊加的）：記下掉落物用了哪個網格，方便對照「世界裡看不見」
    SC_DIAG(DropDiag, Info, TEXT("掉落物 item=%d ×%d 位置=(%.0f,%.0f,%.0f)公分 網格=%s 基本形狀=%d"),
        (int32)InId, Count, GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z,
        Mesh ? *Mesh->GetName() : TEXT("無"), bBasicShape ? 1 : 0);
}

bool ADroppedItemActor::CanPickup(FVector PlayerWorldPos) const
{
    const float DistSq = FVector::DistSquared(GetActorLocation(), PlayerWorldPos);
    const float R      = PickupRadius * 100.f;   // tile → cm
    return DistSq <= R * R;
}

void ADroppedItemActor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    Age += DeltaTime;
    if (IsExpired())
    {
        Destroy();
        SC_EXIT(ItemExit, "ADroppedItemActor::Tick", "IsExpired");
        return;
    }

    // J-12：重力落下邏輯（Godot DroppedItem.cs:13-35，FallInterval=0.18f）
    FallTimer += DeltaTime;
    constexpr float FallInterval = 0.18f;
    if (FallTimer >= FallInterval)
    {
        FallTimer -= FallInterval;
        if (CachedVoxelWorld)
        {
            if (FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld())
            {
                const FVector Loc   = GetActorLocation();
                const float TileSize = WorldScale::TileSizeCm;
                // 2026-12-27：改用 WorldToTile 換算（tile Y＝向下、UE Z＝向上，原本把 Z 直接當 tile Y 是錯的）
                const FGridPos T = WorldScale::WorldToTile(Loc, CachedVoxelWorld->WorldHeight);
                const int32 tx = T.X;
                const int32 ty = T.Y + 1;   // 正下方一格
                const int32 tz = T.Z;
                if (TW->GetTile(tx, ty, tz) == EMaterialType::Air)
                {
                    SetActorLocation(FVector(Loc.X, Loc.Y, Loc.Z - TileSize));
                }
            }
        }
    }
}
