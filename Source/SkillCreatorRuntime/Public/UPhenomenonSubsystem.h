#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ElementType.h"
#include "GridPos.h"
#include "Phenomenon.h"
#include "UPhenomenonSubsystem.generated.h"

class ICombatant;

// 現象系統（最小實作，2026-12-25；設定：docs/設定-現象.md、docs/plan-phenomenon.md）
// 世界裡發生的「事件」：爆炸（小／大／超大）、落雷、持續型領域（調和領域、雷暴、電毒瘴氣）。
// 元素反應的世界效果以後都呼叫這裡。尚未做：抗爆（材質門檻、實體減傷）、掉落物摧毀、特效與音效、
// 領域的存檔。純 C++ API（不暴露給 Blueprint）。
UCLASS()
class SKILLCREATORRUNTIME_API UPhenomenonSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    enum class EFieldKind : uint8
    {
        Harmony,     // 調和領域：每次對範圍內每個實體各 50% 傷害或治療（最大生命 1%）
        Storm,       // 雷暴：每次在範圍內隨機一格落雷
        ChargedGas   // 電毒：範圍內身在瘴氣格的實體每次受雷傷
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

    // 爆炸：破壞地形（FTileWorld3D::Explode）＋範圍內實體傷害（依距離線性衰減）＋群體擊退（上揚）。
    //   Elements：這次爆炸帶的元素（傷害平分給各元素，走克制與抗性）；空＝無元素（能量傷害）。
    //   ZeroDistanceTarget：以該實體為爆心（0 距離、不衰減），雷爆用。
    void Explode(FGridPos Center, Phenomenon::EExplosionTier Tier, const TArray<ESkillElementType>& Elements,
                 ICombatant* ZeroDistanceTarget = nullptr, bool bDestroyTerrain = true);

    // 落雷：落點 3 格內的所有實體受雷傷＋麻痺（水中雷傷 ×2 由傷害管線處理）。回傳被擊中的數量。
    int32 LightningStrike(FGridPos Pos, float Damage = Phenomenon::LightningDamage,
                          int32 ParalysisLayers = Phenomenon::LightningParalysis);

    // 持續型領域（調和領域、雷暴、電毒）；Duration／Interval ≤ 0 用該種類預設值。
    void StartField(EFieldKind Kind, FGridPos Center, float RadiusTiles = 0.f, float Duration = 0.f, float Interval = 0.f);

    // 目前進行中的領域數（測試與除錯用）
    int32 GetActiveFieldCount() const { return Fields.Num(); }

    // UTickableWorldSubsystem
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPhenomenonSubsystem, STATGROUP_Tickables); }

private:
    TArray<FField> Fields;
    FRandomStream  Rng{ 20261225 };

    void RunFieldTick(const FField& F);
};
