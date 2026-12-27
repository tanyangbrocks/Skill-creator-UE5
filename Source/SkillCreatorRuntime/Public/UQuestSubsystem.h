#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Quest.h"
#include "UQuestSubsystem.generated.h"

class ASkillCreatorCharacter;
class ANPCCharacter;

// 任務系統（2026-12-27；docs/設定-任務.md）：接取、進度、追蹤（最多 3 個）、交付、放棄、時限、存讀檔。
// 沒有同時進行上限（你定）；Collect 以背包當下數量為準，Hunt 由擊殺事件累加。
UCLASS()
class SKILLCREATORRUNTIME_API UQuestSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    static UQuestSubsystem* Get(const UObject* WorldContext);

    TArray<FQuestInstance> Quests;           // 所有（進行中、已完成、失敗、已放棄）
    FQuestInstance PendingOffer;             // 玩家剛看過、還沒接的邀約
    bool bHasOffer = false;

    FQuestInstance*       Find(FName Id);
    FQuestInstance*       FindActiveFrom(FName GiverId);
    int32 ActiveCount() const;
    int32 TrackedCount() const;

    // 接取（已存在同 Id 且是「已放棄」→ 覆蓋重接）；回傳是否成功
    bool Accept(const FQuestInstance& Q, int64 NowTick);
    void Abandon(FName Id);
    bool SetTracked(FName Id, bool bTrack);   // 超過 3 個回 false

    void NotifyKill(FName HuntTarget);        // 擊殺事件（melee／ranged／patrol／heavy）
    void NotifyGather(FName MaterialName);    // 挖掉一格地形材質（EMaterialType 名稱，如 Ore_Iron）
    void NotifyCraft(EItemId Item, int32 Count);   // 合成完成
    void UpdateReach(const FIntVector& PlayerTile); // 到達判定（每 0.5 秒由追蹤條呼叫）
    void ExpireOverdue(int64 NowTick);        // 超過時限＝失敗

    // 交付：Collect 從背包扣；發獎（錢袋、經驗、發布者好感）。回傳是否成功與訊息
    bool CanComplete(FName Id, const ASkillCreatorCharacter* P) const;
    bool Complete(FName Id, ASkillCreatorCharacter* P, ANPCCharacter* Giver, FString& OutMsg);

    static int32 CountInBag(const ASkillCreatorCharacter* P, EItemId Item);
    int64 NowTick() const;

    void FillSave(TArray<FString>& Out) const;
    void ApplySave(const TArray<FString>& In);
};
