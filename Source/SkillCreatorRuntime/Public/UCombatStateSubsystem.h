#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GridPos.h"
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

    // ── 連擊（2027-01-01；docs/plan-技能符文.md）──────────────────
    // 玩家命中造成傷害一次＋1；超過 ComboWindowSeconds 沒再命中就歸零。技能符文「連擊數」讀 ComboCount。
    // 【我補的】視窗 3 秒、被打不中斷；是否被打中斷、視窗長度待你決定（見計畫）。
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
    int32 ComboCount = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat")
    float ComboWindowSeconds = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat")
    bool  bComboBreakOnHurt = false;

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
    float ComboTimer  = 0.f;   // 距離上次命中的秒數
    int32 NextBattleId = 1;

    void EnterCombat();
    void ExitCombat();
};
