#include "ASpellProjectile.h"
#include "AVoxelWorldActor.h"
#include "ASkillCreatorCharacter.h"
#include "ABeastCharacter.h"
#include "ICombatant.h"
#include "UCombatantRegistrySubsystem.h"
#include "FCombatResolver.h"
#include "AMirrorImageActor.h"
#include "WorldScale.h"
#include "GameFramework/PlayerController.h"

ASpellProjectile::ASpellProjectile()
{
    // ABaseProjectile constructor 已設 PrimaryActorTick.bCanEverTick = true
}

void ASpellProjectile::Init(FGridPos InOrigin, FVector InDir, AVoxelWorldActor* InVoxelWorld)
{
    InitBase(InOrigin, InDir, InVoxelWorld);
}

void ASpellProjectile::OnTileEntered(FGridPos NewTile)
{
    // 敵人投射物：命中玩家 tile → 走 B-3 物理傷害管線（含 S-4 彈反）
    if (PlayerTarget.IsValid() && PlayerTarget->IsAlive()
        && PlayerTarget->OccupiesTile(NewTile))   // 身體方盒（原本只認中心那 1 個 tile）
    {
        if (OnHitPlayer)   // NPC 技能：由發射者決定怎麼打（元素／能量傷害管線）
        {
            OnHitPlayer(PlayerTarget.Get(), NewTile);
            Destroy();
            return;
        }
        // C-2: 傳 OriginEnemy（投射物發射者）而非 this，S-4 彈反才能凍結正確目標
        // 發射者的攻擊力懲罰與身上元素（虛弱、恐懼、克制）
        FAttackerInfo ProjAtkInfo;
        if (ABeastCharacter* Origin = OriginEnemy.Get())
            ProjAtkInfo = FCombatResolver::MakeAttackerInfo(*Origin);
        ProjAtkInfo.Hit = FDamageHitLocation::AtPoint(FVector(NewTile.X, NewTile.Y, NewTile.Z));   // 投射物進入的 tile＝命中點（身體部位；2026-12-26）
        const FAttackerInfo* ProjAtkInfoPtr = &ProjAtkInfo;   // 沒有發射者時是預設值（效果等同 nullptr）
        PlayerTarget->TakePhysicalDamage(BaseDamage,
            bUseAttackerStats ? &AttackerStats : nullptr,
            OriginEnemy.Get(),
            ProjAtkInfoPtr);
        Destroy();
        return;
    }

    // 玩家技能：透過 UCombatantRegistrySubsystem 找 IsHostile 目標
    if (UWorld* W = GetWorld())
    {
        // 鏡像假身：打到就消失（不打自己的假身），投射物用掉
        if (AMirrorImageActor::DestroyInRadius(W, GetActorLocation(), WorldScale::Units(0.5f) * WorldScale::TileSizeCm,   /* 0.5 格（原 3 tile＝19 cm） */ GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr) > 0)
        {
            Destroy();
            return;
        }
        if (UCombatantRegistrySubsystem* Reg = W->GetSubsystem<UCombatantRegistrySubsystem>())
        {
            ICombatant* CasterC = CasterActor.IsValid() ? Reg->FindByActor(CasterActor.Get()) : nullptr;
            if (ICombatant* Hit = CasterC ? Reg->FindHostileToAt(NewTile, *CasterC) : Reg->FindHostileAt(NewTile))
            {
                AActor* HitActor = Hit->AsActor();
                if (HitActor && PiercedActors.Contains(HitActor)) return;   // 已穿過的敵人，身體還沒離開
                if (OnHitEnemy) OnHitEnemy(Hit, NewTile);
                if (PierceRemaining > 0)
                {
                    --PierceRemaining;
                    if (HitActor) PiercedActors.Add(HitActor);
                    return;   // 穿過去繼續飛
                }
                Destroy();
                return;
            }
        }
    }
}
