#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UCritterSubsystem.generated.h"

class ACritter;

// 小生物生成（2027-01-02；docs/plan-生物捕捉系統.md §六）：玩家附近保持少量小生物。
// 第一版：只依時段（白天／夜晚）與天氣（雨）篩選物種，不看群系（群系分布之後由群系資料決定）。
UCLASS()
class SKILLCREATORRUNTIME_API UCritterSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UCritterSubsystem, STATGROUP_Tickables); }
    virtual bool IsTickableInEditor() const override { return false; }

    static constexpr int32 MaxAlive = 10;            // 同時最多幾隻（第一版）【我補的】
    static constexpr float SpawnEverySeconds = 2.f;
    static constexpr float MinDistUnits = 10.f, MaxDistUnits = 28.f;   // 格
    static constexpr float DespawnDistUnits = 50.f;

    const TArray<TWeakObjectPtr<ACritter>>& GetAlive() const { return Alive; }
    ACritter* SpawnAt(FName CritterId, const FVector& WorldCm);   // 測試與指令用

private:
    TArray<TWeakObjectPtr<ACritter>> Alive;
    float Timer = 0.f;
    void TrySpawnOne();
};
