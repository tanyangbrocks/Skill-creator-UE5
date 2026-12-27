#pragma once
#include "CoreMinimal.h"
#include "WorldScale.h"
#include "AIController.h"
#include "ANPCCharacter.h"
#include "ANPCAIController.generated.h"

class FTileWorld3D;

// NPC AI 控制器：直接在 Tick() 裡執行優先順序 Flee > Follow > Hostile > Wander，
// 不需要 BT_WanderingBard.uasset。若日後設定 BehaviorTreeAsset，自動讓 BT 接管。
UCLASS()
class SKILLCREATORRUNTIME_API ANPCAIController : public AAIController
{
    GENERATED_BODY()
public:
    ANPCAIController();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="AI")
    TObjectPtr<class UBehaviorTree> BehaviorTreeAsset;

    UPROPERTY(EditAnywhere, Category="AI") int32 WanderRadiusTiles  = WorldScale::UnitsI(16.f);   // 16 遊戲單位（原 16 tile）
    UPROPERTY(EditAnywhere, Category="AI") float MinRetryInterval   = 3.f;
    UPROPERTY(EditAnywhere, Category="AI") float MaxRetryInterval   = 8.f;
    UPROPERTY(EditAnywhere, Category="AI") int32 AttackRangeTiles   = WorldScale::UnitsI(2.f);   // 2 遊戲單位（原 2 tile＝12 cm）
    UPROPERTY(EditAnywhere, Category="AI") float MoveInterval       = 0.35f;   // 每走 1 遊戲單位的秒數（速度＝1÷此值 單位/秒）

protected:
    virtual void OnPossess(APawn* InPawn) override;
    virtual void Tick(float DeltaTime)    override;

private:
    float MoveCooldown = 0.f;   // （不再使用；移動改成時間制累積在 NPC->MoveAccum）
    float AttackTimer  = 0.f;   // 反擊冷卻（秒）；原本一次移動間隔 0.35 秒打一次，現在移動不再等間隔，要自己計時

    void StepFlee         (ANPCCharacter* NPC, FTileWorld3D* TW);
    void StepFollow       (ANPCCharacter* NPC, FTileWorld3D* TW);
    void StepCounterAttack(ANPCCharacter* NPC, FTileWorld3D* TW);
    void StepWander       (ANPCCharacter* NPC, FTileWorld3D* TW);
    void StepAvoid        (ANPCCharacter* NPC, FTileWorld3D* TW);   // 迴避危險：往遠離危險的方向走
    void StepToWater      (ANPCCharacter* NPC, FTileWorld3D* TW);   // 走向水邊

    // 找水／喝水狀態（只有 Drink 狀態用）
    bool      bHasWaterTarget = false;
    FIntVector WaterTarget;
    float     WaterSearchTimer = 0.f;   // 距離下次找水的倒數
    float     WaterCheckTimer  = 0.f;   // 距離下次「是否已在水邊」判斷的倒數
    bool      bAtWater         = false;
    int32     WaterStuckSteps  = 0;

    // 共用：往 (Dx, Dz) 方向嘗試移動 NPC 一步，返回是否成功
    bool TryStep(ANPCCharacter* NPC, FTileWorld3D* TW, int32 Dx, int32 Dz);
};
