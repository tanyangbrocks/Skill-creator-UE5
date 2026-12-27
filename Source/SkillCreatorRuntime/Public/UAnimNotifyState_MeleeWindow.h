#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "UAnimNotifyState_MeleeWindow.generated.h"

// 近戰判定區間（docs/plan-動畫通知攻擊判定.md 階段 1）。
// 加在攻擊動畫上：NotifyBegin～NotifyEnd 之間，擁有者（ASkillCreatorCharacter）每幀用手骨位置做球掃描，
// 打到敵人才造成傷害與擊退。骨頭名與球半徑存在通知上，由 scripts/setup_attack_anims.py 依資料檔
// （Content/Data/AttackAnimSetup.json）寫入，不寫死在程式裡。
UCLASS(meta=(DisplayName="近戰判定區間"))
class SKILLCREATORRUNTIME_API UAnimNotifyState_MeleeWindow : public UAnimNotifyState
{
    GENERATED_BODY()
public:
    // 掛判定球的骨頭（用骨頭位置，不需要另外建 socket 資產）
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Melee") FName BoneName = TEXT("RightHand");
    // 球半徑，單位＝格（1 格＝1 公尺＝Grain 個 tile；隨 Grain 縮放）
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Melee") float RadiusUnits = 0.4f;

    virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
    virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
    virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
    virtual FString GetNotifyName_Implementation() const override { return TEXT("MeleeWindow"); }
};
