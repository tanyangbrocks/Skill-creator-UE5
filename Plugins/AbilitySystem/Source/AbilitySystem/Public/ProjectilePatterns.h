#pragma once
// 投射物修飾的規則（純函數；docs/設定-戰技與投射物修飾.md §五.4，2026-12-31 你全部接受）：
// 散射角度、多重射擊的方向、陣型（發射瞬間的位置排列）、路徑改變（相對直線前進的側向／縱向偏移）、追蹤三級參數。
#include "CoreMinimal.h"

namespace ProjectilePatterns
{
    // 座標約定：Forward＝前進方向（單位向量）；Right／Up 為垂直於它的兩個單位向量；長度單位＝格
    struct FBasis { FVector Forward = FVector(1, 0, 0), Right = FVector(0, 1, 0), Up = FVector(0, 0, 1); };
    ABILITYSYSTEM_API FBasis BasisOf(const FVector& Forward);
    // tile 座標的基底：垂直軸是 tile 的 -Y（上），水平面是 X／Z；散射、陣型、路徑偏移都在這個基底裡做
    ABILITYSYSTEM_API FBasis TileBasisOf(const FVector& Forward);

    // ── 散射 ───────────────────────────────
    ABILITYSYSTEM_API bool IsScatterAngle(float Degrees);                 // 30／60／90／120／360（全向）
    // N 發沿水平方向在 SpreadDeg 全角內均勻散開（N＝1 時只有原方向）；360＝繞一整圈；沒有散射（0）＝5° 微散避免重疊
    ABILITYSYSTEM_API TArray<FVector> ScatterDirections(const FBasis& B, int32 N, float SpreadDeg);

    // ── 連射／多重射擊 ───────────────────────
    constexpr int32 MinCount = 2, MaxCount = 10;
    constexpr float BurstInterval = 0.1f;   // 連射的間隔（秒）
    ABILITYSYSTEM_API int32 ClampCount(float N);

    // ── 陣型（發射瞬間的位置排列；方向一致）──────────────
    // 回傳每一發相對發射點的偏移（格）：row=橫排、column=縱排、grid=方陣、ring=環形（半徑 1 格）、wedge=楔形（中心領先）、orbit=蓄勢環繞（位置同環形；另外 1 秒後才射出）
    ABILITYSYSTEM_API const TArray<FName>& AllFormations();
    ABILITYSYSTEM_API TArray<FVector> FormationOffsets(FName Formation, const FBasis& B, int32 N);
    constexpr float FormationSpacing = 0.5f, OrbitSeconds = 1.f;

    // ── 路徑改變 ───────────────────────────
    // 回傳「已飛行 Dist 格（沿前進方向）」時相對直線的偏移（格，在 Right／Up 平面）；Time 給無序用（種子決定）
    ABILITYSYSTEM_API const TArray<FName>& AllPaths();   // pingpong, snake, spiral, chaos, gravity_left, gravity_right, anti_gravity, super_gravity
    ABILITYSYSTEM_API FVector PathOffset(FName Path, const FBasis& B, float DistUnits, float TimeSeconds, uint32 Seed);
    // 乒乓：前進 4 格、後退 2 格循環；回傳沿前進方向的「有效前進距離」（格），其餘路徑回傳原距離
    ABILITYSYSTEM_API float EffectiveForward(FName Path, float DistUnits);

    // ── 追蹤三級 ───────────────────────────
    struct FHoming { float DetectUnits = 0.f; float TurnDegPerSec = 0.f; bool bLockAtCast = false; bool bIgnoreEverything = false; };
    ABILITYSYSTEM_API FHoming HomingOf(FName Level);   // small（6 格、90°/秒）、long（鎖定準星目標、180°/秒）、absolute（穿透一切直到命中）
    ABILITYSYSTEM_API const TArray<FName>& AllHomingLevels();
    // 投射物加速：累加（%），總速度上限 ×4
    ABILITYSYSTEM_API float AccelerateMul(float CurrentMul, float Percent);
    // 路徑變換：把方向繞 x／y／z 軸旋轉 Degrees 度（x、y、z 為世界軸）
    ABILITYSYSTEM_API FVector RotateDirection(const FVector& Dir, TCHAR Axis, float Degrees);
}
