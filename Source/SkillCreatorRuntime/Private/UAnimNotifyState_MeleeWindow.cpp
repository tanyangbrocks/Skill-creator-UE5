#include "UAnimNotifyState_MeleeWindow.h"
#include "ASkillCreatorCharacter.h"
#include "Components/SkeletalMeshComponent.h"

void UAnimNotifyState_MeleeWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
    Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
    if (ASkillCreatorCharacter* C = MeshComp ? Cast<ASkillCreatorCharacter>(MeshComp->GetOwner()) : nullptr)
        C->MeleeWindowBegin(BoneName, RadiusUnits, TotalDuration);
}

void UAnimNotifyState_MeleeWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
    Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);
    if (ASkillCreatorCharacter* C = MeshComp ? Cast<ASkillCreatorCharacter>(MeshComp->GetOwner()) : nullptr)
        C->MeleeWindowTick(FrameDeltaTime);
}

void UAnimNotifyState_MeleeWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
    Super::NotifyEnd(MeshComp, Animation, EventReference);
    if (ASkillCreatorCharacter* C = MeshComp ? Cast<ASkillCreatorCharacter>(MeshComp->GetOwner()) : nullptr)
        C->MeleeWindowEnd();
}
