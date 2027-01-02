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
#include "DiagLog.h"

void UCharacterAnimInstance::NativeUpdateAnimation(float Dt)
{
    Super::NativeUpdateAnimation(Dt);
    ACharacter* C = Cast<ACharacter>(TryGetPawnOwner());
    if (!C) { SC_DECISION_CHANGE(CharacterExit, "UCharacterAnimInstance::NativeUpdateAnimation", false, "C", TEXT("")); return; }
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
    // 瞄準偏移：只有玩家有準心；身體偏移（BodyYawOffset＝身體相對鏡頭轉了多少）取負就是「準心相對身體」
    {
        float TargetYaw = 0.f, TargetPitch = 0.f, TargetAlpha = 0.f;
        if (const ASkillCreatorCharacter* P = Cast<ASkillCreatorCharacter>(C))
        {
            if (P->IsAliveChar() && P->Controller && !P->IsSleeping())
            {
                TargetPitch = FRotator::NormalizeAxis(P->GetControlRotation().Pitch);
                TargetYaw   = -P->GetBodyYawOffset();
                const bool bBlock = bIsRolling || bIsSliding || bIsFlying || (CurrentMontage && CurrentMontage->IsValidLowLevel() && bActionPlaying && CurrentAction != FName(TEXT("stop_run")) && CurrentAction != FName(TEXT("stop_walk")));
                TargetAlpha = bBlock ? 0.f : 1.f;
            }
        }
        static const float YawLimit = 90.f, PitchLimit = 80.f;
        TargetYaw = FMath::Clamp(TargetYaw, -YawLimit, YawLimit); TargetPitch = FMath::Clamp(TargetPitch, -PitchLimit, PitchLimit);
        AimYaw = FMath::FInterpTo(AimYaw, TargetYaw, Dt, 14.f);
        AimPitch = FMath::FInterpTo(AimPitch, TargetPitch, Dt, 14.f);
        AimAlpha = FMath::FInterpTo(AimAlpha, TargetAlpha, Dt, 8.f);
        AimDiagLast += Dt;
        if (AimDiagLast > 3.f && (FMath::Abs(AimYaw) > 1.f || FMath::Abs(AimPitch) > 1.f))
        { AimDiagLast = 0.f; SC_DIAG(AimDiag, Info, TEXT("AimYaw=%.1f AimPitch=%.1f AimAlpha=%.2f 動作=%s 播放中=%d"), AimYaw, AimPitch, AimAlpha, *CurrentAction.ToString(), bActionPlaying); }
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
    if (!OutDef || OutDef->AnimKey.IsNone()) { SC_DECISION_CHANGE(CharacterExit, "UCharacterAnimInstance::ResolveSequence", false, "OutDef_OutDef_AnimKey_IsNone", TEXT("")); return nullptr; }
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
    if (!CurrentMontage) { SC_DECISION_CHANGE(CharacterExit, "UCharacterAnimInstance::GetActionPositionRatio", false, "CurrentMontage", TEXT("")); return 0.f; }
    const float Len = CurrentMontage->GetPlayLength();
    return Len > KINDA_SMALL_NUMBER ? FMath::Clamp(Montage_GetPosition(CurrentMontage) / Len, 0.f, 1.f) : 0.f;
}

float UCharacterAnimInstance::GetActionBlendWeight() const
{
    if (!CurrentMontage) { SC_DECISION_CHANGE(CharacterExit, "UCharacterAnimInstance::GetActionBlendWeight", false, "CurrentMontage", TEXT("")); return 0.f; }
    const FAnimMontageInstance* Inst = GetActiveInstanceForMontage(CurrentMontage);
    return Inst ? Inst->GetWeight() : 0.f;
}

bool UCharacterAnimInstance::PlayAction(FName ActionId, float PlayRateMul)
{
    const Action::FActionDef* D = nullptr;
    UAnimSequence* Seq = ResolveSequence(ActionId, D);
    if (!Seq || !D) { SC_DECISION_CHANGE(CharacterExit, "UCharacterAnimInstance::PlayAction", false, "Seq_D", TEXT("")); return false; }
    UAnimMontage* M = PlaySlotAnimationAsDynamicMontage(Seq, Action::SlotName(D->Slot), D->BlendIn, D->BlendOut, D->PlayRate * FMath::Max(0.05f, PlayRateMul));
    if (!M) { SC_DECISION_CHANGE(CharacterExit, "UCharacterAnimInstance::PlayAction", false, "M", TEXT("")); return false; }
    CurrentMontage = M;
    CurrentAction = ActionId;
    FOnMontageEnded End;
    End.BindUObject(this, &UCharacterAnimInstance::OnMontageEnded);
    Montage_SetEndDelegate(End, M);
    return true;
}

void UCharacterAnimInstance::StopAction(FName ActionId, float BlendOutOverride)
{
    if (!CurrentMontage || (!ActionId.IsNone() && ActionId != CurrentAction)) { SC_DECISION_CHANGE(CharacterExit, "UCharacterAnimInstance::StopAction", false, "CurrentMontage_ActionId_IsNone_ActionId_CurrentAction", TEXT("")); return; }
    Montage_Stop(BlendOutOverride >= 0.f ? BlendOutOverride : 0.15f, CurrentMontage);
}

float UCharacterAnimInstance::GetActionLengthSec(FName ActionId) const
{
    const Action::FActionDef* D = nullptr;
    const UAnimSequence* Seq = ResolveSequence(ActionId, D);
    if (!Seq || !D) { SC_DECISION_CHANGE(CharacterExit, "UCharacterAnimInstance::GetActionLengthSec", false, "Seq_D", TEXT("")); return 0.f; }
    return Seq->GetPlayLength() / FMath::Max(0.05f, D->PlayRate);
}

bool UCharacterAnimInstance::IsActionPlaying(FName ActionId) const
{
    if (!CurrentMontage || !Montage_IsPlaying(CurrentMontage)) { SC_DECISION_CHANGE(CharacterExit, "UCharacterAnimInstance::IsActionPlaying", false, "CurrentMontage_Montage_IsPlaying_CurrentMontage", TEXT("")); return false; }
    return ActionId.IsNone() || ActionId == CurrentAction;
}

void UCharacterAnimInstance::OnMontageEnded(UAnimMontage* Montage, bool /*bInterrupted*/)
{
    if (Montage == CurrentMontage) { CurrentMontage = nullptr; CurrentAction = NAME_None; }
}
