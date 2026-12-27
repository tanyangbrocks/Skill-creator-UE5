#pragma once
#include "CoreMinimal.h"
#include "CharacterStats.h"
#include "CreatureTypes.h"
#include "ElementType.h"
#include "GridPos.h"
#include "IElementalTarget.h"
#include "AttackerInfo.h"
#include "BodyPart.h"

// 身體方盒（tile 空間的浮點座標；2026-12-26，身體部位命中用）。
//   FeetTile：腳底中心（X、Z 水平；Y 向下增大，＝腳底那一面的 Y）。WidthTiles／HeightTiles：身體寬與高（取自目前姿勢的部位表，單位 tile）。
//   FacingXZ：面向（水平，用來分左右）。bValid＝false 表示這個類別沒有身體方盒，傷害不分部位。
struct FBodyBoxTile
{
    bool      bValid      = false;
    FVector   FeetTile    = FVector::ZeroVector;
    float     WidthTiles  = 0.f;
    float     HeightTiles = 0.f;
    FVector2D FacingXZ    = FVector2D(1.0, 0.0);
};

class UElementalAuraComponent;
class USpecialStatusComponent;
class AActor;

// 「能參與戰鬥」的能力契約（純 C++ 介面，SkillCreatorRuntime）。
// 不繼承 ICreature 以避免跨 module 虛繼承；重複宣告同名方法（GetHp/IsAlive/GetPosition），
// 實作類別的單一 override 同時滿足 ICreature 與 ICombatant 兩個介面。
//
// 「敵人」= 查詢條件：任何 ICombatant 且 IsHostile()==true。
class ICombatant
{
public:
    virtual ~ICombatant() = default;

    // ── 生命狀態（與 ICreature 同名；同一 override 滿足兩介面）────
    virtual FGridPos GetPosition() const = 0;
    virtual float    GetHp()       const = 0;
    virtual float    GetMaxHp()    const = 0;
    virtual bool     IsAlive()     const = 0;

    // ── 數值查詢 ─────────────────────────────────────────────────
    virtual FCharacterStats&       GetStats()       = 0;
    virtual const FCharacterStats& GetStats() const = 0;
    virtual ECreatureKind          GetCreatureKind() const = 0;

    // ── 元素系統橋接（消除 USpellCaster lambda 裡的型別轉換）───────
    virtual UElementalAuraComponent* GetAuraComp() const = 0;

    // ── AActor 橋接（UPROPERTY-safe 儲存用；各類別 return this）────
    virtual AActor*           AsActor()           = 0;
    // ── IElementalTarget 橋接（ApplyImmediate 第三參數；各類別 return this）────
    virtual IElementalTarget* AsElementalTarget() = 0;

    // ── 立場（決定是否算「敵人」）────────────────────────────────
    virtual bool IsHostile() const = 0;
    // ── 勢力與敵對關係（施法器解耦 步驟 3）────────────────────────
    // GetFactionId：所屬勢力 Id（FName，資料驅動；沒有勢力＝NAME_None）。牽扯世界觀，之後會調整。
    virtual FName GetFactionId() const { return NAME_None; }
    // IsHostileTo：我對 Other 是否敵對（誰是「施法者的敵人」的唯一判定）。預設規則（定義在 ICombatant.cpp）：
    //   ① 兩邊勢力 Id 都有、勢力關係表有明列 → 照表（敵對／中立／友好）；
    //   ② 否則一方是玩家時＝另一方的 IsHostile()（與舊行為一致）；兩邊都不是玩家＝false。
    // 個體暫時敵對（NPC 被某實體攻擊後對它敵對）由各類別覆寫補上。
    virtual bool IsHostileTo(const ICombatant& Other) const;
    // 技能查詢實體資訊用（AEnemy／NPC 覆寫成自己的法力；其餘 0）
    virtual float GetEntityMp()    const { return 0.f; }
    virtual float GetEntityMaxMp() const { return 0.f; }
    // 技能強制位移（SpellHost 的 MoveEntity）：把實體放到指定 tile。預設不做事。
    virtual void  ForceMoveToTile(FGridPos /*NewPos*/) {}

    // ── 佔位判定（Heavy 等大型生物覆寫為多格）──────────────────────
    virtual bool OccupiesTile(FGridPos Pos) const { return GetPosition() == Pos; }
    // 身體方盒（tile 座標）：以水平半寬 HalfW、垂直範圍（體素 Y 向下為正）[Pos.Y − UpTiles, Pos.Y + DownTiles] 判斷 Pos 是否在身體內。
    // 2026-12-25：命中判定原本只認「中心那一個 tile」，玩家身體現在是 1 格寬、2 格高（Grain 16＝16×32 tile），必須用方盒
    static bool InBodyBox(FGridPos Center, FGridPos Pos, int32 HalfW, int32 UpTiles, int32 DownTiles)
    {
        return FMath::Abs(Pos.X - Center.X) <= HalfW && FMath::Abs(Pos.Z - Center.Z) <= HalfW
            && Pos.Y >= Center.Y - UpTiles && Pos.Y <= Center.Y + DownTiles;
    }

    // ── 特殊狀態修飾（FCombatResolver 在計算前讀取）──────────────
    // DefensePenalty：縮減 PhysicalDefense，[0,1]；0 = 無懲罰
    // DamageTakenBonus：放大進入傷害（物理/能量/元素均適用），>=0
    // IsInvincible：無敵期間所有傷害管線 early return（ApplyFinalDamage(0) 跳過）
    // GetAttackPenalty：攻擊方攻擊力懲罰（恐懼），FCombatResolver 從 Atk ICombatant 讀取
    // 預設回傳 0 / false = 無狀態，各類別若有 SpecialStatusComp 則覆寫
    virtual float GetStatusDefensePenalty()    const { return 0.f; }
    // EnergyDefensePenalty：縮減 EnergyDefense，[0,1]（虛弱；2026-12-24 新增，結凍等只影響物理防禦的不算）
    virtual float GetStatusEnergyDefensePenalty() const { return 0.f; }
    virtual float GetStatusDamageTakenBonus()  const { return 0.f; }
    virtual bool  IsInvincible()               const { return false; }
    virtual float GetStatusAttackPenalty()     const { return 0.f; }
    virtual float GetStatusHitRatePenalty()    const { return 0.f; }   // 沙塵：命中率懲罰（2026-12-25）
    // HasBasicElemResistance：基礎元素抵抗（使元素傷害先套能量防禦再套元素抗性）
    virtual bool  HasBasicElemResistance()     const { return false; }

    // ── 擊退（2026-12-24；docs/設定-擊退.md）──────────────────────
    // ApplyKnockbackMotion：由 FCombatResolver::ApplyKnockback 依通用公式算好後呼叫；
    //   Dir＝水平方向（格座標 X、Z）、DistanceTiles＝位移（格）、DurationSec＝歷時、UpTiles＝上揚（格）。
    //   玩家用角色移動元件掃掠位移；敵人與 NPC 用格子位移執行器（FGridKnockbackMover）。
    // IsSuperArmored：霸體＝抗擊退 1（免疫擊退）。
    virtual void ApplyKnockbackMotion(FVector2D Dir, float DistanceTiles, float DurationSec, float UpTiles) {}
    virtual bool IsSuperArmored() const { return false; }
    // 動量傳遞（2026-12-25）：目前被擊退中的水平速度（格座標 X、Z；格/秒；沒在擊退＝0）與取消擊退。
    virtual FVector2D GetKnockbackVelocity() const { return FVector2D::ZeroVector; }
    virtual void CancelKnockbackMotion() {}

    // ── 現象系統用（2026-12-25）──────────────────────────────────
    // RestoreHp：治療（調和領域等）；超過最大生命則夾住。預設不做事，三個角色類別覆寫。
    virtual void RestoreHp(float Amount) {}
    // 身上是否持有磁性物品（鐵製：生鐵礦、鐵礦碎片、鐵鎬；強磁反應用）；預設沒有，玩家覆寫（查背包與副手）
    virtual bool HasMagneticItem() const { return false; }
    // 裝備提供的物理防禦（已乘轉換係數；玩家覆寫，敵人與 NPC 沒有裝備＝0）。傷害管線把它加到物理防禦上（2026-12-25）
    virtual float GetEquipmentPhysicalDefense() const { return 0.f; }
    // 有效質量（擊退、撞擊傷害、動量傳遞都用這個）：預設＝Stats.Mass；玩家覆寫成「基礎質量＋身上裝備質量」（你已定，2026-12-25）
    virtual float GetEffectiveMass() const { return GetStats().Mass; }
    // 身體部位（2026-12-26；docs/設定-身體部位.md）：身體方盒、部位表、分部位的裝備防禦。
    //   部位表預設人型（唯讀共用）；各生物之後可覆寫成自己的部位表（四足、鳥、史萊姆…）。
    //   GetEquipmentPhysicalDefenseForPart：命中某部位時吃的裝備防禦（已定：防具分部位；直接加、不乘係數）。YFrac＝命中點高度比例（0～1），
    //   （YFracInPart＝命中點在該部位方盒內的高度比例 0～1，用來分腿的上半（褲子）與下半（鞋子））。沒有分部位資訊時傷害管線呼叫 GetEquipmentPhysicalDefense()（面積加權平均）。
    virtual FBodyBoxTile GetBodyBoxTile() const { return FBodyBoxTile(); }
    //   GetBodyPostureId：目前姿勢（站、蹲…）；各姿勢各有一張部位表，部位方盒直接用格寫（做法 A，2026-12-26）。
    virtual FName GetBodyPostureId() const { return BodyPostureId::Stand; }
    virtual const FBodyPartTable& GetBodyPartTable() const { return BodyParts::HumanoidShared().Get(GetBodyPostureId()); }
    virtual float GetEquipmentPhysicalDefenseForPart(FName /*PartId*/, float /*YFracInPart*/) const { return GetEquipmentPhysicalDefense(); }
    // 特殊狀態元件（現象系統要替實體加麻痺等狀態）；沒有則回傳 nullptr。
    virtual USpecialStatusComponent* GetSpecialStatusComp() const { return nullptr; }

    // ── FCombatResolver 呼叫點 ──────────────────────────────────
    // Resolver 算完最終傷害後呼叫此方法；各類別在此扣 HP、ActionBus、觸發死亡
    virtual void ApplyFinalDamage(float FinalDmg) = 0;

    // ── 傷害進入點（外部統一使用，不感知具體類別）───────────────
    // 玩家覆寫 TakePhysicalDamage 以加入 S-4 彈反與元素接觸後處理
    virtual void TakePhysicalDamage(float PhysAtk,
                                    const FCharacterStats* Atk      = nullptr,
                                    AActor*               Attacker  = nullptr,
                                    const FAttackerInfo*  AttackerInfo = nullptr) = 0;
    // AttackerInfo（2026-12-24 新增，尾端選用）：攻擊者的攻擊力懲罰與元素集合，由
    // FCombatResolver::MakeAttackerInfo(攻擊者) 產生；沒有攻擊者實體就傳 nullptr。
    virtual void TakeEnergyDamage(float EnergyAtk,
                                  FName  ManaTypeKey,
                                  const FCharacterStats* Atk = nullptr,
                                  const FAttackerInfo*  AttackerInfo = nullptr) = 0;
    virtual void TakeElementalDamage(float ElemAtk,
                                     ESkillElementType Elem,
                                     bool bEnergyDefenseApplies     = false,
                                     const FCharacterStats* Atk     = nullptr,
                                     const FAttackerInfo*  AttackerInfo = nullptr) = 0;
};
