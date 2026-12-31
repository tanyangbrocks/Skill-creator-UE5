#pragma once
#include "CoreMinimal.h"
#include "CharacterStats.h"
#include "ElementType.h"
#include "AttackerInfo.h"
#include "Knockback.h"
#include "GridPos.h"

class ICombatant;
class FTileWorld3D;
class UWorld;
class AActor;

// 傷害來源標記（2026-12-31，供〔免疫傷害〕判斷）：呼叫端在造成傷害的範圍內放一個 FDamageSourceScope，傷害管線讀目前標記。
// 標記：explosion／projectile／technique／basic；沒標記的物理傷害算 basic（基礎攻擊）。只在遊戲執行緒使用。
struct SKILLCREATORRUNTIME_API FDamageSourceScope
{
    explicit FDamageSourceScope(FName Tag);
    ~FDamageSourceScope();
    static FName Current();
private:
    FName Prev;
};

// 集中所有傷害公式（B-3 管線）的靜態解算器。
// 從 ASkillCreatorCharacter / ANPCCharacter / ABeastCharacter 三份重複邏輯提取而來。
// 所有方法：計算最終傷害 → 呼叫 Target.ApplyFinalDamage()；不直接操作 HP。
struct FCombatResolver
{
    // 物理傷害：FCharacterStats::ResolvePhysicalDmg（命中/閃避/2步防禦/暴擊）
    // 回傳 true=命中（ApplyFinalDamage 已呼叫），false=miss/dodge
    static bool TakePhysicalDamage(ICombatant& Target, float Dmg,
                                   const FCharacterStats* Atk = nullptr,
                                   const FAttackerInfo* AttackerInfo = nullptr);

    // 撞擊傷害（2026-12-24）：墜落、撞牆、撞實體、物品撞擊共用。
    //   DealImpactDamage：套「無敵」（無敵不受傷）與狀態增傷（結凍 +20% 等）後直接扣血，**不吃防禦、元素抗性、暴擊、閃避**（真實傷害）。
    //   ResolveCollision：A 與 B 相撞（B 傳 nullptr＝撞牆）；依 ImpactDamage::Collision 算總動能再按質量反比分配，並各自 DealImpactDamage。
    //   ResolveItemCollision：物品撞到 Victim（物品沒有血量，只算 Victim 的那份）。
    static void DealImpactDamage(ICombatant& Target, float Dmg);
    // 真實傷害（2026-12-25，現象系統的領域用）：擋無敵，其餘全不吃（防禦、抗性、閃避、暴擊、增傷都不算）。
    static void DealTrueDamage(ICombatant& Target, float Dmg);
    static void ResolveCollision(ICombatant& A, ICombatant* B, float RelativeSpeedTilesPerSec);
    static void ResolveItemCollision(ICombatant& Victim, float ItemMass, float RelativeSpeedTilesPerSec);
    // 2026-12-25：兩者「原速度」都納入的版本（相對速度＝A 沿 Dir 的速度 − B 沿 Dir 的速度），並做動量傳遞：
    //   碰撞後共同速度 v′ ＝ (mA·vA + mB·vB) ÷ (mA + mB)；被撞的 B 以 v′ 被推開（吃抗擊退、霸體免疫；v′ < 8 格/秒不動）。
    //   A 撞停在原格（既有行為）。B 為 nullptr＝牆，沿用 ResolveCollision。回傳 B 獲得的 v′（格/秒）。
    static float ResolveCollisionMomentum(ICombatant& A, ICombatant* B, float ASpeedAlongDir, FVector2D Dir);
    // 飛行物（投擲物品、碎塊）撞實體：ItemSpeed＝物體總速度（格/秒），Dir＝水平飛行方向（格座標 X、Z）。
    //   回傳碰撞後物體的速度（共同速度 v′，格/秒），呼叫端據此縮放物體速度。
    static float ResolveFlyingBodyCollision(ICombatant& Victim, float BodyMass, float BodySpeedTiles, FVector2D Dir);
    // 每幀對飛行物做撞擊偵測（沿這幀位移每 0.5 格取樣；速度 < 8 格/秒不檢查）。撞到回傳 true 並填 OutPostSpeedRatio（碰撞後速度÷碰撞前）。
    static bool ProbeFlyingBodyImpact(UWorld* World, FTileWorld3D& TW, const FVector& Now, const FVector& Delta,
                                      float DeltaTime, float BodyMass, AActor* IgnoreActor, float& OutPostSpeedRatio);

    // 擊退入口（2026-12-24）：依通用公式（質量、抗擊退、霸體免疫）算出位移與歷時後交給目標執行。
    // Falloff 是群體衰減（0～1，單體傳 1）。回傳實際位移（格），0＝沒被推（太小、免疫或已死）。
    static float ApplyKnockback(ICombatant& Target, const FKnockbackSpec& Spec, float Falloff = 1.f);
    // 群體擊退：以 Center 為爆心、RadiusTiles 為半徑，對範圍內每個目標依距離線性衰減；方向由爆心向外。
    static void ApplyGroupKnockback(const TArray<ICombatant*>& Targets, FGridPos Center,
                                    float RadiusTiles, const FKnockbackSpec& Spec);

    // 玩家技能傷害的統一入口（2026-12-24：玩家技能傷害改走傷害管線，原本是直接 ApplyFinalDamage）。
    //   有元素 → 元素傷害（吃能量防禦、元素抗性、克制、暴擊…）；沒有元素 → 能量傷害（ManaTypeKey 指定 MP 類型防禦）。
    //   Caster 為施法者實體，提供攻擊力懲罰、命中暴擊數值與身上元素；傳 nullptr 則只用傷害帶的元素。
    //   Hit（2026-12-26）：命中位置（選用）；有就依命中的身體部位套倍率、分部位防具、累計傷勢（docs/設定-身體部位.md）。
    static void DealSpellDamage(ICombatant& Target, float Dmg, ESkillElementType Elem,
                                FName ManaTypeKey, const ICombatant* Caster, const FDamageHitLocation* Hit = nullptr,
                                const FSpellDamageMods* Mods = nullptr);

    // 固定傷害（刻印〔固定傷害〕，2026-12-27）：一個固定數字，不受攻擊者攻擊力懲罰、傷害增幅、身體部位倍率影響，
    // 不吃防禦與減傷、不暴擊，但吃命中閃避與元素抗性（抗性可被〔無視抗性〕抵銷）。Elem 為 None 時沒有抗性可言。
    static void DealFixedDamage(ICombatant& Target, float Amount, ESkillElementType Elem,
                                const ICombatant* Caster, const FSpellDamageMods* Mods = nullptr);

    // 近戰命中位置（2026-12-26）：水平位置取目標身體中心；高度由攻擊者決定——
    //   玩家（傳入 PitchUpRad：視角向上為正）：眼睛高度＋tan(仰角)×水平距離，往上瞄就打到頭、往下瞄就打到腿；
    //   其他攻擊者（PitchUpRad＝0）：攻擊者身高的 0.55 處（胸口高度），打一般身高的目標＝軀幹。
    //   攻擊者或目標沒有身體方盒時回傳 None（不分部位）。
    static FDamageHitLocation MakeMeleeHit(const ICombatant& Attacker, const ICombatant& Target, float PitchUpRad = 0.f);

    // 近戰命中位置（動畫通知判定用，2026-12-27）：命中點由手骨球的實際接觸點決定，不再估高度。
    //   WorldPoint＝世界座標（cm）；AttackerFeetWorldZ＝攻擊者腳底的世界 Z（cm）；
    //   水平位置仍取目標身體中心，高度換成「目標腳底以上」後丟進部位表。
    static FDamageHitLocation MakeMeleeHitAtPoint(const ICombatant& Attacker, const ICombatant& Target, const FVector& WorldPoint, float AttackerFeetWorldZ);

    // 從攻擊者實體產生 FAttackerInfo（攻擊力懲罰＋元素集合）；傷害進入點的呼叫端用
    static FAttackerInfo MakeAttackerInfo(const ICombatant& Attacker);

    // 能量傷害：命中/閃避 → 4步能量防禦 → 暴擊
    static void TakeEnergyDamage(ICombatant& Target, float Dmg,
                                 FName ManaTypeKey,
                                 const FCharacterStats* Atk = nullptr,
                                 const FAttackerInfo* AttackerInfo = nullptr);

    // 元素傷害：命中/閃避 → 元素抗性 → 可選能量防禦路徑 → 暴擊
    static void TakeElementalDamage(ICombatant& Target, float Dmg,
                                    ESkillElementType Elem,
                                    bool bEnergyDefenseApplies = false,
                                    const FCharacterStats* Atk = nullptr,
                                    const FAttackerInfo* AttackerInfo = nullptr);

private:
    // 命中/閃避判定；miss = false，hit = true
    static bool CheckHitDodge(const FCharacterStats& Def, const FCharacterStats* Atk);
    // 暴擊/超暴擊倍率（Atk==null 或 Base==0 直接回傳 Base）
    static float ApplyCrit(float Base, const FCharacterStats& Def, const FCharacterStats* Atk, float ExtraCritRate = 0.f);
};
