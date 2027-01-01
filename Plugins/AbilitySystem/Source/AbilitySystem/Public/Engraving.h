#pragma once
#include "CoreMinimal.h"
#include "Instruction.h"
#include "CondExpr.h"

// ══════════════════════════════════════════════════════════════════
//  刻印：條件／數值刻印與插槽型別（docs/plan-skill-node-graph.md P2a）
//
//  概念（計畫第二節、第十三之一）：
//   - 刻印有「輸出型別」，也可以有插槽；插槽有型別，只接受輸出型別相符的刻印。
//   - 每個插槽有三種填法：直接輸入（數字、文字）、下拉選單、塞入另一個刻印（可多層巢狀）。
//   - 沒塞刻印時，數值插槽用字面值（沒填就用預設值）。條件、實體等沒有字面值的插槽不可留空。
//   - 型別規則由資料模型強制：Validate 檢查，載入存檔時也應呼叫。
//
//  本批只做「條件」與「數值」兩類刻印與其依賴的實體查詢；動作、修飾、呼叫刻印在 P2b。
//  降階：把刻印運算式轉成既有的 FCondExpr（條件）或指令步驟加 FNumRef（數值），
//  所以編譯器與執行引擎不必為刻印新增任何指令。
//
//  純資料與規則，沒有 UObject、沒有 UPROPERTY；整個運算式以值複製即可得到快照。
// ══════════════════════════════════════════════════════════════════

// 插槽型別。序號只能在尾端追加。
// Poly（2026-12-24 追加）：比較與四則運算的運算元槽，收數值、條件、座標、實體；序號只能在尾端追加。
enum class ESlotType : uint8 { Condition, Number, Vector, Entity, List, TotemRef, Poly };

// 插槽的填法種類
enum class ESlotKind : uint8
{
    Typed,    // 有型別：可塞刻印；數值型另可直接輸入數字
    Option,   // 下拉選單：值必須在 Options 內
    Text,     // 文字（例如變數名稱）；不可為空
    Literal,  // 字面數字（2026-01-01，符文用）：只收數字、不收刻印；沒填用 DefaultNumber
};

struct FEngraveSlotDef
{
    FName            Name;
    ESlotKind        Kind          = ESlotKind::Typed;
    ESlotType        Type          = ESlotType::Number;   // Kind == Typed 時有意義
    float            DefaultNumber = 0.f;                 // Typed + Number：沒填時的字面值
    TArray<FName>    Options;                             // Kind == Option
    FName            DefaultOption;                       // Kind == Option：沒填時用這個（必須在 Options 內）
};

// 刻印的角色（P2b）：值＝條件／數值／實體（有輸出型別）；動作＝圖騰節點上「做什麼」（沒有真正的輸出）。
// 流程＝沒有戰鬥效果、管流程與資料的動作（設定變數、等待、廣播、錨點、回溯、終止…），照順序執行，不吃修飾（2026-12-23 四類分類）。
// 序號只能在尾端追加。
// Rune（2026-01-01，docs/plan-技能符文.md）：符文＝沒有 Typed 插槽、只有選單／文字／字面數字、本身代表一個值的刻印；只能放在別的刻印的插槽裡。
enum class EEngraveRole : uint8 { Value, Action, Flow, Rune };

struct FEngraveDef
{
    EEngraveRole            Role = EEngraveRole::Value;
    FName                   Id;
    FString                 DisplayName;   // 繁體中文
    ESlotType               Output = ESlotType::Number;
    TArray<FEngraveSlotDef> Slots;
    bool                    bLegacy = false;   // 舊刻印：讀檔與執行照常，但編輯器面板不再列出（被符文取代；docs/plan-技能符文.md 第六節）
};

// 符文的「對象」選單（2026-01-01）。單一對象永遠代表一個實體（或空）；多值對象（友方、敵方、任意）代表「符合的任何一個」，
// 只能用在條件裡（由含它的最近的非邏輯條件刻印做「存在任何一個」的量詞；見 FEngraveLowering）。
struct ABILITYSYSTEM_API FRuneSubjects
{
    static const TArray<FName>& All();                  // self nearest eye_enemy locked attacker ally enemy any
    static bool  IsMulti(FName Subject);                // ally enemy any
    static uint8 FilterOf(FName Subject);               // 候選篩選：any 0、ally 1、enemy 2（非多值回 255）
};

class ABILITYSYSTEM_API FEngraveRegistry
{
public:
    static const FEngraveDef* Find(FName Id);
    static const TArray<FEngraveDef>& All();
};

// ── 運算式（一棵刻印樹）──────────────────────────────────────────
struct FEngraveFill
{
    bool  bHasNumber = false;       // 直接輸入了數字
    float Number     = 0.f;
    FName Text;                     // Option／Text 的值
    int32 Child      = INDEX_NONE;  // 塞入的刻印（FEngraveExpr::Nodes 的索引）
};

struct FEngraveInst
{
    FName                  DefId;
    TMap<FName, FEngraveFill> Fills;   // 插槽名稱 → 填法
};

struct ABILITYSYSTEM_API FEngraveExpr
{
    static constexpr int32 MaxDepth = 16;   // 巢狀深度上限（防止存檔被改成過深）

    TArray<FEngraveInst> Nodes;
    int32                Root = INDEX_NONE;

    // 新增一個刻印實例，回傳索引（不改 Root）
    int32 Add(FName DefId);
    void  SetNumber(int32 Inst, FName Slot, float V);
    void  SetText(int32 Inst, FName Slot, FName V);
    void  SetChild(int32 Inst, FName Slot, int32 Child);
};

// ── 型別規則（使用者 2026-12-24 決定：照網頁原型，含自動轉型）──────────
//  條件槽收：條件、數值（不等於 0 就成立）
//  數值槽收：數值、條件（成立 1、不成立 0）
//  座標槽收：座標、實體（取其位置）
//  實體槽只收實體；Poly 槽（比較與四則運算的運算元）收：數值、條件、座標、實體
//  四則運算依運算元決定輸出型別：數值∘數值→數值；座標＋－座標→座標；座標×÷數值、數值×座標→座標；其餘組合不合理。
class ABILITYSYSTEM_API FEngraveTypes
{
public:
    static bool Accepts(ESlotType Slot, ESlotType Output);
    // 刻印實例實際算出的型別；不合理的組合（座標×座標、數值＋座標…）回傳 false
    static bool Resolve(const FEngraveExpr& Expr, int32 Inst, ESlotType& OutType, int32 Depth = 0);
};

enum class EEngraveIssueCode : uint8
{
    NoRoot,            // 沒有根，或根索引超出範圍
    BadRootType,       // 根的輸出型別不是要求的型別
    UnknownEngraving,  // 找不到刻印定義
    UnknownSlot,       // 填了這個刻印沒有的插槽
    SlotTypeMismatch,  // 塞入的刻印輸出型別與插槽型別不符
    EmptySlot,         // 沒有字面值的插槽沒填
    InvalidOption,     // 下拉選單的值不在選項內
    BadChildIndex,     // 子刻印索引超出範圍
    Cycle,             // 刻印巢狀形成環
    SharedChild,       // 同一個刻印實例被兩個地方塞入
    TooDeep,           // 巢狀超過 MaxDepth
    RuneHasSlot,       // 符文定義有 Typed 插槽（登記表錯誤；符文只能有選單、文字、字面數字）
    MultiSubjectOutsideCondition,   // 友方／敵方／任意用在條件以外的地方（沒有比較之類的條件刻印來做「存在任何一個」）
    MixedMultiSubject, // 同一個條件裡同時用了不同種類的多值對象（例如友方與敵方）；請拆成兩個條件
};

struct FEngraveIssue
{
    EEngraveIssueCode Code = EEngraveIssueCode::NoRoot;
    int32             Inst = INDEX_NONE;
    FName             Slot;
    FString           Message;   // 給玩家看的繁體中文訊息
};

class ABILITYSYSTEM_API FEngraveValidator
{
public:
    // 檢查整棵樹（只走從根可達的部分）。RootType = 這棵樹應該輸出的型別。
    static TArray<FEngraveIssue> Validate(const FEngraveExpr& Expr, ESlotType RootType);
    // 動作刻印樹：根必須是動作或流程刻印（本表內的 Role＝Action 或 Flow）；其下插槽照一般規則檢查。
    static TArray<FEngraveIssue> ValidateAction(const FEngraveExpr& Expr);
    static bool HasIssues(const TArray<FEngraveIssue>& Issues) { return Issues.Num() > 0; }
};

class ABILITYSYSTEM_API FEngraveLowering
{
public:
    // 條件刻印樹 → FCondExpr。需要先讀值的葉節點（玩家屬性、敵人屬性…）的讀取指令放在該葉節點的 PreCode，
    // 所以每次評估條件都會重新讀取（放在重複的條件裡也正確）。
    // TempPrefix：暫存變數名稱前綴，不同運算式要不同。失敗（驗證不過）回傳 false，Issues 說明原因。
    static bool LowerCondition(const FEngraveExpr& Expr, const FString& TempPrefix,
                               FCondExpr& Out, TArray<FEngraveIssue>& Issues);

    // 數值刻印樹 → 依序執行的指令步驟加結果引用。
    // 動作刻印樹 → 依序執行的指令（前面是求值用的步驟，最後是動作本身）。
    // 不需要新增指令：動作都對應引擎既有指令（設變數、寫實體屬性、移動到實體、施加狀態、廣播、錨點、回溯、等待、終止）。
    static bool LowerAction(const FEngraveExpr& Expr, const FString& TempPrefix,
                            TArray<FInstruction>& OutSteps, TArray<FEngraveIssue>& Issues);

    static bool LowerNumber(const FEngraveExpr& Expr, const FString& TempPrefix,
                            TArray<FInstruction>& OutSteps, FNumRef& OutResult, TArray<FEngraveIssue>& Issues);
};
