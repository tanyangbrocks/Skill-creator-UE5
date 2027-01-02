#include "ActionDef.h"
#include "DiagLog.h"

namespace Action
{
    namespace
    {
        FActionDef A(const TCHAR* Id, const TCHAR* Key, ESlot Slot, float In, float Out, bool bLock, const TCHAR* Note)
        {
            FActionDef D; D.Id = FName(Id); D.AnimKey = (Key && *Key) ? FName(Key) : NAME_None; D.Slot = Slot; D.BlendIn = In; D.BlendOut = Out; D.bLocksMovement = bLock; D.Note = Note; return D;
        }
        FActionDef AR(const TCHAR* Id, const TCHAR* Key, ESlot Slot, float In, float Out, float Rate, const TCHAR* Note)
        {
            FActionDef D = A(Id, Key, Slot, In, Out, false, Note); D.PlayRate = Rate; return D;
        }
        const TArray<FActionDef>& Table()
        {
            static TArray<FActionDef> V;
            if (V.Num() == 0)
            {
                const ESlot U = ESlot::UpperBody, F = ESlot::FullBody;
                // 第一批（基礎動作，計畫 4.5）。AnimKey 為空＝還沒有對應動畫（P3 之後補）；Punch 是目前唯一有的。
                V.Add(A(TEXT("attack_basic"),  TEXT("Punch"), U, 0.1f, 0.2f, false, TEXT("目前的蓄力出拳（沿用舊的 Punch）")));
                V.Add(A(TEXT("attack_light"),  TEXT("LeadJab"), U, 0.08f, 0.2f, false, TEXT("輕攻擊；之後依武器類別有變體 attack_light.sword 等")));
                V.Add(A(TEXT("attack_heavy"),  TEXT("StandingMeleeKick"), U, 0.1f, 0.25f, false, TEXT("重攻擊")));
                V.Add(A(TEXT("attack_charge"), TEXT("FightIdle"), U, 0.12f, 0.2f, false, TEXT("蓄力攻擊（蓄力中的姿勢）")));
                V.Add(A(TEXT("attack_air"),    TEXT("JumpAttack"), U, 0.08f, 0.2f, false, TEXT("空中攻擊（跳砍）")));
                // 依武器類別的攻擊變體（add_weapon_variants.py）：FindForWeapon 先找 <Id>.<武器類別>，沒有的類別沿用徒手
                V.Add(AR(TEXT("attack_light.sword"), TEXT("StableSwordInwardSlash"), U, 0.1f, 0.2f, 1.6f, TEXT("輕攻擊（sword）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_heavy.sword"), TEXT("SwordAndShieldAttack"), U, 0.1f, 0.2f, 1.0f, TEXT("重攻擊（sword）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_light.blade"), TEXT("StableSwordOutwardSlash"), U, 0.1f, 0.2f, 1.5f, TEXT("輕攻擊（blade）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_heavy.blade"), TEXT("SwordAndShieldAttack"), U, 0.1f, 0.2f, 1.0f, TEXT("重攻擊（blade）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_light.dagger"), TEXT("ThrustSlash"), U, 0.1f, 0.2f, 2.2f, TEXT("輕攻擊（dagger）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_heavy.dagger"), TEXT("StableSwordOutwardSlash"), U, 0.1f, 0.2f, 1.6f, TEXT("重攻擊（dagger）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_light.halberd"), TEXT("GreatSwordAttack"), U, 0.1f, 0.2f, 1.0f, TEXT("輕攻擊（halberd）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_heavy.halberd"), TEXT("GreatSwordSlash"), U, 0.1f, 0.2f, 1.0f, TEXT("重攻擊（halberd）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_air.halberd"), TEXT("GreatSwordJumpAttack"), U, 0.1f, 0.2f, 1.4f, TEXT("空中攻擊（halberd）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_light.spear"), TEXT("ThrustSlash"), U, 0.1f, 0.2f, 2.2f, TEXT("輕攻擊（spear）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_heavy.spear"), TEXT("GreatSwordAttack"), U, 0.1f, 0.2f, 1.0f, TEXT("重攻擊（spear）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_air.spear"), TEXT("GreatSwordJumpAttack"), U, 0.1f, 0.2f, 1.4f, TEXT("空中攻擊（spear）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_light.staff"), TEXT("GreatSwordAttack"), U, 0.1f, 0.2f, 1.0f, TEXT("輕攻擊（staff）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_heavy.staff"), TEXT("GreatSwordSlash"), U, 0.1f, 0.2f, 1.0f, TEXT("重攻擊（staff）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_air.staff"), TEXT("GreatSwordJumpAttack"), U, 0.1f, 0.2f, 1.4f, TEXT("空中攻擊（staff）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_light.axe"), TEXT("StandingMeleeAttackDownward"), U, 0.1f, 0.2f, 1.6f, TEXT("輕攻擊（axe）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_heavy.axe"), TEXT("Smash"), U, 0.1f, 0.2f, 2.0f, TEXT("重攻擊（axe）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_light.hammer"), TEXT("Smash"), U, 0.1f, 0.2f, 2.0f, TEXT("輕攻擊（hammer）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_heavy.hammer"), TEXT("HeavyWeaponSwing"), U, 0.1f, 0.2f, 3.5f, TEXT("重攻擊（hammer）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_light.whip"), TEXT("SlashAdvance"), U, 0.1f, 0.2f, 1.8f, TEXT("輕攻擊（whip）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_heavy.whip"), TEXT("StandingMeleeAttackHorizontal"), U, 0.1f, 0.2f, 1.8f, TEXT("重攻擊（whip）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_light.fan"), TEXT("SlashAdvance"), U, 0.1f, 0.2f, 1.8f, TEXT("輕攻擊（fan）；判定區間見 attack_anim_setup.json")));
                V.Add(AR(TEXT("attack_heavy.fan"), TEXT("StandingMeleeAttackHorizontal"), U, 0.1f, 0.2f, 1.8f, TEXT("重攻擊（fan）；判定區間見 attack_anim_setup.json")));
                V.Add(A(TEXT("roll"),          TEXT("SprintingForwardRoll"), F, 0.08f, 0.15f, false, TEXT("翻滾（X）；前衝由程式給衝量")));
                V.Add(A(TEXT("slide"),         TEXT("RunningSlide"), F, 0.08f, 0.2f, false, TEXT("滑鏟（疾跑中 X）")));
                V.Add(A(TEXT("backdash"),      TEXT("StandingDodgeBackward"), F, 0.05f, 0.15f, false, TEXT("快速後撤（L）")));
                V.Add(A(TEXT("jump_start"),    TEXT("Jump"), F, 0.05f, 0.1f, false, TEXT("起跳（含大跳、二段跳）")));
                V.Add(A(TEXT("land"),          TEXT("Landing"), F, 0.05f, 0.15f, false, TEXT("落地（依下墜速度有輕重）")));
                V.Add(A(TEXT("guard_hit"),     TEXT("StandingBlockReactLarge"), U, 0.05f, 0.15f, false, TEXT("防禦時被打")));
                V.Add(A(TEXT("hit_light"),     TEXT("StandingReactSmallFromFront"), U, 0.05f, 0.15f, false, TEXT("輕受擊")));
                V.Add(A(TEXT("hit_heavy"),     TEXT("StandingReactLargeFromFront"), F, 0.05f, 0.2f, false, TEXT("重受擊")));
                V.Add(A(TEXT("knockback"),     TEXT("GettingHitBackwards"), F, 0.05f, 0.2f, false, TEXT("被擊退")));
                V.Add(A(TEXT("fall_down"),     TEXT("KnockedDown"), F, 0.1f, 0.3f, true, TEXT("倒地")));
                V.Add(A(TEXT("death"),         TEXT("StandingDeathForward01"), F, 0.15f, 0.f, true, TEXT("死亡（播完停在最後一格）")));
                V.Add(A(TEXT("mine"),          TEXT("MinePry"), U, 0.1f, 0.15f, false, TEXT("採掘（LMB 長按）：往前撬、由上往下壓；2027-01-02 由過頂下鑿 Mine 重做")));
                V.Add(A(TEXT("chop"),          TEXT("Chop"), U, 0.1f, 0.15f, false, TEXT("砍樹（斧；LMB 長按）；自製動作，側邊橫砍")));
                V.Add(A(TEXT("place"),         TEXT("PuttingDown"), U, 0.08f, 0.15f, false, TEXT("放置")));
                V.Add(A(TEXT("interact"),      TEXT("ButtonPushing"), U, 0.08f, 0.15f, false, TEXT("交互（開箱、操作）")));
                V.Add(A(TEXT("eat"),           TEXT("TakingAPill"), U, 0.15f, 0.2f, false, TEXT("吃（固定 1 秒）")));
                V.Add(A(TEXT("drink"),         TEXT("Drinking"), U, 0.15f, 0.2f, false, TEXT("喝")));
                V.Add(A(TEXT("throw_item"),    TEXT("Throw"), U, 0.08f, 0.2f, false, TEXT("丟東西（F）")));
                V.Add(A(TEXT("carry"),         TEXT("Carrying"), U, 0.15f, 0.2f, false, TEXT("搬運（拿取中）；持續到放下")));
                V.Add(A(TEXT("wave"),          TEXT("Waving"), U, 0.2f, 0.25f, false, TEXT("招手（社交；玩家與 NPC 共用）")));
                V.Add(A(TEXT("talk_idle"),     TEXT("Talking"), U, 0.25f, 0.25f, false, TEXT("對話待機")));
                V.Add(A(TEXT("cast_start"),    TEXT("Standing1HCastSpell01"), U, 0.1f, 0.2f, false, TEXT("施法前搖")));
                V.Add(A(TEXT("cast_release"),  TEXT("Standing1HMagicAttack01"), U, 0.05f, 0.2f, false, TEXT("施法出手／投射物發射")));
                // 原地轉身（全身）：Mixamo 的轉身動畫自己會把身體轉 ±90／180 度（2027-01-02 用 Blender 量：髖部朝向 ±90.0／±180.0，位移約 0.1 m），
                // 程式（UpdateBodyTurn）在動作結束時把這個旋轉換成網格朝向，所以這裡的角度要和素材一致
                V.Add(AR(TEXT("turn_left_90"),  TEXT("Turn90Left"),  F, 0.1f, 0.15f, 1.25f, TEXT("原地左轉 90 度（身體自帶旋轉 -90）")));
                V.Add(AR(TEXT("turn_right_90"), TEXT("Turn90Right"), F, 0.1f, 0.15f, 1.25f, TEXT("原地右轉 90 度（身體自帶旋轉 +90）")));
                V.Add(AR(TEXT("turn_180"),      TEXT("Quick180Turn"), F, 0.1f, 0.15f, 1.4f,  TEXT("原地轉身 180 度（身體自帶旋轉 +180）")));
                V.Add(A(TEXT("stop_run"),      TEXT("RunToStop"), F, 0.1f, 0.2f, false, TEXT("跑步煞停（髖部已釘在原地；停前最高速高於 Anim.StopRunSpeed）")));
                V.Add(A(TEXT("stop_walk"),     TEXT("StopWalking"), F, 0.1f, 0.25f, false, TEXT("走路煞停（原 3 秒裁成 1.2 秒，髖部釘在原地）")));
                V.Add(A(TEXT("start_sprint"),  TEXT("IdleToSprint"), F, 0.05f, 0.15f, false, TEXT("衝刺起步（髖部釘在原地）")));
                V.Add(A(TEXT("sleep"),         TEXT("LayingSleeping"), F, 0.3f, 0.3f, true, TEXT("睡覺")));
                // 對照表補齊（add_action_defs.py）：各武器類別與施放形式的動作；之後依武器類別用 <Id>.<武器類別> 變體
                V.Add(A(TEXT("cast_form_combo"), TEXT("PunchCombo"), U, 0.08f, 0.2f, false, TEXT("施放形式：多重連擊")));
                V.Add(A(TEXT("cast_form_whirl"), TEXT("StandingMeleeAttack360High"), F, 0.1f, 0.25f, false, TEXT("施放形式：迴旋旋風")));
                V.Add(A(TEXT("cast_form_fan"), TEXT("StandingMeleeAttackHorizontal"), U, 0.08f, 0.2f, false, TEXT("施放形式：扇形衝擊")));
                V.Add(A(TEXT("unarmed_kick"), TEXT("InsideCrescentKick"), F, 0.08f, 0.2f, false, TEXT("踢類技能、格鬥動作補充")));
                V.Add(A(TEXT("sword_slash"), TEXT("StableSwordInwardSlash"), U, 0.08f, 0.2f, false, TEXT("斬擊（劍、刀）")));
                V.Add(A(TEXT("sword_thrust"), TEXT("ThrustSlash"), U, 0.08f, 0.2f, false, TEXT("刺擊（劍、匕、槍）")));
                V.Add(A(TEXT("sword_heavy"), TEXT("SwordAndShieldAttack"), U, 0.1f, 0.25f, false, TEXT("劍類重攻擊、蓄力斬")));
                V.Add(A(TEXT("sword_draw"), TEXT("DrawSword1"), U, 0.1f, 0.15f, false, TEXT("拔劍、收劍")));
                V.Add(A(TEXT("sword_react"), TEXT("SwordAndShieldImpact"), U, 0.05f, 0.15f, false, TEXT("持劍受擊、死亡")));
                V.Add(A(TEXT("greatsword_attack"), TEXT("GreatSwordAttack"), U, 0.1f, 0.25f, false, TEXT("大劍、長柄攻擊")));
                V.Add(A(TEXT("greatsword_draw"), TEXT("DrawAGreatSword1"), U, 0.1f, 0.15f, false, TEXT("拔收大劍")));
                V.Add(A(TEXT("cast_form_smash"), TEXT("Smash"), U, 0.1f, 0.25f, false, TEXT("施放形式：敲擊（棍、鎚、斧）")));
                V.Add(A(TEXT("cast_form_chop"), TEXT("StandingMeleeAttackDownward"), U, 0.1f, 0.2f, false, TEXT("施放形式：砍擊（斧、刀砍下）")));
                V.Add(A(TEXT("whip_fan_light"), TEXT("SlashAdvance"), U, 0.08f, 0.2f, false, TEXT("鞭、扇、剪、刷、暗器等輕武器揮動（借用：庫裡沒有鞭、扇專用動作，先借單手揮砍；要有特色得另外生成）")));
                V.Add(A(TEXT("tool_dig"), TEXT("Digging"), U, 0.1f, 0.15f, false, TEXT("鏟、鋤（挖、翻土）")));
                V.Add(A(TEXT("bow_shoot"), TEXT("StandingDrawArrow"), U, 0.1f, 0.2f, false, TEXT("拉弓、放箭")));
                V.Add(A(TEXT("bow_equip"), TEXT("StandingEquipBow"), U, 0.1f, 0.15f, false, TEXT("拿出、收起弓")));
                V.Add(A(TEXT("gun_fire"), TEXT("ShootingPistol"), U, 0.05f, 0.15f, false, TEXT("開槍與換彈")));
                V.Add(A(TEXT("gun_equip"), TEXT("DrawingGun"), U, 0.1f, 0.15f, false, TEXT("拔槍、收槍")));
                V.Add(A(TEXT("cast_area"), TEXT("Standing2HMagicAreaAttack01"), F, 0.1f, 0.25f, false, TEXT("範圍施法（撼地、範圍魔法）")));
                V.Add(A(TEXT("cast_buff"), TEXT("MagicHeal"), U, 0.15f, 0.2f, false, TEXT("增益、治療、蓄能")));
                V.Add(A(TEXT("cast_weapon"), TEXT("GreatSwordCasting"), U, 0.1f, 0.2f, false, TEXT("持武器施法（劍技、魔劍）")));
            }
            return V;
        }
    }

    const TArray<FActionDef>& All() { return Table(); }
    const FActionDef* Find(FName Id) { for (const FActionDef& D : Table()) if (D.Id == Id) return &D; return nullptr; }
    const FActionDef* FindForWeapon(FName Id, FName WeaponClass)
    {
        if (!WeaponClass.IsNone())
            if (const FActionDef* D = Find(FName(*FString::Printf(TEXT("%s.%s"), *Id.ToString(), *WeaponClass.ToString())))) { SC_EXIT(CoreExit, "檔案", "const_FActionDef_D_Find_FName_FString_Printf_TEXT_s_s_Id"); return D; }
        return Find(Id);
    }
    FName SlotName(ESlot S) { return S == ESlot::FullBody ? FName(TEXT("FullBody")) : FName(TEXT("UpperBody")); }
}
