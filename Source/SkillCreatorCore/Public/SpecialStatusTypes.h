#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "IElementalTarget.h"

// ── 特殊狀態類別 ────────────────────────────────────────────────────────────
// 所有可臨時賦予或移除的效果均屬「特殊狀態」，分三類：
//   Elemental — 元素 Aura 反應產生（由 UElementalAuraComponent 管理）
//   Abnormal  — 異常狀態（正面/負面，可疊加/不可疊加）
//   Other     — 其餘特殊狀態（腳本技能、環境特效等）
enum class ESpecialStatusCategory : uint8
{
    Elemental,
    Abnormal,
    Other,
};

// 異常狀態極性（正面 = 增益；負面 = 減益）
enum class EAbnormalPolarity : uint8
{
    Positive,
    Negative,
};

// ── 異常/其他特殊狀態基底（純 C++，不繼承 UObject）──────────────────────────
// 生命週期由 USpecialStatusComponent 以 TUniquePtr 管理。
// 具體狀態在子類中定義，架構上與 FElementalStatusEffect 對稱但獨立。
class FAbnormalStatusEffect
{
public:
    virtual ~FAbnormalStatusEffect() = default;

    // 剩餘持續時間（秒）；<=0 自動移除
    float RemainingDuration = 0.f;

    // ── Identity ──────────────────────────────────────────────────────────
    virtual FName              GetStatusId()    const = 0;
    virtual FText              GetDisplayName() const = 0;
    virtual ESpecialStatusCategory GetCategory()   const { return ESpecialStatusCategory::Abnormal; }
    virtual EAbnormalPolarity  GetPolarity()    const { return EAbnormalPolarity::Negative; }

    // ── 疊加策略 ──────────────────────────────────────────────────────────
    // IsStackable() == false: 同 Id 只允許 1 層，新層會刷新 RemainingDuration
    // IsStackable() == true:  允許最多 GetMaxStacks() 層各自獨立計時
    virtual bool  IsStackable()  const { return false; }
    virtual int32 GetMaxStacks() const { return 1; }

    // ── 生命週期回呼 ──────────────────────────────────────────────────────
    virtual void OnApply(IElementalTarget* Target)                    {}
    virtual void OnRemove(IElementalTarget* Target)                   {}
    virtual void OnProcess(float DeltaTime, IElementalTarget* Target) {}

    // ── 聚合數值修飾（負面：填正數；正面：見 Bonus/Has 欄）──────────────────
    virtual float GetSpeedPenalty()              const { return 0.f;  }
    virtual bool  GetImmobilizes()               const { return false; }  // 無法進行任何基礎動作
    virtual bool  GetCannotCastSkills()          const { return false; }  // 無法施放技能（含被動）
    virtual uint8 GetImmunityMask()              const { return 0; }      // 免疫異常狀態（2026-12-28）：位元 1＝控制類、2＝減益類；只有 FImmunityStatus 會填
    virtual FName GetDamageImmunityType() const { return NAME_None; }   // 免疫某種傷害（2026-12-31）：explosion／projectile／basic／technique／各元素 Id；只有 FDamageImmunityStatus 會填
    virtual int32 GetImmunityLevel()      const { return 3; }           // 爆炸保護的等級（1 小／2 中／3 大＝全部）
    virtual bool  GetCannotUseMP()               const { return false; }  // 所有 MP 鎖住
    virtual float GetDamageTakenBonus()          const { return 0.f;  }  // >0 = 多受傷
    virtual float GetDefensePenalty()            const { return 0.f;  }  // [0,1]；1 = 完全移除（只作用於物理防禦）
    virtual float GetEnergyDefensePenalty()      const { return 0.f;  }  // [0,1]；能量防禦懲罰（2026-12-24 新增；虛弱用）
    virtual float GetAttackPenalty()             const { return 0.f;  }  // >0 = 攻擊降低（負面）
    virtual float GetAttackSpeedPenalty()        const { return 0.f;  }  // >0 = 攻速降低
    virtual float GetLuckPenalty()               const { return 0.f;  }  // >0 = 幸運降低
    virtual float GetMiningSpeedPenalty()        const { return 0.f;  }  // >0 = 採掘速度降低
    virtual float GetAttackBonus()               const { return 0.f;  }  // >0 = 攻擊增強（正面）
    virtual float GetDefenseBonus()              const { return 0.f;  }  // >0 = 防禦增強（正面）
    // 正面狀態標旗
    virtual bool  GetHasSuperArmor()             const { return false; }  // 霸體：免疫行動封鎖
    virtual bool  GetIsEthereal()                const { return false; }  // 虛化：穿透
    virtual bool  GetIsInvincible()              const { return false; }  // 無敵：傷害歸零
    virtual bool  GetHasBasicElemResistance()    const { return false; }  // 基礎元素抵抗
    virtual bool  GetHasAdvancedElemResistance() const { return false; }  // 進階元素抵抗
    virtual float GetHitRatePenalty()            const { return 0.f;  }  // 命中率懲罰（沙塵）
    virtual bool  GetRemovesNearDeathProtection() const { return false; } // 凋零：移除週期傷害的「瀕死停止」
    virtual bool  GetBlocksHealing()             const { return false; }  // 飢餓：所有回血手段無效（2026-12-25）
    // 暫時重傷（2026-12-26；docs/設定-身體部位.md §八）
    virtual float GetJumpPenalty()               const { return 0.f;  }  // 跳躍高度懲罰 [0,1]（跛行）
    virtual bool  GetBlocksSprintRoll()          const { return false; } // 不能疾跑與翻滾（跛行）
    virtual bool  GetBlocksGuard()               const { return false; } // 不能持盾防禦（手傷）
    virtual float GetThrowPenalty()              const { return 0.f;  }  // 投擲距離懲罰 [0,1]（手傷）
    virtual float GetMaxHpPenalty()              const { return 0.f;  }  // 最大生命懲罰 [0,1]（內傷）
    virtual float GetHealingPenalty()            const { return 0.f;  }  // 回血效果懲罰 [0,1]（內傷）
    // 增益（2026-12-28）
    virtual bool  GetDeflects()                  const { return false; } // 偏折護盾：正前方 120° 內的投射物被偏折
    virtual bool  GetStealthed()                 const { return false; } // 隱匿：偵測距離縮到 1/4；自己出手或受傷就解除
    virtual float GetTimeFlowBonus()             const { return 0.f;  }  // 加速時流：自己的計時流速加成（0.5＝×1.5）
    virtual bool  GetGrantsFlight()              const { return false; } // 飛翔：允許進行飛行
    virtual bool  GetReflectsProjectiles()       const { return false; } // 反射攻擊（投射物）：任何方向打來的投射物直接彈回去
    virtual bool  GetReflectsTechniques()        const { return false; } // 反射攻擊（戰技）：打到自己的戰技，傷害與效果改打攻擊者
    virtual bool  GetProtectsCasting()           const { return false; } // 專注：施法不會被「受傷造成的打斷」（蓄力攻擊的擊退）打斷；控制類異常狀態與〔打斷〕刻印仍會
    virtual float GetThornsRatio()               const { return 0.f;  }  // 反傷：受到傷害的這個比例反彈給攻擊者
    virtual float GetLifestealRatio()            const { return 0.f;  }  // 吸血：造成傷害的這個比例轉成生命
    virtual float GetAbsorbRatio(uint8 /*Mode*/) const { return 0.f;  }  // 吸收：Mode 0 護盾、1 生命、2 MP；受到傷害的這個比例轉成它

    // ── 快照支援 ──────────────────────────────────────────────────────────
    virtual float GetAccumulatedState()            const { return 0.f; }
    virtual void  RestoreAccumulatedState(float V)       {}
};

// UI 顯示用快照（由 USpecialStatusComponent::GetStatusSnapshots 生成）
struct FStatusDisplaySnapshot
{
    FName             StatusId;           // 圖示路徑 STA_{StatusId}，UI 讀這個
    FGameplayTag      StatusTag;          // GAS-2：供未來 UI 查詢 ASC tag hierarchy
    FText             DisplayName;
    EAbnormalPolarity Polarity          = EAbnormalPolarity::Negative;
    float             RemainingDuration = 0.f;
    int32             StackCount        = 1;
};
