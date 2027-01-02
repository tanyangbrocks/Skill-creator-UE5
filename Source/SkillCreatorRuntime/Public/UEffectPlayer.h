#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UEffectPlayer.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class USceneComponent;
struct FEffectEntry;

// 特效播放器（最小版，2027-01-02；設計見 docs/plan-特效接入.md P2）。
// 兩類：①一次性／附著型 Niagara 特效（Play／PlayAt／PlayAttached；Id 可帶變體，例如 "status_abnormal.burn" 找不到就退回 "status_abnormal"）；
// ②持續型形狀特效（ShowShape）：採掘框、採掘進度色塊等每幀由呼叫端更新、停止更新就自動隱藏的東西。
// 診斷前綴 [EffectPlayer]；主控台：Effect.Play <Id> [縮放]、Effect.PlayAll [間隔秒]、Effect.Dump。
// 呼叫端只說特效 Id（EffectIds.h）；Id 對應哪個材質由 UEffectRegistry 決定（Kind＝MeshMaterial 的 Material 欄）。
// 登記表沒有這個 Id 或沒有材質時，HasMaterial 回傳 false，呼叫端自己決定退回做法（採掘退回 DrawDebug 線框）。
// 之後會在這裡加：一次性特效（Niagara）、附著型特效、數量上限與池化、參數對應。
UCLASS()
class SKILLCREATORRUNTIME_API UEffectPlayer : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    enum class EShape : uint8 { Box, Sphere, Cylinder };
    struct FShapeParams
    {
        EShape Shape = EShape::Box;
        FVector Center = FVector::ZeroVector;
        FVector Extent = FVector(50.f);       // 半長（公分）
        FLinearColor Tint = FLinearColor::White;
        float Fill = 1.f;                     // 0～1：由中心往外擴散的比例（整體等比例縮放）
        bool bFrame = false;                  // true＝只畫外框（方盒＝12 條邊；球／圓柱＝殼，靠材質邊緣光）
        float EdgeThicknessCm = 1.f;          // 方盒外框的邊粗（公分；呼叫端用 WorldScale 換算）
    };

    struct FPlayParams
    {
        FVector Location = FVector::ZeroVector;
        FRotator Rotation = FRotator::ZeroRotator;
        float Scale = 1.f;                     // 乘上登記表的 DefaultScale
        FLinearColor Tint = FLinearColor::White;
        bool bPersistent = false;              // true＝不依名稱或時間自動停，由呼叫端自己 Deactivate（狀態型：防禦盾、飛行拖尾）
        bool bUseTint = false;                 // true 且登記表有 ColorParam 才會設顏色（每個 Fab 包參數名不同）
        USceneComponent* AttachTo = nullptr;   // 非空＝附著
        FName Socket = NAME_None;
    };

    static UEffectPlayer* Get(const UObject* WorldContext);
    /** 方便用：一行播放；找不到登記或沒素材回傳 nullptr（不報錯） */
    static UNiagaraComponent* PlayAt(const UObject* WorldContext, FName Id, const FVector& Loc, float Scale = 1.f, const FRotator& Rot = FRotator::ZeroRotator);
    static UNiagaraComponent* PlayAttached(const UObject* WorldContext, FName Id, USceneComponent* To, float Scale = 1.f);
    /** 查表：Id 找不到或沒素材就去掉最後一段「.變體」再找；OutUsed 回傳實際用到的 Id */
    static const FEffectEntry* Resolve(FName Id, FName& OutUsed);
    UNiagaraComponent* Play(FName Id, const FPlayParams& P);
    /** 主控台用：在玩家前方依序播出登記表裡所有有素材的特效 */
    void PlayAllInFront(float GapSeconds);
    void DumpRegistry() const;

    /** 登記表裡這個 Id 有沒有可用的材質 */
    bool HasMaterial(FName Id) const;
    /** 每幀呼叫一次；下一幀沒呼叫就自動隱藏。Id＝EffectIds 常數（每個 Id 同時只有一個實例） */
    void ShowShape(FName Id, const FShapeParams& P);
    void HideShape(FName Id);

    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UEffectPlayer, STATGROUP_Tickables); }
    virtual void Deinitialize() override;

private:
    struct FSlot
    {
        TArray<TWeakObjectPtr<UStaticMeshComponent>> Parts;
        EShape BuiltShape = EShape::Box;
        bool bBuiltFrame = false;
        bool bBuilt = false;
        uint64 LastFrame = 0;
    };
    TMap<FName, FSlot> Slots;
    TArray<TWeakObjectPtr<UNiagaraComponent>> Live;   // 數量上限用
    static constexpr int32 MaxLive = 64;
    TArray<FName> PlayAllIds; int32 PlayAllIdx = 0; FVector PlayAllPos = FVector::ZeroVector; FTimerHandle PlayAllHandle;
    void PlayAllStep();

    UPROPERTY() TObjectPtr<AActor> Holder;
    UPROPERTY() TMap<FName, TObjectPtr<UMaterialInstanceDynamic>> Mids;

    AActor* EnsureHolder();
    UMaterialInstanceDynamic* EnsureMid(FName Id);
    void Rebuild(FName Id, FSlot& S, const FShapeParams& P);
    void SetPartsVisible(FSlot& S, bool bVisible);
    UStaticMeshComponent* MakePart(UStaticMesh* Mesh, UMaterialInterface* Mat);
};
