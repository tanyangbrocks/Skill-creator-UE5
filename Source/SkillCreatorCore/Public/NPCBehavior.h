#pragma once
#include "CoreMinimal.h"
#include "ItemId.h"

// NPC 子類的行為資料（2026-12-26；docs/plan-npc-framework.md）
// 通用架構的第一步：NPC 的身體、AI、生成都讀這張表，新增一種 NPC 子類只要加一列資料，不必改 AI 程式。
// 以子類 Id（FName，對應 FNPCKindRegistry）為 key。查不到的子類用預設值（＝游蕩詩人那種中立遊蕩者）。
//
// ⚠ 欄位的數值是【我補的，待確認】；除了游蕩詩人之外的列只是示範資料表能表達什麼（那些子類使用者說「暫不實作」，
//   不會被生成）。名字、數值之後會依世界觀調整：全部放資料，不寫死在 AI 或 NPC 程式裡。

// 被玩家打到時的反應
enum class ENPCHurtReaction : uint8
{
    Fight,   // 轉敵對、反擊（游蕩詩人：規格「如果被玩家攻擊，會嘗試反擊」）
    Flee,    // 逃跑（逃難者、商人、村民）
    None     // 不反應（昏迷者）
};

// 隨機抽取規則：從 PoolId 指的池子抽 Count 個（依權重、不重複），整次抽取有 Chance 的機率發生。
// 物品池在 Core（FNPCItemPoolRegistry）；技能組合池在 Runtime（FNPCSpellTemplates，因為要用 FSpellArray）。
struct FNPCLoadoutPick
{
    FName PoolId;
    int32 Count  = 1;
    float Chance = 1.f;   // 0～1
};

struct FNPCItemPoolEntry
{
    EItemId Item   = EItemId::None;
    int32   Count  = 1;
    float   Weight = 1.f;
};

struct SKILLCREATORCORE_API FNPCItemPoolRegistry
{
    // 查不到回空陣列
    static const TArray<FNPCItemPoolEntry>& Get(FName PoolId);
    static const TMap<FName, TArray<FNPCItemPoolEntry>>& All();
};

// 分池法力：某種 MP 類型自己的上限與每秒回復（施法器解耦 後續；ManaKey 是 MP 類型 Id，如 mo_fa、wu_dao）
struct FNPCManaPoolDef
{
    FName ManaKey;
    float Max          = 40.f;   // 【我補的，待確認】
    float RegenPerSec  = 2.f;    // 【我補的，待確認】
};

struct SKILLCREATORCORE_API FNPCBehaviorDef
{
    FName            SubtypeId;
    float            MaxHp              = 50.f;
    // 遊蕩
    float            WanderRadiusUnits  = 16.f;    // 以出生點為中心的遊蕩半徑（格）
    float            SecPerUnit         = 0.35f;   // 走 1 格需要的秒數（速度＝1 ÷ 此值 格/秒）
    // 被打
    ENPCHurtReaction OnHurt             = ENPCHurtReaction::Fight;
    float            HostileCooldownSec = 15.f;    // 反擊／逃跑多久後恢復平靜（秒）
    // 主動攻擊（罪犯）：中立狀態下玩家進入這個範圍就轉敵對
    bool             bAggressive        = false;
    float            AggroRangeUnits    = 8.f;     // 格
    // 互動（右鍵）
    bool             bInteractable      = true;
    FName            InteractKind       = TEXT("Talk");   // Talk（對話）／Trade（交易）／Quest（任務）…；目前只有 Talk 有介面
    float            TalkRangeUnits     = 8.f;     // 對話中玩家離開超過這個距離（格）就自動結束；必須大於玩家的互動距離（6 格），否則在 3～6 格外開啟的對話會立刻被結束（2026-12-28）
    // 初始狀態與物品
    bool             bStartsUnconscious = false;   // 昏迷者：出生就昏迷（不遊蕩、不反應，仍可互動）
    int32            GoodsSlots         = 0;       // 持有物品格數（商人才有）；0＝沒有物品欄
    // 戰鬥（2026-12-26：敵對時走完整傷害管線，這兩個值只是攻擊力與出手間隔）
    float            AttackPower        = 5.f;     // 物理攻擊力（Stats.Power 大於 0 時以 Stats 為準）【我補的，待確認】
    float            AttackIntervalSec  = 0.8f;    // 兩次出手的間隔（秒）【我補的，待確認】
    // 生存需求（2026-12-26）：低於這個值就主動找東西吃／找水喝（飽足、口渴都是 0～100）
    float            EatBelow           = 50.f;    // 【我補的，待確認】
    float            DrinkBelow         = 50.f;    // 【我補的，待確認】
    // 出生攜帶物品（進物品欄；可裝備的自動穿上）
    TArray<TPair<EItemId, int32>> StartItems;
    // 固有身份帶的東西「一定程度隨機」（2026-12-26）：物品（武器、防具、雜物）與技能組合各自從池子抽。
    // 抽取以 NPC 的 Id 為種子，同一個 NPC 每次出現抽到同一組。武器放在前面抽，才會排在熱鍵欄前面
    TArray<FNPCLoadoutPick> ItemPicks;
    TArray<FNPCLoadoutPick> SpellPicks;
    // 法力與施法（NPC 只有一池法力，不分 MP 類型）
    float            MaxMp              = 40.f;    // 【我補的，待確認】
    float            MpRegenPerSec      = 2.f;     // 【我補的，待確認】
    // 分池法力：空＝單池（用上面的 MaxMp／MpRegenPerSec，MP 類型只決定傷害防禦類型）；有內容＝每種 MP 類型各自一池，
    // 技能依各類型的消耗分別從對應池扣，缺任何一池就放不出來。此時 MaxMp 不再使用，Mp／MaxMp 只是各池加總（給 AI 與查詢用）。
    TArray<FNPCManaPoolDef> ManaPools;
    // 連鎖反制（2026-12-28；docs/plan-chain-system.md §六）：看到敵對的玩家宣告了宣告型技能，反應多久、有多大機率連鎖。【數值我補的，待確認】
    float            ChainReactionSec   = 0.35f;   // 看到對方的層之後多久才出手（秒，實際隨機 ×0.8～1.4；窗口比這短就來不及）
    float            ChainChance        = 0.5f;    // 每次有機會時連鎖的機率（0＝不連鎖）
    float            SpellRangeUnits    = 10.f;    // 敵對時在這個距離（格）內就會施放技能（投射物）
    // 互動選單與社交（2026-12-27；docs/設定-貨幣與交易.md §十二）【數值我補的，待確認】
    TArray<FName>    MenuOptions        = { TEXT("Talk"), TEXT("Trade"), TEXT("Quest"), TEXT("Gift"), TEXT("Inspect"), TEXT("Spar"), TEXT("Threaten"), TEXT("Steal"), TEXT("Recruit"), TEXT("Info"), TEXT("Leave") };
    float            Courage            = 0.5f;    // 膽量 0～1：威脅的門檻＝4×膽量
    float            SparWillingness    = 0.6f;    // 願意切磋的機率（0～1，依 NPC Id＋遊戲日決定，確定性）
    float            Stealth            = 0.f;     // 隱密度：探查的對抗值（玩家洞察度 vs 這個）
    float            Alertness          = 0.f;     // 警覺：偷竊的對抗值（玩家隱密度 vs 這個）
    bool             bGivesQuests       = false;   // 會發任務（選單的「任務」選項）
    FName            MerchantId;                   // 非空＝商人（FMerchantRegistry 的 Id）；空＝走個人交易
    FName            PersonalityId      = TEXT("plain");   // 話術性格（砍價用）
    int32            FallbackSpellLevel = 10;      // 施法用等級（能力點上限用）：身份→等級表查不到時的預設。【我補的，待確認】
};

// 身份 → 施法等級表（資料驅動；施法器解耦 步驟 4）。Key＝身份的階級／職業（Identity.Role 轉 FName）；現在是空表，之後由使用者給。
struct FNPCSpellLevelTable
{
    static TMap<FName, int32>& Map() { static TMap<FName, int32> M; return M; }
    static int32 Find(FName Key, int32 Default) { if (const int32* L = Map().Find(Key)) return *L; return Default; }
};

struct SKILLCREATORCORE_API FNPCBehaviorRegistry
{
    static const TArray<FNPCBehaviorDef>& All();
    // 查不到回傳預設值（SubtypeId 是傳入的）
    static const FNPCBehaviorDef& Get(FName SubtypeId);
};
