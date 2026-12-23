#include "SpellHost.h"
#include "ICombatant.h"
#include "ASkillCreatorCharacter.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"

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
    TWeakObjectPtr<ASkillCreatorCharacter> WeakChar = Env.Char;
    TSharedRef<FAnchorState> Anchor = MakeShared<FAnchorState>();

    Ctx.RaycastQuery = [TW](FVector Start, FVector Dir, float Dist) -> FRaycastResult
    {
        FRaycastResult Out;
        if (!TW) return Out;
        const FVector StartF = GridToVec(VecToGrid(Start));   // 與拆分前一致：起點先截斷成整數格
        FRaycastResult3D R = TW->Raycast(StartF, Dir, Dist);
        Out.bHit   = R.bHit;
        Out.HitPos = GridToVec(FGridPos(R.HitCell.X, R.HitCell.Y, R.HitCell.Z));
        Out.HitKind = R.bHit ? (int32)TW->GetTile(R.HitCell.X, R.HitCell.Y, R.HitCell.Z) : 0;
        return Out;
    };

    Ctx.FocalPointQuery = [WeakChar]() -> FVector
    {
        ASkillCreatorCharacter* Char = WeakChar.Get();
        if (!Char) return FVector::ZeroVector;
        FVector Fwd = Char->GetActorForwardVector();
        FGridPos CP = Char->GetPosition();
        return GridToVec(FGridPos(
            CP.X + FMath::RoundToInt(Fwd.X * 5.f),
            CP.Y + FMath::RoundToInt(Fwd.Y * 5.f),
            CP.Z + FMath::RoundToInt(Fwd.Z * 5.f)
        ));
    };

    Ctx.AnchorAction = [TW, WeakChar, Anchor](int32 Radius)
    {
        ASkillCreatorCharacter* Char = WeakChar.Get();
        if (!TW || !Char) return;
        FGridPos CP = Char->GetPosition();
        Anchor->Min   = FIntVector(CP.X - Radius, CP.Y - Radius, CP.Z - Radius);
        Anchor->Max   = FIntVector(CP.X + Radius, CP.Y + Radius, CP.Z + Radius);
        Anchor->Cells = TW->SnapshotRegion(Anchor->Min, Anchor->Max);
        Anchor->bValid = true;
    };

    // 瞬移到指定座標（P1.5）。目標格不是空氣時忽略，避免卡進牆內；維持角色目前的 Y（2.5D 深度）。
    Ctx.MoveSelfToFn = [TW, WeakChar](FVector Target)
    {
        ASkillCreatorCharacter* Char = WeakChar.Get();
        if (!Char) return;
        const FGridPos G = VecToGrid(Target);
        if (TW && TW->GetTile(G.X, G.Y, G.Z) != EMaterialType::Air) return;
        Char->TeleportTo(FVector((double)G.X, Char->GetActorLocation().Y, (double)G.Z), Char->GetActorRotation());
    };

    Ctx.RollbackAction = [TW, Anchor]()
    {
        if (!TW || !Anchor->bValid) return;
        TW->RestoreRegion(Anchor->Min, Anchor->Max, Anchor->Cells);
        Anchor->bValid = false;
    };
}
