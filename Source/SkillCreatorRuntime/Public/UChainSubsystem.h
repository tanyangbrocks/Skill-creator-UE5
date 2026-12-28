#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ChainStack.h"
#include "UChainSubsystem.generated.h"

class AActor;

// 連鎖系統（docs/plan-ability-system.md §11.2；2026-12-28）：世界裡同一時間只有一個連鎖堆疊。
// 宣告型技能施放後進入堆疊，窗口內附近的任何人（玩家、NPC）都可以再宣告宣告型技能加一層；窗口到期後由頂端往底部結算。
// 純邏輯在 AbilitySystem 的 FChainStack；這裡只負責「世界裡誰在範圍內」「每幀推進計時」。
UCLASS()
class SKILLCREATORRUNTIME_API UChainSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static UChainSubsystem* Get(const UObject* WorldContext);

    // 連鎖範圍：宣告者要在堆疊裡任何一層的宣告者附近這麼遠（格）才能加入。【我補的，待確認】
    static constexpr float ChainRangeUnits = 30.f;

    enum class EJoin : uint8
    {
        Open,          // 目前沒有堆疊：可以開一個新的
        Join,          // 有堆疊，在範圍內、沒滿：可以加一層
        Refuse,        // 結算中或已達深度上限：不能宣告（呼叫端不要扣 MP）
        OutOfRange     // 有堆疊但太遠：不加入（呼叫端照一般宣告窗口處理）
    };
    EJoin CanJoin(const AActor* Caster) const;

    // 宣告一層；回傳層編號（INDEX_NONE＝被拒）。呼叫端已付 MP
    int32 Declare(AActor* Owner, FChainLayer Layer);

    FChainStack& GetStack() { return Stack; }
    const FChainStack& GetStack() const { return Stack; }

    // 連鎖 UI 用：剛剛每一層的結果，顯示幾秒後消失
    struct FResultLine { FString Text; EChainOutcome Outcome = EChainOutcome::Resolved; bool bOwnerIsPlayer = false; float TimeLeft = 0.f; };
    static constexpr float ResultShowSec = 3.f;
    const TArray<FResultLine>& GetResults() const { return Results; }
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    static uint64 KeyOf(const AActor* A) { return A ? static_cast<uint64>(A->GetUniqueID()) : 0ull; }

    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UChainSubsystem, STATGROUP_Tickables); }

private:
    FChainStack Stack;
    TArray<FResultLine> Results;
    TArray<TWeakObjectPtr<AActor>> Participants;   // 這個堆疊裡每一層的宣告者（範圍判斷用）
};
