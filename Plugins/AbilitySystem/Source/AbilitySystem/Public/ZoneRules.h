#pragma once
#include "CoreMinimal.h"
#include "SpellArray.h"

// ══════════════════════════════════════════════════════════════════
//  領域規則（docs/plan-zone-container.md P2；2026-12-28）
//
//  領域是容器：生成後是「世界當前的規則」，每幀由遊戲端告訴它「現在誰在範圍內」，這裡算出進入／每隔／離開事件、壽命。
//  領域的設定來自〔領域修飾〕刻印（zone_*），沒放就用預設。純邏輯，沒有 UObject、沒有遊戲依賴，可單元測試。
//  數值預設都是「我補的」，待確認（見設定集）。
// ══════════════════════════════════════════════════════════════════

enum class EZoneAnchor : uint8 { Place, Caster, Target };      // 固定在施放位置／跟著施放者／跟著目標
enum class EZoneLife   : uint8 { Timed, Toggle, Mp };          // 限時／開關（再按一次解除）／持續扣 MP
enum class EZoneTargets: uint8 { Enemy, Ally, All, Self };     // 領域事件的對象
enum class EZoneWhen   : uint8 { Tick, Enter, Exit };          // 每隔一段時間／進入時／離開時

struct ABILITYSYSTEM_API FZoneConfig
{
    float        RadiusUnits = 8.f;       // 半徑（格，隨 Grain 縮放；runtime 乘 GrainCurrent 轉 tile）
    EZoneAnchor  Anchor      = EZoneAnchor::Place;
    EZoneLife    Life        = EZoneLife::Timed;
    float        Seconds     = 10.f;      // Life＝Timed 時的壽命
    EZoneTargets Targets     = EZoneTargets::Enemy;
    EZoneWhen    When        = EZoneWhen::Enter;   // 2026-12-31：領域發動只是一個動作，預設對進入的物體產生效果；每隔、離開改由定義圖騰做（〔領域觸發〕修飾已移除）
    float        Interval    = 1.f;       // When＝Tick 時的間隔（秒；目前沒有刻印可設，只有測試與之後的容器專屬動作會用）
    FName        BlockKey;                // 持續封鎖：None＝這個領域沒有封鎖；"all"＝所有技能；其他＝元素／法則 Id
    int32        PriorityBonus = 0;       // 持續封鎖的優先級加成（點數）
    float        MpPerSecond = 2.f;       // Life＝Mp 時每秒維持費【我補的】

    // 從刻印清單讀設定（沒放的用預設；有放的照參數宣告取值）
    static FZoneConfig FromEngravings(const TArray<FEngraveData>& Engravings);
};

struct ABILITYSYSTEM_API FZoneEvents
{
    TArray<int32> Enter;   // 本幀新進入的（只有 When＝Enter 才會填）
    TArray<int32> Exit;    // 本幀離開的（只有 When＝Exit 才會填）
    TArray<int32> Tick;    // 這一幀要各跑一次定義的對象（同一個人跨多個間隔會重複出現）
};

struct ABILITYSYSTEM_API FZoneState
{
    FZoneConfig Config;
    float       Remaining = 0.f;      // Timed 的剩餘秒數
    float       TickAccum = 0.f;
    int32       RotateCursor = 0;     // 超過上限時輪流
    TSet<int32> Members;              // 目前在範圍內的對象 Id

    void Init(const FZoneConfig& C) { Config = C; Remaining = C.Seconds; TickAccum = 0.f; RotateCursor = 0; Members.Reset(); }
};

// 持續封鎖（設計稿 §11.3）：一個「蓋在某個人身上的」封鎖規則（呼叫端先篩好：在範圍內、對象符合、不是自己的領域）
struct FZoneBlockRule
{
    uint64 OwnerKey = 0;     // 領域擁有者
    int32  Serial = 0;       // 生效順序（越大越晚）
    int32  Priority = 0;     // 領域優先級＝放出它的技能的合併優先級（法則＞MP 層次＞屬性）＋優先級加成（只在前面平手時有用）
    FName  Key;              // "all"＝所有技能；"mp_all"／"mp:<key>"＝封鎖 MP；否則是元素／法則 Id
    int32  ManaPrio = 0;     // 放出這個領域的技能的 MP 類型優先級（封鎖 MP 時用它比較）
};

class ABILITYSYSTEM_API FZoneRules
{
public:
    // 技能帶的元素／法則 Id（小寫，例如 fire、time）：由刻印編號 elem_／law_ 去掉前綴
    static TArray<FName> SkillKeysFromEngraveIds(const TArray<FName>& EngraveIds);
    // 技能用到的 MP 類型：每個綁了 MP 類型的因子一個 "mp:<key>"；有 MP 消耗再加 "mp_any"（對應封鎖對象「所有 MP」）
    static TArray<FName> MpKeysFromSpell(const FSpellArray& Spell);
    // 封鎖規則的 Key 是否涵蓋這個技能
    static bool KeyCovers(FName RuleKey, const TArray<FName>& SkillKeys);
    // 這條規則有沒有被壓制：別的擁有者有一條優先級更高、或同級但更晚生效的規則（被壓制的不消失，壓制解除就恢復）
    static bool IsSuppressed(const TArray<FZoneBlockRule>& Rules, int32 Index);
    // 技能被哪一條規則擋住（INDEX_NONE＝沒被擋）：規則沒被壓制、涵蓋這個技能、而且技能優先級「不高於」領域優先級
    // 封鎖 MP（Key 是 mp_all 或 mp:<key>）改比 MP 類型優先級（2026-12-28 你定案）：領域者釋放領域所用的 MP 優先級至少等於對象欲放技能所用的（取最高層），就封得住；
    // 其他封鎖（所有技能、元素、法則）仍比技能優先級。
    static int32 FindBlocking(const TArray<FZoneBlockRule>& Rules, const TArray<FName>& SkillKeys, int32 SkillPriority, int32 SkillManaPrio = 0);
    static bool  IsMpKey(FName RuleKey);

    static constexpr int32 MaxTargetsPerTrigger = 20;   // 每次觸發最多對幾個目標執行（超過的下次輪流）【我補的】
    static constexpr int32 MaxTickRunsPerStep   = 4;    // 一幀最多補跑幾個間隔（避免卡頓後一次爆發）
    static constexpr int32 MaxZonesPerOwner     = 3;    // 每位擁有者同時最多幾個領域【我補的】
    static constexpr int32 MaxZonesPerWorld     = 32;   // 世界最多幾個領域【我補的】

    // 推進一幀：Inside＝這一幀在範圍內且符合對象的 Id。回傳 false＝領域壽命到了（只有 Timed 會到期）
    static bool Step(FZoneState& S, float Dt, const TArray<int32>& Inside, FZoneEvents& Out);
};
