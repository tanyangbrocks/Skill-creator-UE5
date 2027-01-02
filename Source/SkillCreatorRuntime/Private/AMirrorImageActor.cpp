#include "AMirrorImageActor.h"
#include "DiagLog.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "GridKnockbackMover.h"

AMirrorImageActor::AMirrorImageActor()
{
    PrimaryActorTick.bCanEverTick = true;
    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent = Root;
    SkelMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SkelMesh"));
    SkelMesh->SetupAttachment(Root);
    SkelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SkelMesh->SetVisibility(false);
    StaticMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StaticMesh"));
    StaticMesh->SetupAttachment(Root);
    StaticMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    StaticMesh->SetVisibility(false);
}

void AMirrorImageActor::Init(AActor* InSource, const FVector& OffsetCm, float LifetimeSec)
{
    Source = InSource;
    VoxelWorld = AVoxelWorldActor::FindInWorld(GetWorld());
    Offset = OffsetCm;
    SetLifeSpan(FMath::Max(0.1f, LifetimeSec));
    if (!InSource) { SC_EXIT(RuntimeExit, "AMirrorImageActor::Init", "InSource"); return; }

    if (USkeletalMeshComponent* Src = InSource->FindComponentByClass<USkeletalMeshComponent>())
    {
        if (USkeletalMesh* Asset = Src->GetSkeletalMeshAsset())
        {
            SkelMesh->SetSkeletalMeshAsset(Asset);
            for (int32 i = 0; i < Src->GetNumMaterials(); ++i)
                SkelMesh->SetMaterial(i, Src->GetMaterial(i));
            SkelMesh->SetRelativeTransform(Src->GetRelativeTransform());
            SkelMesh->SetLeaderPoseComponent(Src);       // 動作完全同步
            SkelMesh->SetVisibility(true);
            SC_EXIT(RuntimeExit, "AMirrorImageActor::Init", "USkeletalMesh_Asset_Src_GetSkeletalMeshAsset");
            return;
        }
    }
    if (UStaticMeshComponent* SrcS = InSource->FindComponentByClass<UStaticMeshComponent>())
    {
        StaticMesh->SetStaticMesh(SrcS->GetStaticMesh());
        for (int32 i = 0; i < SrcS->GetNumMaterials(); ++i)
            StaticMesh->SetMaterial(i, SrcS->GetMaterial(i));
        StaticMesh->SetRelativeTransform(SrcS->GetRelativeTransform());
        StaticMesh->SetVisibility(true);
    }
}

void AMirrorImageActor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    AActor* S = Source.Get();
    if (!S) { SC_EXIT(RuntimeExit, "AMirrorImageActor::Tick", "S"); Destroy(); return; }
    const FVector Desired = S->GetActorLocation() + Offset;
    // 撞牆自行停住（不穿牆）：目標位置在固體方塊裡就留在原地，只更新朝向
    bool bBlocked = false;
    if (AVoxelWorldActor* VW = VoxelWorld.Get())
        if (FTileWorld3D* TW = VW->GetTileWorld())
            bBlocked = !KnockbackTilePassable(*TW, WorldScale::WorldToTile(Desired, TW->Height));
    if (bBlocked) SetActorRotation(S->GetActorRotation());
    else          SetActorLocationAndRotation(Desired, S->GetActorRotation());
}

bool AMirrorImageActor::TryRedirectAttack(UWorld* World, AActor* Target)
{
    if (!World || !Target) { SC_EXIT(RuntimeExit, "AMirrorImageActor::TryRedirectAttack", "World_Target"); return false; }
    AMirrorImageActor* Pick = nullptr;
    for (TActorIterator<AMirrorImageActor> It(World); It; ++It)
        if (It->Source.Get() == Target && !It->IsActorBeingDestroyed()) { SC_EXIT(RuntimeExit, "AMirrorImageActor::TryRedirectAttack", "It_Source_Get_Target_It_IsActorBeingDestroyed"); Pick = *It; break; }
    if (!Pick || FMath::FRand() >= 1.f / 3.f) { SC_EXIT(RuntimeExit, "AMirrorImageActor::TryRedirectAttack", "Pick_FMath_FRand_1_f_3_f"); return false; }
    Pick->Destroy();      // 假身被打到：消失（消失特效與本體不同，還沒有素材）
    return true;
}

int32 AMirrorImageActor::DestroyInRadius(UWorld* World, const FVector& Center, float RadiusCm, const AActor* IgnoreSource)
{
    if (!World) { SC_EXIT(RuntimeExit, "AMirrorImageActor::DestroyInRadius", "World"); return 0; }
    TArray<AMirrorImageActor*> Victims;
    for (TActorIterator<AMirrorImageActor> It(World); It; ++It)
        if (FVector::Dist(It->GetActorLocation(), Center) <= RadiusCm && (!IgnoreSource || It->Source.Get() != IgnoreSource)) Victims.Add(*It);
    for (AMirrorImageActor* A : Victims) A->Destroy();
    return Victims.Num();
}

