#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "ActionDef.h"
#include "UCharacterAnimInstance.generated.h"

class UAnimMontage;

// 角色動畫實例（路線 C，docs/plan-角色動作與手持.md 4.2、8.1；2026-12-31，未編譯未實測）。
// 玩家與 NPC 的動畫藍圖都以它當父類：C++ 每幀把遊戲狀態整理成變數，動畫藍圖的固定圖表（只做一次，做法見 docs/動作/動畫藍圖做法.md）讀這些變數；
// 所有「動作」（翻滾、揮砍、招手…）都用 PlayAction(動作 Id) 播，資料來自動作表（Action::FActionDef）＋素材登記表，不用再改圖表。
UCLASS(Blueprintable, Transient)
class SKILLCREATORRUNTIME_API UCharacterAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    // ── 給動畫藍圖讀的變數 ──
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") float Speed = 0.f;            // 水平速度（cm/s）
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") float SpeedRatio = 0.f;       // Speed ÷ 基礎步行速度（0＝停、1＝走、2＝疾跑、4＝超速）
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") bool bIsFalling = false;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") bool bIsCrouching = false;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") bool bIsFlying = false;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") bool bIsSprinting = false;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") bool bIsSuperSprinting = false;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") bool bIsGuarding = false;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") bool bIsRolling = false;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") bool bIsSliding = false;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") bool bIsCarrying = false;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Locomotion") bool bIsDead = false;
    // ── 瞄準偏移（2027-01-02）：頭、脊椎跟著準心 ──
    // AimYaw：準心（鏡頭）相對身體的左右角度（度，正＝準心在身體右側；已限制在 ±AimYawLimit）。身體落後鏡頭時，這段差距交給脊椎與頭補上
    // AimPitch：準心上下角度（度，正＝往上看）。AimAlpha：0＝不套（死亡、翻滾、滑行、飛行、睡覺、播其他全身動作）～1＝全套
    UPROPERTY(BlueprintReadOnly, Category="Anim|Aim") float AimYaw = 0.f;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Aim") float AimPitch = 0.f;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Aim") float AimAlpha = 0.f;
    // ── 手持 ──
    UPROPERTY(BlueprintReadOnly, Category="Anim|Held") bool bHasHeldItem = false;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Held") FName HoldPose;        // hold_1h_blade、hold_2h_pole、hold_shield…（none＝空手）
    UPROPERTY(BlueprintReadOnly, Category="Anim|Held") FName WeaponClass;     // sword、axe…（none＝空手）
    // 雙手武器的另一隻手：動畫藍圖的雙骨 IK 用（元件空間座標；Alpha＝0 時不套）
    UPROPERTY(BlueprintReadOnly, Category="Anim|Held") float OffHandIKAlpha = 0.f;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Held") FVector OffHandIKLocation = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="Anim|Held") FRotator OffHandIKRotation = FRotator::ZeroRotator;
    // ── 動作 ──
    UPROPERTY(BlueprintReadOnly, Category="Anim|Action") FName CurrentAction;     // 正在播的動作 Id（沒有＝None）
    UPROPERTY(BlueprintReadOnly, Category="Anim|Action") bool bActionPlaying = false;

    // 播動作（資料驅動）：回傳 false＝動作表沒有、或素材登記表還沒登記動畫（呼叫端應退回舊做法或略過）
    UFUNCTION(BlueprintCallable, Category="Anim|Action") bool PlayAction(FName ActionId, float PlayRateMul = 1.f);
    UFUNCTION(BlueprintCallable, Category="Anim|Action") void StopAction(FName ActionId, float BlendOutOverride = -1.f);
    UFUNCTION(BlueprintPure, Category="Anim|Action") bool IsActionPlaying(FName ActionId = NAME_None) const;
    // 動作有沒有可播的動畫（不實際播）：判斷「要不要退回舊做法」用
    UFUNCTION(BlueprintPure, Category="Anim|Action") bool HasAnimFor(FName ActionId) const;
    // 動作以原速播一次要幾秒（動畫長度 ÷ 動作表的 PlayRate）；沒有動畫回 0。採掘揮動速率依採掘秒數調整時用
    UFUNCTION(BlueprintPure, Category="Anim|Action") float GetActionLengthSec(FName ActionId) const;
    // 目前動作的播放進度（0~1）與混合權重（0~1；淡出時遞減）。轉身動作結束時，角色程式靠它把動畫自帶的旋轉換成網格朝向，避免彈回去
    UFUNCTION(BlueprintPure, Category="Anim|Action") float GetActionPositionRatio() const;
    UFUNCTION(BlueprintPure, Category="Anim|Action") float GetActionBlendWeight() const;

    virtual void NativeUpdateAnimation(float DeltaSeconds) override;

private:
    float AimDiagLast = 0.f;
    class UAnimSequence* ResolveSequence(FName ActionId, const Action::FActionDef*& OutDef) const;
    void OnMontageEnded(UAnimMontage* Montage, bool bInterrupted);
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> CurrentMontage;
};
