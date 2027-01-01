#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SpecialStatusTypes.h"
#include "BodyInjury.h"
#include "BodyPart.h"
#include "USpecialStatusComponent.generated.h"

class UElementalAuraComponent;
class IElementalTarget;

// ── 特殊狀態管理元件（所有可臨時賦予或移除效果的統一入口）──────────────────
//
// 每個生物掛一個，並列的 UElementalAuraComponent 管元素反應；
// 本元件管「異常狀態」與「其他特殊狀態」，並彙整三類的聚合輸出供角色/UI讀取。
//
// 疊加策略（由 FAbnormalStatusEffect::IsStackable / GetMaxStacks 決定）：
//   IsStackable == false → 同 Id 只維持 1 層，新層刷新 RemainingDuration
//   IsStackable == true  → 每層獨立計時，上限 GetMaxStacks()
//
// 脫戰清除：呼叫 ClearOutOfCombat() 可快速移除帶 bClearOnExitCombat 旗標的效果；
//   由 UCombatStateSubsystem::ExitCombat 在脫戰時呼叫（尚未接線，架構已預留）。
UCLASS(ClassGroup=SkillCreator, meta=(BlueprintSpawnableComponent))
class SKILLCREATORRUNTIME_API USpecialStatusComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    USpecialStatusComponent();

    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
                               FActorComponentTickFunction* ThisTickFunction) override;

    // ── 聚合輸出（所有類別合算；角色/AI/UI 讀這裡）─────────────────────────
    // 負面
    float TotalSpeedPenalty        = 0.f;   // 移速懲罰加總
    bool  bIsImmobilized           = false; // 無法進行任何基礎動作
    bool  bCannotCastSkills        = false; // 無法施放技能（含被動）
    bool  bCannotUseMP             = false; // 所有 MP 鎖住
    float TotalDamageTakenBonus    = 0.f;   // 受傷倍率加成
    float TotalDefensePenalty      = 0.f;   // 防禦懲罰，已 clamp [0,1]
    float TotalEnergyDefensePenalty = 0.f;  // 能量防禦懲罰，已 clamp [0,1]
    float TotalAttackPenalty       = 0.f;   // 攻擊力懲罰加總
    float TotalAttackSpeedPenalty  = 0.f;   // 攻速懲罰加總
    float TotalLuckPenalty         = 0.f;   // 幸運值懲罰加總
    float TotalMiningSpeedPenalty  = 0.f;   // 採掘速度懲罰，已 clamp [0,0.9]
    // 正面
    // 增益聚合（2026-12-28）
    bool  bDeflects        = false;   // 偏折護盾
    bool  bStealthed       = false;   // 隱匿
    bool  bGrantsFlight    = false;   // 飛翔：允許飛行
    bool  bReflectsProjectiles = false;   // 反射攻擊（投射物）
    bool  bReflectsTechniques  = false;   // 反射攻擊（戰技）
    bool  bProtectsCasting = false;   // 專注：施法不被受傷造成的打斷打斷
    float TimeFlowBonus    = 0.f;     // 加速時流：自己的計時流速加成（0.5＝×1.5）
    float ThornsRatio      = 0.f;     // 反傷比例（多個取加總，上限 1）
    float LifestealRatio   = 0.f;     // 吸血比例（加總，上限 1）
    float AbsorbRatio[3]   = { 0.f, 0.f, 0.f };   // 吸收：護盾／生命／MP（各自加總，上限 1）
    float TotalAttackBonus         = 0.f;   // 攻擊增益（正面狀態）
    float TotalDefenseBonus        = 0.f;   // 防禦增益（正面狀態）
    bool  bHasSuperArmor           = false; // 霸體：蓋掉所有行動/技能封鎖
    bool  bIsEthereal              = false; // 虛化：穿透
    bool  bIsInvincible            = false; // 無敵：傷害歸零
    bool  bHasBasicElemResistance  = false; // 基礎元素抵抗
    bool  bHasAdvElemResistance    = false; // 進階元素抵抗
    // 視覺類（2026-12-24；供 HUD 的 UVisionOverlayWidget 與 AI 讀取）
    bool  bVisionFog               = false; // 視線遮蔽：霧
    int32 VisionBlackLayers        = 0;     // 視線遮蔽：黑 的層數（0～3）
    bool  bBlind                   = false; // 失明
    bool  bNoNearDeathProtection   = false; // 凋零：週期傷害沒有「瀕死停止」
    bool  bBlocksHealing           = false; // 飢餓：所有回血手段無效（RestoreHp、自然回血都要看）
    // 暫時重傷（2026-12-26）
    float TotalJumpPenalty         = 0.f;   // 跳躍高度懲罰（跛行），已 clamp [0,1]
    bool  bBlocksSprintRoll        = false; // 不能疾跑與翻滾（跛行）
    bool  bBlocksGuard             = false; // 不能持盾防禦（手傷）
    float TotalThrowPenalty        = 0.f;   // 投擲距離懲罰（手傷），已 clamp [0,1]
    float TotalMaxHpPenalty        = 0.f;   // 最大生命懲罰（內傷），已 clamp [0,0.9]
    float TotalHealingPenalty      = 0.f;   // 回血效果懲罰（內傷），已 clamp [0,1]
    float TotalHitRatePenalty      = 0.f;   // 命中率懲罰加總（沙塵）
    bool  bGlowing                 = false; // 發光：可被透視、醒目標記、不顯示名稱與血量（UI 讀這個旗標）

    // ── 異常狀態 API ──────────────────────────────────────────────────────
    // 新增一個異常/其他特殊狀態（所有權移交本元件）
    void ApplyStatus(TUniquePtr<FAbnormalStatusEffect> Effect, IElementalTarget* Target = nullptr);
    // 移除指定 Id 的所有層（若 OnRemove 需通知目標，傳入 Target）
    void RemoveStatus(FName StatusId, IElementalTarget* Target = nullptr);
    // 是否有該狀態
    bool  HasStatus(FName StatusId)       const;
    // 免疫某種傷害（2026-12-31）：身上有 Type 的免疫、且等級 >= Level（爆炸用；其他種傳 1）
    bool  IsImmuneToDamageType(FName Type, int32 Level = 1) const;
    // 目前層數
    int32 GetStackCount(FName StatusId)   const;
    // 技能符文「剛施加／剛解除」（2026-01-01）：該狀態的第一層是否在本幀或上一幀才加上（bApplied）／最後一層才解除（!bApplied）
    bool  StatusEventRecently(FName StatusId, bool bApplied) const;

    // ── 清除 API ──────────────────────────────────────────────────────────
    void ClearAll(IElementalTarget* Target = nullptr);
    void ClearCategory(ESpecialStatusCategory Category, IElementalTarget* Target = nullptr);
    // 脫戰快速清除（未來由 UCombatStateSubsystem 呼叫）
    void ClearOutOfCombat(IElementalTarget* Target = nullptr);

    // 由 Owner（角色）在 BeginPlay 主動呼叫，供 ProcessEffects 使用（無 RTTI 不可 dynamic_cast）
    void SetOwnerTarget(IElementalTarget* T) { CachedTarget = T; }

    // 蒸氣暴露（2026-12-24）：呼叫端每幀回報「身體所在格是不是蒸氣（Steam）」。
    // 在蒸氣內：每 0.25 秒把「視線遮蔽：霧」刷新為 3 秒；每滿 2 秒附加 1 層燒傷；離開蒸氣即重新起算。
    void TickSteamExposure(bool bInSteam, float DeltaTime);
    // 霧氣接觸（2026-12-25）：身在霧氣（Mist，ContactEffect＝FogVision）每 0.25 秒把「視線遮蔽：霧」刷新為 3 秒
    void TickFogContact(bool bInFog, float DeltaTime);

    // 部位受傷（2026-12-26）：傷害管線在「物理／元素／能量傷害實際扣血」後呼叫；累計該部位傷勢，
    // 達成重傷就套用該部位的重傷狀態（FBodyPartDef::InjuryStatusId；60 秒、同狀態重新計時）。
    // 頭部重傷另外施加：暈眩 3 秒（霸體會擋）與視線遮蔽：霧 30 秒。
    void OnPartDamaged(const FBodyPartDef& Part, float FinalDamage, float MaxHp);
    FBodyInjuryTracker Injury;   // 各部位傷勢值

    // 元素命中效果的冷卻（2026-12-26；docs/設定-元素作用與克制.md §九「通用觸發規則」）：
    // 同一目標同一元素 1 秒內最多觸發一次。回傳 true＝可以觸發（並記下時間）。
    bool TryElementHit(ESkillElementType Elem);

    // UI 用：取得目前所有活躍狀態快照（依 StatusId 合併疊加層）
    void GetStatusSnapshots(TArray<FStatusDisplaySnapshot>& Out) const;

private:
    // 元素 Aura（不擁有，BeginPlay 查詢 Owner 上的元件）
    UPROPERTY() TObjectPtr<UElementalAuraComponent> ElementalAura;

    // 異常狀態 + 其他特殊狀態（同一陣列，由 GetCategory() 區分）
    TArray<TUniquePtr<FAbnormalStatusEffect>> ActiveEffects;
    TMap<FName, uint64> StatusAppliedFrame;   // 各狀態最近一次「第一層加上」的幀號（GFrameCounter）
    TMap<FName, uint64> StatusRemovedFrame;   // 各狀態最近一次「最後一層解除」的幀號

    // 由 SetOwnerTarget() 設定，供 ProcessEffects / CheckChainTriggers 使用
    IElementalTarget* CachedTarget = nullptr;
    TMap<uint8, double> ElemHitLastTime;   // 各元素上次觸發命中效果的時間（秒）
    // 凍傷觸發結凍後的 5 秒免疫計時
    float FrostbiteToFrozenCooldown = 0.f;
    // 著火：距離下一次「+1 層燒傷＋10 點火傷」的累積秒數
    float OnFireTickTimer = 0.f;
    // 蒸氣暴露計時
    float SteamBurnTimer  = 0.f;
    float SteamFogTimer   = 0.f;
    float FogContactTimer = 0.f;
    // 發光的視覺：點光源（亮度 8）＋自訂深度（供後製描邊／透視使用；模板值 250）
    UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> GlowLight;
    void UpdateGlowVisual(bool bOn);

    void ProcessOnFire(float DeltaTime);

    void ProcessEffects(float DeltaTime);
    void RecalcAggregates();
    void CheckChainTriggers();
    int32 GetMaxStacksForStatus(FName StatusId) const;
};
