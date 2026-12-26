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
    float            TalkRangeUnits     = 3.f;     // 對話中玩家離開超過這個距離（格）就自動結束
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
};

struct SKILLCREATORCORE_API FNPCBehaviorRegistry
{
    static const TArray<FNPCBehaviorDef>& All();
    // 查不到回傳預設值（SubtypeId 是傳入的）
    static const FNPCBehaviorDef& Get(FName SubtypeId);
};
