#pragma once
#include "CoreMinimal.h"
#include "WorldScale.h"

// 格子步進角色（敵人、NPC）的移動時間換算（2026-12-25）。
// 先前每次 AI 執行只走 1 tile，速度取決於幀率與 tile 大小（Grain 變大就變慢）。改成以「遊戲單位/秒」計速：
// 每次執行依經過的時間累積，換算出這次要走幾 tile；速度不隨 Grain 與幀率改變。
namespace GridMove
{
    // NPC 預設每走 1 遊戲單位的秒數（原本 ANPCAIController::MoveInterval＝0.35，那時 1 tile＝1 單位）
    constexpr float NpcSecPerUnit = 0.35f;

    // 單次執行最多走幾 tile（避免卡頓後一次衝太遠）：2 遊戲單位
    inline int32 MaxStepsPerRun() { return WorldScale::GrainCurrent * 2; }

    // 累積時間、回傳這次要走的 tile 數。Accum 是角色身上的小數累積。
    inline int32 ConsumeSteps(float& Accum, float DeltaTime, float SecPerUnit)
    {
        const float TilesPerSec = WorldScale::Units(1.f / FMath::Max(0.01f, SecPerUnit));
        Accum += FMath::Min(DeltaTime, 0.25f) * TilesPerSec;
        int32 N = static_cast<int32>(Accum);
        Accum -= static_cast<float>(N);
        return FMath::Min(N, MaxStepsPerRun());
    }

    // A* 節點預算：路徑長度以 tile 計，Grain 越大越長（節點數約隨 Grain 平方成長）
    inline int32 PathNodeBudget() { return 1024 * WorldScale::GrainCurrent; }

    // 追擊目標移動超過 0.5 單位才重算路徑（否則玩家每走 1 tile 就重算）
    inline bool GoalMoved(const FGridPos& A, const FGridPos& B)
    {
        return A.ChebyshevDistance(B) >= FMath::Max(1, WorldScale::UnitsI(0.5f));
    }
}
