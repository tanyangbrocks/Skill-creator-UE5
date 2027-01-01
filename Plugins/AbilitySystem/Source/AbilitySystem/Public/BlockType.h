#pragma once
#include "CoreMinimal.h"
#include "BlockType.generated.h"

// 積木型別（對應 Godot BlockType.cs）
// 設計時積木 AST 節點的型別識別；執行時由 SpellCompiler 轉為 EOpCode 指令序列
//
// ⚠️ 技能存檔（FBlockNodeSaveData.TypeOrdinal）以「序號」記錄積木型別。
//    這個列舉只能在尾端追加新值；插入、刪除或調整順序都會讓既有存檔的積木變成別的積木。
//    改名不影響存檔。詳見 docs/skill-save-format.md。
UENUM(BlueprintType)
enum class EBlockType : uint8
{
    // ── 控制流 ─────────────────────────────────────────────
    If,
    Evaluate,
    RepeatN,
    RepeatWhile,
    ForEachNearby,
    Wait,
    Sleep,
    Die,
    RandomChoice,
    SequentialGate,

    // ── 邊緣觸發 ──────────────────────────────────────────
    RisingEdge,
    FallingEdge,
    AlternateTrigger,
    SinglePulse,

    // ── 捨棄 ─────────────────────────────────────────────
    Discard,

    // ── 效果標記 ─────────────────────────────────────────
    EffectLabel,
    OnEffectStart,
    OnEffectEnd,

    // ── 呼叫 ─────────────────────────────────────────────
    InvokeSpell,
    InvokeTotem,

    // ── 技能因子狀態查詢 ──────────────────────────────────
    TotemDone,
    TotemHit,
    TotemFizzle,

    // ── 發動類型切換 ─────────────────────────────────────
    SetActivationInstant,
    SetActivationDeclare,
    SetActivationSustained,

    // ── 數值變數 ─────────────────────────────────────────
    SetVar,
    GetVar,
    Compare,

    // ── 布林變數 ─────────────────────────────────────────
    SetVarBool,
    GetVarBool,

    // ── 列表 ─────────────────────────────────────────────
    ListCreate,
    ListAppend,
    ListPop,
    ListDequeue,
    ListGet,
    ListSet,
    ListLength,
    ListContains,
    ListRemoveAt,
    ListClear,

    // ── 任務計數器 ────────────────────────────────────────
    TaskCounterSet,
    TaskCounterAdd,
    TaskCounterGet,
    TaskCounterOnReach,
    TaskCounterReset,

    // ── 實體查詢 ─────────────────────────────────────────
    QueryNear,
    QueryNearest,
    GetEntityProp,
    SetEntityProp,

    // ── 廣播通訊 ─────────────────────────────────────────
    Broadcast,
    BroadcastAndWait,
    OnReceive,

    // ── 執行追蹤 ─────────────────────────────────────────
    LoopcastIndex,
    SuccessCount,

    // ── 戰鬥統計 ─────────────────────────────────────────
    GetBattleStat,
    GetComboCount,

    // ── 向量運算 ─────────────────────────────────────────
    VecMake,
    VecGetComp,
    VecAdd,
    VecSub,
    VecScale,
    VecNegate,
    VecNorm,
    VecLength,
    VecDot,
    VecCross,
    VecFromEntity,
    Raycast,
    FocalPoint,

    // ── 被動反應觸發 ─────────────────────────────────────
    DetectProjectile,
    DetectAttack,
    DetectHitReceived,
    DetectHpThreshold,
    DetectMpThreshold,
    DetectEntityEnter,
    DetectStatusChange,

    // ── 觸發時機 ─────────────────────────────────────────
    EndOfChain,

    // ── Phase 4：行動攔截 ─────────────────────────────────
    DamageShield,
    DeathGuard,

    // ── Phase 4：狀態快照 ─────────────────────────────────
    Anchor,
    Rollback,

    // ── 技能因子／刻印 ────────────────────────────────────
    Totem,
    Engraving,

    // GAS-4: apply a status GameplayEffect
    ApplyStatus,

    // ── P1.5 引擎補強（節點化計畫第十三節）─────────────────
    ReadPlayerStat,    // 讀玩家屬性（hp／mp／hpPct／mpPct…）進變數
    ReadTookDamage,    // 讀「本幀是否受到傷害」（0／1）進變數
    MathOp,            // 四則運算：結果 = A 運算 B，存進變數
    MoveSelfTo,        // 把施法者瞬移到向量變數指定的座標
    EntityStore,       // 把「目前迭代到的實體」存進實體變數
    EntityNearest,     // 取第 N 近的實體存進實體變數
    GetEntityPropOf,   // 讀實體變數所指實體的屬性
    StoreEntityPropOf, // 寫實體變數所指實體的屬性（hp 傷害、x／y／z 移動）
    VecFromEntityVar,  // 實體變數所指實體的座標 → 向量變數
    ChoiceGate,        // 〔選擇〕：玩家在執行中挑一支（Arms）
    EdgeIf,            // 邊緣觸發的「如果」：剛成立／剛結束／第一次成立（Params["args"]=FEdgeTestArgs，條件同 If）
    PassiveLoop,       // 被動形態：LoopBody 每幀執行一次，永遠重複（睡 1 幀再回頭）
    SpendMp,           // 扣 MP（Params["args"]=FSpendMpArgs）；不夠就讓這次執行失敗

    // 2026-12-24：運算刻印補強（序號只能在尾端追加；存檔相容）
    EntitySelf,              // 把施法者自己存進實體變數
    QueryProjectileCount,    // 半徑內投射物數量 → 變數
    ReadStatusEvent,         // 本幀某狀態剛施加／解除（0／1）→ 變數
    VecFacingFromEntityVar,  // 實體的面向向量 → 向量變數
    LoopBreak,               // 跳出最內層迴圈（不在迴圈內時不產生指令）
    LoopContinue,            // 繼續最內層迴圈的下一輪（不在迴圈內時不產生指令）

    // 2026-01-01：技能符文（序號只能在尾端追加；存檔相容）。AnyEntityCond 只出現在條件葉節點的 PreCode 裡，不需要積木型別。
    ReadRune,                // 向符文提供者要一個值 → 變數（Params["args"]=FReadRuneArgs）
};
