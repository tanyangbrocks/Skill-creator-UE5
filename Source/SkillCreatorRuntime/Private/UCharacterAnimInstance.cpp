#include "UCharacterAnimInstance.h"
#include "ActionDef.h"
#include "GripData.h"
#include "UGameAssetRegistry.h"
#include "UHeldItemComponent.h"
#include "ASkillCreatorCharacter.h"
#include "WorldScale.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"

void UCharacterAnimInstance::NativeUpdateAnimation(float Dt)
{
    Super::NativeUpdateAnimation(Dt);
    ACharacter* C = Cast<ACharacter>(TryGetPawnOwner());
    if (!C) return;
    const FVector V = C->GetVelocity();
    Speed = FVector(V.X, V.Y, 0.f).Size();
    SpeedRatio = Speed / FMath::Max(1.f, WorldScale::WalkSpeedCm);
    if (const UCharacterMovementComponent* M = C->GetCharacterMovement()) bIsFalling = M->IsFalling();
    if (const ASkillCreatorCharacter* P = Cast<ASkillCreatorCharacter>(C))
    {
        bIsCrouching = P->IsCrouching(); bIsFlying = P->IsFlying(); bIsSuperSprinting = P->IsSuperSprinting();
        bIsSprinting = P->MovementState == EPlayerMovementState::Sprinting || bIsSuperSprinting;
        bIsGuarding = P->IsGuarding(); bIsRolling = P->IsRolling(); bIsSliding = P->IsSliding(); bIsCarrying = P->IsCarrying();
        bIsDead = !P->IsAliveChar();
    }
    // 手持
    bHasHeldItem = false; HoldPose = Grip::BareHandPose(); WeaponClass = TEXT("none"); OffHandIKAlpha = 0.f;
    if (const UHeldItemComponent* H = C->FindComponentByClass<UHeldItemComponent>())
    {
        bHasHeldItem = H->GetHeldItem() != EItemId::None;
        HoldPose = H->GetHoldPose();
        WeaponClass = bHasHeldItem ? H->GetGrip().Id : FName(TEXT("none"));
        FTransform World;
        if (H->GetOffHandIKTarget(World))
        {
            const FTransform CS = World.GetRelativeTransform(GetSkelMeshComponent()->GetComponentTransform());   // 世界 → 元件空間
            OffHandIKLocation = CS.GetLocation(); OffHandIKRotation = CS.Rotator(); OffHandIKAlpha = 1.f;
        }
    }
    bActionPlaying = CurrentMontage != nullptr && Montage_IsPlaying(CurrentMontage);
    if (!bActionPlaying) CurrentAction = NAME_None;
}

UAnimSequence* UCharacterAnimInstance::ResolveSequence(FName ActionId, const Action::FActionDef*& OutDef) const
{
    OutDef = Action::FindForWeapon(ActionId, WeaponClass);
    if (!OutDef || OutDef->AnimKey.IsNone()) return nullptr;
    const UGameAssetRegistry* Reg = UGameAssetRegistry::Get();
    return Reg ? Reg->ResolvePlayerAnim(OutDef->AnimKey) : nullptr;   // 登記表沒有＝還沒有這個動畫
}

bool UCharacterAnimInstance::HasAnimFor(FName ActionId) const
{
    const Action::FActionDef* D = nullptr;
    return ResolveSequence(ActionId, D) != nullptr;
}

float UCharacterAnimInstance::GetActionPositionRatio() const
{
    if (!CurrentMontage) return 0.f;
    const float Len = CurrentMontage->GetPlayLength();
    return Len > KINDA_SMALL_NUMBER ? FMath::Clamp(Montage_GetPosition(CurrentMontage) / Len, 0.f, 1.f) : 0.f;
}

float UCharacterAnimInstance::GetActionBlendWeight() const
{
    if (!CurrentMontage) return 0.f;
    const FAnimMontageInstance* Inst = GetActiveInstanceForMontage(CurrentMontage);
    return Inst ? Inst->GetWeight() : 0.f;
}

bool UCharacterAnimInstance::PlayAction(FName ActionId, float PlayRateMul)
{
    const Action::FActionDef* D = nullptr;
    UAnimSequence* Seq = ResolveSequence(ActionId, D);
    if (!Seq || !D) return false;
    UAnimMontage* M = PlaySlotAnimationAsDynamicMontage(Seq, Action::SlotName(D->Slot), D->BlendIn, D->BlendOut, D->PlayRate * FMath::Max(0.05f, PlayRateMul));
    if (!M) return false;
    CurrentMontage = M;
    CurrentAction = ActionId;
    FOnMontageEnded End;
    End.BindUObject(this, &UCharacterAnimInstance::OnMontageEnded);
    Montage_SetEndDelegate(End, M);
    return true;
}

void UCharacterAnimInstance::StopAction(FName ActionId, float BlendOutOverride)
{
    if (!CurrentMontage || (!ActionId.IsNone() && ActionId != CurrentAction)) return;
    Montage_Stop(BlendOutOverride >= 0.f ? BlendOutOverride : 0.15f, CurrentMontage);
}

bool UCharacterAnimInstance::IsActionPlaying(FName ActionId) const
{
    if (!CurrentMontage || !Montage_IsPlaying(CurrentMontage)) return false;
    return ActionId.IsNone() || ActionId == CurrentAction;
}

void UCharacterAnimInstance::OnMontageEnded(UAnimMontage* Montage, bool /*bInterrupted*/)
{
    if (Montage == CurrentMontage) { CurrentMontage = nullptr; CurrentAction = NAME_None; }
}
