#pragma once
#include "CoreMinimal.h"
#include "Engraving.h"
#include "SpellGraph.h"
#include "SpellGraphLowering.h"
#include "SkillModify.h"

// ══════════════════════════════════════════════════════════════════
//  圖騰節點的刻印內容（docs/plan-skill-node-graph.md P2b）
//
//  取代過渡的 FGraphPayload：圖騰節點上放的是刻印，不是舊積木。
//   - 條件（如果／重複的條件／使用條件）：條件刻印樹
//   - 重複次數、附近查詢半徑：數值刻印樹（本批只接受「字面數字或變數」，需要先求值的樹不支援）
//   - 執行：一串動作；每個動作是「動作刻印」加若干「修飾刻印」
//
//  動作有兩種來源：
//   1. 新動作與流程刻印（FEngraveRegistry 內 Role＝Action 或 Flow；設定變數、設定實體屬性、廣播、設錨點、回溯、等待、終止歸 Flow）：設定變數、設定實體屬性、移動到實體、施加狀態、廣播、
//      設錨點、回溯、等待、終止技能。對應引擎既有指令，降階成積木後照舊編譯。
//   2. 舊動作刻印（act_*，29 個，由 FTotemLibrary 提供）：降階成「圖騰積木＋刻印積木」，與舊編輯器相同的設計時標記，
//      遊戲端照舊用編號處理。圖騰的基礎能力點跟著動作刻印走（計畫第八節）。
//
//  修飾刻印沿用舊資料庫（FTotemLibrary）的編號與縮放，降階成刻印積木（設計時標記）。
//  合併後的〔附加異常狀態〕〔附加元素〕〔附加法則〕以選單選擇，降階時換回舊編號，所以執行端與能力點不變。
//  已決定移除的舊刻印（條件觸發、性質改造、使用條件、選擇型效果）不可使用。
//
//  純資料與規則，沒有 UObject。
// ══════════════════════════════════════════════════════════════════

// 一個修飾刻印：Id 為舊刻印編號，或合併刻印 attach_status／attach_element／attach_law（Option 為選單值）
struct FModifierEntry
{
    FName Id;
    FName Option;
    float Points = 0.f;
    FString Text;   // 詠唱刻印（yellow_chant）的咒語文字；其他刻印為空（2026-12-27）
};

struct FActionEntry
{
    FEngraveExpr Expr;            // 新動作刻印（Root 有效時使用）
    FName        LegacyActionId;  // 舊動作刻印編號（act_*）；MergedId 為空且本欄非空時使用
    // 合併後的動作刻印（召喚／範圍衝擊／投射物）：MergedId＝act_summon／act_area／act_projectile，Option＝選單值。
    // 選單換了，圖騰基礎能力點、等級門檻、MP 消耗都跟著換（依選單項查舊動作刻印與圖騰庫）。MergedId 非空時優先。
    FName        MergedId;
    FName        Option;
    FName        ManaTypeKey;     // 舊動作刻印：此圖騰插槽注入的 MP 類型（遷移自舊存檔時帶入；None＝未指定）
    TArray<FModifierEntry> Mods;
};

struct FNodeContent
{
    FEngraveExpr Cond;            // Root 無效＝沒放條件
    FEngraveExpr Count;           // 重複（次數）：Root 無效＝用節點上的 RepeatCount
    FEngraveExpr Radius;          // 對附近每個：Root 無效＝預設半徑
    FName        QueryVar;        // 對附近每個：結果變數名
    float        MpCost = 0.f;    // 被動形態的執行圖騰：每次執行扣的 MP（呼叫端已含 ×1.5）
    TArray<FActionEntry> Actions; // 執行
    TArray<FModifierEntry> ModifyMods; // 「改造」圖騰：改造刻印（多段發動、可儲存式、不可打斷、快速取消）
    TArray<FModifierEntry> GlobalMods; // 只對入口能量圖騰有意義：舊的「全域刻印」（降階時放在積木樹最前面，套用整個技能）
};

using FSpellGraphContents = TMap<int32, FNodeContent>;

struct FContentLowerResult
{
    FSpellGraphPayloads Payloads;
    TArray<FGraphIssue> Issues;   // 內容有問題（BadParameter，錯誤）；有問題的部分不輸出
    bool Ok() const { return !FSpellGraph::HasErrors(Issues); }
};

class ABILITYSYSTEM_API FNodeContentLowering
{
public:
    static constexpr float DefaultQueryRadius = 10.f;

    // 全圖的刻印內容 → 過渡的 FGraphPayload（再交給 FSpellGraphLowering）
    static FContentLowerResult ToPayloads(const FSpellGraph& Graph, const FSpellGraphContents& Contents);

    // 便利函式：內容 → 載荷 → 積木樹。Issues 合併兩階段的問題。
    static FLowerResult LowerEntry(const FSpellGraph& Graph, const FSpellGraphContents& Contents);
    static FLowerResult LowerDefine(const FSpellGraph& Graph, const FSpellGraphContents& Contents, int32 DefineId);

    // 修飾刻印 → 舊刻印編號（合併刻印換回舊編號）。找不到或不允許時回傳 false 並說明原因。
    static bool ResolveModifier(const FModifierEntry& M, FName& OutLegacyId, FString& OutError);
    // 合併刻印的選單
    static const TArray<FName>& StatusOptions();    // Stun, Burn, Bleed, Petrify, Fear, Paralysis, Frozen, InstantDeath, SuperArmor, Invincible（〔附加狀態〕）
    static const TArray<FName>& ElementOptions();   // metal, wood, water, fire, earth, ice, wind, light, dark, thunder, poison
    // 白色傷害刻印的選單（2026-12-27）：〔持續傷害〕white_chain（觸發間隔 i025／i05／i1／i2）、〔無視防禦〕white_ignore_def（physical／energy）、
    // 〔無視抗性〕white_ignore_res（11 種元素＋14 種法則）。降階時換回 white_chain_<選項>、white_ignore_def_<選項>、white_ignore_res_<選項>。
    static const TArray<FName>& DotIntervalOptions();     // 連續傷害 white_chain 的觸發間隔：i01／i025／i05／i1／i2／i3／i5
    static const TArray<FName>& ChainPowerOptions();      // 連續傷害強度 white_chain_power：p10…p100
    static const TArray<FName>& StageWindowOptions();     // 多段發動 blue_multi：w0（不限時）、w1…w10（等下一次按鍵的秒數）
    static const TArray<FName>& SkillTransferOptions();   // 技能（奪取／複製）red_skill：steal／copy；點數＝成功機率 %
    static const TArray<FName>& RedDotRateOptions();      // 紅色持續傷害頻率 red_dot_rate：r025…r5（每幾秒一跳）
    static const TArray<FName>& NegativeCostOptions();    // 負面代價 yellow_negative_cost：所有負面異常狀態 Id
    static const TArray<FName>& DeclareWindowOptions();   // 宣告窗口 blue_declare_window：short（縮短）／long（拉長）；點數＝調整量
    static const TArray<FName>& ToggleOptions();          // 開關切換 blue_toggle：on（預設開啟）／off（預設關閉）
    static const TArray<FName>& StatusTimeOptions();      // 附加狀態持續時間 attach_status_time：可設定秒數的狀態（Stun…Slow，不含即死）
    static const TArray<FName>& HealKindOptions();        // 單次回復 green_heal／持續回復 green_hot：max_hp…fixed_sp 九項
    static const TArray<FName>& RedDotDurationOptions();  // 紅色持續傷害 red_dot：d3／d5／d10／d15（秒）
    static const TArray<FName>& WhiteMenuOptions(FName MergedId);   // 依合併刻印編號取選單（不是這幾個回傳空）
    static const TArray<FName>& IgnoreDefOptions();
    static const TArray<FName>& IgnoreResOptions();
    static const TArray<FName>& LawOptions();       // time, space, genesis, causality, cycle, life_death, soul, yin_yang, extreme, infinite, create, dimension, world, chaos

    // 合併後的動作刻印選單（各自對應舊的 act_<家族>_<選單值>）
    static const TArray<FName>& SummonOptions();       // minion, turret, guardian, weapon, building, vehicle
    static const TArray<FName>& AreaOptions();         // fan, around, distant, beam
    static const TArray<FName>& ProjectileOptions();   // energy, physical
    static const TArray<FName>& TechniqueOptions();    // sword（劍技）, punch（打擊，原「拳擊」；空手可用）。※ 還沒檢查玩家是否持有對應武器
    // 動作 → 舊動作刻印編號（合併形式依選單換成對應編號）。兩種都沒填或選單值不在清單內時回傳 false 並說明原因。
    static bool ResolveAction(const FActionEntry& A, FName& OutLegacyId, FString& OutError);

    // 動作的 MP 消耗（依選單項）。**目前沒有任何選單項有定案數值，預設都是 0**；數值由遊戲端在啟動時登錄
    // （RegisterActionMp，以舊動作刻印編號為鍵），或之後直接寫進資料表。TotalMp 加總所有動作。
    // ⚠ 這只是計算函式；技能實際施放時的 MP 仍用 FSpellArray::BaseMpCost，接進施放與右側統計列在 P4。
    static void  RegisterActionMp(FName LegacyActionId, float Mp);
    static float ActionMp(const FActionEntry& A);
    static float TotalMp(const FSpellGraphContents& Contents);

    // 「改造」圖騰（2026-12-27）：讀入口能量圖騰「改造」埠上的改造圖騰內容，整理成技能設定（多段、次數上限、不可打斷、快速取消）。
    // 沒有改造圖騰回傳預設值。問題（改造圖騰放了非改造刻印、段超過段數等）由 ToPayloads 回報。
    static FSkillModifyConfig ReadModifyConfig(const FSpellGraph& Graph, const FSpellGraphContents& Contents);

    // 能力點：舊動作刻印＝圖騰基礎點＋動作刻印本身；修飾刻印＝舊刻印的 TotalAbilityPointCost（含限制型為負）。
    // 新動作刻印本批為 0（成本待你決定）。遷移（P2c）用它核對前後總點數一致。
    static int32 ActionPoints(const FActionEntry& A);
    static int32 TotalPoints(const FSpellGraphContents& Contents);
    // 只算「會被執行」的節點（從能量／定義圖騰接得到的）。沒接上的節點不計點（使用者決定 2026-12-24；與編輯器一致）。
    // 上面不帶圖的版本把所有內容加總，保留給遷移與既有測試使用。
    static int32 TotalPointsActive(const FSpellGraph& Graph, const FSpellGraphContents& Contents);
};
