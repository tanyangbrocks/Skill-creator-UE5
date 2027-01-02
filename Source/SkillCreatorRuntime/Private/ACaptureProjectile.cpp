#include "ACaptureProjectile.h"
#include "DiagLog.h"
#include "UCaptureSubsystem.h"
#include "ICapturable.h"
#include "ACritter.h"
#include "ABeastCharacter.h"
#include "ANPCCharacter.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialRegistry.h"
#include "WorldScale.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

ACaptureProjectile::ACaptureProjectile()
{
    PrimaryActorTick.bCanEverTick = true;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    RootComponent = Mesh;
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCastShadow(false);
    Mesh->SetWorldScale3D(FVector(WorldScale::GeCm(0.2f) / 100.f));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));   // 佔位外觀（素材記錄表 M30）
    if (Sphere.Succeeded()) Mesh->SetStaticMesh(Sphere.Object);
}

void ACaptureProjectile::Init(UCaptureSubsystem* InOwner, EItemId InItem, FName InDeviceId, AActor* InThrower, const FVector& V, float InRangeCm)
{
    Sys = InOwner; ItemId = InItem; DeviceId = InDeviceId; Thrower = InThrower; Velocity = V; RangeCm = InRangeCm; Start = GetActorLocation();
}

void ACaptureProjectile::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (bDone) { SC_EXIT(RuntimeExit, "ACaptureProjectile::Tick", "bDone"); return; }
    UCaptureSubsystem* S = Sys.Get();
    UWorld* W = GetWorld();
    if (!S || !W) { SC_EXIT(RuntimeExit, "ACaptureProjectile::Tick", "S_W"); Destroy(); return; }
    Age += DeltaTime;
    const FVector Prev = GetActorLocation();
    Velocity.Z -= WorldScale::GeCm(9.8f) * DeltaTime;   // 重力：9.8 格/秒²
    const FVector Next = Prev + Velocity * DeltaTime;

    // 命中判定：線段（上一幀→這一幀）到生物中心的距離 ≤ 半徑。候選＝獸、NPC、小生物（同時最多幾十隻，每幀掃一次可接受）
    AActor* Hit = nullptr; float BestT = TNumericLimits<float>::Max();
    auto Try = [&](AActor* A, float RadiusCm, float UpCm)
    {
        if (!A || A == Thrower.Get() || !CaptureUtil::AsCapturable(A)) { SC_EXIT(RuntimeExit, "ACaptureProjectile::Tick", "A_A_Thrower_Get_CaptureUtil_AsCapturable_A"); return; }
        const FVector C = A->GetActorLocation() + FVector(0.f, 0.f, UpCm);
        if (FMath::PointDistToSegment(C, Prev, Next) > RadiusCm) { SC_EXIT(RuntimeExit, "ACaptureProjectile::Tick", "FMath_PointDistToSegment_C_Prev_Next_RadiusCm"); return; }
        const float T = FVector::DistSquared(Prev, C);
        if (T < BestT) { BestT = T; Hit = A; }
    };
    for (TActorIterator<ABeastCharacter> It(W); It; ++It) Try(*It, WorldScale::GeCm(0.6f), WorldScale::GeCm(0.5f));
    for (TActorIterator<ANPCCharacter> It(W); It; ++It) Try(*It, WorldScale::GeCm(0.6f), WorldScale::GeCm(0.7f));
    for (TActorIterator<ACritter> It(W); It; ++It) Try(*It, It->GetBodyRadiusCm(), 0.f);
    if (Hit)
    {
        bDone = true;
        S->OnProjectileHit(DeviceId, ItemId, Thrower.Get(), Hit, Next);
        Destroy();
        SC_EXIT(RuntimeExit, "ACaptureProjectile::Tick", "Hit");
        return;
    }

    // 落空：碰到固體地形、射程用完或飛太久
    bool bLanded = false;
    if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(W))
        if (FTileWorld3D* TW = VW->GetTileWorld())
        {
            const FGridPos G = WorldScale::WorldToTile(Next, TW->Height);
            const EMaterialType M = TW->GetTile(G.X, G.Y, G.Z);
            if (M != EMaterialType::Air)
            {
                const EPhysicsCategory P = FMaterialRegistry::Get(M).Physics;
                bLanded = (P == EPhysicsCategory::Static || P == EPhysicsCategory::Powder);
            }
        }
    if (bLanded || Age > 4.f || FVector::DistSquared(Start, Next) > RangeCm * RangeCm)
    {
        bDone = true;
        S->OnProjectileMiss(DeviceId, ItemId, bLanded ? Prev : Next);
        Destroy();
        SC_EXIT(RuntimeExit, "ACaptureProjectile::Tick", "bLanded_Age_4_f_FVector_DistSquared_Start_Next_RangeCm_R");
        return;
    }
    SetActorLocation(Next);
}
