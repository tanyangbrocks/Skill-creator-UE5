#pragma once
#include "CoreMinimal.h"
#include "SpellArray.h"

// 技能因子 + 刻印完整資料庫（對應 Godot UI/TotemLibrary.cs）。
// 積木編輯器 UMG 重做的 Phase 0 前置——Palette 沒有這份資料表就沒有東西可以列。
// 純靜態資料，不依賴任何 UI/UObject，AbilitySystem plugin 內（不是 SkillCreatorUI，
// 因為 FSpellSlotSync 已經需要查這份表，UI plugin 不能反過來被低層 plugin 依賴）。
// 持續傷害刻印的觸發間隔選項（2026-12-27）：Option 是選單值（也是 white_chain_<Option> 的後綴），Label 是顯示用秒數，Seconds 是實際間隔
struct FDotInterval
{
    FName   Option;
    FString Label;
    float   Seconds = 1.f;
};

// 選單選項附帶一個數值（連續傷害強度的比例、紅色持續傷害的持續秒數）
struct FOptionValue
{
    FName   Option;
    FString Label;
    float   Value = 0.f;
};

class ABILITYSYSTEM_API FTotemLibrary
{
public:
    // 〔連續傷害強度〕white_chain_power：每秒傷害＝本次傷害 × 比例（選項值）；沒放時用 DefaultChainPower
    static const TArray<FOptionValue>& ChainPowers();
    static constexpr float DefaultChainPower = 0.2f;
    // 〔持續傷害〕red_dot（紅色，固定傷害型）：選單＝持續秒數，點數＝每跳固定傷害（每秒一跳）
    static const TArray<FOptionValue>& RedDotDurations();
    // 紅色持續傷害的觸發頻率（每幾秒一跳；選單，沒放＝1 秒）
    static const TArray<FOptionValue>& RedDotRates();
    // 多段發動 blue_multi 的「等下一次按鍵的時間限制」選單（秒；w0＝不限時）【數字是我定的，使用者說數字我定】
    static const TArray<FOptionValue>& StageWindows();
    // 詠唱 yellow_chant：選單 type（輸入詠唱）／voice（發聲詠唱）
    static const TArray<FName>& ChantModeOptions();
    // 技能（奪取／複製）red_skill：選單 steal／copy
    static const TArray<FName>& SkillTransferOptions();
    // 負面代價 yellow_negative_cost：選單＝可以給自己附加的異常狀態（Option＝異常狀態 Id，Label＝名稱）；點數＝持續秒數
    static const TArray<FOptionValue>& NegativeCostStatuses();
    // 回復（單次回復 green_heal／持續回復 green_hot）的九項選單：最大／已失去（百分比）×固定（數字）× 生命值／MP／體力。
    // Option＝<max|lost|fixed>_<hp|mp|sp>；Value＝1 表示輸入的是百分比（最大、已失去），0 表示固定數字。點數＝玩家填的數字。
    static const TArray<FOptionValue>& HealKinds();
    // 附加狀態持續時間（attach_status_time）的選單：可以在附加時設定持續秒數的狀態（Option＝附加狀態選單的值，Label＝名稱）；點數＝秒數
    static const TArray<FOptionValue>& StatusTimeKinds();
    static float OptionValueOf(const TArray<FOptionValue>& Table, FName Option, float Default = 0.f);
    // ── 白色傷害刻印的選單（2026-12-27；〔持續傷害〕〔無視防禦〕〔無視抗性〕）──
    // 各選項在 AllEngravings() 是獨立刻印：white_chain_<選項>、white_ignore_def_<選項>、white_ignore_res_<選項>。
    // 這幾個函式不可呼叫 AllEngravings()（刻印表建構時會用到）。
    static const TArray<FDotInterval>& DotIntervals();
    static const TArray<FName>&        IgnoreDefOptions();   // physical, energy
    static const TArray<FName>&        IgnoreResOptions();   // 11 種元素＋14 種法則（小寫 Id，與 NodeContent 的元素／法則選單同一組）
    static FString                     IgnoreOptionLabel(FName Option);   // 物理、能量、金…混沌
    // 取出 white_chain_ 後綴對應的間隔（找不到回傳 1 秒）
    static float                       DotIntervalSeconds(FName Option);

    // 29 個技能因子（Godot UI/TotemLibrary.cs:15-65；標頭註解寫「27種」是 Godot 自己的過時註解，
    // 實際數量以 new TotemData 出現次數核實為 29）
    static const TArray<FTotemData>& AllTotems();

    // 117 個刻印（Godot UI/TotemLibrary.cs:71-213；標頭註解寫「90種」同樣是過時註解，
    // 實際數量以 new EngraveData 出現次數核實為 117）
    static const TArray<FEngraveData>& AllEngravings();

    // 哪些 Action 刻印雙擊後要進入容器效果編輯（Godot TotemLibrary.cs:219-229）
    static const TSet<FName>& ContainerActionIds();

    // 技能因子 Id → 預設自動插入的 Action 刻印 Id（Godot TotemLibrary.cs:235-266）
    static const TMap<FName, FName>& DefaultActionEngraveId();

    static const FTotemData*   FindTotem(FName Id);
    static const FEngraveData* FindEngraving(FName Id);

    // ── 遊戲端追加內容 ───────────────────────────────────────────
    // 內建的 29 個圖騰、117 個刻印是技能核心的預設詞彙（對照 Godot）；遊戲端可在模組啟動時追加自己的。
    // Id 為空或已存在 → 略過並回傳 false，不覆蓋內建內容。
    // ⚠️ 只能在啟動階段呼叫：FindTotem / FindEngraving 回傳陣列內的指標，追加可能使既有指標失效。
    // ⚠️ 追加後 AllTotems() / AllEngravings() 的數量會增加；AbilitySystemTests 內的 29／117 筆檢查是針對內建內容。
    static bool RegisterTotem(FTotemData Data);
    static bool RegisterEngraving(FEngraveData Data);
    // 追加「雙擊後進入容器效果編輯」的 Action 刻印 Id
    static bool RegisterContainerActionId(FName ActionEngraveId);
    // 追加「技能因子 Id → 預設自動插入的 Action 刻印 Id」
    static bool RegisterDefaultActionEngraveId(FName TotemId, FName ActionEngraveId);

private:
    static TArray<FTotemData>&   MutableTotems();
    static TArray<FEngraveData>& MutableEngravings();
    static TSet<FName>&          MutableContainerActionIds();
    static TMap<FName, FName>&   MutableDefaultActionEngraveId();
};
