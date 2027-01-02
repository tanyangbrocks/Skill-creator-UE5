#pragma once
#include "CoreMinimal.h"
#include "SpecialStatusTypes.h"
#include "CharacterStats.h"
#include "ElementType.h"

// ── 全部異常狀態 ID 常數（含暫不實作的佔位）─────────────────────────────────
namespace AbnormalStatusId
{
    // 負面（已實作）
    static const FName Burn          = TEXT("Burn");
    static const FName Suffocation   = TEXT("Suffocation");
    static const FName Wet           = TEXT("Wet");
    static const FName Frostbite     = TEXT("Frostbite");
    static const FName Frozen        = TEXT("Frozen");
    static const FName Poison        = TEXT("Poison");
    static const FName DarkErosion   = TEXT("DarkErosion");
    static const FName InstantDeath  = TEXT("InstantDeath");
    static const FName Paralysis     = TEXT("Paralysis");
    static const FName EnergySeal    = TEXT("EnergySeal");
    static const FName SkillSeal     = TEXT("SkillSeal");
    static const FName Bleed         = TEXT("Bleed");
    static const FName Petrification = TEXT("Petrification");
    static const FName Dizzy         = TEXT("Dizzy");
    static const FName Cripple       = TEXT("Cripple");
    static const FName Fear          = TEXT("Fear");
    static const FName ExtremeFear   = TEXT("ExtremeFear");
    static const FName BadLuck       = TEXT("BadLuck");
    static const FName MiningFatigue = TEXT("MiningFatigue");
    // 2026-12-24 新增（設定見 docs/設定-元素作用與克制.md §二；尾端追加）
    static const FName OnFire        = TEXT("OnFire");        // 著火
    static const FName VisionFog     = TEXT("VisionFog");     // 視線遮蔽：霧
    static const FName VisionBlack   = TEXT("VisionBlack");   // 視線遮蔽：黑
    static const FName Blind         = TEXT("Blind");         // 失明
    static const FName Stagger       = TEXT("Stagger");       // 硬直（被擊退時）
    static const FName Glowing       = TEXT("Glowing");       // 發光（2026-12-25；光元素命中、折光、霜華、磷光）
    static const FName Wither        = TEXT("Wither");        // 凋零（異常狀態；與元素反應「凋零」不同）
    static const FName Rooted        = TEXT("Rooted");       // 紮根（行動封鎖、技能可用；被火傷或單次大傷害解除）
    static const FName Dust          = TEXT("Dust");          // 沙塵（命中率 −30%）
    static const FName Mirror        = TEXT("Mirror");        // 鏡像（正面；幻象反應）
    static const FName Slow          = TEXT("Slow");
    // 增益（2026-12-28；尾端追加）
    static const FName Deflect       = TEXT("Deflect");       // 偏折護盾
    static const FName Stealth       = TEXT("Stealth");       // 隱匿
    static const FName TimeHaste     = TEXT("TimeHaste");     // 加速時流
    static const FName Flight        = TEXT("Flight");        // 飛翔
    static const FName ReflectAttack = TEXT("ReflectAttack"); // 反射攻擊（綠色修飾；投射物與戰技各自一個狀態）
    static const FName Focus         = TEXT("Focus");         // 專注
    static const FName Absorb        = TEXT("Absorb");        // 吸收（護盾／生命／MP 三種各自一個）
    static const FName Thorns        = TEXT("Thorns");        // 反傷
    static const FName Lifesteal     = TEXT("Lifesteal");     // 吸血
    static const FName DamageImmunity = TEXT("DamageImmunity");   // 免疫某種傷害（2026-12-31；正面）
    static const FName Immunity      = TEXT("Immunity");      // 免疫異常狀態（2026-12-28；正面）          // 減速（2026-12-28；每層移速 −10%，最多 10 層，預設 5 秒；尾端追加）
    // 正面（已實作）
    static const FName SuperArmor      = TEXT("SuperArmor");
    static const FName Ethereal        = TEXT("Ethereal");
    static const FName Invincible      = TEXT("Invincible");
    static const FName BasicElemResist = TEXT("BasicElemResist");
    static const FName AdvElemResist   = TEXT("AdvElemResist");
    // 佔位（暫不實作，無對應 class）
    static const FName Seal         = TEXT("Seal");          // 封印
    static const FName MoveBan      = TEXT("MoveBan");       // 移動禁制
    static const FName AttackBan    = TEXT("AttackBan");     // 攻擊禁制
    static const FName Unconscious  = TEXT("Unconscious");  // 昏迷
    static const FName Dejection    = TEXT("Dejection");    // 沮喪
    static const FName Decadence    = TEXT("Decadence");    // 頹廢
    static const FName Rage         = TEXT("Rage");         // 憤怒
    static const FName Madness      = TEXT("Madness");      // 瘋狂
    static const FName Illusion     = TEXT("Illusion");     // 幻象
    static const FName Weakness     = TEXT("Weakness");     // 虛弱（2026-12-24 已實作 FWeaknessStatus）
    static const FName Aging        = TEXT("Aging");        // 老化
    static const FName Curse        = TEXT("Curse");        // 詛咒
    static const FName Tracked      = TEXT("Tracked");      // 被追蹤
    static const FName CritWound    = TEXT("CritWound");    // 重創
    static const FName Excitement   = TEXT("Excitement");   // 興奮
    static const FName Starvation   = TEXT("Starvation");   // 飢餓（2026-12-25；飽足＝0；尾端追加）
    // 暫時重傷（2026-12-26；部位受重傷；尾端追加）
    static const FName Limp           = TEXT("Limp");           // 跛行（腿）
    static const FName HandInjury     = TEXT("HandInjury");     // 手傷（臂）
    static const FName Concussion     = TEXT("Concussion");     // 腦震盪（頭）
    static const FName InternalInjury = TEXT("InternalInjury"); // 內傷（軀幹）
}

// ── 週期傷害基底（內部用）────────────────────────────────────────────────────
// 每層獨立計時，0.5s 觸發一次傷害；bUseDirect=true 為真實傷害（流血）。
// bLethal=false 時在瀕死（HP<=MaxHP*5%）停止輸出。
class FPeriodicDamageStatus : public FAbnormalStatusEffect
{
protected:
    static constexpr float NearDeathRatio = 0.05f;

    float             DmgPerTick;
    ESkillElementType DmgElem;
    float             TickInterval;
    bool              bUseDirect;
    bool              bLethal;
    int32             MaxStacksVal;
    float             TickTimer = 0.f;

    FPeriodicDamageStatus(float Dmg, ESkillElementType Elem, float Duration,
                          int32 MaxStacks, float Interval = 0.5f,
                          bool bDirect = false, bool bIsLethal = false)
        : DmgPerTick(Dmg), DmgElem(Elem), TickInterval(Interval)
        , bUseDirect(bDirect), bLethal(bIsLethal), MaxStacksVal(MaxStacks)
    { RemainingDuration = Duration; }

public:
    bool  IsStackable()  const override { return true; }
    int32 GetMaxStacks() const override { return MaxStacksVal; }

    void OnProcess(float DeltaTime, IElementalTarget* Target) override
    {
        if (!Target) return;
        TickTimer += DeltaTime;
        while (TickTimer >= TickInterval)
        {
            TickTimer -= TickInterval;
            if (!bLethal && !Target->IsNearDeathProtectionDisabled() && Target->GetHp() <= Target->GetMaxHp() * NearDeathRatio) break;
            if (bUseDirect)
                Target->TakeDirectDamage(DmgPerTick);
            else
                Target->TakeElementalDamage(DmgPerTick, DmgElem);
        }
    }
};

// ─── 負面狀態 ─────────────────────────────────────────────────────────────────

// 燒傷（可疊 10，3s，每層每 0.5s 10 火元素，瀕死停止）
class FBurnStatus final : public FPeriodicDamageStatus
{
public:
    explicit FBurnStatus(float Duration = 3.f, float Dmg = 10.f, int32 MaxS = 10)
        : FPeriodicDamageStatus(Dmg, ESkillElementType::Fire, Duration, MaxS) {}
    FName GetStatusId()    const override { return AbnormalStatusId::Burn; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("燒傷")); }
};

// 窒息（不可疊，每 0.5s 扣 MaxHP*15%，致命，由氧氣系統外部移除）
class FSuffocationStatus final : public FAbnormalStatusEffect
{
    float TickTimer    = 0.f;
    float TickInterval;
    float DmgRatio;
public:
    explicit FSuffocationStatus(float Interval = 0.5f, float Ratio = 0.15f)
        : TickInterval(Interval), DmgRatio(Ratio)
    { RemainingDuration = 1e30f; }

    FName GetStatusId()    const override { return AbnormalStatusId::Suffocation; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("窒息")); }

    void OnProcess(float DeltaTime, IElementalTarget* Target) override
    {
        if (!Target) return;
        TickTimer += DeltaTime;
        while (TickTimer >= TickInterval)
        {
            TickTimer -= TickInterval;
            Target->TakeDirectDamage(Target->GetMaxHp() * DmgRatio);
        }
    }
};

// 飢餓（2026-12-25 你定；docs/設定-食物與藥水.md §八）：飽足＝0 時由角色 Tick 套用、飽足 >0 移除。
// 每秒扣最大生命 5%（真實傷害，可致命、不受瀕死停止；無敵不擋），且所有回血手段無效。
class FStarvationStatus final : public FAbnormalStatusEffect
{
    float TickTimer = 0.f;
public:
    static constexpr float Interval = 1.f;
    static constexpr float DmgRatio = 0.05f;
    FStarvationStatus() { RemainingDuration = 1e30f; }
    FName GetStatusId()    const override { return AbnormalStatusId::Starvation; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("飢餓")); }
    bool  GetBlocksHealing() const override { return true; }
    void OnProcess(float DeltaTime, IElementalTarget* Target) override
    {
        if (!Target) return;
        TickTimer += DeltaTime;
        while (TickTimer >= Interval)
        {
            TickTimer -= Interval;
            Target->TakeDirectDamage(Target->GetMaxHp() * DmgRatio);
        }
    }
};

// ── 暫時重傷（2026-12-26；docs/設定-身體部位.md §八；數值是我補的草案）──────────────
// 都是不可疊、60 秒、同部位再重傷＝重新計時。
class FLimpStatus final : public FAbnormalStatusEffect      // 跛行（腿）：移速 −40%、跳躍高度 −50%、不能疾跑與翻滾
{
public:
    explicit FLimpStatus(float Duration = 60.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Limp; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("跛行")); }
    float GetSpeedPenalty()      const override { return 0.4f; }
    float GetJumpPenalty()       const override { return 0.5f; }
    bool  GetBlocksSprintRoll()  const override { return true; }
};
class FHandInjuryStatus final : public FAbnormalStatusEffect   // 手傷（臂）：攻速 −30%、投擲距離 −50%、不能持盾防禦
{
public:
    explicit FHandInjuryStatus(float Duration = 60.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::HandInjury; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("手傷")); }
    float GetAttackSpeedPenalty() const override { return 0.3f; }
    float GetThrowPenalty()       const override { return 0.5f; }
    bool  GetBlocksGuard()        const override { return true; }
};
class FConcussionStatus final : public FAbnormalStatusEffect   // 腦震盪（頭）：標記；暈眩 3 秒與霧 30 秒由套用處另外施加
{
public:
    explicit FConcussionStatus(float Duration = 60.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Concussion; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("腦震盪")); }
};
class FInternalInjuryStatus final : public FAbnormalStatusEffect   // 內傷（軀幹）：最大生命 −10%、回血效果 −50%
{
public:
    explicit FInternalInjuryStatus(float Duration = 60.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::InternalInjury; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("內傷")); }
    float GetMaxHpPenalty()   const override { return 0.1f; }
    float GetHealingPenalty() const override { return 0.5f; }
};

// 潮濕（不可疊，5s，OnApply 賦予水元素 Aura；impl 在 .cpp）
class FWetStatus final : public FAbnormalStatusEffect
{
public:
    explicit FWetStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Wet; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("潮濕")); }
    void  OnApply(IElementalTarget* Target) override;
};

// 凍傷（可疊 5，3s，每層每 0.5s 5 冰元素，瀕死停止；疊滿觸發結凍由 Component 處理）
class FFrostbiteStatus final : public FPeriodicDamageStatus
{
public:
    explicit FFrostbiteStatus(float Duration = 3.f, float Dmg = 5.f, int32 MaxS = 5)
        : FPeriodicDamageStatus(Dmg, ESkillElementType::Ice, Duration, MaxS) {}
    FName GetStatusId()    const override { return AbnormalStatusId::Frostbite; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("凍傷")); }
};

// 結凍（不可疊，行動封鎖，物理防禦完全移除）
class FFrozenStatus final : public FAbnormalStatusEffect
{
public:
    explicit FFrozenStatus(float Duration = 2.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Frozen; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("結凍")); }
    bool  GetImmobilizes()      const override { return true; }
    bool  GetCannotCastSkills() const override { return true; }
    float GetDefensePenalty()   const override { return 1.f; }
};

// 中毒（可疊 99999，3s，每層每 0.5s 8 毒元素，瀕死停止）
class FPoisonStatus final : public FPeriodicDamageStatus
{
public:
    explicit FPoisonStatus(float Duration = 3.f, float Dmg = 8.f, int32 MaxS = 99999)
        : FPeriodicDamageStatus(Dmg, ESkillElementType::Poison, Duration, MaxS) {}
    FName GetStatusId()    const override { return AbnormalStatusId::Poison; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("中毒")); }
};

// 暗蝕（可疊 10，3s，每層每 0.5s 20 暗元素，致命不停止）
class FDarkErosionStatus final : public FPeriodicDamageStatus
{
public:
    explicit FDarkErosionStatus(float Duration = 3.f, float Dmg = 20.f, int32 MaxS = 10)
        : FPeriodicDamageStatus(Dmg, ESkillElementType::Dark, Duration, MaxS, 0.5f, false, true) {}
    FName GetStatusId()    const override { return AbnormalStatusId::DarkErosion; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("暗蝕")); }
};

// 即死（OnApply 直接致命）
class FInstantDeathStatus final : public FAbnormalStatusEffect
{
public:
    explicit FInstantDeathStatus() { RemainingDuration = 0.f; }
    FName GetStatusId()    const override { return AbnormalStatusId::InstantDeath; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("即死")); }
    void OnApply(IElementalTarget* Target) override
    {
        if (Target) Target->TakeDirectDamage(1e9f);
    }
};

// 麻痺（可疊 10，1s，每層每 0.5s 7 雷元素，瀕死停止，行動+技能封鎖）
class FParalysisStatus final : public FPeriodicDamageStatus
{
public:
    explicit FParalysisStatus(float Duration = 1.f, float Dmg = 7.f, int32 MaxS = 10)
        : FPeriodicDamageStatus(Dmg, ESkillElementType::Thunder, Duration, MaxS) {}
    FName GetStatusId()    const override { return AbnormalStatusId::Paralysis; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("麻痺")); }
    bool  GetImmobilizes()      const override { return true; }
    bool  GetCannotCastSkills() const override { return true; }
};

// 能量封印（不可疊，持續時間由外部決定，鎖住所有 MP）
class FEnergySealStatus final : public FAbnormalStatusEffect
{
public:
    explicit FEnergySealStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::EnergySeal; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("能量封印")); }
    bool  GetCannotUseMP() const override { return true; }
};

// 封技（不可疊，持續時間由外部決定，技能+被動全失效）
class FSkillSealStatus final : public FAbnormalStatusEffect
{
public:
    explicit FSkillSealStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::SkillSeal; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("封技")); }
    bool  GetCannotCastSkills() const override { return true; }
};

// 流血（可疊 10，3s，每層每 0.5s 8 真實傷害，瀕死停止）
class FBleedStatus final : public FPeriodicDamageStatus
{
public:
    explicit FBleedStatus(float Duration = 3.f, float Dmg = 8.f, int32 MaxS = 10)
        : FPeriodicDamageStatus(Dmg, ESkillElementType::None, Duration, MaxS, 0.5f, true) {}
    FName GetStatusId()    const override { return AbnormalStatusId::Bleed; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("流血")); }
};

// 石化（不可疊，行動+技能封鎖，物理防禦完全移除）
class FPetrificationStatus final : public FAbnormalStatusEffect
{
public:
    explicit FPetrificationStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Petrification; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("石化")); }
    bool  GetImmobilizes()      const override { return true; }
    bool  GetCannotCastSkills() const override { return true; }
    float GetDefensePenalty()   const override { return 1.f; }
};

// 暈眩（不可疊，行動+技能封鎖）
class FDizzyStatus final : public FAbnormalStatusEffect
{
public:
    explicit FDizzyStatus(float Duration = 3.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Dizzy; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("暈眩")); }
    bool  GetImmobilizes()      const override { return true; }
    bool  GetCannotCastSkills() const override { return true; }
};

// 癱瘓（不可疊，行動封鎖但技能可用）
class FCrippleStatus final : public FAbnormalStatusEffect
{
public:
    explicit FCrippleStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Cripple; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("癱瘓")); }
    bool  GetImmobilizes() const override { return true; }
    // GetCannotCastSkills 保持 false = 技能仍可使用
};

// 恐懼（可疊 10，3s，每層 -10% 攻擊/移速/攻速；疊滿觸發極度恐懼由 Component 處理）
class FFearStatus final : public FAbnormalStatusEffect
{
    int32 MaxStacksVal;
public:
    explicit FFearStatus(float Duration = 3.f, int32 MaxS = 10)
        : MaxStacksVal(MaxS) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Fear; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("恐懼")); }
    bool  IsStackable()    const override { return true; }
    int32 GetMaxStacks()   const override { return MaxStacksVal; }
    float GetAttackPenalty()      const override { return 0.1f; }
    float GetSpeedPenalty()       const override { return 0.1f; }
    float GetAttackSpeedPenalty() const override { return 0.1f; }
};

// ── 異常狀態分類（2026-12-28；〔免疫異常狀態〕用，分類是我先分的、待你確認）──
//  控制類：行動或技能被封鎖、被強制的狀態（暈眩、結凍、石化、麻痺、癱瘓、極度恐懼、紮根、硬直、封技、能量封印）
//  減益類：其餘負面狀態（燒傷、流血、中毒、潮濕、凍傷、暗蝕、窒息、飢餓、恐懼、噩運、採掘疲勞、虛弱、著火、霧／黑、失明、凋零、沙塵、減速、即死…）
//  暫時重傷（跛行、手傷、腦震盪、內傷）是傷害的後果，不受免疫影響；正面狀態不受影響
namespace AbnormalStatusClass
{
    enum class EClass : uint8 { Control, Debuff, Injury, None };
    inline EClass Of(FName Id, bool bNegative)
    {
        if (!bNegative) return EClass::None;
        static const TSet<FName> Control = {
            AbnormalStatusId::Dizzy, AbnormalStatusId::Frozen, AbnormalStatusId::Petrification, AbnormalStatusId::Paralysis, AbnormalStatusId::Cripple,
            AbnormalStatusId::ExtremeFear, AbnormalStatusId::Rooted, AbnormalStatusId::Stagger, AbnormalStatusId::SkillSeal, AbnormalStatusId::EnergySeal };
        static const TSet<FName> Injury = { AbnormalStatusId::Limp, AbnormalStatusId::HandInjury, AbnormalStatusId::Concussion, AbnormalStatusId::InternalInjury };
        if (Control.Contains(Id)) return EClass::Control;
        if (Injury.Contains(Id))  return EClass::Injury;
        return EClass::Debuff;
    }
    inline uint8 MaskOf(EClass C) { return C == EClass::Control ? 1 : (C == EClass::Debuff ? 2 : 0); }
}

// 免疫異常狀態（正面）：持續期間內，施法者身上不會被加上對應類別的負面異常狀態（Mask 位元 1＝控制類、2＝減益類；全部＝3）。
// 可疊：不同範圍各自一層，各自計時。
class FImmunityStatus final : public FAbnormalStatusEffect
{
    uint8 Mask;
public:
    explicit FImmunityStatus(uint8 InMask, float Duration) : Mask(InMask) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Immunity; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("免疫異常狀態")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    bool  IsStackable()    const override { return true; }
    int32 GetMaxStacks()   const override { return 3; }
    uint8 GetImmunityMask() const override { return Mask; }
};

// 免疫某種傷害（2026-12-31 你定案：〔免疫傷害〕與〔爆炸保護〕）：持續期間內不受該類傷害。Type＝explosion／projectile／basic（基礎攻擊）／technique（戰技）／各元素 Id（fire…）；
// Level 只給爆炸用：1 小、2 中、3 大（免疫等級以下的爆炸；〔免疫爆炸傷害〕＝3 全部）。可疊：各自計時。
class FDamageImmunityStatus final : public FAbnormalStatusEffect
{
    FName Type; int32 Level;
public:
    FDamageImmunityStatus(FName InType, int32 InLevel, float Duration) : Type(InType), Level(InLevel) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::DamageImmunity; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("免疫傷害")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    bool  IsStackable()    const override { return true; }
    int32 GetMaxStacks()   const override { return 40; }
    FName GetDamageImmunityType() const override { return Type; }
    int32 GetImmunityLevel() const override { return Level; }
};

// ── 增益（2026-12-28 你定案；docs/設定-增益狀態.md）──────────────────────────────
// 偏折護盾：預設 6 秒；正前方 120° 內的投射物被偏折（反射方向，不造成傷害）；能量衝擊與近戰不受影響；不疊
class FDeflectStatus final : public FAbnormalStatusEffect
{
public:
    explicit FDeflectStatus(float Duration = 6.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Deflect; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("偏折護盾")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    bool  GetDeflects()    const override { return true; }
};
// 隱匿：預設 10 秒；偵測距離縮到 1/4；自己出手（會造成傷害的技能）或受傷就解除；不疊
class FStealthStatus final : public FAbnormalStatusEffect
{
public:
    explicit FStealthStatus(float Duration = 10.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Stealth; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("隱匿")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    bool  GetStealthed()   const override { return true; }
};
// 加速時流：預設 5 秒；自己的計時（技能冷卻、其他狀態的倒數）流速 ×1.5；MP 消耗不變；不疊。自己的倒數照真實時間
class FTimeHasteStatus final : public FAbnormalStatusEffect
{
public:
    explicit FTimeHasteStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::TimeHaste; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("加速時流")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    float GetTimeFlowBonus() const override { return 0.5f; }
};
// 飛翔：預設 10 秒；期間可以進行飛行；時間到若還在飛就落下。原本就能飛的實體沒有效果；不疊
class FFlightStatus final : public FAbnormalStatusEffect
{
public:
    explicit FFlightStatus(float Duration = 10.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Flight; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("飛翔")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    bool  GetGrantsFlight() const override { return true; }
};
// 反射攻擊（綠色修飾〔反射攻擊〕，原橙色；2026-12-28 你定案）：期間內，投射物（Bits 1）直接彈回去、戰技（Bits 2）的傷害與效果反彈給攻擊者
class FReflectAttackStatus final : public FAbnormalStatusEffect
{
    uint8 Bits;   // 1 投射物、2 戰技
public:
    FReflectAttackStatus(uint8 InBits, float Duration) : Bits(InBits) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return FName(*(FString(TEXT("ReflectAttack_")) + FString::FromInt(Bits))); }
    FText GetDisplayName() const override { return FText::FromString(TEXT("反射攻擊")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    bool  GetReflectsProjectiles() const override { return (Bits & 1) != 0; }
    bool  GetReflectsTechniques()  const override { return (Bits & 2) != 0; }
};
// 專注：預設 8 秒；施法與蓄力不會被「受傷造成的打斷」（蓄力攻擊的擊退）打斷；暈眩、結凍等控制類狀態與〔打斷〕刻印仍然有效；不疊。比霸體窄
class FFocusStatus final : public FAbnormalStatusEffect
{
public:
    explicit FFocusStatus(float Duration = 8.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Focus; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("專注")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    bool  GetProtectsCasting() const override { return true; }
};
// 反傷（綠色修飾〔反傷〕）：期間內，受到傷害的 Ratio 反彈給攻擊者（真實傷害，不會再被反傷）；不疊（再套用刷新時間）
class FThornsStatus final : public FAbnormalStatusEffect
{
    float Ratio;
public:
    FThornsStatus(float InRatio, float Duration) : Ratio(InRatio) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Thorns; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("反傷")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    float GetThornsRatio() const override { return Ratio; }
};
// 吸血（綠色修飾〔吸血〕）：期間內，造成傷害的 Ratio 轉成自己的生命
class FLifestealStatus final : public FAbnormalStatusEffect
{
    float Ratio;
public:
    FLifestealStatus(float InRatio, float Duration) : Ratio(InRatio) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Lifesteal; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("吸血")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    float GetLifestealRatio() const override { return Ratio; }
};
// 吸收（綠色修飾〔吸收〕）：期間內，受到傷害的 Ratio 轉成護盾（Mode 0）／生命（1）／MP（2）；三種模式各自一個狀態
class FAbsorbStatus final : public FAbnormalStatusEffect
{
    uint8 Mode; float Ratio;
public:
    FAbsorbStatus(uint8 InMode, float InRatio, float Duration) : Mode(InMode), Ratio(InRatio) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return FName(*(FString(TEXT("Absorb_")) + FString::FromInt(Mode))); }
    FText GetDisplayName() const override { return FText::FromString(TEXT("吸收")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    float GetAbsorbRatio(uint8 M) const override { return M == Mode ? Ratio : 0.f; }
};

// 臨時強化（2026-12-28 你定案，綠色修飾〔臨時強化〕；正面）：持續期間內，某個戰鬥屬性增加指定的百分比（以套用當下的數值為基準），到期還原。
// 每個屬性各自一個狀態（再次套用同屬性＝只刷新持續時間，不疊第二層）。基準是 0 的屬性（例如沒有防禦的人加物理防禦）不會有效果。
// 屬性鍵：crit_rate 暴擊率、crit_dmg 暴擊傷害倍率、phys_def 物理防禦、energy_def 能量防禦、hit_rate 命中率、power 力量（物理攻擊力；目前只有 NPC、野獸的普通攻擊吃它）
class FTempBoostStatus final : public FAbnormalStatusEffect
{
    FName AttrKey; float Pct; float Applied = 0.f;
public:
    FTempBoostStatus(FName InAttr, float InPct, float Duration) : AttrKey(InAttr), Pct(InPct) { RemainingDuration = Duration; }
    static float* FieldOf(FCharacterStats& S, FName Key)
    {
        if (Key == TEXT("crit_rate"))   return &S.CritRate;
        if (Key == TEXT("crit_dmg"))    return &S.CritDmgMult;
        if (Key == TEXT("phys_def"))    return &S.PhysicalDefense;
        if (Key == TEXT("energy_def"))  return &S.EnergyDefense;
        if (Key == TEXT("hit_rate"))    return &S.HitRate;
        if (Key == TEXT("power"))       return &S.Power;
        return nullptr;
    }
    FName GetStatusId()    const override { return FName(*(FString(TEXT("TempBoost_")) + AttrKey.ToString())); }
    FText GetDisplayName() const override { return FText::FromString(TEXT("臨時強化")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    void OnApply(IElementalTarget* Target) override
    {
        if (FCharacterStats* S = Target ? Target->GetStatsMutable() : nullptr)
            if (float* F = FieldOf(*S, AttrKey)) { Applied = *F * Pct; *F += Applied; }
    }
    void OnRemove(IElementalTarget* Target) override
    {
        if (Applied == 0.f) return;
        if (FCharacterStats* S = Target ? Target->GetStatsMutable() : nullptr)
            if (float* F = FieldOf(*S, AttrKey)) *F -= Applied;
        Applied = 0.f;
    }
};

// 減速（2026-12-28 使用者定案；取代舊的〔減速〕刻印）：可疊 10 層，每層移動速度 −10%，預設持續 5 秒（附加時可設定秒數）
class FSlowStatus final : public FAbnormalStatusEffect
{
    int32 MaxStacksVal;
public:
    explicit FSlowStatus(float Duration = 5.f, int32 MaxS = 10)
        : MaxStacksVal(MaxS) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Slow; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("減速")); }
    bool  IsStackable()    const override { return true; }
    int32 GetMaxStacks()   const override { return MaxStacksVal; }
    float GetSpeedPenalty() const override { return 0.1f; }
};

// 極度恐懼（不可疊，恐懼疊滿時由 Component 觸發，恐懼降層時由 Component 移除）
class FExtremeFearStatus final : public FAbnormalStatusEffect
{
public:
    explicit FExtremeFearStatus() { RemainingDuration = 1e30f; }
    FName GetStatusId()    const override { return AbnormalStatusId::ExtremeFear; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("極度恐懼")); }
    bool  GetImmobilizes()      const override { return true; }
    bool  GetCannotCastSkills() const override { return true; }
};

// 噩運（可疊 10，3s，每層 -5 幸運值）
class FBadLuckStatus final : public FAbnormalStatusEffect
{
    int32 MaxStacksVal;
    float LuckPenPerStack;
public:
    explicit FBadLuckStatus(float Duration = 3.f, int32 MaxS = 10, float PenPerStack = 5.f)
        : MaxStacksVal(MaxS), LuckPenPerStack(PenPerStack) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::BadLuck; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("噩運")); }
    bool  IsStackable()    const override { return true; }
    int32 GetMaxStacks()   const override { return MaxStacksVal; }
    float GetLuckPenalty() const override { return LuckPenPerStack; }
};

// 採掘疲勞（可疊 3，180s，每層 -30% 採掘速度）
class FMiningFatigueStatus final : public FAbnormalStatusEffect
{
    int32 MaxStacksVal;
    float SpeedPenPerStack;
public:
    explicit FMiningFatigueStatus(float Duration = 180.f, int32 MaxS = 3, float PenPerStack = 0.3f)
        : MaxStacksVal(MaxS), SpeedPenPerStack(PenPerStack) { RemainingDuration = Duration; }
    FName GetStatusId()           const override { return AbnormalStatusId::MiningFatigue; }
    FText GetDisplayName()        const override { return FText::FromString(TEXT("採掘疲勞")); }
    bool  IsStackable()           const override { return true; }
    int32 GetMaxStacks()          const override { return MaxStacksVal; }
    float GetMiningSpeedPenalty() const override { return SpeedPenPerStack; }
};

// ─── 正面狀態 ─────────────────────────────────────────────────────────────────

// 霸體（免疫所有行動/技能封鎖）
class FSuperarmorStatus final : public FAbnormalStatusEffect
{
public:
    explicit FSuperarmorStatus(float Duration = 1.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::SuperArmor; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("霸體")); }
    EAbnormalPolarity GetPolarity()  const override { return EAbnormalPolarity::Positive; }
    bool  GetHasSuperArmor()        const override { return true; }
};

// 虛化（穿透；碰撞層切換待 Phase C）
class FEtherealStatus final : public FAbnormalStatusEffect
{
public:
    explicit FEtherealStatus(float Duration = 1.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Ethereal; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("虛化")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    bool  GetIsEthereal()           const override { return true; }
};

// 無敵（傷害歸零；FCombatResolver 接入待 Phase C）
class FInvincibleStatus final : public FAbnormalStatusEffect
{
public:
    explicit FInvincibleStatus(float Duration = 1.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Invincible; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("無敵")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
    bool  GetIsInvincible()         const override { return true; }
};

// 基礎元素抵抗
class FBasicElemResistStatus final : public FAbnormalStatusEffect
{
public:
    explicit FBasicElemResistStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::BasicElemResist; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("基礎元素抵抗")); }
    EAbnormalPolarity GetPolarity()          const override { return EAbnormalPolarity::Positive; }
    bool  GetHasBasicElemResistance()        const override { return true; }
};

// 進階元素抵抗
class FAdvancedElemResistStatus final : public FAbnormalStatusEffect
{
public:
    explicit FAdvancedElemResistStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::AdvElemResist; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("進階元素抵抗")); }
    EAbnormalPolarity GetPolarity()             const override { return EAbnormalPolarity::Positive; }
    bool  GetHasAdvancedElemResistance()        const override { return true; }
};

// ─── 2026-12-24 新增狀態（設定：docs/設定-元素作用與克制.md §二）──────────────────

// 虛弱（可疊 5，3s，每層：物理／能量攻擊力、物理／能量防禦、移速各 -10%，加算最多 -50%）
// 每層獨立計時（與燒傷等現有疊層狀態一致）。
// 接線：移速（TotalSpeedPenalty）、物理防禦（GetStatusDefensePenalty）、能量防禦（GetStatusEnergyDefensePenalty）、
// 攻擊力（FAttackerInfo::AttackPenalty，攻擊者身上的懲罰）都由 FCombatResolver 讀取。
class FWeaknessStatus final : public FAbnormalStatusEffect
{
    int32 MaxStacksVal;
public:
    static constexpr float PenaltyPerStack = 0.1f;
    explicit FWeaknessStatus(float Duration = 3.f, int32 MaxS = 5)
        : MaxStacksVal(MaxS) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Weakness; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("虛弱")); }
    bool  IsStackable()    const override { return true; }
    int32 GetMaxStacks()   const override { return MaxStacksVal; }
    float GetAttackPenalty()  const override { return PenaltyPerStack; }
    float GetDefensePenalty() const override { return PenaltyPerStack; }
    float GetEnergyDefensePenalty() const override { return PenaltyPerStack; }
    float GetSpeedPenalty()   const override { return PenaltyPerStack; }
};

// 著火（不可疊，5s，重複施加＝刷新）
// 每 1 秒附加 1 層燒傷並造成 10 點火元素傷害（HP<=5% 停止，不致命）——
// 這段由 USpecialStatusComponent 處理（需要操作同一元件的其他狀態）。
// 進入水／被潮濕／結凍時熄滅，也在元件裡處理。
// 尚未接線：光源（亮度 10）、環境溫度 +30°C、傳染實體／可燃材質／可燃掉落物、火焰特效。
class FOnFireStatus final : public FAbnormalStatusEffect
{
public:
    static constexpr float TickInterval = 1.f;
    static constexpr float DamagePerTick = 10.f;
    explicit FOnFireStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::OnFire; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("著火")); }
};

// 視線遮蔽：霧（不可疊，3s）。畫面白霧由 UVisionOverlayWidget 顯示；本身無數值效果。
class FVisionFogStatus final : public FAbnormalStatusEffect
{
public:
    explicit FVisionFogStatus(float Duration = 3.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::VisionFog; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("視線遮蔽：霧")); }
};

// 視線遮蔽：黑（可疊 3，每層 3s）；疊滿第 3 層時由 USpecialStatusComponent 觸發「失明」並清掉所有黑層。
class FVisionBlackStatus final : public FAbnormalStatusEffect
{
    int32 MaxStacksVal;
public:
    explicit FVisionBlackStatus(float Duration = 3.f, int32 MaxS = 3)
        : MaxStacksVal(MaxS) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::VisionBlack; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("視線遮蔽：黑")); }
    bool  IsStackable()    const override { return true; }
    int32 GetMaxStacks()   const override { return MaxStacksVal; }
};

// 失明（不可疊，1.5s）：畫面整片黑，HUD 保留。獨立狀態，任何來源都可直接施加。
class FBlindStatus final : public FAbnormalStatusEffect
{
public:
    explicit FBlindStatus(float Duration = 1.5f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Blind; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("失明")); }
};

// 硬直（不可疊，擊退期間＋0.15 秒）：不能移動、不能攻擊與施放；由擊退（ApplyKnockbackMotion）施加給敵人與 NPC。
// 與暈眩的差別：時間短、完全由擊退決定，不吃狀態圖示的一般設定。
class FStaggerStatus final : public FAbnormalStatusEffect
{
public:
    explicit FStaggerStatus(float Duration = 0.4f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Stagger; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("硬直")); }
    bool  GetImmobilizes()      const override { return true; }
    bool  GetCannotCastSkills() const override { return true; }
};

// 發光（不可疊，5s）：光元素命中等來源施加。效果＝可被透視、醒目標記、不顯示名稱與血量（設定：docs/設定-元素作用與克制.md §九）。
// 目前只有狀態本身（HasStatus(Glowing) 可查）；亮度 8 的光源、透視與標記的表現尚未接。
class FGlowingStatus final : public FAbnormalStatusEffect
{
public:
    explicit FGlowingStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Glowing; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("發光")); }
};

// 凋零（異常狀態；最多 5 層，各層獨立計時 5 秒；2026-12-25 你的規格，與元素反應「凋零」不同）
//   ① 疊上一層的當下：造成最大生命 2～5%（隨機）的真實傷害——這個傷害只在疊層時發生（OnApply）。
//   ② 持續期間：每層每秒造成最大生命 1% 的真實傷害；每層每次造成此傷害後有 50% 機率立即移除該層。
//   ③ 只要身上有凋零，該實體所受任何傷害都移除「不致死」特性（週期傷害的瀕死停止失效）。
// 補充（我補的、你確認 OK）：疊滿 5 層後再施加不刷新；兩種傷害都是真實傷害（TakeDirectDamage，會致死）。
class FWitherStatus final : public FAbnormalStatusEffect
{
    float Timer = 0.f;
public:
    static constexpr float TickInterval   = 1.f;
    static constexpr float TickRatio      = 0.01f;
    static constexpr float ApplyRatioMin  = 0.02f;
    static constexpr float ApplyRatioMax  = 0.05f;
    static constexpr float RemoveChance   = 0.5f;
    explicit FWitherStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Wither; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("凋零")); }
    bool  IsStackable()    const override { return true; }
    int32 GetMaxStacks()   const override { return 5; }
    bool  GetRemovesNearDeathProtection() const override { return true; }
    void OnApply(IElementalTarget* Target) override
    {
        if (Target) Target->TakeDirectDamage(Target->GetMaxHp() * FMath::FRandRange(ApplyRatioMin, ApplyRatioMax));
    }
    void OnProcess(float DeltaTime, IElementalTarget* Target) override
    {
        if (!Target) return;
        Timer += DeltaTime;
        while (Timer >= TickInterval)
        {
            Timer -= TickInterval;
            Target->TakeDirectDamage(Target->GetMaxHp() * TickRatio);
            if (FMath::FRand() < RemoveChance) { RemainingDuration = 0.f; return; }   // 這一層立即移除
        }
    }
};

// 沙塵（不可疊，3s，重複＝刷新）：命中率 −30%（直接減，下限 0）。進水或被潮濕時解除（USpecialStatusComponent 處理）。
class FDustStatus final : public FAbnormalStatusEffect
{
public:
    explicit FDustStatus(float Duration = 3.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Dust; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("沙塵")); }
    float GetHitRatePenalty() const override { return 0.3f; }
};

// 鏡像（正面，不可疊，5s，重複＝刷新）：本體有 2～4 個假身（AMirrorImageActor）。
// 狀態本身只是旗標；假身由幻象反應生成，各自有 5 秒壽命。
class FMirrorStatus final : public FAbnormalStatusEffect
{
public:
    explicit FMirrorStatus(float Duration = 5.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Mirror; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("鏡像")); }
    EAbnormalPolarity GetPolarity() const override { return EAbnormalPolarity::Positive; }
};

// 紮根（不可疊，2s；紮根反應）：只封鎖移動，技能仍可用（與癱瘓相同的封鎖，但有自己的解除條件）。
// 解除：時間到、受到火元素傷害、單次傷害 ≥ 最大生命 20%（FCombatResolver 的 NotifyDamageTaken 處理）。
class FRootedStatus final : public FAbnormalStatusEffect
{
public:
    explicit FRootedStatus(float Duration = 2.f) { RemainingDuration = Duration; }
    FName GetStatusId()    const override { return AbnormalStatusId::Rooted; }
    FText GetDisplayName() const override { return FText::FromString(TEXT("紮根")); }
    bool  GetImmobilizes() const override { return true; }
};

