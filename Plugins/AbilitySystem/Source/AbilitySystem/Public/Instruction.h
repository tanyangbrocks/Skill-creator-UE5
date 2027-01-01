#pragma once
#include "CoreMinimal.h"
#include "StructUtils/InstancedStruct.h"
#include "OpCode.h"
#include "SpellArray.h"
#include "Instruction.generated.h"

// ══════════════════════════════════════════════════════════════════
//  FNumRef — 可解析數值：字面 float 或命名變數
//  Var.IsNone() → 使用 Val；否則在 InstanceVars/GlobalVars 查 Var
// ══════════════════════════════════════════════════════════════════
USTRUCT()
struct FNumRef
{
    GENERATED_BODY()
    UPROPERTY() float Val = 0.f;
    UPROPERTY() FName Var;

    static FNumRef Lit(float V)  { FNumRef R; R.Val = V; return R; }
    static FNumRef Ref(FName V)  { FNumRef R; R.Var = V; return R; }
};

// ══════════════════════════════════════════════════════════════════
//  EConditionType / FConditionArgs
//  用於 JumpIfFalse / WhileCheck / Edge* 的條件評估
// ══════════════════════════════════════════════════════════════════
UENUM()
enum class EConditionType : uint8
{
    Compare     = 0,    // Left op Right（op = "==" / "!=" / "<" / "<=" / ">" / ">="）
    VarBool     = 1,    // BoolVar 對應的 float 變數非零即 true
    TotemHit    = 2,
    TotemDone   = 3,
    TotemFizzle = 4,
};

USTRUCT()
struct FConditionArgs
{
    GENERATED_BODY()

    UPROPERTY() EConditionType Type = EConditionType::Compare;

    // Compare 用
    UPROPERTY() FNumRef Left;
    UPROPERTY() FNumRef Right;
    UPROPERTY() FName   Op;         // "==" / "!=" / "<" / "<=" / ">" / ">="

    // TotemHit / TotemDone / TotemFizzle 用
    UPROPERTY() FName TotemName;

    // VarBool 用（變數名稱，非零 = true）
    UPROPERTY() FName BoolVar;
};

// ══════════════════════════════════════════════════════════════════
//  OpCode Args Structs
//  每個 EOpCode 對應一個固定 Args struct；型別由 OpCode 隱式決定
//  讀取：Instr.Payload.GetPtr<FWaitArgs>()
// ══════════════════════════════════════════════════════════════════

// Wait
USTRUCT()
struct FWaitArgs
{
    GENERATED_BODY()
    UPROPERTY() FNumRef Duration;
};

// SleepFrames
USTRUCT()
struct FSleepArgs
{
    GENERATED_BODY()
    UPROPERTY() FNumRef Frames;
};

// Jump（無條件跳轉）
USTRUCT()
struct FJumpArgs
{
    GENERATED_BODY()
    UPROPERTY() int32 TargetPC = 0;
};

// JumpIfFalse（條件跳轉；條件 false 時跳到 TargetPC）
USTRUCT()
struct FJumpIfArgs
{
    GENERATED_BODY()
    UPROPERTY() int32          TargetPC = 0;
    UPROPERTY() FConditionArgs Cond;
};

// MathOp（結果 = A 運算 B；Op 對應 NumExpr.h 的 MathOpKind：0 加、1 減、2 乘、3 除；除以 0 → 0）
USTRUCT()
struct FMathOpArgs
{
    GENERATED_BODY()
    UPROPERTY() uint8   Op = 0;
    UPROPERTY() FNumRef A;
    UPROPERTY() FNumRef B;
    UPROPERTY() FName   ResultVar;
    UPROPERTY() bool    bGlobal = false;
};

// MoveSelfTo（把施法者瞬移到向量變數 Vec 的座標）
USTRUCT()
struct FMoveSelfToArgs
{
    GENERATED_BODY()
    UPROPERTY() FName Vec;
    UPROPERTY() bool  bGlobal = false;
};

// SetVar（含 GetVar / SetVarBool / GetVarBool 複用語義）
USTRUCT()
struct FSetVarArgs
{
    GENERATED_BODY()
    UPROPERTY() FName   VarName;
    UPROPERTY() FNumRef Value;      // Var.IsNone() → 字面數值；否則複製來源變數
    UPROPERTY() bool    bGlobal = false;
};

// InvokeTotem
USTRUCT()
struct FInvokeTotemArgs
{
    GENERATED_BODY()
    UPROPERTY() FName SlotRef;      // SpellArray.Slots 具名參照
};

// InvokeSpell（連段）
USTRUCT()
struct FInvokeSpellArgs
{
    GENERATED_BODY()
    UPROPERTY() FName SpellName;
};

// ══════════════════════════════════════════════════════════════════
//  設計時積木參數（不產生 VM 指令，僅供 SyncSlotsFromBlocks 掃描）
//  對應 Godot AbilityEditorUI.SyncSlotsFromBlocks() 讀取的
//  BlockNode.Params["totemId"/"customName"/"manaTypeKey"] 與
//  BlockNode.Params["engraveId"/"pts"]。
//  UE5 目前無 TotemLibrary/AllEngravings 資料表（已知缺口，見 實作進度.md），
//  故 Totem 積木本身直接攜帶 TotemType/BaseAbilityPointCost，
//  不像 Godot 透過 totemId 查表取得——這是唯一可行的對應方式。
// ══════════════════════════════════════════════════════════════════

// EBlockType::Totem 設計時參數（Params["args"]）
USTRUCT()
struct FTotemBlockArgs
{
    GENERATED_BODY()

    // 技能因子 ID（"custom" = 自訂；其餘對應未來 TotemLibrary 條目）
    UPROPERTY() FName TotemId;

    // TotemId == "custom" 時的顯示名稱覆寫
    UPROPERTY() FText CustomName;

    // 因子類型（無 TotemLibrary 可查表時，由積木本身攜帶）
    UPROPERTY() ETotemType TotemType = ETotemType::Custom;

    UPROPERTY() int32 BaseAbilityPointCost = 10;

    // 此插槽注入的 MP 類型（None = 未指定）
    UPROPERTY() FName ManaTypeKey;

    // AutoInsertBaseEngravings() 已處理過此節點（對應 Godot AbilityEditorUI.cs:1212 _actInserted）
    UPROPERTY() bool bActInserted = false;
};

// EBlockType::Engraving 設計時參數（Params["args"]）
USTRUCT()
struct FEngravingBlockArgs
{
    GENERATED_BODY()

    UPROPERTY() FName   EngraveId;
    UPROPERTY() float   Points = 0.f;
    UPROPERTY() FString Text;   // 詠唱刻印的咒語文字（其他刻印為空）
    UPROPERTY() TMap<FName, FString> Params;   // 多參數刻印的參數值（2026-12-28）
};

// RepeatPush（推入 RepeatN 迭代次數）
USTRUCT()
struct FRepeatPushArgs
{
    GENERATED_BODY()
    UPROPERTY() FNumRef Count;
};

// RepeatStep（遞減計數，>0 跳回 LoopStartPC）
USTRUCT()
struct FRepeatStepArgs
{
    GENERATED_BODY()
    UPROPERTY() int32 LoopStartPC = 0;
};

// WhileCheck（條件 false 跳到 LoopEndPC）
USTRUCT()
struct FWhileArgs
{
    GENERATED_BODY()
    UPROPERTY() int32          LoopEndPC = 0;
    UPROPERTY() FConditionArgs Cond;
};

// ForEachStart / QueryNearest / QueryNearCount（共用 Radius + ResultVar）
USTRUCT()
struct FQueryArgs
{
    GENERATED_BODY()
    UPROPERTY() FNumRef Radius;
    UPROPERTY() FName   ResultVar;
    UPROPERTY() int32   LoopEndPC = 0;  // ForEachStart 專用
};

// ForEachStep（前進 ForEach 迭代器）
USTRUCT()
struct FForEachStepArgs
{
    GENERATED_BODY()
    UPROPERTY() int32 LoopStartPC = 0;
};

// StoreCompare（Compare 積木：儲存比較結果到變數）
USTRUCT()
struct FStoreCompareArgs
{
    GENERATED_BODY()
    UPROPERTY() FNumRef Left;
    UPROPERTY() FNumRef Right;
    UPROPERTY() FName   Op;
    UPROPERTY() FName   ResultVar;
    UPROPERTY() bool    bGlobal = false;
};

// GetEntityProp / StoreEntityProp
USTRUCT()
struct FEntityPropArgs
{
    GENERATED_BODY()
    UPROPERTY() FName   PropName;   // "hp" / "maxhp" / "x" / "y" / "z"
    UPROPERTY() FName   ResultVar;
    UPROPERTY() FNumRef Value;      // StoreEntityProp 用
};

// 實體變數（P1.5）：變數裡存的是「實體 Id + 1」，0 代表沒有實體。
// 實體死亡或消失後，讀取屬性得 0、對它的動作被忽略，不報錯。
USTRUCT()
struct FEntityVarArgs
{
    GENERATED_BODY()
    UPROPERTY() FName   EntityVar;    // 存實體的變數名
    UPROPERTY() FName   PropName;     // "hp" / "maxhp" / "mp" / "maxmp" / "x" / "y" / "z"
    UPROPERTY() FName   ResultVar;    // GetEntityPropOf 的結果、VecFromEntityVar 的向量名
    UPROPERTY() FNumRef Value;        // StoreEntityPropOf 寫入的值
    UPROPERTY() FNumRef Radius;       // EntityNearest：搜尋半徑
    UPROPERTY() FNumRef Index;        // EntityNearest：第幾近（0＝最近）
    UPROPERTY() bool    bGlobal = false;   // 寫入 EntityVar／ResultVar 時用全域變數
};

// Broadcast / OnReceive
USTRUCT()
struct FBroadcastArgs
{
    GENERATED_BODY()
    UPROPERTY() FName SignalName;
};

// 列表操作（多用途）
USTRUCT()
struct FListArgs
{
    GENERATED_BODY()
    UPROPERTY() FName   ListName;
    UPROPERTY() FNumRef Value;      // Append / Set 的來源（支援字面或變數）
    UPROPERTY() FName   ResultVar;  // Get / Pop / Dequeue 的目標
    UPROPERTY() FNumRef Index;      // 1-based（Get / Set / RemoveAt）
    UPROPERTY() bool    bGlobal = false;
};

// 任務計數器
USTRUCT()
struct FTaskCounterArgs
{
    GENERATED_BODY()
    UPROPERTY() FName   CounterName;
    UPROPERTY() FNumRef Value;
    UPROPERTY() FName   ResultVar;
    UPROPERTY() int32   TargetPC  = 0;  // OnReach：條件不滿足時跳出
    UPROPERTY() bool    bGlobal   = false;
};

// 向量 Make（3D）
USTRUCT()
struct FVecMakeArgs
{
    GENERATED_BODY()
    UPROPERTY() FName   ResultName;
    UPROPERTY() FNumRef X;
    UPROPERTY() FNumRef Y;
    UPROPERTY() FNumRef Z;
    UPROPERTY() bool    bGlobal = false;
};

// 向量雙目運算（VecAdd / VecSub / VecDot / VecCross）
// VecDot、VecCross：Result 為純量變數（存入 InstanceVars[Result]）
// VecAdd、VecSub：Result 為向量名稱（存入 Result.x / Result.y / Result.z 三鍵）
USTRUCT()
struct FVecBinopArgs
{
    GENERATED_BODY()
    UPROPERTY() FName VecA;
    UPROPERTY() FName VecB;
    UPROPERTY() FName Result;
    UPROPERTY() bool  bGlobal = false;
};

// 向量縮放（VecScale — scalar 支援字面值或變數）
USTRUCT()
struct FVecScaleArgs
{
    GENERATED_BODY()
    UPROPERTY() FName   Vec;
    UPROPERTY() FNumRef Scalar;
    UPROPERTY() FName   Result;
    UPROPERTY() bool    bGlobal = false;
};

// 向量單目運算（VecNegate / VecNorm / VecLength / VecGetComp）
// VecLength / VecGetComp：Result 為純量；VecNegate / VecNorm：Result 為向量名稱
// Component："x" / "y" / "z"（VecGetComp 用）
USTRUCT()
struct FVecUnopArgs
{
    GENERATED_BODY()
    UPROPERTY() FName Vec;
    UPROPERTY() FName Result;
    UPROPERTY() FName Component;
    UPROPERTY() bool  bGlobal = false;
};

// GetFocalPoint（滑鼠/準心格座標 → 向量）
USTRUCT()
struct FGetFocalPointArgs
{
    GENERATED_BODY()
    UPROPERTY() FName ResultVec;
    UPROPERTY() bool  bGlobal = false;
};

// VecFromEntity（從當前迭代實體位置建立向量）
USTRUCT()
struct FVecFromEntityArgs
{
    GENERATED_BODY()
    UPROPERTY() FName ResultVec;
    UPROPERTY() bool  bGlobal = false;
};

// Raycast
USTRUCT()
struct FRaycastArgs
{
    GENERATED_BODY()
    UPROPERTY() FName   StartVec;
    UPROPERTY() FName   DirVec;
    UPROPERTY() FNumRef MaxDist;
    UPROPERTY() FName   ResultVec;  // result.x/y/z / result.hit / result.mat
    UPROPERTY() bool    bGlobal = false;
};

// WaitCondition（被動觸發：等待條件成立）
USTRUCT()
struct FWaitConditionArgs
{
    GENERATED_BODY()
    UPROPERTY() FName CondKey;      // "hpPct" / "mpPct" / "damaged" / "entityInRange"
    UPROPERTY() float Threshold = 0.f;
};

// ReadBattleStat / ReadExecStat
USTRUCT()
struct FReadStatArgs
{
    GENERATED_BODY()
    UPROPERTY() FName StatName;
    UPROPERTY() FName ResultVar;
    UPROPERTY() bool  bGlobal = false;
};

// ReadStatusEvent：本幀某狀態剛施加（bApplied）或剛解除 → 1／0 存進 ResultVar（2026-12-24）
USTRUCT()
struct FStatusEventArgs
{
    GENERATED_BODY()
    UPROPERTY() FName StatusId;
    UPROPERTY() bool  bApplied = true;
    UPROPERTY() FName ResultVar;
    UPROPERTY() bool  bGlobal = false;
};

// ReadRune：向遊戲端的符文提供者要一個值（2026-01-01；docs/plan-技能符文.md）。
// RuneId 是符文的刻印 Id（例如 rune_emotion）；EntityVar／EntityVar2 是對象（實體變數，存「實體 Id + 1」，空名＝沒有對象）；
// Arg1／Arg2 是選單或文字參數，Num1／Num2 是字面數字參數（順序依符文定義裡的插槽順序）。
// ResultKind：0 數值、1 座標（寫成向量變數 ResultVar）、2 條件（0／1）、3 實體（寫實體變數）。
USTRUCT()
struct FReadRuneArgs
{
    GENERATED_BODY()
    UPROPERTY() FName   RuneId;
    UPROPERTY() FName   EntityVar;
    UPROPERTY() FName   EntityVar2;
    UPROPERTY() FName   Arg1;
    UPROPERTY() FName   Arg2;
    UPROPERTY() float   Num1 = 0.f;
    UPROPERTY() float   Num2 = 0.f;
    UPROPERTY() FName   ResultVar;
    UPROPERTY() uint8   ResultKind = 0;
    UPROPERTY() bool    bGlobal = false;
};

// LoopBreak：跳出迴圈。Kind＝要先清掉的迴圈狀態：0 無（條件迴圈）、1 重複 N 次（彈出計數）、2 附近每個（彈出迭代器）
USTRUCT()
struct FLoopBreakArgs
{
    GENERATED_BODY()
    UPROPERTY() int32 Kind = 0;
    UPROPERTY() int32 TargetPC = 0;
};

// RandomJump（從 Targets 陣列隨機選一個 PC）
USTRUCT()
struct FRandomJumpArgs
{
    GENERATED_BODY()
    UPROPERTY() TArray<int32> Targets;
};

// AlternateJump（偶次呼叫 → EvenPC；奇次 → OddPC）
USTRUCT()
struct FAlternateJumpArgs
{
    GENERATED_BODY()
    UPROPERTY() int32 EvenPC = 0;
    UPROPERTY() int32 OddPC  = 0;
};

// SequentialJump（第 N 次呼叫走 Targets[N % Targets.Num()]；編譯器產生，不寫進存檔）
USTRUCT()
struct FSequentialJumpArgs
{
    GENERATED_BODY()
    UPROPERTY() TArray<int32> Targets;
};

// SetActivationMode（0=Instant / 1=Declare / 2=Sustained）
USTRUCT()
struct FSetActivationModeArgs
{
    GENERATED_BODY()
    UPROPERTY() uint8 Mode = 0;
};

// RegisterFilter（Phase 4 行動攔截）
USTRUCT()
struct FRegisterFilterArgs
{
    GENERATED_BODY()
    UPROPERTY() FName  FilterType;   // "DamageShield" / "DeathGuard"
    UPROPERTY() FName  Mode;         // "cancel" / "halve" / "cap"
    UPROPERTY() bool   bOneShot   = true;
    UPROPERTY() float  Threshold  = 0.f;
    UPROPERTY() float  CapValue   = 1.f;
};

// AnchorSnapshot / RollbackSnapshot（Phase 4 快照）
USTRUCT()
struct FSnapshotArgs
{
    GENERATED_BODY()
    UPROPERTY() FNumRef Radius;
};

// ApplyStatus 指令的參數（EOpCode::ApplyStatus）。
// ⚠️ 結構名 FApplyGasEffectArgs 與欄位名 StatusTagLeaf 會被寫進技能存檔（FBlockNodeSaveData 以結構路徑＋欄位名記錄），
//    改名會讓舊存檔的狀態積木無聲消失，因此暫不改名；待 S8 存檔遷移時一併處理。
USTRUCT()
struct FApplyGasEffectArgs
{
    GENERATED_BODY()
    // GE asset leaf name, e.g. "Burn" -> /Game/Abilities/GE_Burn
    UPROPERTY() FName  StatusTagLeaf;
    UPROPERTY() float  Level = 1.f;
    // true = apply to caster; false = apply to current ForEach entity
    UPROPERTY() bool   bSelf = true;
};

// EdgeRising / EdgeFalling / EdgeSinglePulse
// TargetPC：SinglePulse 用（ThenBranch 結尾地址）；EdgeRising/Falling 忽略
USTRUCT()
struct FEdgeArgs
{
    GENERATED_BODY()
    UPROPERTY() int32          TargetPC = 0;
    UPROPERTY() FConditionArgs Cond;
};

// EdgeTest（不卡住的邊緣判斷，P1.5 項目 8）
// Mode：0 剛成立（上次假、這次真）、1 剛結束（上次真、這次假）、2 第一次成立（整個執行只觸發一次）。
// 每個節點各自記住「上次的結果」，最初視為假。符合邊緣就往下，否則跳到 TargetPC。
USTRUCT()
struct FEdgeTestArgs
{
    GENERATED_BODY()
    UPROPERTY() uint8          Mode = 0;
    UPROPERTY() int32          TargetPC = 0;
    UPROPERTY() FConditionArgs Cond;
};

// ChantWait（詠唱刻印：執行到才要求詠唱；2026-12-27）
USTRUCT()
struct FChantWaitArgs
{
    GENERATED_BODY()
    UPROPERTY() uint8   Mode = 0;   // 0＝輸入詠唱、1＝發聲詠唱（SkillChant::EMode）
    UPROPERTY() FString Text;       // 咒語
};

// SpendMp（被動形態：每次執行到效果時才扣的 MP；P1.5 項目 8）
USTRUCT()
struct FSpendMpArgs
{
    GENERATED_BODY()
    UPROPERTY() float Cost = 0.f;
};

// ══════════════════════════════════════════════════════════════════
//  FInstruction — VM 執行單元
// ══════════════════════════════════════════════════════════════════
USTRUCT()
struct FInstruction
{
    GENERATED_BODY()

    UPROPERTY() EOpCode OpCode = EOpCode::Wait;

    // 型別由 OpCode 隱式決定；讀取：Instr.Payload.GetPtr<FWaitArgs>()
    UPROPERTY() FInstancedStruct Payload;

    // 這條指令來自節點圖的哪個節點（舊積木編輯器產生的為 INDEX_NONE）。指令不寫進存檔。
    UPROPERTY() int32 SourceNodeId = INDEX_NONE;
};
