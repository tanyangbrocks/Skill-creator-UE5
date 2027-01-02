#pragma once
// 由 scripts/build_vfx_table.py 產生，請勿手改。特效 Id 常數；要新增請改腳本資料再重跑。
// 用法：FName(EffectId::SlashLight) → UEffectRegistry::Find()。Id 對應哪個資產由登記表決定，程式不管。
#include "CoreMinimal.h"

namespace EffectId
{
    inline constexpr const TCHAR* SlashLight = TEXT("slash_light");  // A 輕攻擊（揮砍）
    inline constexpr const TCHAR* SlashHeavy = TEXT("slash_heavy");  // A 重攻擊
    inline constexpr const TCHAR* ChargeLoop = TEXT("charge_loop");  // A 蓄力攻擊（蓄力中）
    inline constexpr const TCHAR* ChargeRelease = TEXT("charge_release");  // A 蓄力攻擊（釋放）
    inline constexpr const TCHAR* RollAfterimage = TEXT("roll_afterimage");  // A 翻滾
    inline constexpr const TCHAR* SlideDust = TEXT("slide_dust");  // A 滑鏟
    inline constexpr const TCHAR* Backdash = TEXT("backdash");  // A 快速後撤（L）
    inline constexpr const TCHAR* SprintTrail = TEXT("sprint_trail");  // A 疾跑／超速跑
    inline constexpr const TCHAR* JumpRing = TEXT("jump_ring");  // A 起跳／二段跳／大跳
    inline constexpr const TCHAR* LandDust = TEXT("land_dust");  // A 落地
    inline constexpr const TCHAR* FlyTrail = TEXT("fly_trail");  // A 飛行／疾飛
    inline constexpr const TCHAR* GuardShield = TEXT("guard_shield");  // A 防禦
    inline constexpr const TCHAR* ParrySpark = TEXT("parry_spark");  // A 彈反成功
    inline constexpr const TCHAR* MineDebris = TEXT("mine_debris");  // A 採掘揮動
    inline constexpr const TCHAR* HitSpark = TEXT("hit_spark");  // A 受擊
    inline constexpr const TCHAR* DeathFade = TEXT("death_fade");  // A 死亡
    inline constexpr const TCHAR* FormStrike = TEXT("form_strike");  // B 打擊
    inline constexpr const TCHAR* FormSlash = TEXT("form_slash");  // B 斬擊
    inline constexpr const TCHAR* FormPierce = TEXT("form_pierce");  // B 刺擊
    inline constexpr const TCHAR* FormSmash = TEXT("form_smash");  // B 敲擊
    inline constexpr const TCHAR* FormChop = TEXT("form_chop");  // B 砍擊
    inline constexpr const TCHAR* FormFanBlast = TEXT("form_fan_blast");  // B 扇形衝擊
    inline constexpr const TCHAR* FormMultiHit = TEXT("form_multi_hit");  // B 多重連擊
    inline constexpr const TCHAR* FormWhirlwind = TEXT("form_whirlwind");  // B 迴旋旋風
    inline constexpr const TCHAR* FormQuickChain = TEXT("form_quick_chain");  // B 快速連擊
    inline constexpr const TCHAR* FormMultiBody = TEXT("form_multi_body");  // B 多重身
    inline constexpr const TCHAR* FormWave = TEXT("form_wave");  // B 能量衝擊波
    inline constexpr const TCHAR* FormGiantShadow = TEXT("form_giant_shadow");  // B 巨大能量虛影
    inline constexpr const TCHAR* FormWeakPoint = TEXT("form_weak_point");  // B 弱點打擊
    inline constexpr const TCHAR* FormCustomPath = TEXT("form_custom_path");  // B 自訂路徑
    inline constexpr const TCHAR* ImpactSelf = TEXT("impact_self");  // C 身邊擴散
    inline constexpr const TCHAR* ImpactFan = TEXT("impact_fan");  // C 扇形衝擊
    inline constexpr const TCHAR* ImpactLine = TEXT("impact_line");  // C 直線衝擊
    inline constexpr const TCHAR* ImpactFar = TEXT("impact_far");  // C 遠處
    inline constexpr const TCHAR* ProjBolt = TEXT("proj_bolt");  // D 能量彈
    inline constexpr const TCHAR* ProjArrow = TEXT("proj_arrow");  // D 能量箭矢
    inline constexpr const TCHAR* ProjHitBurst = TEXT("proj_hit_burst");  // D 命中爆點
    inline constexpr const TCHAR* ProjPierce = TEXT("proj_pierce");  // D 穿透
    inline constexpr const TCHAR* ProjBounce = TEXT("proj_bounce");  // D 反彈
    inline constexpr const TCHAR* ProjTracking = TEXT("proj_tracking");  // D 追蹤（小／長期／絕對）
    inline constexpr const TCHAR* ProjSplit = TEXT("proj_split");  // D 分裂
    inline constexpr const TCHAR* ProjMuzzle = TEXT("proj_muzzle");  // D 連射／多重射擊／散射／陣型
    inline constexpr const TCHAR* ProjPhase = TEXT("proj_phase");  // D 相位躍遷
    inline constexpr const TCHAR* ProjAccel = TEXT("proj_accel");  // D 加速
    inline constexpr const TCHAR* BoomSmall = TEXT("boom_small");  // E 小爆炸
    inline constexpr const TCHAR* BoomLarge = TEXT("boom_large");  // E 大爆炸
    inline constexpr const TCHAR* BoomHuge = TEXT("boom_huge");  // E 超大爆炸
    inline constexpr const TCHAR* TerrainChunkSmoke = TEXT("terrain_chunk_smoke");  // E 地形碎塊飛出／新斷面燒紅
    inline constexpr const TCHAR* ExplosionGuard = TEXT("explosion_guard");  // E 爆炸保護／免疫爆炸
    inline constexpr const TCHAR* ElemAura = TEXT("elem_aura");  // F 元素附著（身上光環）
    inline constexpr const TCHAR* ElemHit = TEXT("elem_hit");  // F 元素命中
    inline constexpr const TCHAR* ElemReaction = TEXT("elem_reaction");  // F 元素反應
    inline constexpr const TCHAR* BuffDeflectShield = TEXT("buff_deflect_shield");  // G 偏折護盾
    inline constexpr const TCHAR* BuffSuperarmor = TEXT("buff_superarmor");  // G 霸體／無敵
    inline constexpr const TCHAR* BuffStealth = TEXT("buff_stealth");  // G 隱匿
    inline constexpr const TCHAR* BuffHasteFlyFocus = TEXT("buff_haste_fly_focus");  // G 加速時流／飛翔／專注
    inline constexpr const TCHAR* BuffAbsorbThorns = TEXT("buff_absorb_thorns");  // G 吸收／反傷／臨時強化／免疫傷害
    inline constexpr const TCHAR* StatusAbnormal = TEXT("status_abnormal");  // G 異常狀態（燃燒、中毒、凍結、暈眩、恐懼、石化、麻痺、流血…）
    inline constexpr const TCHAR* Domain = TEXT("domain");  // H 領域
    inline constexpr const TCHAR* Summon = TEXT("summon");  // H 召喚
    inline constexpr const TCHAR* Teleport = TEXT("teleport");  // H 傳送陣／傳送
    inline constexpr const TCHAR* Mark = TEXT("mark");  // H 標記
    inline constexpr const TCHAR* CastWindup = TEXT("cast_windup");  // H 技能施放前搖（吟唱）
    inline constexpr const TCHAR* EmoBerserk = TEXT("emo_berserk");  // I 失控：狂暴
    inline constexpr const TCHAR* EmoBreakOther = TEXT("emo_break_other");  // I 失控：崩潰／麻木／驚慌
    inline constexpr const TCHAR* EmoChaosWarning = TEXT("emo_chaos_warning");  // I 心緒大亂預警
    inline constexpr const TCHAR* LevelUp = TEXT("level_up");  // J 升級
    inline constexpr const TCHAR* SkillLearned = TEXT("skill_learned");  // J 存下新技能／學會技能
    inline constexpr const TCHAR* QuestDone = TEXT("quest_done");  // J 完成任務
    inline constexpr const TCHAR* SleepWake = TEXT("sleep_wake");  // J 睡覺／醒來
    inline constexpr const TCHAR* WorldParticles = TEXT("world_particles");  // J 水花／火焰蔓延／煙／方塊破壞碎屑

    inline constexpr const TCHAR* MineFrame = TEXT("mine_frame");  // A 採掘框（準心對準時框出整個採掘形狀；2027-01-02 新增）
    inline constexpr const TCHAR* MineProgress = TEXT("mine_progress");  // A 採掘進度色塊（從形狀中心往外擴散；2027-01-02 新增）

    inline constexpr int32 Count = 73;
}
