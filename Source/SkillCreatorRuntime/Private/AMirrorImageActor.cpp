#include "AMirrorImageActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/SkeletalMesh.h"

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
    Offset = OffsetCm;
    SetLifeSpan(FMath::Max(0.1f, LifetimeSec));
    if (!InSource) return;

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
    if (!S) { Destroy(); return; }
    SetActorLocationAndRotation(S->GetActorLocation() + Offset, S->GetActorRotation());
}
