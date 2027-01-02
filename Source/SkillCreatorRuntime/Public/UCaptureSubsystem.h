#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ItemId.h"
#include "CaptureModel.h"
#include "UCaptureSubsystem.generated.h"

class ASkillCreatorCharacter;
class ACaptureProjectile;
class ICapturable;

// 捕捉流程（2027-01-02；docs/plan-生物捕捉系統.md §四、§五）：丟出捕捉道具 → 命中 → 判定 → 三次搖晃 → 成功（進眷屬空間）或失敗。
// 規則（門檻、曲線、加成、狀態倍率）在 CaptureModel.h；工具力（捕捉力／網力）經 ToolPowerAdapter 含裝備、天氣、狀態修飾。
// 只有玩家能丟；通緝系統接口：捕捉 NPC 時廣播 OnNpcCaptureAttempt（目擊者清單＋位置＋結果），這裡不處理通緝。
UCLASS()
class SKILLCREATORRUNTIME_API UCaptureSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UCaptureSubsystem, STATGROUP_Tickables); }
    virtual bool IsTickableInEditor() const override { return false; }

    // 丟出：空間已滿（提示、不消耗）→ false；否則消耗一個、生出投射物 → true
    bool Throw(ASkillCreatorCharacter* Thrower, int32 HotbarIdx, EItemId ItemId);
    void OnProjectileHit(FName DeviceId, EItemId ItemId, AActor* Thrower, AActor* Target, const FVector& At);
    void OnProjectileMiss(FName DeviceId, EItemId ItemId, const FVector& At);

    // 通緝接口（你下一步做城邦通緝時接）：捕捉者、被捕者（成功後已銷毀，僅供識別）、目擊者（範圍內的其他 NPC，不檢查視線）、位置、是否成功
    DECLARE_MULTICAST_DELEGATE_FiveParams(FOnNpcCaptureAttempt, AActor* /*Capturer*/, AActor* /*Victim*/, const TArray<AActor*>& /*Witnesses*/, const FVector& /*Location*/, bool /*bSuccess*/);
    FOnNpcCaptureAttempt OnNpcCaptureAttempt;

    int32 GetSessionCount() const { return Sessions.Num(); }

private:
    struct FSession
    {
        TWeakObjectPtr<AActor> Target;
        TWeakObjectPtr<AActor> Thrower;
        EItemId ItemId = EItemId::None;
        FName   DeviceId;
        bool    bNet = false;
        float   Chance = 0.f;
        int32   FailShake = 0;      // 0＝成功；1～3＝第幾次收緊時脫出
        float   Elapsed = 0.f, ResolveAt = 0.f;
        FVector Location = FVector::ZeroVector;
    };
    TArray<FSession> Sessions;
    void Resolve(FSession& S);
    void RefundItem(EItemId ItemId, const FVector& At);
};
