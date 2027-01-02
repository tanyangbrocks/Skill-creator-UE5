#include "ADebrisActor.h"
#include "DiagLog.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "WorldScale.h"
#include "ItemRegistry.h"
#include "ASkillCreatorCharacter.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "FCombatResolver.h"
#include "TerrainFracture.h"
#include "Materials/MaterialInstanceDynamic.h"

ADebrisActor::ADebrisActor()
{
    PrimaryActorTick.bCanEverTick = true;

    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    RootComponent = Mesh;

    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(
        TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (SphereMesh.Succeeded())
        Mesh->SetStaticMesh(SphereMesh.Object);
    // 碎塊造型（generate_scenery.py）；沒有時沿用上面的 Sphere
    static ConstructorHelpers::FObjectFinder<UStaticMesh> DebrisMesh(TEXT("/Game/Placed/SM_Debris.SM_Debris"));
    if (DebrisMesh.Succeeded())
        Mesh->SetStaticMesh(DebrisMesh.Object);

    Mesh->SetRelativeScale3D(FVector(0.15f));
    Mesh->SetSimulatePhysics(true);
    Mesh->SetCollisionProfileName(TEXT("PhysicsActor"));
    Mesh->SetLinearDamping(0.5f);
    Mesh->SetAngularDamping(1.0f);

    // 撿取偵測球（G-10）
    PickupSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
    PickupSphere->SetupAttachment(RootComponent);
    PickupSphere->SetSphereRadius(WorldScale::GeCm(1.5f));   // 1.5 格（原 3 tile＝19 cm），與掉落物撿取半徑一致
    PickupSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    PickupSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
}

void ADebrisActor::BeginPlay()
{
    Super::BeginPlay();
}

void ADebrisActor::Init(EItemId InId, int32 InCount)
{
    FragmentItemId = InId;
    FragmentCount  = FMath::Max(0, InCount);
    Age            = 0.f;
}

void ADebrisActor::LaunchImpulse(FVector VelocityCms)
{
    // bVelChange=true：直接設速度，不乘質量（碎塊質量不影響飛行視覺）
    Mesh->AddImpulse(VelocityCms, NAME_None, /*bVelChange=*/true);
}

void ADebrisActor::SetNewFaceInfo(int32 InNewFaces, int32 InTiles)
{
    if (InNewFaces <= 0 || InTiles <= 0) { SC_EXIT(RuntimeExit, "ADebrisActor::SetNewFaceInfo", "InNewFaces_0_InTiles_0"); return; }
    bHeat = true;
    HeatAge = 0.f;
    HeatWeight = FMath::Clamp(float(InNewFaces) / (6.f * float(InTiles)) * 3.f, 0.4f, 1.f);
}

void ADebrisActor::TickHeat(float DeltaTime)
{
    if (!bHeat || !Mesh) { SC_EXIT(RuntimeExit, "ADebrisActor::TickHeat", "bHeat_Mesh"); return; }
    static const TerrainFracture::FHeatStyle Style;   // 全材質共用的過渡外觀；之後有正式內部材質設計就換掉
    HeatAge += DeltaTime;
    const TerrainFracture::FHeatSample S = TerrainFracture::SampleHeat(Style, HeatAge);
    if (!HeatMid) HeatMid = Mesh->CreateAndSetMaterialInstanceDynamic(0);
    if (HeatMid)
    {
        // 基本形狀材質的「Color」參數；亮度 >1 近似自發光（正式版改用專用發光材質參數）
        const FLinearColor C = S.Color * (1.f + S.Intensity * HeatWeight);
        HeatMid->SetVectorParameterValue(TEXT("Color"), C);
    }
    if (S.bFinal) bHeat = false;   // 焦黑後不再更新
}

bool ADebrisActor::CanPickup(FVector PlayerWorldPos) const
{
    return FVector::DistSquared(GetActorLocation(), PlayerWorldPos) <= PickupRadius * PickupRadius;
}

void ADebrisActor::TickFlightImpact(float DeltaTime)
{
    HitLockout = FMath::Max(0.f, HitLockout - DeltaTime);
    const FVector Now = GetActorLocation();
    if (!bHasLastSample) { SC_EXIT(RuntimeExit, "ADebrisActor::TickFlightImpact", "bHasLastSample"); LastSampleLoc = Now; bHasLastSample = true; return; }
    const FVector Delta = Now - LastSampleLoc;
    LastSampleLoc = Now;
    if (HitLockout > 0.f || !Mesh || !Mesh->IsSimulatingPhysics()) { SC_EXIT(RuntimeExit, "ADebrisActor::TickFlightImpact", "HitLockout_0_f_Mesh_Mesh_IsSimulatingPhysics"); return; }
    AVoxelWorldActor* VWA = AVoxelWorldActor::FindInWorld(GetWorld());
    FTileWorld3D* TW = VWA ? VWA->GetTileWorld() : nullptr;
    if (!TW) { SC_EXIT(RuntimeExit, "ADebrisActor::TickFlightImpact", "TW"); return; }
    float Ratio = 1.f;
    if (FCombatResolver::ProbeFlyingBodyImpact(GetWorld(), *TW, Now, Delta, DeltaTime,
                                               GetMass() * FMath::Max(1, FragmentCount), nullptr, Ratio))
    {
        HitLockout = 0.5f;
        Mesh->SetPhysicsLinearVelocity(Mesh->GetPhysicsLinearVelocity() * Ratio);
    }
}

void ADebrisActor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    TickHeat(DeltaTime);   // 新裂面外觀（地形破裂碎塊才有）

    if (bBeingCarried)
    {
        // 跟隨攜帶者，懸浮在角色前方
        if (Carrier.IsValid())
        {
            FVector HoldPos = Carrier->GetActorLocation()
                + Carrier->GetActorForwardVector() * WorldScale::GeCm(0.75f)   // 前方 0.75 格（原 2 tile＝12 cm，在膠囊裡面）
                + FVector(0.f, 0.f, WorldScale::GeCm(0.25f));
            SetActorLocation(HoldPos);
        }
        SC_EXIT(RuntimeExit, "ADebrisActor::Tick", "bBeingCarried");
        return;  // 攜帶中不計 Age，也不自毀
    }

    TickFlightImpact(DeltaTime);

    Age += DeltaTime;
    if (Lifetime > 0.f && Age >= Lifetime)
        Destroy();
}

// ── G-10 IPhysicalPickable 實作 ───────────────────────────────────────────

FText ADebrisActor::GetPickupHintText() const
{
    if (FragmentItemId != EItemId::None)
    {
        const FText Name = FItemRegistry::Get(FragmentItemId).DisplayName;
        SC_EXIT(RuntimeExit, "ADebrisActor::GetPickupHintText", "FragmentItemId_EItemId_None");
        return FText::Format(NSLOCTEXT("Debris", "PickupHint", "G 拿取碎塊（{0}）"), Name);
    }
    return NSLOCTEXT("Debris", "PickupHintGeneric", "G 拿取碎塊");
}

void ADebrisActor::OnCarried(ASkillCreatorCharacter* InCarrier)
{
    bBeingCarried = true;
    Carrier       = InCarrier;
    // 停止 Chaos 物理，改由 Tick 手動跟隨
    if (Mesh) Mesh->SetSimulatePhysics(false);
    SetActorEnableCollision(false);
}

void ADebrisActor::OnReleased(FVector ThrowVelocityCms)
{
    bBeingCarried = false;
    Carrier       = nullptr;
    SetActorEnableCollision(true);
    // 恢復 Chaos 物理並給予投擲初速
    if (Mesh)
    {
        Mesh->SetSimulatePhysics(true);
        if (!ThrowVelocityCms.IsNearlyZero())
            Mesh->AddImpulse(ThrowVelocityCms * GetMass(), NAME_None, /*bVelChange=*/false);
    }
}
