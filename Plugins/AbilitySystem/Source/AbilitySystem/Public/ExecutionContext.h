#pragma once
#include "CoreMinimal.h"
#include "Instruction.h"

// ── 執行狀態機 ────────────────────────────────────────────────────
enum class EExecutionState : uint8
{
    Running,
    Waiting,            // Wait 計時中；PC 停在原位，Step 計時歸零後 PC++
    WaitingFrames,      // SleepFrames 計幀中；每幀遞減，歸零後 PC++
    WaitingSignal,      // OnReceive 等待廣播訊號
    WaitingCondition,   // DetectHp/Mp/Hit/EntityEnter 條件等待
    WaitingRisingEdge,
    WaitingChoice,      // 〔選擇〕圖騰：等玩家挑一支效果（P1.5 項目 9）；由 ResolveChoice 恢復
    WaitingFallingEdge,
    Completed,
    Fizzled,            // 目標消失或 While 超限（MP 不退還）
    WaitingChant,       // 詠唱刻印：等玩家詠唱（2026-12-27；序號只能尾端追加）；遊戲端通過後恢復，取消就結束
};

// ── 實體快照（純 POD，可在背景執行緒讀取）────────────────────────
struct FEntityInfo
{
    int32    Id      = -1;
    FVector  Position = FVector::ZeroVector;   // 位置：單位由遊戲端決定（目前為 tile 格數），技能核心只當三個數字處理
    float    Hp      = 0.f;
    float    MaxHp   = 0.f;
    float    Mp      = 0.f;   // 能量（P1.5）；遊戲端不提供時為 0
    float    MaxMp   = 0.f;
    // 2026-12-24 新增（運算刻印「實體屬性」補強）；遊戲端不提供時為 0
    float    Attack  = 0.f;
    float    Defense = 0.f;
    float    Speed   = 0.f;
    FVector  Facing  = FVector::ZeroVector;   // 面向（單位向量）
};

// ── 符文提供者（2026-01-01；docs/plan-技能符文.md 3.4）──────────────
// 技能核心不認識遊戲：符文的值由遊戲端註冊的提供者算，這裡只定義問與答的格式。
struct FRuneQuery
{
    FName  RuneId;
    int32  EntityId  = -1;     // 對象實體 Id（-1＝沒有對象或已不存在）
    int32  EntityId2 = -1;     // 第二個對象（「比對相同」用）
    FName  Arg1, Arg2;         // 選單／文字參數
    float  Num1 = 0.f, Num2 = 0.f;
};
struct FRuneValue
{
    enum class EKind : uint8 { None, Number, Vector, Bool, Entity };
    EKind   Kind     = EKind::None;   // None＝提供者不認識這個符文或算不出來；一律當成 0／空
    double  Number   = 0.0;
    FVector Vector   = FVector::ZeroVector;
    bool    bBool    = false;
    int32   EntityId = -1;
    static FRuneValue Num(double V) { FRuneValue R; R.Kind = EKind::Number; R.Number = V; return R; }
    static FRuneValue Vec(const FVector& V) { FRuneValue R; R.Kind = EKind::Vector; R.Vector = V; return R; }
    static FRuneValue Bool(bool B) { FRuneValue R; R.Kind = EKind::Bool; R.bBool = B; return R; }
    static FRuneValue Ent(int32 Id) { FRuneValue R; R.Kind = EKind::Entity; R.EntityId = Id; return R; }
};

// ── ForEach 迭代器堆疊元素 ────────────────────────────────────────
struct FEntityIterFrame
{
    TArray<FEntityInfo> Entities;
    int32               CurrentIndex = 0;
};

// ── Raycast 結果 ──────────────────────────────────────────────────
struct FRaycastResult
{
    FVector  HitPos  = FVector::ZeroVector;
    int32    HitKind = 0;      // 命中物的種類編號：意義由遊戲端定義（目前為材質編號）
    bool     bHit    = false;
};

// ═════════════════════════════════════════════════════════
//  FSpellGlobalState — 跨技能整構共享的全域狀態
//
//  原本是 FExecutionContext 的 static 成員（整個行程共用一份，PIE 重開會殘留）。
//  改成可注入的物件：由遊戲端決定共享範圍與生命週期（例如每個世界一份）。
//  純 C++ 結構（非 UObject）。
// ═════════════════════════════════════════════════════════
struct FSpellGlobalState
{
    TMap<FName, float>         Vars;                // 全域變數
    TMap<FName, TArray<float>> Lists;               // 全域列表
    TMap<FName, float>         TaskCounters;        // 任務計數器
    TSet<FName>                TaskCounterReached;  // 已達成的計數器門檻
    bool                       bTraceMode = false;  // VM 指令追蹤（除錯用）

    void Reset()
    {
        Vars.Empty();
        Lists.Empty();
        TaskCounters.Empty();
        TaskCounterReached.Empty();
        bTraceMode = false;
    }
};

// ══════════════════════════════════════════════════════════════════
//  FExecutionContext — 單一技能施放的完整執行狀態
//
//  純 C++ 類別（非 UObject）；所有遊戲層依賴以 TFunction delegate 注入。
//  全域狀態放在 Globals（FSpellGlobalState），由遊戲端注入共享實例。
// ══════════════════════════════════════════════════════════════════
class ABILITYSYSTEM_API FExecutionContext
{
public:
    // ── 編譯後的指令序列 ──────────────────────────────────────────
    TArray<FInstruction> Code;
    int32                PC    = 0;
    EExecutionState      State = EExecutionState::Running;

    float WaitRemaining       = 0.f;
    int32 WaitFramesRemaining = 0;
    float MpConsumed          = 0.f;
    TOptional<FVector> LastAnchorPoint;   // 最近一次「設錨點」時施法者的位置（技能符文「錨點」讀它；沒設過＝空）
    double ElapsedSeconds     = 0.0;   // 這次執行從開始累計的秒數（技能已執行秒數符文讀它；Step 每次累加 DeltaTime）
    int32 LoopcastIndex       = 0;

    // ── 迴圈計數器 ────────────────────────────────────────────────
    TArray<int32>      LoopCounters;        // RepeatN 堆疊
    TMap<int32, int32> WhileIterCounters;   // WhileCheck 安全計數：PC → 已迭代次數
    // 統一的迴圈索引堆疊（技能符文「迴圈第幾輪」讀最後一個；從 1 開始；RepeatN／ForEach／While 共用，巢狀時最內層在最後）
    TArray<int32>      LoopIndexStack;

    // ── 遊戲層 delegate（由呼叫方在 Submit 前注入）────────────────
    TFunction<TArray<FEntityInfo>(float Radius)>                        EntityQuery;
    TFunction<FRaycastResult(FVector Start, FVector Dir, float Dist)>   RaycastQuery;
    TFunction<FVector()>                                                FocalPointQuery;
    TFunction<float(FName Key)>                                         PlayerStatsQuery;
    TFunction<bool(FName Signal)>                                       HasSignalFn;
    TFunction<void(FName Signal)>                                       BroadcastFn;
    TFunction<float(FName StatKey)>                                     BattleStatFn;
    TFunction<bool()>                                                   TookDamageThisTickFn;
    TFunction<void(int32 Radius)>                                       AnchorAction;
    // 把施法者瞬移到指定座標（P1.5）；沒有注入時指令不做事。目標不可站立時由遊戲端決定是否忽略。
    TFunction<void(FVector Target)>                                     MoveSelfToFn;
    // 〔選擇〕圖騰執行到時呼叫（P1.5，第 22 個注入點），參數是可選的支數；遊戲端顯示選擇介面，
    // 玩家選定後呼叫 Ctx.ResolveChoice(Index)。沒有注入時不等待，直接走第 1 支。
    TFunction<void(int32 OptionCount)>                                  RequestChoiceFn;
    // 被動形態每次執行到效果時扣 MP（P1.5，第 23 個注入點）；回傳 false＝MP 不足，該技能執行失敗（被動就此關閉）。
    // 沒有注入時視為扣款成功。
    TFunction<bool(float Cost)>                                         SpendMpFn;
    // 依 Id 取單一實體（P1.5，第 21 個注入點）；實體已死亡或不存在時回傳空值。不受半徑限制。
    TFunction<TOptional<FEntityInfo>(int32 Id)>                         EntityByIdFn;
    // 2026-12-24 新增的三個注入點（第 24～26 個；沒有注入時：自己＝-1 讀屬性得 0、投射物數量 0、狀態事件 false）
    TFunction<int32()>                                                  SelfEntityIdFn;      // 施法者自己的實體 Id（須能被 EntityByIdFn 查到）
    TFunction<int32(float Radius)>                                      ProjectileCountFn;   // 半徑內的投射物數量
    TFunction<bool(FName StatusId, bool bApplied)>                      StatusEventFn;       // 本幀該狀態是否剛施加（bApplied）／剛解除
    // 2026-01-01 新增的兩個注入點（符文）：沒有注入時符文讀到 0／空、「任意」不成立
    TFunction<FRuneValue(const FRuneQuery&)>                            RuneQueryFn;         // 向遊戲端的符文提供者要值
    TFunction<TArray<FEntityInfo>(uint8 Filter)>                        EntityCandidatesFn;  // 「任意」的候選實體：0 任意、1 友方、2 敵方；活著且已載入的，不設半徑
    TFunction<void()>                                                   RollbackAction;
    TFunction<void(int32 Mode)>                                         SetActivationModeFn;
    TFunction<void(FName FilterType, FName Mode, bool bOneShot, float Threshold, float CapValue)>
                                                                        RegisterFilterFn;
    // InvokeTotem 分派（TryCast 時按技能整構設定，捕捉 slot 對照表）
    TFunction<void(FExecutionContext&, FName TotemName)>                InvokeTotemFn;
    // 套用狀態。StatusId 為遊戲端定義的狀態名；EntityId==-1 -> 施法者；>=0 -> ForEach 目前實體
    TFunction<void(FName StatusId, float Level, int32 EntityId)>       ApplyStatusFn;

    // ── ForEach 實體迭代 ──────────────────────────────────────────
    TArray<FEntityIterFrame> EntityIterators;
    TOptional<FEntityInfo>   CurrentIterEntity;

    // ── 待處理遊戲動作（SpellRunner 消費後清除）──────────────────
    int32    PendingEntityDamageId     = -1;
    float    PendingEntityDamageAmount = 0.f;
    int32    PendingEntityMoveId       = -1;
    FVector  PendingEntityMovePos = FVector::ZeroVector;

    // ── 等待狀態 ──────────────────────────────────────────────────
    FName WaitingSignalName;

    // ── 選擇（P1.5）─────────────────────────────────────────────
    // ChoiceJump 把各支的起點放這裡並進入 WaitingChoice；ResolveChoice 選定一支後跳過去繼續。
    TArray<int32> PendingChoiceTargets;
    // 玩家做出選擇（Index 從 0 起；超出範圍視為最後一支）。不在等待選擇時回傳 false，不做事。
    bool ResolveChoice(int32 Index)
    {
        if (State != EExecutionState::WaitingChoice || PendingChoiceTargets.Num() == 0) return false;
        const int32 Pick = FMath::Clamp(Index, 0, PendingChoiceTargets.Num() - 1);
        PC = PendingChoiceTargets[Pick];
        PendingChoiceTargets.Reset();
        State = EExecutionState::Running;
        return true;
    }
    FName WaitingConditionKey;
    float WaitingConditionThreshold = 0.f;

    // ── 邊緣觸發狀態 ──────────────────────────────────────────────
    int32             WaitingEdgePC = -1;
    TMap<int32, bool> EdgeState;
    TSet<int32>       PulseArmed;
    TSet<int32>       EdgeFired;   // EdgeTest「第一次成立」已觸發過的節點（以 PC 識別）

    // ── 變數（instance 獨立；Global 跨技能整構共享）─────────────
    TMap<FName, float>         InstanceVars;
    TMap<FName, TArray<float>> InstanceLists;

    // 全域狀態（跨技能整構共享）。預設每個 Context 各持一份獨立的；
    // 遊戲端要讓多個技能共享時，在 Submit 前把同一個 FSpellGlobalState 指給每個 Context。
    TSharedRef<FSpellGlobalState> Globals = MakeShared<FSpellGlobalState>();

    // ── 技能因子執行結果 ──────────────────────────────────────────
    TSet<FName> HitTotems;
    TSet<FName> DoneTotems;
    TSet<FName> FizzledTotems;

    // 「改造」圖騰（2026-12-27）：定義圖騰被呼叫時另開的執行，DefineDepth 是呼叫深度（防止互相呼叫無限展開）；
    // OwnerTag 標記這個執行屬於哪個技能（快速取消、不可打斷用，由遊戲端填）
    int32 DefineDepth = 0;
    FName OwnerTag;

    // 詠唱（ChantWait 指令填入；遊戲端的 SpellRunner 輪詢後彈出詠唱介面）。RequestChantFn 沒設（例如 NPC）就直接放行
    TFunction<void()> RequestChantFn;
    // 這個執行正常跑完時呼叫一次（被取消、被清除不會呼叫）。遊戲端用來「先詠唱、通過後再放效果」（投射物容器沒有經過虛擬機）
    TFunction<void()> OnFinished;
    uint8   PendingChantMode = 0;
    FString PendingChantText;
    bool    bChantAsked = false;

    // ── 待執行的 Invoke（SpellRunner 在 Step 後消費）─────────────
    FName PendingInvokeSpell;
    FName PendingInvokeTotem;

    // ── 其他執行期狀態 ────────────────────────────────────────────
    TMap<int32, int32> AlternateCounts;
    TOptional<FVector> FixedOrigin;

    // ── 生命週期 ──────────────────────────────────────────────────
    FExecutionContext() = default;
    explicit FExecutionContext(TArray<FInstruction> InCode);

    bool IsFinished() const
    {
        return State == EExecutionState::Completed || State == EExecutionState::Fizzled;
    }

    // ── List 輔助 ─────────────────────────────────────────────────
    TArray<float>&  GetOrCreateList(FName Name, bool bGlobal);
    TArray<float>*  GetList(FName Name, bool bGlobal);
};
