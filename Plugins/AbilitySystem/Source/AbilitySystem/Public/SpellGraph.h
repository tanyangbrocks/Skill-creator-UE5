#pragma once
// ─────────────────────────────────────────────────────────────────────────────
// SpellGraph — 技能整構的「圖騰節點圖」資料模型（docs/plan-skill-node-graph.md，P1a 第一批）
//
// 概念：一張畫布上有三種圖騰節點，節點之間以「埠 → 子節點」的連線表示執行順序。
//   能量圖騰  Energy    入口；只決定 MP 類型（最多 3 種）；可放多個（預設最多 3 個），入口只有一個
//   定義圖騰  Define    具名起點（像函式）；也可承載容器效果；不是入口
//   結構圖騰  Structure 如果 / 重複 / 分流 / 執行；各有具名輸出埠
//
// 規則（皆由本類別強制或檢查）：
//   - 每個輸出埠只接一條線（一條鏈）；鏈走到盡頭自動回到擁有它的結構圖騰（降階時處理）
//   - 每個節點最多一個上游；能量與定義圖騰是根，不能被連入
//   - 不允許環（迴圈只能由「重複」圖騰產生）
//   - 定義圖騰名稱在同一技能整構內不可重複
//   - 刪除節點預設連同其下游整串一起刪（RemoveWithChain）；先 Disconnect 下游再刪即可只刪一個
//
// 本檔只有純資料與規則，沒有 UObject、沒有 UPROPERTY；整個圖以值複製即可得到快照
// （撤銷重做的基礎，見計畫「撤銷與重做」）。刻印、降階成積木樹、序列化在後續批次。
// ─────────────────────────────────────────────────────────────────────────────
#include "CoreMinimal.h"

// 技能整構的三種形態（原「持續生效」改名「被動」；對應 EAbilityActivationType 見 ToActivationType）
enum class ESpellForm : uint8 { Instant, Declare, Passive };

enum class EGraphNodeKind : uint8 { Energy, Define, Structure };
// 序號只能在尾端追加（存檔以序號儲存）。
//   Choice（選擇）：玩家在執行中挑一支效果；埠同分流（Arm0…＋After）。降階為 ChoiceGate、編譯為 ChoiceJump（等待選擇狀態，P1.5 項目 9），已支援（測試：VmExtensionTests）。
//   Require（使用條件）：只能接在能量／定義圖騰的「門檻」埠，自己沒有輸出埠；一個條件欄位（內容放在載荷的 Cond／CondExpr）。
//   Modify（改造）：只能接在能量／定義圖騰的「改造」埠，自己沒有輸出埠；裡面放改造刻印（多段發動、可儲存式、不可打斷、快速取消，內容放在載荷之外的 FNodeContent::ModifyMods）。
enum class EStructureKind : uint8 { If, Repeat, Branch, Execute, Choice, Require, Modify };

// 「如果」的觸發方式（取代原本的如果／條件剛成立／條件剛結束／條件首次成立）
enum class EIfTrigger : uint8 { WhileTrue, RisingEdge, FallingEdge, FirstTrue };
// 「重複」的模式（次數／條件成立時／直到條件／對每個附近敵人）
enum class ERepeatMode : uint8 { Count, While, Until, ForEachNearby };
// 「分流」的模式（隨機／依序輪流／奇偶輪流）
enum class EBranchMode : uint8 { Random, Sequential, OddEven };

// 輸出埠名稱
namespace SpellGraphPorts
{
    inline const FName& Out()   { static const FName N(TEXT("Out"));   return N; }   // 能量圖騰
    inline const FName& Body()  { static const FName N(TEXT("Body"));  return N; }   // 定義圖騰、重複（每次）
    inline const FName& Then()  { static const FName N(TEXT("Then"));  return N; }   // 如果：成立
    inline const FName& Else()  { static const FName N(TEXT("Else"));  return N; }   // 如果：不成立
    inline const FName& Gate()  { static const FName N(TEXT("Gate"));  return N; }   // 能量／定義圖騰右側的「門檻」埠，只接使用條件
    inline const FName& Modify() { static const FName N(TEXT("Modify")); return N; }   // 能量／定義圖騰的「改造」埠，只接改造圖騰
    inline const FName& After() { static const FName N(TEXT("After")); return N; }   // 結構圖騰做完之後
    inline FName Arm(int32 Index) { return FName(*FString::Printf(TEXT("Arm%d"), Index)); }  // 分流的第 N 支
}

struct FGraphNode
{
    int32          Id   = INDEX_NONE;
    EGraphNodeKind Kind = EGraphNodeKind::Structure;

    // 輸出埠 → 該埠接出的第一個子節點 Id（鏈）；沒有的埠不在表內
    TMap<FName, int32> Ports;

    // Energy：選擇的 MP 類型 key（最多 FSpellGraph::MaxManaPerEnergy 種）
    TArray<FName> ManaTypes;

    // Define：名稱（同一圖內不可重複）
    FName Name;

    // Define：第幾段（多段發動；0＝不是段）。被改造的那串是第 1 段，所以段從 2 起算
    int32 Stage = 0;

    // Structure
    EStructureKind Structure   = EStructureKind::Execute;
    EIfTrigger     IfTrigger   = EIfTrigger::WhileTrue;
    ERepeatMode    RepeatMode  = ERepeatMode::Count;
    int32          RepeatCount = 1;
    EBranchMode    BranchMode  = EBranchMode::Random;
    int32          BranchArms  = 2;
};

enum class EGraphConnectResult : uint8
{
    Ok,
    SelfLink,            // 連到自己
    ParentNotFound,
    ChildNotFound,
    InvalidPort,         // 該節點沒有這個埠
    PortOccupied,        // 這個埠已經接了一條線
    ChildAlreadyLinked,  // 子節點已經有上游
    ChildIsRoot,         // 能量／定義圖騰不能被連入
    WouldCycle,          // 會形成環
};

enum class EGraphIssueSeverity : uint8 { Warning, Error };

enum class EGraphIssueCode : uint8
{
    NoEnergyTotem,           // 沒有能量圖騰
    TooManyEnergyTotems,     // 能量圖騰超過上限
    NoEntry,                 // 沒有入口，或入口不是能量圖騰
    EnergyNoManaType,        // 能量圖騰尚未指定 MP 類型
    EnergyTooManyManaTypes,  // 單一能量圖騰超過 3 種 MP
    TooManyManaTypes,        // 整個技能整構的 MP 種類總數超過上限
    DefineNoName,
    DuplicateDefineName,
    InvalidPort,             // 連線的埠不屬於該節點
    DanglingLink,            // 連線的目標節點不存在
    LinkToRoot,              // 連到能量／定義圖騰
    MultipleParents,         // 一個節點被多條線連入
    Cycle,                   // 有環
    BadParameter,            // 參數不合法（重複次數 < 1、分流支數不在範圍）
    Unreachable,             // 結構圖騰沒有接到任何能量／定義圖騰（警告）
    Unsupported,             // 降階轉換器尚未支援的組合（錯誤；見 SpellGraphLowering.h）
    PassiveOnly,             // 被動專屬的結構（邊緣觸發的「如果」）用在非被動形態（2026-12-24）
};

struct FGraphIssue
{
    EGraphIssueCode     Code     = EGraphIssueCode::NoEnergyTotem;
    EGraphIssueSeverity Severity = EGraphIssueSeverity::Error;
    int32               NodeId   = INDEX_NONE;   // 相關節點；與整張圖有關時為 INDEX_NONE
    FString             Message;                 // 給玩家看的繁體中文訊息
};

struct ABILITYSYSTEM_API FSpellGraph
{
    static constexpr int32 DefaultMaxEnergyTotems = 3;   // 能量圖騰預設上限（可由遊戲覆寫 MaxEnergyTotems）
    static constexpr int32 MaxManaPerEnergy       = 3;   // 單一能量圖騰最多選幾種 MP
    static constexpr int32 DefaultManaTypeLimit   = 3;   // 整個技能整構的 MP 種類總上限（特殊方式 5，由遊戲傳入）
    static constexpr int32 MinBranchArms          = 2;
    static constexpr int32 MaxBranchArms          = 8;

    ESpellForm       Form = ESpellForm::Instant;
    TArray<FGraphNode> Nodes;
    int32            EntryNodeId     = INDEX_NONE;
    int32            NextNodeId      = 1;
    int32            MaxEnergyTotems = DefaultMaxEnergyTotems;

    // ── 建立節點 ─────────────────────────────────────────
    // 回傳新節點 Id。能量圖騰超過 MaxEnergyTotems 時回傳 INDEX_NONE（不建立）。
    // 第一個放入的能量圖騰自動成為入口。
    int32 AddEnergy();
    int32 AddDefine(FName Name);
    int32 AddStructure(EStructureKind Kind);

    // ── 查詢 ────────────────────────────────────────────
    // 能量／定義圖騰的使用條件節點 Id（門檻埠上的那個）；沒有則 INDEX_NONE
    int32 FindGate(int32 OwnerId) const
    {
        const FGraphNode* N = Find(OwnerId);
        const int32* G = N ? N->Ports.Find(SpellGraphPorts::Gate()) : nullptr;
        return G ? *G : (int32)INDEX_NONE;
    }
    // 能量／定義圖騰的改造圖騰節點 Id（改造埠上的那個）；沒有則 INDEX_NONE
    int32 FindModify(int32 OwnerId) const
    {
        const FGraphNode* N = Find(OwnerId);
        const int32* M = N ? N->Ports.Find(SpellGraphPorts::Modify()) : nullptr;
        return M ? *M : (int32)INDEX_NONE;
    }
    FGraphNode*       Find(int32 Id);
    const FGraphNode* Find(int32 Id) const;
    int32 CountKind(EGraphNodeKind Kind) const;
    // 某節點的上游（沒有則 INDEX_NONE）；OutPort 回傳是上游的哪個埠
    int32 FindParent(int32 ChildId, FName* OutPort = nullptr) const;
    // 該節點與其所有下游（含自己），依深度優先順序
    TArray<int32> CollectChain(int32 Id) const;
    // 該類型節點有哪些輸出埠（Branch 依 BranchArms）
    static TArray<FName> PortsOf(const FGraphNode& Node);
    static bool IsValidPort(const FGraphNode& Node, FName Port);

    // ── 編輯 ────────────────────────────────────────────
    EGraphConnectResult Connect(int32 ParentId, FName Port, int32 ChildId);
    // 把子節點從它的上游拆下來（子節點的下游跟著它走）。沒有上游回傳 false。
    bool Disconnect(int32 ChildId);
    // 刪除節點與其下游整串；回傳被刪除的所有 Id（含自己）。若刪掉入口，入口自動改為剩下的第一個能量圖騰。
    TArray<int32> RemoveWithChain(int32 Id);
    // 設定入口；只有能量圖騰可以
    bool SetEntry(int32 Id);
    // 能量圖騰的 MP 類型：重複、超過單一圖騰上限或空名稱回傳 false
    bool AddManaType(int32 EnergyId, FName ManaType);
    bool RemoveManaType(int32 EnergyId, FName ManaType);
    // 分流支數：超出 [MinBranchArms, MaxBranchArms]，或縮減會讓已連線的支被截掉時回傳 false
    bool SetBranchArms(int32 BranchId, int32 Arms);

    // ── 驗證 ────────────────────────────────────────────
    // 回傳所有問題（不 early-return）；ManaTypeLimit = 整個技能整構允許的 MP 種類總數
    TArray<FGraphIssue> Validate(int32 ManaTypeLimit = DefaultManaTypeLimit) const;
    static bool HasErrors(const TArray<FGraphIssue>& Issues);
};

// 形態 ↔ 既有的發動類型（存檔欄位 EAbilityActivationType 的列舉值不更名，只在顯示上改稱「被動」）
ABILITYSYSTEM_API uint8 SpellFormToActivationTypeValue(ESpellForm Form);
