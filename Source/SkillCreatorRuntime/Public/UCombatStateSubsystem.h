#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GridPos.h"
#include "ComboTracker.h"
#include "UCombatStateSubsystem.generated.h"

// (座標, 傷害量, 是否玩家受傷)
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FCombatHitSignature,
    FGridPos, HitPos, float, Damage, bool, bIsPlayerHurt);

// 戰鬥狀態子系統（對應 Godot CombatState.cs §9-B）。
// UGameInstanceSubsystem 取代 static class，跨 Actor 透過 GetSubsystem<> 取用。
UCLASS()
class SKILLCREATORRUNTIME_API UCombatStateSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    static constexpr float OutOfCombatTimeout = 5.f;

    // ── 狀態 ──────────────────────────────────────────────────────
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
    bool  bInCombat = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
    int32 BattleId  = 0;

    // ── 本場統計 ──────────────────────────────────────────────────
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
    int32 CastCount = 0;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
    float DamageDealt = 0.f;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
    int32 KillCount = 0;

    // ── 連擊（2027-01-01；docs/plan-連擊系統.md）──────────────────
    // 每個實體（玩家、敵人、NPC）各有一份 FComboTracker，綁在戰鬥傷害管線：FCombatResolver 傷害結算時，
    // 攻擊者（已知且與受害者敵對）登記一次打擊、受害者被打中斷連擊。視窗最多 3 秒，被打中斷（你 2027-01-01 決定）。
    // 技能符文「連擊數／打擊間隔／準拍」讀施法者自己的追蹤器。
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Combo", meta=(ClampMin="0.3", ClampMax="3.0"))
    float ComboWindowSeconds = Combo::MaxWindowSeconds;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Combo")
    bool  bComboBreakOnHurt = true;

    // 某實體打中一次（EntityId＝ElementalTarget 的實體 Id）；Count＝登記後的連擊數，Gap＝距上一擊的秒數（第一擊為 0）
    DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnComboHit, int32 /*EntityId*/, int32 /*Count*/, float /*GapSeconds*/);
    FOnComboHit OnComboHit;
    DECLARE_MULTICAST_DELEGATE_TwoParams(FOnComboBroken, int32 /*EntityId*/, int32 /*FinalCount*/);
    FOnComboBroken OnComboBroken;

    void RegisterComboHit(int32 AttackerEntityId);
    void RegisterComboHurt(int32 VictimEntityId);
    const Combo::FComboTracker* FindCombo(int32 EntityId) const { return Combos.Find(EntityId); }
    double ComboNow() const;                     // 連擊用的時間（遊戲世界秒數；暫停時凍結）
    int32  GetComboCount(int32 EntityId) const;  // 已逾時＝0
    int32  GetPlayerEntityId() const { return PlayerEntityId(); }   // 連擊畫面用

    // ── 本幀事件 ──────────────────────────────────────────────────
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
    bool bTookDamageThisFrame = false;
    // 本幀受到的傷害量（技能符文「本幀受傷量」讀它；每幀 Advance 歸零）
    float DamageTakenThisFrame = 0.f;

    // ── 事件委派 ──────────────────────────────────────────────────
    UPROPERTY(BlueprintAssignable, Category="Combat")
    FCombatHitSignature OnHit;

    // ── 事件通知 API（由 SpellCaster / Character 呼叫）────────────
    UFUNCTION(BlueprintCallable, Category="Combat")
    void OnSpellCast();

    UFUNCTION(BlueprintCallable, Category="Combat")
    void OnPlayerDealtDamage(float Amount);

    UFUNCTION(BlueprintCallable, Category="Combat")
    void OnPlayerTookDamage(float Amount = 0.f);

    UFUNCTION(BlueprintCallable, Category="Combat")
    void OnEnemyKilled();

    // ── 每幀更新（GameMode / GameState 的 Tick 呼叫）────────────
    UFUNCTION(BlueprintCallable, Category="Combat")
    void Advance(float DeltaTime);

    // ── 場景重啟 ──────────────────────────────────────────────────
    UFUNCTION(BlueprintCallable, Category="Combat")
    void Reset();

private:
    float IdleTimer   = 0.f;
    TMap<int32, Combo::FComboTracker> Combos;   // 實體 Id → 連擊追蹤器
    int32 PlayerEntityId() const;
    int32 NextBattleId = 1;

    void EnterCombat();
    void ExitCombat();
};
