#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemId.h"
#include "GripData.h"
#include "UHeldItemComponent.generated.h"

class UStaticMeshComponent;
class USkeletalMeshComponent;

// 手持物品（docs/plan-角色動作與手持.md P1，2026-12-31；未編譯未實測）。
// 玩家與 NPC 共用：自動跟隨「目前手持的物品」（物品欄的使用中格），把物品模型掛在手骨頭上，位置、角度、縮放由握法資料表（Grip::FGripDef）決定。
// 雙手武器：算出另一隻手的 IK 目標（世界座標），給動畫藍圖的雙骨 IK 用。
// 骨頭名稱：Mixamo 骨架匯入後可能叫 mixamorig:RightHand 或 mixamorig_RightHand，這裡用「結尾比對」找，不寫死前綴。
// 調整握法（遊戲內主控台，只影響目前這次執行；調好請告訴我回填資料表）：
//   Grip.AxisFix P Y R     全域手骨頭軸向修正（所有握法同時套；第一次校準用）
//   Grip.Nudge x y z p yaw r   微調目前手持物的位置與旋轉（疊加）
//   Grip.Reset             清掉上面兩個
//   Grip.Dump              印出目前手持物的握法與實際相對變換
UCLASS(ClassGroup=SkillCreator, meta=(BlueprintSpawnableComponent))
class SKILLCREATORRUNTIME_API UHeldItemComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UHeldItemComponent();

    // true＝每幀檢查物品欄的使用中格自動更換；false＝只由 SetHeldItem 手動指定
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HeldItem") bool bFollowActiveSlot = true;

    void SetHeldItem(EItemId Id);
    EItemId GetHeldItem() const { return Held; }
    // 目前握法（沒拿東西回空手）
    const Grip::FGripDef& GetGrip() const { return *Def; }
    FName GetHoldPose() const { return Held == EItemId::None ? Grip::BareHandPose() : Def->HoldPose; }
    FName GetFingerPose() const { return Held == EItemId::None ? NAME_None : Def->FingerPose; }
    // 雙手武器時另一隻手的 IK 目標（世界座標）；單手或沒拿東西回 false
    bool GetOffHandIKTarget(FTransform& OutWorld) const;
    UStaticMeshComponent* GetItemMesh() const { return ItemMesh; }
    // 近戰武器的打擊線段（世界座標）：起點＝握把、終點＝武器另一端（劍尖、矛尖、斧頭端）。直接量手上的模型，換不同長度的武器資產會自動跟著變。
    // 只對「長條形近戰武器」回 true（劍、刀、匕、戟、槍、杖、斧、鎚、鞭）；空手、弓、槍械、盾、扇、工具、沒有模型回 false，呼叫端退回手骨球。
    // OutThicknessCm＝武器最細那一邊的半寬（世界公分），呼叫端再跟最小半徑取大。
    bool GetMeleeSegment(FVector& OutBase, FVector& OutTip, float& OutThicknessCm) const;

    virtual void BeginPlay() override;
    virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Fn) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    // 偵錯用（Grip.Dump）
    FString DebugString() const;
    // 主控台調整用的全域值（Grip.* 指令寫入；元件每幀讀）
    static FRotator GAxisFix;
    static FTransform GNudge;
    static int32 GVersion;

private:
    USkeletalMeshComponent* FindBodyMesh() const;
    FName FindBone(const USkeletalMeshComponent* Mesh, const FString& Suffix) const;
    void Rebuild();            // 換物品或換骨架時重掛
    void ApplyTransform();     // 只更新相對變換（握法或 Grip.* 變動時）

    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> ItemMesh;
    EItemId Held = EItemId::None;
    const Grip::FGripDef* Def = nullptr;
    FName AttachBone, OffHandBone;
    int32 AppliedVersion = -1;
    bool bWarnedNoBone = false;
    bool bBasicShape = false;
};
