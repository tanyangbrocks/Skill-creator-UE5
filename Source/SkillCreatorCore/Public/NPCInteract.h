#pragma once
#include "CoreMinimal.h"

// NPC 互動選單與社交選項的純邏輯（2026-12-27；docs/設定-貨幣與交易.md §十二）
// 世界觀相關・之後會調整：選項清單、話術、數值都是資料／參數；演算法不知道具體 NPC 是誰。數值【我補的，待確認】。

struct FNPCMenuOptionDef { FName Id; FText Label; bool bImplemented = true; };

namespace NPCMenu
{
    // 順序＝顯示順序（你定）：對話、交易、任務、送禮、探查、切磋、威脅、邀請同行、打聽消息、離開
    SKILLCREATORCORE_API const TArray<FNPCMenuOptionDef>& AllOptions();
    SKILLCREATORCORE_API const FNPCMenuOptionDef* Find(FName Id);

    struct FContext
    {
        bool  bHostileOrFleeing = false;   // 敵對或逃跑中
        bool  bUnconscious      = false;
        float Affection         = 0.f;     // NPC 對玩家的好感
        bool  bOccupiedMerchant = false;   // 被占領中的城邦商人
        bool  bGivesQuests      = true;    // 這個 NPC 會發任務
        bool  bShopClosed       = false;   // 商人現在沒營業
        FString ShopHoursText;             // 營業時間文字（提示用）
    };
    struct FAvail { bool bEnabled = true; FText Reason; };
    // 該選項此刻可不可按：敵對／逃跑／昏迷時只剩「離開」（昏迷者另外還有「切磋」，點下去只回「……」）；
    // 好感 ≤ −50 交易灰色；未實作的選項灰色「（尚未開放）」
    SKILLCREATORCORE_API FAvail Availability(FName OptionId, const FContext& Ctx);
}

namespace Spar
{
    constexpr float EndHpFraction  = 0.2f;    // 任一方 HP 降到 20% 就結束
    constexpr float MinNpcHpFraction = 0.5f;  // NPC HP＜50% 婉拒
    constexpr float WinAffection = 3.f, LoseAffection = 1.f;
    constexpr float XpPerNpcLevel = 5.f;
    constexpr int32 AffectionRewardsPerDay = 3;
    constexpr float NonFighterDamageMult = 0.3f;   // 不會戰鬥者（商人、兒童）同意時的傷害倍率

    enum class EReply : uint8 { Accept, RefuseAffection, RefuseHurt, RefuseNeeds, RefuseUnwilling, Silent };
    struct FContext
    {
        bool   bUnconscious = false;
        float  Affection    = 0.f;
        float  HpFraction   = 1.f;
        bool   bHungryOrThirsty = false;
        float  Willingness  = 0.6f;
        uint32 Seed         = 0;     // NPC Id 的雜湊＋遊戲日（確定性）
    };
    SKILLCREATORCORE_API EReply Decide(const FContext& C);
    SKILLCREATORCORE_API FString Line(EReply R, uint32 Seed);
}

namespace Threaten
{
    enum class EOutcome : uint8 { Yield, Retreat, Scoff, Enraged };
    struct FResult { EOutcome Outcome = EOutcome::Scoff; int32 AffectionDelta = 0; float FleeSeconds = 0.f; float YieldCashFraction = 0.f; };
    // 威懾差＝玩家等級＋武器加成（手持武器 +2）＋氣質/10 − NPC 等級；門檻＝4×膽量
    SKILLCREATORCORE_API float  Margin(int32 PlayerLevel, bool bHoldingWeapon, float Temperament, int32 NpcLevel);
    SKILLCREATORCORE_API FResult Evaluate(float Margin, float Courage);
    SKILLCREATORCORE_API FString Line(EOutcome O, uint32 Seed);
}

namespace Inspect
{
    constexpr float MpCost = 10.f;
    constexpr float CooldownSec = 3.f;
    constexpr int32 Layer3Margin = 20, Layer4Margin = 40;
    // 解鎖到第幾層（1～4）；bNoticed＝玩家洞察度低於對方隱密度，被察覺（好感 −5）
    struct FResult { int32 Layers = 1; bool bNoticed = false; };
    SKILLCREATORCORE_API FResult Resolve(float Insight, float Stealth);
}

namespace Gift
{
    constexpr int32 RewardsPerDay = 3;           // 每個 NPC 每遊戲日前 3 次送禮增加好感
    struct FResult { int32 AffectionDelta = 0; FString Line; };
    // 好感 ＝ clamp(round(1 ＋ log2(1＋價值 VP)/1.5), 1, 10)；超過每日次數仍收下，但好感不再增加
    SKILLCREATORCORE_API FResult Evaluate(int64 ItemValueVP, int32 GivenToday, uint32 Seed);
}

namespace Steal
{
    constexpr float YieldWalletFraction = 0.05f;  // 偷錢袋 5%（上限 200 VP）
    constexpr int64 WalletCapVP = 200;
    constexpr int32 CaughtAffection = -20;
    // 成功率 ＝ clamp(0.5 ＋ (玩家隱密度 − NPC 警覺) × 0.01, 0.1, 0.9)；用種子決定（確定性，不能讀檔重試刷）
    SKILLCREATORCORE_API float  Chance(float PlayerStealth, float NpcAlertness);
    SKILLCREATORCORE_API bool   Succeeds(float PlayerStealth, float NpcAlertness, uint32 Seed);
    SKILLCREATORCORE_API FString Line(bool bSuccess, uint32 Seed);
}

namespace Recruit
{
    constexpr float MinAffection = 30.f;          // 好感 ≥ 30 才肯同行
    constexpr int32 MaxCompanions = 2;            // 同行者上限【我補的】
    constexpr float DisbandDistanceUnits = 80.f;  // 跟丟（超過這個距離，格）就解散
    SKILLCREATORCORE_API int64 FeeVP(int32 NpcLevel);   // 邀請費 ＝ 50 ＋ 10 × NPC 等級（一次性，付給對方）
    enum class EReply : uint8 { Accept, RefuseAffection, RefuseMerchant, RefuseHurt, RefuseFull, Silent };
    SKILLCREATORCORE_API EReply Check(float Affection, bool bMerchant, float HpFraction, int32 CurrentCompanions, bool bUnconscious);
    SKILLCREATORCORE_API FString Line(EReply R, uint32 Seed);
}

namespace Info
{
    struct FRumor { FName Id; FString Text; float MinAffection = 0.f; };
    // 傳聞池（資料；世界觀相關・之後會調整，現在是通用占位句）；用 NPC＋遊戲日當種子挑，每日每個 NPC 只說一則
    SKILLCREATORCORE_API const TArray<FRumor>& Rumors();
    SKILLCREATORCORE_API const FRumor* Pick(float Affection, uint32 Seed);
    constexpr float NearbyInfoMinAffection = 10.f;   // 好感 ≥ 10 才會告訴你附近的人（最近的商人在哪）
    // 方位名稱（8 方位；dx＝東為正、dz＝南為正，與格座標 X、Z 一致）
    SKILLCREATORCORE_API FString DirectionName(float Dx, float Dz);
}
