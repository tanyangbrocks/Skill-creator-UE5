#include "ADroppedItemActor.h"
#include "Components/StaticMeshComponent.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialType.h"
#include "WorldScale.h"
#include "ItemRegistry.h"
#include "UGameAssetRegistry.h"
#include "Engine/StaticMesh.h"
#include "UObject/Class.h"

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

    // 2026-12-27：先前沒有指定網格，掉落物是空的、世界裡看不見。查找順序同 APhysicalItemActor::Init：
    // 素材登記表 → FItemData::MeshPath → 慣例路徑 /Game/Items/SM_{名稱} → 引擎基本形狀。
    const FItemData& Data = FItemRegistry::Get(InId);
    UStaticMesh* Mesh = nullptr;
    FString Name;
    if (const UEnum* E = StaticEnum<EItemId>())
    {
        Name = E->GetNameStringByValue((int64)InId);
        if (Name == TEXT("None")) Name.Reset();
    }
    if (!Name.IsEmpty())
    {
        if (const UGameAssetRegistry* Reg = UGameAssetRegistry::Get()) Mesh = Reg->ResolveItemMesh(FName(*Name));
    }
    if (!Mesh && !Data.MeshPath.IsNull()) Mesh = Cast<UStaticMesh>(Data.MeshPath.TryLoad());
    if (!Mesh && !Name.IsEmpty()) Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Items/SM_%s.SM_%s"), *Name, *Name));
    if (!Mesh) Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Mesh)
    {
        MeshComp->SetStaticMesh(Mesh);
        // 不論來源模型多大，縮到最長邊約 0.3 格（30 公分），免得太大或太小看不見
        const float Longest = FMath::Max(1.f, Mesh->GetBounds().BoxExtent.GetMax() * 2.f);
        MeshComp->SetRelativeScale3D(FVector(30.f / Longest));
        MeshComp->SetVisibility(true);
    }
    UE_LOG(LogTemp, Log, TEXT("[DropDiag] 掉落物 %s ×%d 位置=(%.0f,%.0f,%.0f)公分 網格=%s"),
        Name.IsEmpty() ? TEXT("?") : *Name, Count, GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z,
        Mesh ? *Mesh->GetName() : TEXT("無"));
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
