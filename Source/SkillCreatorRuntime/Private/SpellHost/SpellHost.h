#pragma once
// ─────────────────────────────────────────────────────────────────────────────
// SpellHost — 技能核心（AbilitySystem）與「本遊戲世界」之間的轉接層（S6）
//
// 技能核心只透過 FExecutionContext / FSpellRunner 上的注入函式（TFunction）與外界溝通。
// 這裡把原本全部寫在 USpellCaster::BuildContext 與 BeginPlay 的注入函式，依用途分組，
// 每組一個 .cpp。換遊戲時逐組重寫即可；說明見 docs/spell-host-interface.md。
//
// 分組                      檔案                    綁定的注入函式
//   實體                    SpellHostEntity.cpp     EntityQuery；Runner：OnEntityDamage / OnEntityMove
//   符文                    SpellHostRunes.cpp      RuneQueryFn、EntityCandidatesFn、SelfEntityIdFn、ProjectileCountFn
//   空間                    SpellHostSpatial.cpp    RaycastQuery、FocalPointQuery、AnchorAction、RollbackAction
//   數值                    SpellHostStats.cpp      PlayerStatsQuery、BattleStatFn、TookDamageThisTickFn；Runner：OnMpRefund
//   訊號                    SpellHostSignals.cpp    HasSignalFn、BroadcastFn（＋每幀清空）
//   狀態                    SpellHostStatus.cpp     ApplyStatusFn（GAS 後端）、RegisterFilterFn、SetActivationModeFn
//   技能呼叫（留在 USpellCaster）InvokeTotemFn、OnBuildComboContext、OnInvokeTotem
//     —— 這組依賴本遊戲的圖騰執行器（ResolveTotem），屬遊戲專用，不放進通用分組。
// ─────────────────────────────────────────────────────────────────────────────
#include "CoreMinimal.h"
#include "GridPos.h"
#include "ElementType.h"
#include "ExecutionContext.h"
#include "SpellRunner.h"
#include "ISpellCasterHost.h"

class UWorld;
class AActor;
class AEnemyManager;
class AVoxelWorldActor;
class FTileWorld3D;

// 轉接層需要的世界物件。每次綁定時由 USpellCaster 建好傳入；
// 敵人管理器與世界用 getter，維持原本「呼叫當下才取 CachedXxx」的行為。
struct FSpellHostEnv
{
    TWeakObjectPtr<AActor>                 Actor;                 // 施法者 Actor（只用來判斷還活著，避免懸空）
    ISpellCasterHost*                      Host = nullptr;        // 施法者介面（玩家、NPC 都實作）
    ISpellCasterHost* GetHost() const { return Actor.IsValid() ? Host : nullptr; }
    TWeakObjectPtr<UWorld>                 World;
    FTileWorld3D*                          TileWorld = nullptr;   // 可為 null（世界尚未載入）
    TFunction<AEnemyManager*()>            GetEnemyMgr;
};

namespace SpellHost
{
    // 技能核心位置（FVector，單位 tile 格數）↔ 本遊戲格座標。
    // 轉回格座標以 (int32) 截斷，與拆分前 ExecutionLoop 的行為一致。
    FORCEINLINE FVector  GridToVec(const FGridPos& G) { return FVector((double)G.X, (double)G.Y, (double)G.Z); }
    FORCEINLINE FGridPos VecToGrid(const FVector& V)  { return FGridPos((int32)V.X, (int32)V.Y, (int32)V.Z); }

    // ── 實體 ───────────────────────────────────────────────
    void BindEntityQueries(FExecutionContext& Ctx, const FSpellHostEnv& Env);
    void DamageEntity(const FSpellHostEnv& Env, int32 EntityId, float Damage,
                      ESkillElementType Elem = ESkillElementType::None, FName ManaTypeKey = NAME_None);        // Runner.OnEntityDamage
    void MoveEntity(const FSpellHostEnv& Env, int32 EntityId, const FVector& NewPos); // Runner.OnEntityMove

    // ── 符文（2026-01-01）──────────────────────────────────
    // 自己的實體 Id、「任意」的候選實體、投射物數量、符文提供者（SpellHostRunes.cpp）
    void BindRunes(FExecutionContext& Ctx, const FSpellHostEnv& Env);

    // ── 空間 ───────────────────────────────────────────────
    void BindSpatial(FExecutionContext& Ctx, const FSpellHostEnv& Env);

    // ── 數值 ───────────────────────────────────────────────
    void BindStats(FExecutionContext& Ctx, const FSpellHostEnv& Env);
    void RefundMp(const FSpellHostEnv& Env, float MpAmount);                          // Runner.OnMpRefund

    // ── 訊號 ───────────────────────────────────────────────
    void BindSignals(FExecutionContext& Ctx);
    void ClearSignalsForNewFrame();   // 每個新引擎幀開頭呼叫一次（對應 Godot EventBus.ClearFrame）

    // ── 狀態與其他 ─────────────────────────────────────────
    void BindStatus(FExecutionContext& Ctx, const FSpellHostEnv& Env, UObject* WorldContext);
}
