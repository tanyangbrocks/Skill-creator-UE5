#include "AEnemyManager.h"
#include "DiagLog.h"
#include "ActivityHooks.h"
#include "ContactEffects.h"
#include "ASpellProjectile.h"
#include "UCombatStateSubsystem.h"
#include "UDroppedItemManager.h"
#include "DropTable.h"
#include "UQuestSubsystem.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialType.h"
#include "MaterialRegistry.h"
#include "WorldScale.h"
#include "ASkillCreatorCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "CelestialFx.h"
#include "UObject/ConstructorHelpers.h"

AEnemyManager::AEnemyManager()
{
    PrimaryActorTick.bCanEverTick = true;

    static ConstructorHelpers::FClassFinder<AEnemy> EnemyBPClass(TEXT("/Game/BP_Enemy"));
    if (EnemyBPClass.Succeeded())
        EnemyClassToSpawn = EnemyBPClass.Class;
    else
        EnemyClassToSpawn = AEnemy::StaticClass();
}

AEnemy* AEnemyManager::Spawn(FGridPos Pos, EEnemyType Type, float MaxHp, ESpawnCategory Cat)
{
    int32 WorldH = WorldScale::DefaultWorldHeight;
    if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(GetWorld()))
        WorldH = VW->WorldHeight;
    FVector WorldLoc = WorldScale::TileToWorld(Pos, WorldH);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AEnemy* Enemy = GetWorld()->SpawnActor<AEnemy>(EnemyClassToSpawn, WorldLoc, FRotator::ZeroRotator, Params);
    if (!Enemy) { SC_EXIT(RuntimeExit, "AEnemyManager::Spawn", "Enemy"); return nullptr; }

    Enemy->Type         = Type;
    Enemy->Category     = Cat;
    Enemy->GridPosition = Pos;
    if (MaxHp > 0.f) Enemy->MaxHp = MaxHp;
    Enemy->ApplyBodyColor(); // Type 在 BeginPlay 跑完之後才設定，這裡再上色一次套用正確顏色

    Enemies.Add(Enemy);
    if (Cat == ESpawnCategory::Common || Cat == ESpawnCategory::Area)
        DynamicActiveCount++;

    return Enemy;
}

void AEnemyManager::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    // 清理失效的敵人投射物指針
    EnemyProjectiles.RemoveAll(
        [](const TObjectPtr<ASpellProjectile>& P) { return !IsValid(P); });

    // 擊退位移（格子位移執行器）：敵人是格子 pawn，沒有自己的 Tick，由管理器每幀推進
    for (AEnemy* E : Enemies)
        if (IsValid(E)) { E->TickKnockback(DeltaTime); ActivityHooks::TrackMovement(E, DeltaTime); }   // 實體行為事件：開始移動／停下來

    // 環境傷害：站在 Fire/Lava tile 的敵人每幀扣血
    if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(GetWorld()))
    {
        if (FTileWorld3D* TW = VW->GetTileWorld())
        {
            for (AEnemy* E : Enemies)
            {
                if (!IsValid(E) || !E->IsAlive()) { SC_EXIT(RuntimeExit, "AEnemyManager::Tick", "IsValid_E_E_IsAlive"); continue; }
                E->ActionBus.Update(DeltaTime);  // DamageShield 倒數計時，對應 C-6 修正
                EMaterialType Mat = static_cast<EMaterialType>(
                    TW->GetTile(E->GridPosition.X, E->GridPosition.Y, E->GridPosition.Z));
                float Dps = 0.f;
                if (Mat == EMaterialType::Fire) Dps = FireDps;
                else if (Mat == EMaterialType::Lava) Dps = LavaDps;
                if (Dps > 0.f) E->TakeDamageAmount(Dps * DeltaTime);
                // 材質接觸效果（2026-12-25：敵人也吃；含臨時覆蓋，例如汙濁的毒水）
                ContactEffects::Apply(*E, TW->GetEffectiveMaterialData(E->GridPosition.X, E->GridPosition.Y, E->GridPosition.Z), Mat, DeltaTime);
            }
        }
    }

    for (int32 i = Enemies.Num() - 1; i >= 0; --i)
    {
        AEnemy* E = Enemies[i];
        if (!IsValid(E) || !E->IsAlive())
        {
            if (IsValid(E))
            {
                if (auto* GI = GetWorld()->GetGameInstance())
                if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
                    Sub->OnEnemyKilled();

                // I-11b：死亡後發放 XP 給玩家（Godot EnemyManager.cs:61 player.GainXp(e.XpReward)）
                if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
                if (ASkillCreatorCharacter* Char = Cast<ASkillCreatorCharacter>(PC->GetPawn()))
                {
                    Char->GainXp(E->GetXpReward());
                    const float KillHeal = CelestialFx::Night(this, TEXT("kill_heal"));   // 暴食之夜：擊殺回復最大生命
                    if (KillHeal > 0.f) Char->RestoreHp(Char->GetMaxHp() * KillHeal);
                }

                if (auto* DropMgr = GetWorld()->GetSubsystem<UDroppedItemManager>())
                {
                    // 掉落表（2026-12-27 G8）：各戰鬥型態指向一張資料表（DropTable.cpp）；
                    // 表上 bDropFootFragment＝相容原本「掉腳下方塊碎片」的暫行做法（無法取得世界時 fallback 到碎石）
                    const FName TableId = FDropTableRegistry::EnemyTableId(static_cast<int32>(E->Type));
                    const FDropTableDef* Table = FDropTableRegistry::Find(TableId);
                    if (!Table || Table->bDropFootFragment)
                    {
                        EItemId DropItem = EItemId::FragmentStone;
                        if (AVoxelWorldActor* VW = AVoxelWorldActor::FindInWorld(GetWorld()))
                            if (FTileWorld3D* TW = VW->GetTileWorld())
                            {
                                EItemId Frag = FMaterialRegistry::GetFragmentItem(
                                    static_cast<EMaterialType>(
                                        TW->GetTile(E->GridPosition.X, E->GridPosition.Y, E->GridPosition.Z)));
                                if (Frag != EItemId::None) DropItem = Frag;
                            }
                        DropMgr->SpawnDrop(DropItem, 1, E->GridPosition);
                    }
                    // 任務：擊殺事件（Hunt 目標；戰鬥型態 Id＝掉落表 Id 去掉 enemy_ 前綴）
                    if (UQuestSubsystem* QS = UQuestSubsystem::Get(this))
                        QS->NotifyKill(FName(*TableId.ToString().RightChop(6)));
                    FRandomStream DropRng(FMath::Rand());
                    // 星恩／魔神夜：狩獵順遂（全部掉落機率）、貪婪之夜（稀有 +25%／普通 −15%）、幸運骰子（稀有 ×1.1）
                    const float LootBase = CelestialFx::Night(this, TEXT("loot_drop"));
                    const float CommonM = 1.f + LootBase + CelestialFx::Night(this, TEXT("common_drop"));
                    const float RareM = (1.f + LootBase + CelestialFx::Night(this, TEXT("rare_drop"))) * (1.f + CelestialFx::Night(this, TEXT("luck")));
                    for (const FRolledDrop& R : FDropTableRegistry::Roll(TableId, DropRng, CommonM, RareM))
                        DropMgr->SpawnDrop(R.Item, R.Count, E->GridPosition);
                }

                bool bDynamic = (E->Category == ESpawnCategory::Common || E->Category == ESpawnCategory::Area);
                if (bDynamic)
                {
                    DynamicActiveCount = FMath::Max(0, DynamicActiveCount - 1);
                    E->Destroy();
                    Enemies.RemoveAt(i);
                }
                // Named/Boss: 復活邏輯 → M-5 MobSpawnController
            }
            else
            {
                Enemies.RemoveAt(i);
            }
        }
    }
}

void AEnemyManager::ApplyExplosionDamage(FGridPos Center, int32 Radius, float Damage)
{
    int32 R2 = Radius * Radius;
    for (AEnemy* E : Enemies)
    {
        if (!IsValid(E) || !E->IsAlive()) { SC_EXIT(RuntimeExit, "AEnemyManager::ApplyExplosionDamage", "IsValid_E_E_IsAlive"); continue; }
        FGridPos D = E->GridPosition - Center;
        if (D.X * D.X + D.Y * D.Y + D.Z * D.Z <= R2)
            E->TakeDamageAmount(Damage);
    }
}

void AEnemyManager::ReleaseCaptured(ABeastCharacter* Beast)
{
    if (!Beast) { SC_EXIT(RuntimeExit, "AEnemyManager::ReleaseCaptured", "Beast"); return; }
    for (int32 i = Enemies.Num() - 1; i >= 0; --i)
        if (Enemies[i] == Beast)
        {
            if (Beast->Category == ESpawnCategory::Common || Beast->Category == ESpawnCategory::Area) DynamicActiveCount = FMath::Max(0, DynamicActiveCount - 1);
            Enemies.RemoveAt(i);
        }
    Beast->Destroy();
}

void AEnemyManager::ClearAllEnemies()
{
    for (AEnemy* E : Enemies)
        if (IsValid(E))
            E->Destroy();
    Enemies.Empty();
    EnemyProjectiles.Empty();
    DynamicActiveCount = 0;
}
