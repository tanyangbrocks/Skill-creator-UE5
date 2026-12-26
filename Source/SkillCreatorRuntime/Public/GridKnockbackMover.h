#pragma once
#include "WorldScale.h"
#include "CoreMinimal.h"
#include "GridPos.h"
#include "Knockback.h"
#include "TileWorld3D.h"
#include "MaterialRegistry.h"

// 格子位移執行器（敵人、NPC 這類以 GridPosition 逐格移動的 APawn 用；設定：docs/設定-擊退.md）
// 把「推開 D 格、歷時 T 秒、先快後慢」換成逐格位移：每幀依 ease-out 進度累積位移，
// 湊滿 1 格就沿主軸走一格；遇到固體格就停下並回報撞擊速度（交給 ImpactDamage 算撞擊傷害）。
// 採「增量」做法：從目前所在格往前推，不會與同時進行的 AI 移動打架。

// 該格能不能被擊退穿過（出界或固體／粉末不能）
inline bool KnockbackTilePassable(const FTileWorld3D& TW, const FGridPos& P)
{
    if (!TW.InBounds(P.X, P.Y, P.Z)) return false;
    const EPhysicsCategory C = FMaterialRegistry::GetPhysics(static_cast<uint8>(TW.GetTile(P.X, P.Y, P.Z)));
    return C != EPhysicsCategory::Static && C != EPhysicsCategory::Powder;
}

// 擊退後往下落（直到腳下不是空氣；最多 4 格，避免無限迴圈）
inline void KnockbackSettleDown(const FTileWorld3D& TW, FGridPos& Pos)
{
    for (int32 i = 0; i < 4 * WorldScale::GrainCurrent; ++i)   // 4 格（原 64 tile）
    {
        if (!TW.InBounds(Pos.X, Pos.Y + 1, Pos.Z)) break;
        if (TW.GetTile(Pos.X, Pos.Y + 1, Pos.Z) != EMaterialType::Air) break;
        ++Pos.Y;
    }
}

struct FGridKnockbackMover
{
    bool      bActive    = false;
    FVector2D Dir        = FVector2D(1.0, 0.0);   // 單位水平方向（格座標 X、Z）
    float     Distance   = 0.f;                   // 總位移（格）
    float     Duration   = 0.f;                   // 歷時（秒）
    float     Elapsed    = 0.f;
    float     TravelDone = 0.f;                   // 已換算過的位移（格）
    FVector2D Acc        = FVector2D::ZeroVector; // 尚未湊滿 1 格的累積位移

    struct FStepResult
    {
        bool  bMoved       = false;
        bool  bBlocked     = false;   // 撞到固體而停下
        float ImpactSpeed  = 0.f;     // 撞擊當下的瞬時速度（格/秒），bBlocked 時有值
    };

    void Start(FVector2D InDir, float InDistance, float InDuration)
    {
        Dir = InDir.GetSafeNormal();
        if (Dir.IsNearlyZero()) Dir = FVector2D(1.0, 0.0);
        Distance   = InDistance;
        Duration   = FMath::Max(InDuration, 0.01f);
        Elapsed    = 0.f;
        TravelDone = 0.f;
        Acc        = FVector2D::ZeroVector;
        bActive    = true;
    }

    // 剩餘位移（格）；用於「同時多個擊退只保留剩餘位移較大的」
    float RemainingDistance() const
    {
        return bActive ? Distance * (1.f - Knockback::Progress(Elapsed / Duration)) : 0.f;
    }

    // 前進 Dt 秒；Pos 為目前所在格（會被更新）；IsPassable(const FGridPos&) 回傳該格能否進入
    template <typename PassableFn>
    FStepResult Step(float Dt, FGridPos& Pos, PassableFn&& IsPassable)
    {
        FStepResult R;
        if (!bActive) return R;
        Elapsed += Dt;
        const float X      = FMath::Clamp(Elapsed / Duration, 0.f, 1.f);
        const float Travel = Distance * Knockback::Progress(X);
        Acc       += Dir * (Travel - TravelDone);
        TravelDone = Travel;

        while (FMath::Abs(Acc.X) >= 1.0 || FMath::Abs(Acc.Y) >= 1.0)
        {
            const bool    bAxisX = FMath::Abs(Acc.X) >= FMath::Abs(Acc.Y);
            const int32   Sx = bAxisX ? (Acc.X > 0.0 ? 1 : -1) : 0;
            const int32   Sz = bAxisX ? 0 : (Acc.Y > 0.0 ? 1 : -1);
            const FGridPos Next(Pos.X + Sx, Pos.Y, Pos.Z + Sz);
            if (!IsPassable(Next))
            {
                R.bBlocked    = true;
                R.ImpactSpeed = Knockback::SpeedTilesPerSec(Distance, Duration, Elapsed);
                bActive       = false;
                Acc           = FVector2D::ZeroVector;
                return R;
            }
            Pos    = Next;
            R.bMoved = true;
            Acc.X -= Sx;
            Acc.Y -= Sz;
        }
        if (X >= 1.f) bActive = false;
        return R;
    }
};
