#pragma once
#include "CoreMinimal.h"
#include "OpCode.generated.h"

// VM 位元組碼指令集（對應 Godot OpCode.cs）
// SpellCompiler 將 FBlockNode AST 編譯為 FInstruction 陣列，每條指令帶一個 EOpCode
UENUM(BlueprintType)
enum class EOpCode : uint8
{
    // ── 基本控制流 ────────────────────────────────────────
    Wait,             // 等待 N 秒（SpellRunner 跨幀計時）
    JumpIfFalse,      // 條件為 false 跳到 else/end
    Jump,             // 無條件跳轉（跳過 else 分支）
    SetVar,
    InvokeTotem,
    InvokeSpell,

    // ── 迴圈 ─────────────────────────────────────────────
    RepeatPush,       // RepeatN：推入迭代次數
    RepeatStep,       // RepeatN：遞減計數，>0 跳回；否則結束
    WhileCheck,       // RepeatWhile：條件 false 跳出
    ForEachStart,     // ForEachNearby：查詢實體，空則跳出
    ForEachStep,      // ForEachNearby：前進迭代器

    // ── 比較與查詢 ────────────────────────────────────────
    StoreCompare,
    QueryNearest,
    GetEntityProp,
    StoreEntityProp,

    // ── 列表 ─────────────────────────────────────────────
    ListCreate,
    ListAppend,
    ListPop,
    ListGet,
    ListDequeue,
    ListSet,
    ListLength,
    ListContains,
    ListRemoveAt,
    ListClear,

    // ── 廣播 ─────────────────────────────────────────────
    Broadcast,
    OnReceive,

    // ── 進階控制流 ────────────────────────────────────────
    Die,
    SleepFrames,

    // ── 執行追蹤 ─────────────────────────────────────────
    ReadExecStat,

    // ── 任務計數器 ────────────────────────────────────────
    TaskCounterSet,
    TaskCounterAdd,
    TaskCounterGet,
    TaskCounterOnReach,
    TaskCounterReset,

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
    GetFocalPoint,

    // ── 戰鬥狀態 ─────────────────────────────────────────
    ReadBattleStat,

    // ── 被動反應 ─────────────────────────────────────────
    WaitCondition,

    // ── 補完 ─────────────────────────────────────────────
    QueryNearCount,
    RandomJump,
    EdgeRising,
    EdgeFalling,
    EdgeSinglePulse,

    // ── Phase 4 ───────────────────────────────────────────
    RegisterFilter,
    AnchorSnapshot,
    RollbackSnapshot,
    AlternateJump,
    SetActivationMode,

    // 對目標套用狀態（遊戲端以 ApplyStatusFn 實作，核心不依賴 GAS）
    ApplyStatus,

    // N 支依序輪流（第 1 次走第 1 支、第 2 次走第 2 支…循環；計數與 AlternateJump 共用 Ctx.AlternateCounts）
    SequentialJump,

    // P1.5：把玩家屬性／本幀受傷讀進變數（使用 Ctx.PlayerStatsQuery／TookDamageThisTickFn）
    ReadPlayerStat,
    ReadTookDamage,
    MathOp,            // 結果 = A 運算 B（FMathOpArgs）
    MoveSelfTo,        // 瞬移施法者到向量變數的座標（FMoveSelfToArgs；注入點 MoveSelfToFn）

    // P1.5 實體變數（FEntityVarArgs；注入點 EntityByIdFn／EntityQuery）
    EntityStore,
    EntityNearest,
    GetEntityPropOf,
    StoreEntityPropOf,
    VecFromEntityVar,

    // P1.5 項目 9：〔選擇〕。Payload 同 SequentialJump（FSequentialJumpArgs：各支起點）；進入 WaitingChoice 等玩家選。
    ChoiceJump,

    // P1.5 項目 8
    EdgeTest,          // 不卡住的邊緣判斷（FEdgeTestArgs）
    SpendMp,           // 扣 MP（FSpendMpArgs；注入點 SpendMpFn）

    // 2026-12-24：運算刻印補強（序號只能在尾端追加）
    EntitySelf,              // 把施法者自己存進實體變數（FEntityVarArgs.EntityVar；注入點 SelfEntityIdFn）
    QueryProjectileCount,    // 半徑內投射物數量（FQueryArgs；注入點 ProjectileCountFn）
    ReadStatusEvent,         // 本幀某狀態剛施加／解除（FStatusEventArgs；注入點 StatusEventFn）
    VecFacingFromEntityVar,  // 實體變數所指實體的面向向量 → 向量變數（FEntityVarArgs；讀 FEntityInfo::Facing）
    LoopBreak,               // 跳出最內層迴圈（FLoopBreakArgs：先依 Kind 清掉迴圈狀態再跳到 TargetPC）
    LoopContinue,            // 繼續下一輪：只是編譯器用的占位，編譯後會被改成跳轉；萬一沒被改到就等於空操作

    // 2026-12-27：詠唱刻印。執行到這個刻印才要求玩家詠唱（FChantWaitArgs）；進入 WaitingChant，由遊戲端處理後才繼續（通過）或結束（取消）
    ChantWait,

    // 2026-01-01：技能符文（docs/plan-技能符文.md R2；序號只能在尾端追加）
    ReadRune,          // 向遊戲端的符文提供者要一個值（FReadRuneArgs；注入點 RuneQueryFn）；結果依 ResultKind 寫進變數
    AnyEntityCond,     // 「存在任何一個」：對候選實體逐一跑一段預先編譯好的條件子程式，有一個成立就得 1（FAnyEntityArgs；注入點 EntityCandidatesFn）
};
