#pragma once
#include "CoreMinimal.h"
#include "ItemId.h"

// 任務（2026-12-27；docs/設定-任務.md）。世界觀相關・之後會調整：任務標題、模板池、敵人類別 Id 都是資料；
// 演算法只認目標類型（FName）與數量。數值【我補的，待確認】（倍率、懸賞價你已確認照草案；經驗公式我決定）。
// 目標類型：Collect（交付物品）、Hunt（擊殺某類敵人）、Gather（挖某種地形材質 N 格）、Craft（合成某物品 N 個）、Reach（前往某地點）。
// 還沒做：Deliver（要先有任務物品與收件人）、Talk（要指定另一個 NPC）。

enum class EQuestState : uint8 { Active, Completed, Failed, Abandoned };

struct FQuestObjective
{
    FName   Type;                    // Collect／Hunt／Gather／Craft／Reach
    EItemId Item   = EItemId::None;  // Collect 用
    FName   Target;                  // Hunt 用：敵人戰鬥型態 Id（melee／ranged／patrol／heavy）
    int32   Count  = 1;
    FIntVector Pos = FIntVector::ZeroValue;   // Reach 用：目標格座標（tile）
};

struct FQuestInstance
{
    FName   Id;
    FName   GiverId;                 // 發布者 NPC Id
    FString Title;
    int32   Tier = 1;
    TArray<FQuestObjective> Objectives;
    TArray<int32> Progress;          // 與 Objectives 同長；Collect 的進度以背包當下數量為準，不存這裡
    int64   RewardVP        = 0;
    int32   RewardAffection = 0;
    int32   RewardXp        = 0;
    float   DeadlineDays    = 0.f;   // 0＝沒有時限；接取時換成 DeadlineTick
    int64   DeadlineTick    = 0;
    EQuestState State       = EQuestState::Active;
    bool    bTracked        = false;
};

namespace Quest
{
    constexpr int32 MaxTracked = 3;                 // 你定：不限同時進行數，追蹤最多 3 個
    SKILLCREATORCORE_API float CountMult(int32 Tier);     // 數量倍率 1／1.5／2／3／4
    SKILLCREATORCORE_API float RewardMult(int32 Tier);    // 獎勵倍率 1.0／1.2／1.4／1.7／2.0
    SKILLCREATORCORE_API int64 BountyVP(FName HuntTarget);// 懸賞價：近戰 15、遠程 25、巡邏 20、重裝 80
    SKILLCREATORCORE_API FString TargetName(FName HuntTarget);
    // 依發布者 Id＋遊戲日產生（確定性：同一天同一個 NPC 發同一個任務）
    SKILLCREATORCORE_API FQuestInstance Generate(FName GiverId, int64 Day, int32 Tier, FIntVector GiverTile = FIntVector::ZeroValue);
    constexpr float ReachRadiusUnits = 8.f;     // Reach：到達半徑（格）
    SKILLCREATORCORE_API int64 GatherValueVP(FName MaterialName);
    // 獎勵公式：Collect＝Σ(基準價×數量)×1.5×獎勵倍率；Hunt＝Σ(懸賞價×數量)×1.2×獎勵倍率
    SKILLCREATORCORE_API int64 ComputeRewardVP(const FQuestInstance& Q);
    // 經驗＝round(獎勵 VP × 0.3)；含 Hunt 的任務 ×0.5（殺敵本身已給經驗）
    SKILLCREATORCORE_API int32 ComputeRewardXp(const FQuestInstance& Q);
    // 目標是否達成：Collect 傳入「背包現有數量」查詢函式
    SKILLCREATORCORE_API bool ObjectiveDone(const FQuestInstance& Q, int32 Index, TFunctionRef<int32(EItemId)> CountInBag);
    SKILLCREATORCORE_API bool AllDone(const FQuestInstance& Q, TFunctionRef<int32(EItemId)> CountInBag);
    SKILLCREATORCORE_API FString Describe(const FQuestInstance& Q, TFunctionRef<int32(EItemId)> CountInBag);
    // 存讀檔（任務 Id 與目標都存 FName／字串，改名不壞檔）
    SKILLCREATORCORE_API FString Serialize(const FQuestInstance& Q);
    SKILLCREATORCORE_API bool Deserialize(const FString& S, FQuestInstance& Out);
}
