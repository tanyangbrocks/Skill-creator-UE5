#include "ASandboxGameMode.h"
#include "ASkillCreatorCharacter.h"
#include "ASkillCreatorPlayerController.h"
#include "ASandboxHUD.h"
#include "ASandboxWaveSpawner.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavigationSystem.h"

static const float ArenaHalf = 1000.f; // 競技場半邊長 cm（總 2000x2000）
static const float WallH     = 400.f;  // 牆高 cm

ASandboxGameMode::ASandboxGameMode()
{
    DefaultPawnClass       = ASkillCreatorCharacter::StaticClass();
    PlayerControllerClass  = ASkillCreatorPlayerController::StaticClass();
    HUDClass               = ASandboxHUD::StaticClass();
}

void ASandboxGameMode::BeginPlay()
{
    Super::BeginPlay();
    SpawnArena();
    SpawnWaveSystem();
}

void ASandboxGameMode::SpawnWaveSystem()
{
    UWorld* W = GetWorld();
    if (!W) return;

    FActorSpawnParameters SP;
    SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    W->SpawnActor<ASandboxWaveSpawner>(ASandboxWaveSpawner::StaticClass(),
        FTransform::Identity, SP);
}

void ASandboxGameMode::SpawnArena()
{
    UWorld* W = GetWorld();
    if (!W) return;

    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (!Plane) return;

    // 地板（Plane 預設 100x100cm，scale 20x20 = 2000x2000cm）
    SpawnPlane(W, Plane,
        FVector(0.f, 0.f, 0.f),
        FRotator::ZeroRotator,
        FVector(ArenaHalf / 50.f, ArenaHalf / 50.f, 1.f));

    // 四面牆（垂直 Plane，scale x=Arena/50, y=WallH/50）
    const float WY = WallH / 2.f;
    // 北
    SpawnPlane(W, Plane,
        FVector(0.f,  ArenaHalf, WY),
        FRotator(90.f, 0.f, 0.f),
        FVector(ArenaHalf / 50.f, WallH / 50.f, 1.f));
    // 南
    SpawnPlane(W, Plane,
        FVector(0.f, -ArenaHalf, WY),
        FRotator(90.f, 0.f, 0.f),
        FVector(ArenaHalf / 50.f, WallH / 50.f, 1.f));
    // 東
    SpawnPlane(W, Plane,
        FVector( ArenaHalf, 0.f, WY),
        FRotator(90.f, 90.f, 0.f),
        FVector(ArenaHalf / 50.f, WallH / 50.f, 1.f));
    // 西
    SpawnPlane(W, Plane,
        FVector(-ArenaHalf, 0.f, WY),
        FRotator(90.f, 90.f, 0.f),
        FVector(ArenaHalf / 50.f, WallH / 50.f, 1.f));

    // NavMeshBoundsVolume（供 S-4 敵人 NavMesh AI 使用）
    FActorSpawnParameters SP;
    SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ANavMeshBoundsVolume* Nav = W->SpawnActor<ANavMeshBoundsVolume>(
        ANavMeshBoundsVolume::StaticClass(),
        FTransform(FVector(0.f, 0.f, WallH / 2.f)), SP);
    if (Nav)
    {
        Nav->GetRootComponent()->SetRelativeScale3D(
            FVector(ArenaHalf * 2.f / 100.f, ArenaHalf * 2.f / 100.f, WallH / 100.f));
        if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(W))
            NavSys->OnNavigationBoundsUpdated(Nav);
    }
}

AStaticMeshActor* ASandboxGameMode::SpawnPlane(UWorld* W, UStaticMesh* Mesh,
    const FVector& Loc, const FRotator& Rot, const FVector& Scale)
{
    FActorSpawnParameters SP;
    SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AStaticMeshActor* A = W->SpawnActor<AStaticMeshActor>(
        AStaticMeshActor::StaticClass(), FTransform(Rot, Loc), SP);
    if (A)
    {
        A->GetStaticMeshComponent()->SetStaticMesh(Mesh);
        A->GetStaticMeshComponent()->SetWorldScale3D(Scale);
        A->SetMobility(EComponentMobility::Static);
    }
    return A;
}
