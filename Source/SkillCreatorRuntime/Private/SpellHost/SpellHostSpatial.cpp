#include "SpellHost.h"
#include "DiagLog.h"
#include "UEffectPlayer.h"
#include "EffectIds.h"
#include "ICombatant.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "WorldScale.h"

namespace
{
    // Anchor 快照狀態（AnchorAction 與 RollbackAction 共用，每次施放一份）
    struct FAnchorState
    {
        FIntVector        Min, Max;
        TArray<FTileCell> Cells;
        bool              bValid = false;
    };
}

void SpellHost::BindSpatial(FExecutionContext& Ctx, const FSpellHostEnv& Env)
{
    FTileWorld3D* TW = Env.TileWorld;
    TWeakObjectPtr<AActor> WeakActor = Env.Actor;
    ISpellCasterHost* HostPtr = Env.Host;
    auto GetHostFn = [WeakActor, HostPtr]() -> ISpellCasterHost* { return WeakActor.IsValid() ? HostPtr : nullptr; };
    TSharedRef<FAnchorState> Anchor = MakeShared<FAnchorState>();

    Ctx.RaycastQuery = [TW](FVector Start, FVector Dir, float Dist) -> FRaycastResult
    {
        FRaycastResult Out;
        if (!TW) { SC_EXIT(RuntimeExit, "SpellHost::BindSpatial", "TW"); return Out; }
        const FVector StartF = GridToVec(VecToGrid(Start));   // 與拆分前一致：起點先截斷成整數格
        // 節點的距離是格（2026-12-25），射線函式吃 tile；座標（Start、回傳的命中點）仍是 tile 座標
        FRaycastResult3D R = TW->Raycast(StartF, Dir, Dist * WorldScale::GrainCurrent);
        Out.bHit   = R.bHit;
        Out.HitPos = GridToVec(FGridPos(R.HitCell.X, R.HitCell.Y, R.HitCell.Z));
        Out.HitKind = R.bHit ? (int32)TW->GetTile(R.HitCell.X, R.HitCell.Y, R.HitCell.Z) : 0;
        return Out;
    };

    Ctx.FocalPointQuery = [GetHostFn]() -> FVector
    {
        ISpellCasterHost* Host = GetHostFn();
        if (!Host) { SC_EXIT(RuntimeExit, "SpellHost::BindSpatial", "Host"); return FVector::ZeroVector; }
        FVector Fwd = Host->HostForward();
        FGridPos CP = Host->HostCombatant().GetPosition();
        return GridToVec(FGridPos(
            CP.X + FMath::RoundToInt(Fwd.X * WorldScale::Units(5.f)),   // 預設焦點：前方 5 格（原 5 tile）
            CP.Y + FMath::RoundToInt(Fwd.Y * WorldScale::Units(5.f)),
            CP.Z + FMath::RoundToInt(Fwd.Z * WorldScale::Units(5.f))
        ));
    };

    Ctx.AnchorAction = [TW, GetHostFn, Anchor](int32 Radius)
    {
        ISpellCasterHost* Host = GetHostFn();
        if (!TW || !Host) { SC_EXIT(RuntimeExit, "SpellHost::BindSpatial", "TW_Host"); return; }
        FGridPos CP = Host->HostCombatant().GetPosition();
        // 節點的錨點半徑是格；快照整個方盒要複製所有格子，上限 4 格見方的一半（半徑 4 格＝約 210 萬格，Grain 16）
        Radius = FMath::Min(Radius * WorldScale::GrainCurrent, WorldScale::UnitsI(4.f));
        Anchor->Min   = FIntVector(CP.X - Radius, CP.Y - Radius, CP.Z - Radius);
        Anchor->Max   = FIntVector(CP.X + Radius, CP.Y + Radius, CP.Z + Radius);
        Anchor->Cells = TW->SnapshotRegion(Anchor->Min, Anchor->Max);
        Anchor->bValid = true;
    };

    // 瞬移到指定座標（P1.5）。目標格不是空氣時忽略，避免卡進牆內；維持角色目前的 Y（2.5D 深度）。
    Ctx.MoveSelfToFn = [TW, GetHostFn](FVector Target)
    {
        ISpellCasterHost* Host = GetHostFn();
        if (!Host) { SC_EXIT(RuntimeExit, "SpellHost::BindSpatial", "Host"); return; }
        const FGridPos G = VecToGrid(Target);
        if (TW && TW->GetTile(G.X, G.Y, G.Z) != EMaterialType::Air) { SC_EXIT(RuntimeExit, "SpellHost::BindSpatial", "TW_TW_GetTile_G_X_G_Y_G_Z_EMaterialType_Air"); return; }
        AActor* TpActor = Host->HostActor();
        const FVector TpFrom = TpActor ? TpActor->GetActorLocation() : FVector::ZeroVector;
        Host->HostTeleportTo(WorldScale::TileToWorld(G, TW ? TW->Height : WorldScale::DefaultWorldHeight), Host->HostRotation());
        if (TpActor)   // 特效：傳送（起點、終點各一次；2027-01-02）
        {
            UEffectPlayer::PlayAt(TpActor, FName(EffectId::Teleport), TpFrom);
            UEffectPlayer::PlayAt(TpActor, FName(EffectId::Teleport), TpActor->GetActorLocation());
        }   // tile 座標換成世界座標（原本直接當公分用）
    };

    Ctx.RollbackAction = [TW, Anchor]()
    {
        if (!TW || !Anchor->bValid) { SC_EXIT(RuntimeExit, "SpellHost::BindSpatial", "TW_Anchor_bValid"); return; }
        TW->RestoreRegion(Anchor->Min, Anchor->Max, Anchor->Cells);
        Anchor->bValid = false;
    };
}
