#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ElementType.h"
#include "GridPos.h"
#include "Phenomenon.h"
#include "UPhenomenonSubsystem.generated.h"

class ICombatant;
class AActor;

// 現象發生時廣播（特效、音效、UI 之後都綁這個）：現象 Id（見 Phenomenon::FindDef）與爆心／中心格
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnPhenomenonTriggered, FName /*Id*/, FGridPos /*Center*/);

// 現象系統（設定：docs/設定-現象.md、docs/plan-phenomenon.md）
// 世界裡發生的「事件」：爆炸（小／大／超大）、落雷、持續型領域（調和領域、雷暴、電毒瘴氣、凍土、毒瘴）。
// 元素反應的世界效果都呼叫這裡（見 ReactionEffects.h）。
// 2026-12-25：加入抗爆（材質門檻、實體減傷）、掉落物被爆炸或岩漿摧毀、現象資料表（Phenomenon.h）、
//   延遲執行與持續治療、事件廣播與除錯用佔位視覺（正式特效與音效資產還沒有）。純 C++ API。
UCLASS()
class SKILLCREATORRUNTIME_API UPhenomenonSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    enum class EFieldKind : uint8
    {
        Harmony,        // 調和領域：每次對範圍內每個實體各 50% 傷害或治療（最大生命 1%）
        Storm,          // 雷暴：每次在範圍內隨機一格落雷
        ChargedGas,     // 電毒：範圍內身在瘴氣格的實體每次受雷傷
        FrozenGround,   // 凍土：範圍內的實體每次 +1 層凍傷（此來源最多 3 層）
        MiasmaPoison    // 毒瘴：範圍內身在瘴氣格的實體每次 +1 層中毒（最多 5 層）
    };

    struct FField
    {
        EFieldKind Kind = EFieldKind::Harmony;
        FGridPos   Center;
        float      RadiusTiles = 0.f;
        float      Remaining   = 0.f;
        float      Interval    = 1.f;
        float      Accum       = 0.f;
    };

    static UPhenomenonSubsystem* Get(const UObject* WorldContext);

    // 依現象資料表的 Id 觸發（explosion_small／large／huge、lightning、field_*）。
    void Trigger(FName Id, FGridPos Center, const TArray<ESkillElementType>& Elements = TArray<ESkillElementType>(),
                 ICombatant* ZeroDistanceTarget = nullptr);

    // 爆炸：破壞地形（吃材質抗爆門檻）＋摧毀範圍內掉落物＋範圍內實體傷害（依距離衰減、吃實體抗爆）＋群體擊退（上揚）。
    //   Elements：這次爆炸帶的元素（傷害平分給各元素，走克制與抗性）；空＝無元素（能量傷害）。
    //   ZeroDistanceTarget：以該實體為爆心（0 距離、不衰減），雷爆用。
    void Explode(FGridPos Center, Phenomenon::EExplosionTier Tier, const TArray<ESkillElementType>& Elements,
                 ICombatant* ZeroDistanceTarget = nullptr, bool bDestroyTerrain = true);

    // 技能爆炸（原本散在 USpellCaster 的 TW->Explode＋擊退）：自訂半徑，只做地形（門檻）、掉落物與群體擊退，不算現象傷害
    // （技能傷害走既有的 DealSpellDamage）。強度依半徑分級。
    //   KnockbackRadiusTiles ≤ 0＝與地形同一個半徑。
    // 只破壞地形（吃材質抗爆門檻），不傷人、不擊退、不摧毀掉落物；給〔可破壞地形〕用
    // Form／Dir／Force 給地形破裂用：形式 Id（NAME_None＝爆炸）、tile 座標的力方向、力道（<0＝依半徑換算擊退力 P）
    void TerrainOnlyBlast(FGridPos Center, int32 RadiusTiles, FName Form = NAME_None, FVector DirTile = FVector::ZeroVector, float Force = -1.f);
    void SpellExplosion(FGridPos Center, int32 RadiusTiles, float KnockbackP, float Upward = 0.f, float KnockbackRadiusTiles = 0.f,
                        const TArray<class ICombatant*>* SkipKnockback = nullptr);   // SkipKnockback：這些實體不吃擊退（反射攻擊〔戰技〕的目標，擊退改反彈給施放者）

    // 落雷：落點 3 格內的所有實體受雷傷＋麻痺（水中雷傷 ×2 由傷害管線處理）。回傳被擊中的數量。
    int32 LightningStrike(FGridPos Pos, float Damage = Phenomenon::LightningDamage,
                          int32 ParalysisLayers = Phenomenon::LightningParalysis);

    // 持續型領域；Duration／Interval ≤ 0 用該種類預設值。
    void StartField(EFieldKind Kind, FGridPos Center, float RadiusTiles = 0.f, float Duration = 0.f, float Interval = 0.f);

    // 延遲執行（塌陷等）
    void ScheduleAfter(float DelaySeconds, TFunction<void()> Fn);

    // 持續回復：每秒回復最大生命 RatioPerSec，持續 Duration 秒（光合）；再次觸發＝刷新
    void StartRegen(AActor* Actor, float RatioPerSec, float Duration);

    // 強磁：把 Actor 以 SpeedCmPerSec 拉向 DestWorld，持續 Duration 秒（到達即停）
    void StartPull(AActor* Actor, const FVector& DestWorld, float SpeedCmPerSec, float Duration);

    // 超載：從 Start 附近（SearchRadius tile 內，預設 3 遊戲單位、實際受掃描上限限制）最近的導電方塊起，沿導電度 ≥ 門檻的相連方塊廣度優先擴散，
    // 最遠 MaxSteps 步（預設 40 遊戲單位）、總數不超過 ChargeHardCapCells，使其「帶電」Duration 秒（亮度臨時 12）。實體碰到（身體或腳下格）→ 小爆炸＋20 雷傷，該格解除。回傳帶電格數。
    int32 ChargeConductors(FGridPos Start, int32 SearchRadius = WorldScale::UnitsI(3.f), int32 MaxSteps = Phenomenon::ChargeMaxSteps,
                           float Duration = Phenomenon::ChargeDuration);

    int32 GetActiveFieldCount() const { return Fields.Num(); }

    // 現象發生事件（特效、音效、UI 綁這裡）
    FOnPhenomenonTriggered OnPhenomenonTriggered;

    // UTickableWorldSubsystem
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPhenomenonSubsystem, STATGROUP_Tickables); }

private:
    struct FScheduled { float Remaining; TFunction<void()> Fn; };
    struct FRegen     { TWeakObjectPtr<AActor> Actor; float Ratio; float Remaining; float Accum; };

    TArray<FField>     Fields;
    TArray<FScheduled> Scheduled;
    TArray<FRegen>     Regens;
    struct FPull    { TWeakObjectPtr<AActor> Actor; FVector Dest; float Speed; float Remaining; };
    struct FCharged { FIntVector Pos; float Remaining; };
    TArray<FPull>      Pulls;
    TArray<FCharged>   Charged;
    float              ChargeCheckTimer = 0.f;
    void TickPulls(float DeltaTime);
    void TickCharged(float DeltaTime);
    FRandomStream      Rng{ 20261225 };
    float              LavaCheckTimer = 0.f;

    void RunFieldTick(const FField& F);
    void DestroyDroppedItems(FGridPos Center, float RadiusTiles, float Strength);
    void TickLavaDestroysDrops();
    void Announce(FName Id, FGridPos Center, float RadiusTiles, const FColor& Color);
};
