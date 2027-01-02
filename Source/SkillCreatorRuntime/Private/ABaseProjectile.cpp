#include "ABaseProjectile.h"
#include "DiagLog.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialType.h"

ABaseProjectile::ABaseProjectile()
{
    PrimaryActorTick.bCanEverTick = true;
}

void ABaseProjectile::InitBase(FGridPos InOrigin, FVector InDir, AVoxelWorldActor* InVoxelWorld)
{
    CurrentPos = InOrigin;
    TileDir    = InDir.GetSafeNormal();
    FloatPos   = FVector((float)InOrigin.X, (float)InOrigin.Y, (float)InOrigin.Z);
    VoxelWorld = InVoxelWorld;
    SetActorLocation(FloatPos);
}

void ABaseProjectile::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    MoveTimer += DeltaTime;
    while (MoveTimer >= MoveInterval)
    {
        MoveTimer -= MoveInterval;
        AdvanceOneTile();
        if (!IsValid(this)) { SC_DECISION_CHANGE(SpellExit, "ABaseProjectile::Tick", false, "IsValid_this", TEXT("")); return; }
    }
}

void ABaseProjectile::AdvanceOneTile()
{
    if (TilesTravelled >= MaxRange)
    {
        Destroy();
        SC_EXIT(SpellExit, "ABaseProjectile::AdvanceOneTile", "TilesTravelled_MaxRange");
        return;
    }

    OnBeforeStep();
    FloatPos += TileDir;

    FGridPos NextPos(
        FMath::RoundToInt(FloatPos.X),
        FMath::RoundToInt(FloatPos.Y),
        FMath::RoundToInt(FloatPos.Z)
    );

    // 對角線移動時浮點累積未跨整格，繼續等
    if (NextPos == CurrentPos)
    {
        ++TilesTravelled;
        SC_EXIT(SpellExit, "ABaseProjectile::AdvanceOneTile", "NextPos_CurrentPos");
        return;
    }

    // ① 子類先做生物/玩家命中偵測；命中時 Destroy() 後跳出
    OnTileEntered(NextPos);
    if (!IsValid(this)) { SC_DECISION_CHANGE(SpellExit, "ABaseProjectile::AdvanceOneTile", false, "IsValid_this", TEXT("")); return; }
    if (bMoveCancelled)
    {
        bMoveCancelled = false;
        ++TilesTravelled;   // 反彈也算飛行距離，射程到了照樣消失
        SC_EXIT(SpellExit, "ABaseProjectile::AdvanceOneTile", "bMoveCancelled");
        return;
    }

    // ② 再檢查實心 tile 碰撞
    if (VoxelWorld)
    {
        if (FTileWorld3D* TW = VoxelWorld->GetTileWorld())
        {
            if (TW->GetTile(NextPos.X, NextPos.Y, NextPos.Z) != EMaterialType::Air)
            {
                OnHitSolidTile(NextPos);
                SC_EXIT(SpellExit, "ABaseProjectile::AdvanceOneTile", "TW_GetTile_NextPos_X_NextPos_Y_NextPos_Z_EMaterialType_A");
                return;
            }
        }
    }

    CurrentPos = NextPos;
    ++TilesTravelled;
    SetActorLocation(FloatPos);
}
