#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ZoneRules.h"
#include "GridPos.h"
#include "UZoneSubsystem.generated.h"

class AActor;
class ICombatant;
class USpellCaster;
struct FSpellArray;

// 領域子系統（docs/plan-zone-container.md P2；2026-12-28）：世界裡所有生效中的領域。
// 領域是容器：每幀找出範圍內符合對象的實體，交給 FZoneRules 算進入／每隔／離開，事件發生時對事件對象執行領域選的定義圖騰
// （USpellCaster::RunDefineForEvent）。領域生效後是世界規則，不進連鎖。
// 範圍用水平距離（X、Z）；半徑單位是格，乘 WorldScale::GrainCurrent 轉成 tile。
UCLASS()
class SKILLCREATORRUNTIME_API UZoneSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static UZoneSubsystem* Get(const UObject* WorldContext);

    // 放一個領域。同一位擁有者、同一個技能、同一個定義＝已經有就刷新壽命（開關式則是再按一次解除）。
    // 超過每位擁有者 3 個／世界 32 個時，擠掉最舊的。AnchorActor 只有「跟著目標」才用。
    void SpawnOrToggle(USpellCaster* Caster, TSharedPtr<FSpellArray> Spell, FName Define, const FZoneConfig& Cfg, FGridPos Center, AActor* AnchorActor, int32 SpellPriority, int32 ManaPrio);

    // 解除領域：破除施法者現在所在的所有領域（含自己的）中，MP 類型優先級不高於 MyManaPrio 的；回傳破除了幾個
    int32 DispelAt(const ICombatant& Caster, int32 MyManaPrio);
    // 取消某擁有者的領域（技能無效化的「對方正在持續的能力」用）：KeyFilter 非空＝只取消帶該元素／法則的；MP 類型優先級不夠的不取消
    int32 RemoveOwnedBy(const AActor* Owner, FName KeyFilter, int32 MyManaPrio);
    // 抵擋領域：這個人在期間內不受 MP 類型優先級不高於 ManaPrio 的領域影響（事件、持續封鎖都不算）
    void GrantResist(AActor* Who, float Seconds, int32 ManaPrio);
    bool IsResisting(const AActor* Who, int32 ZoneManaPrio) const;

    // 持續封鎖：這個人現在能不能放這個技能。被擋住回傳 true，OutWhy 寫原因（給玩家看的提示）。只擋新的發動。
    // 自己的領域不擋自己；領域之間的衝突見 FZoneRules::IsSuppressed。
    bool IsCastBlocked(const ICombatant& Caster, const TArray<FName>& SkillKeys, int32 SkillPriority, int32 SkillManaPrio, FString& OutWhy) const;

    // 領域資訊 UI：現在影響這個人的領域（範圍內、對象符合；包含自己的）
    struct FZoneInfo
    {
        FString SpellName, OwnerName, BlockText;
        float   TimeLeft = -1.f;   // <0＝不是限時
        bool    bMine = false, bBlockSuppressed = false;
    };
    TArray<FZoneInfo> GetZonesAffecting(const ICombatant& Who) const;

    int32 NumZones() const { return Zones.Num(); }

    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UZoneSubsystem, STATGROUP_Tickables); }

private:
    struct FZone
    {
        TWeakObjectPtr<USpellCaster> Caster;
        TWeakObjectPtr<AActor>       OwnerActor;
        TWeakObjectPtr<AActor>       AnchorActor;
        TSharedPtr<FSpellArray>      Spell;
        FName                        Define;
        FString                      Key;
        FGridPos                     Center;
        FZoneState                   State;
        float                        UpkeepAccum = 0.f;   // Life＝Mp：累積到 1 秒就扣一次維持費
        int32                        Serial = 0;
        int32                        ManaPrio = 0;        // 放出它的技能因子的 MP 類型優先級（解除、抵擋用）
        int32                        Priority = 0;        // 放出它的技能的優先級＋持續封鎖的加成
    };
    bool Covers(const FZone& Z, const ICombatant& Who, bool bIncludeOwn) const;   // 這個人是不是在這個領域的範圍內、而且是領域的對象
    TArray<FZone> Zones;
    int32 SerialCounter = 0;
    struct FResist { float Remaining = 0.f; int32 ManaPrio = 0; };
    TMap<TWeakObjectPtr<AActor>, FResist> Resists;
};
