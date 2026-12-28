#pragma once
#include "CoreMinimal.h"
#include "ExecutionContext.h"

class FExecutionLoop;

// ══════════════════════════════════════════════════════════════════
//  FSpellRunner — 持久化技能執行容器
//
//  每幀呼叫 Tick()；Submit() 提交一個已注入 delegate 的 Context。
//  遊戲層在 Submit 前把 EntityQuery / PlayerStatsQuery 等注入 Ctx。
//  SpellRunner 本身不持有遊戲層參照，只透過 On* callback 回報事件。
// ══════════════════════════════════════════════════════════════════
class ABILITYSYSTEM_API FSpellRunner
{
public:
    FSpellRunner();
    ~FSpellRunner();

    // ── 提交一個已就緒的技能執行（呼叫方負責注入所有 delegate）─
    // MpCost：此次施放已扣除的 MP，供 PruneAfter 退還用（對應 Godot ActiveSpell.MpCost）
    void Submit(TUniquePtr<FExecutionContext> Ctx, float MpCost = 0.f);

    // ── 每幀驅動（從 AActor::Tick 或 UActorComponent::TickComponent 呼叫）
    void Tick(float DeltaTime);

    // ── 清除所有執行中的技能整構
    void PruneAll();

    // 詠唱（2026-12-27）：執行到詠唱刻印的執行會進入 WaitingChant。遊戲端每幀來問有沒有人在等，彈出詠唱介面；
    // 通過就 ResolveChant(true)（接著執行），取消就 ResolveChant(false)（整個執行直接移除，不退 MP）。
    struct FChantRequest { uint8 Mode = 0; FString Text; FName OwnerTag; };
    bool PopChantRequest(FChantRequest& Out);
    void ResolveChant(bool bSuccess);
    bool IsChantPending() const { return ChantCtx != nullptr; }

    // 只清除屬於某個技能（Ctx.OwnerTag）的執行；bRefund＝是否退還已扣的 MP（快速取消與被打斷都不退）。回傳清掉幾個
    int32 PruneByTag(FName Tag, bool bRefund = false);
    // 清掉全部，但保留指定標記的執行（開關切換的被動技能被擊退時不會被關掉）；不退 MP
    void PruneExceptTags(const TSet<FName>& KeepTags);
    // 某個技能目前有幾個執行中
    int32 CountByTag(FName Tag) const;
    // 依執行標記找執行中的上下文（附加標記每個標記一個獨一無二的標記名）；找不到回傳 nullptr
    FExecutionContext* FindByTag(FName Tag) const;

    // ── 清除已執行超過 MaxAgeSeconds 的技能整構（對應 Godot SpellRunner.PruneAfter）
    void PruneAfter(float MaxAgeSeconds);

    // 玩家做出選擇：交給第一個正在等待選擇的技能（P1.5 項目 9）。沒有在等的回傳 false。
    bool ResolveChoice(int32 Index);

    int32 GetActiveCount() const { return ActiveContexts.Num(); }

    // ── 遊戲層 callback（SpellRunner 在每次 InvokeTotem 等之後呼叫）──
    // C-5：PruneAfter 清除時呼叫，通知遊戲層退還 MP（對應 Godot SpellRunner.cs:118）
    TFunction<void(float MpToRefund)>                        OnMpRefund;
    TFunction<void(FExecutionContext&, FName TotemName)>     OnInvokeTotem;
    TFunction<void(int32 EntityId, float Damage)>            OnEntityDamage;
    TFunction<void(int32 EntityId, FVector NewPos)>           OnEntityMove;
    // 連段：遊戲層負責建立並回傳已注入 delegate 的新 Context；nullptr 表示拒絕連段
    TFunction<TUniquePtr<FExecutionContext>(FName SpellName)> OnBuildComboContext;

private:
    struct FActiveEntry
    {
        TUniquePtr<FExecutionContext> Ctx;
        int32                        ComboDepth  = 0;
        float                        ElapsedTime = 0.f;
        float                        MpCost      = 0.f;  // C-5：施放時扣除的 MP，PruneAfter 退還用
    };

    TArray<FActiveEntry>       ActiveContexts;
    FExecutionContext*         ChantCtx = nullptr;   // 正在詠唱中的執行（只用來比對，不擁有）
    TUniquePtr<FExecutionLoop> Loop;

    void Advance(FActiveEntry& Entry, float DeltaTime);
};
