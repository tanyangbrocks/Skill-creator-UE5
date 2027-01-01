#include "ActionDef.h"

namespace Action
{
    namespace
    {
        FActionDef A(const TCHAR* Id, const TCHAR* Key, ESlot Slot, float In, float Out, bool bLock, const TCHAR* Note)
        {
            FActionDef D; D.Id = FName(Id); D.AnimKey = (Key && *Key) ? FName(Key) : NAME_None; D.Slot = Slot; D.BlendIn = In; D.BlendOut = Out; D.bLocksMovement = bLock; D.Note = Note; return D;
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
                V.Add(A(TEXT("mine"),          TEXT("Mine"), U, 0.1f, 0.15f, false, TEXT("採掘揮動（LMB 長按）")));
                V.Add(A(TEXT("chop"),          TEXT("Chop"), U, 0.1f, 0.15f, false, TEXT("砍樹（斧；LMB 長按）；自製動作，過頂下劈")));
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
                V.Add(A(TEXT("sleep"),         TEXT("LayingSleeping"), F, 0.3f, 0.3f, true, TEXT("睡覺")));
            }
            return V;
        }
    }

    const TArray<FActionDef>& All() { return Table(); }
    const FActionDef* Find(FName Id) { for (const FActionDef& D : Table()) if (D.Id == Id) return &D; return nullptr; }
    const FActionDef* FindForWeapon(FName Id, FName WeaponClass)
    {
        if (!WeaponClass.IsNone())
            if (const FActionDef* D = Find(FName(*FString::Printf(TEXT("%s.%s"), *Id.ToString(), *WeaponClass.ToString())))) return D;
        return Find(Id);
    }
    FName SlotName(ESlot S) { return S == ESlot::FullBody ? FName(TEXT("FullBody")) : FName(TEXT("UpperBody")); }
}
