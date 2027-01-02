#include "ABeastCharacter.h"
#include "NPCNaming.h"
#include "AbilitySystemComponent.h"
#include "SkillCreatorAttributeSet.h"
#include "UElementalAuraComponent.h"
#include "USpecialStatusComponent.h"
#include "AEnemyAIController.h"
#include "AVoxelWorldActor.h"
#include "WorldScale.h"
#include "ImpactDamage.h"
#include "AbnormalStatusEffects.h"
#include "AMirrorImageActor.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"
#include "AFloatingDamageActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "UMobMeshRegistry.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ASkillCreatorCharacter.h"
#include "FCombatResolver.h"
#include "UCombatantRegistrySubsystem.h"
#include "ActivityHooks.h"
#include "DiagLog.h"

int32 ABeastCharacter::NextId = 0;

ABeastCharacter::ABeastCharacter()
{
    PrimaryActorTick.bCanEverTick = false;
    AuraComp          = CreateDefaultSubobject<UElementalAuraComponent>(TEXT("AuraComp"));
    SpecialStatusComp = CreateDefaultSubobject<USpecialStatusComponent>(TEXT("SpecialStatusComp"));
    AbilitySystemComp = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComp"));
    AbilitySystemComp->SetIsReplicated(false);
    Attrs             = CreateDefaultSubobject<USkillCreatorAttributeSet>(TEXT("AttributeSet"));
    UniqueId = ++NextId;

    MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComp"));
    SetRootComponent(MeshComp);
    MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    MeshComp->SetCollisionObjectType(ECC_Pawn);
    MeshComp->SetCastShadow(false);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (CubeFinder.Succeeded())
    {
        MeshComp->SetStaticMesh(CubeFinder.Object);
        const float UnitCm = WorldScale::TileSizeCm * static_cast<float>(WorldScale::GrainCurrent);
        const float S = UnitCm / 100.f;
        MeshComp->SetRelativeScale3D(FVector(S));
        MeshComp->SetRelativeLocation(FVector(0.f, 0.f, UnitCm * 0.5f));
    }

    BodyMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("BodyMesh"));
    BodyMesh->SetupAttachment(MeshComp);
    BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BodyMesh->SetCastShadow(false);
    BodyMesh->SetVisibility(false);

    static ConstructorHelpers::FClassFinder<AAIController> AIControllerBPClass(TEXT("/Game/BP_EnemyAIController"));
    if (AIControllerBPClass.Succeeded())
        AIControllerClass = AIControllerBPClass.Class;
    else
        AIControllerClass = AEnemyAIController::StaticClass();
}

void ABeastCharacter::ApplyMobMesh()
{
    // 鍵 = "Beast_" + 型態名（Melee/Ranged/Patrol/Heavy）；找不到就保留方塊
    const UEnum* E = StaticEnum<EEnemyType>();
    if (!E || !BodyMesh || !MeshComp) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::ApplyMobMesh", false, "E_BodyMesh_MeshComp", TEXT("")); return; }
    const FName Key(*(FString(TEXT("Beast_")) + E->GetNameStringByValue(static_cast<int64>(Type))));
    const FMobMeshResolved R = FMobMeshRegistry::Find(Key);
    if (!R.IsValid())
    {
        SC_DIAG(MobMesh, Warn, TEXT("登記表沒有 %s，沿用方塊"), *Key.ToString());
        return;
    }
    BodyMesh->SetSkeletalMesh(R.Mesh);
    if (R.Material) BodyMesh->SetMaterial(0, R.Material);
    if (R.AnimBPClass) BodyMesh->SetAnimInstanceClass(R.AnimBPClass);
    BodyMesh->SetVisibility(true);
    MeshComp->SetVisibility(false, false);   // 隱藏方塊，只留碰撞與位置
}

void ABeastCharacter::ApplyBodyColor()
{
    if (!MeshComp) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::ApplyBodyColor", false, "MeshComp", TEXT("")); return; }

    FLinearColor Col;
    switch (Type)
    {
    case EEnemyType::Melee:  Col = FLinearColor(0.90f, 0.15f, 0.15f); break; // 紅
    case EEnemyType::Ranged: Col = FLinearColor(0.90f, 0.50f, 0.10f); break; // 橙
    case EEnemyType::Patrol: Col = FLinearColor(0.35f, 0.25f, 0.80f); break; // 藍紫
    case EEnemyType::Heavy:  Col = FLinearColor(0.55f, 0.08f, 0.08f); break; // 暗紅
    default:                 Col = FLinearColor(0.60f, 0.60f, 0.60f); break;
    }

    UMaterialInterface* Base = MeshComp->GetMaterial(0);
    if (!Base) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::ApplyBodyColor", false, "Base", TEXT("")); return; }
    UMaterialInstanceDynamic* MID = MeshComp->CreateAndSetMaterialInstanceDynamic(0);
    if (!MID) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::ApplyBodyColor", false, "MID", TEXT("")); return; }
    MID->SetVectorParameterValue(TEXT("Color"),     Col);
    MID->SetVectorParameterValue(TEXT("BaseColor"), Col);
    MID->SetVectorParameterValue(TEXT("Tint"),      Col);
}

UAbilitySystemComponent* ABeastCharacter::GetAbilitySystemComponent() const
{
    return AbilitySystemComp;
}

void ABeastCharacter::BeginPlay()
{
    Super::BeginPlay();
    if (SpecialStatusComp) SpecialStatusComp->SetOwnerTarget(this);

    ApplyBodyColor();
    ApplyMobMesh();

    for (TActorIterator<AVoxelWorldActor> It(GetWorld()); It; ++It)
    {
        CachedVoxelWorld = *It;
        break;
    }

    if (MaxHp <= 0.f)
    {
        MaxHp = [this]() -> float {
            switch (Type)
            {
            case EEnemyType::Heavy:  return 150.f;
            case EEnemyType::Ranged: return 35.f;
            case EEnemyType::Patrol: return 45.f;
            default:                 return 50.f;
            }
        }();
    }
    Hp = MaxHp;

    SpawnGridPos = GridPosition;

    if (UCombatantRegistrySubsystem* Reg = GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>())
        Reg->Register(this);

    Stats.MaxHpBase = MaxHp;
    switch (Type)
    {
    case EEnemyType::Heavy:
        Stats.Mass = 200.f;  Stats.KnockbackResistance = 0.5f;  Stats.BlastResistance = 0.3f;    // 重型：很重、很難推
        Stats.PhysicalDefense = 8.f;
        Stats.CritRate        = 0.02f;
        Stats.Power           = 25.f;
        break;
    case EEnemyType::Ranged:
        Stats.Mass = 50.f;   Stats.KnockbackResistance = 0.f;     // 遠程：輕、容易被推開
        Stats.CritRate = 0.10f;
        Stats.Power    = 12.f;
        break;
    case EEnemyType::Patrol:
        Stats.Mass = 90.f;   Stats.KnockbackResistance = 0.25f;  Stats.BlastResistance = 0.1f;   // 巡邏：偏重、稍微站得穩
        Stats.DodgeRate = 0.05f;
        Stats.Power     = 6.f;
        break;
    default:
        Stats.Mass = 80.f;   Stats.KnockbackResistance = 0.1f;  Stats.BlastResistance = 0.05f;    // 近戰：一般
        Stats.Power = 8.f;
        break;
    }
}

// ── ICombatant 方法 ─────────────────────────────────────────────────────────

UElementalAuraComponent* ABeastCharacter::GetAuraComp() const { return AuraComp; }

const FBodyPartTable& ABeastCharacter::GetBodyPartTable() const
{
    // 敵人身體比人小（一般 1 格寬 1 格高、重型 2 格寬 2 格高）：拿人型表縮放（部位的相對位置不變；之後各生物可換成自己的表）
    static const FBodyPartSet Normal = BodyParts::Scaled(BodyParts::HumanoidShared(), 1.f, 0.5f);
    static const FBodyPartSet Heavy  = BodyParts::Scaled(BodyParts::HumanoidShared(), 2.f, 1.f);
    return (Type == EEnemyType::Heavy ? Heavy : Normal).Get(GetBodyPostureId());
}

FBodyBoxTile ABeastCharacter::GetBodyBoxTile() const
{
    // 位置＝腳下那格（整數 tile，中心在整數座標）；身體往上長 BodyH 個 tile：一般 1 格高、重型 2 格高；寬 1 格／2 格
    const float G = static_cast<float>(WorldScale::GrainCurrent);
    const FGridPos P = GetPosition();
    const FBodyPartTable& Tab = GetBodyPartTable();
    FBodyBoxTile B;
    B.bValid = true;
    B.FeetTile    = FVector(static_cast<float>(P.X), static_cast<float>(P.Y) + 0.5f, static_cast<float>(P.Z));
    B.WidthTiles  = Tab.WidthUnits  * G;
    B.HeightTiles = Tab.HeightUnits * G;
    const FVector F = GetActorForwardVector();
    B.FacingXZ = FVector2D(F.X, F.Y);
    return B;
}

bool ABeastCharacter::OccupiesTile(FGridPos Pos) const
{
    // 身體方盒（2026-12-25：原本只認 1 個 tile，重型 2×2 tile，是 Godot 還沒有 Grain 時的尺寸）：
    // 一般敵人寬 1 格、高 1 格；重型寬 2 格、高 2 格。位置＝腳下那格，身體往上（體素 Y 變小）長
    const int32 G = WorldScale::GrainCurrent;
    const bool bHeavy = (Type == EEnemyType::Heavy);
    const int32 HalfW = bHeavy ? G : G / 2;
    const int32 BodyH = bHeavy ? 2 * G : G;
    return InBodyBox(GetPosition(), Pos, HalfW, BodyH - 1, 0);
}

// B-3 管線：FCombatResolver 統一公式 → ApplyFinalDamage → TakeDamageAmount
void ABeastCharacter::TakePhysicalDamage(float PhysAtk, const FCharacterStats* Atk, AActor* /*Attacker*/, const FAttackerInfo* AttackerInfo)
{
    FCombatResolver::TakePhysicalDamage(*this, PhysAtk, Atk, AttackerInfo);
}

void ABeastCharacter::TakeEnergyDamage(float EnergyAtk, FName ManaTypeKey, const FCharacterStats* Atk, const FAttackerInfo* AttackerInfo)
{
    FCombatResolver::TakeEnergyDamage(*this, EnergyAtk, ManaTypeKey, Atk, AttackerInfo);
}

void ABeastCharacter::TakeElementalDamage(float ElemAtk, ESkillElementType Element, bool bEnergyDefenseApplies, const FCharacterStats* Atk, const FAttackerInfo* AttackerInfo)
{
    FCombatResolver::TakeElementalDamage(*this, ElemAtk, Element, bEnergyDefenseApplies, Atk, AttackerInfo);
}

float ABeastCharacter::GetStatusDefensePenalty()   const
{
    return SpecialStatusComp ? SpecialStatusComp->TotalDefensePenalty   : AuraComp->DefensePenalty;
}
float ABeastCharacter::GetStatusEnergyDefensePenalty() const { return SpecialStatusComp ? SpecialStatusComp->TotalEnergyDefensePenalty : 0.f; }
float ABeastCharacter::GetStatusDamageTakenBonus() const
{
    return SpecialStatusComp ? SpecialStatusComp->TotalDamageTakenBonus : AuraComp->DamageTakenBonus;
}
bool  ABeastCharacter::IsInvincible()           const { return SpecialStatusComp && SpecialStatusComp->bIsInvincible; }
float ABeastCharacter::GetStatusAttackPenalty() const { return SpecialStatusComp ? SpecialStatusComp->TotalAttackPenalty : 0.f; }
bool  ABeastCharacter::HasBasicElemResistance() const { return SpecialStatusComp && SpecialStatusComp->bHasBasicElemResistance; }

void ABeastCharacter::ApplyElementalAuraImmediate(ESkillElementType Elem, float Duration)
{
    if (AuraComp) AuraComp->ApplyImmediate(Elem, Duration, this);
}

void ABeastCharacter::TakeDamageAmount(float Amount)
{
    if (!IsAlive()) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::TakeDamageAmount", false, "IsAlive", TEXT("")); return; }
    float Modified = ActionBus.DispatchPlayerDamage(Amount);
    Hp = FMath::Max(0.f, Hp - Modified);
    if (Modified > 0.f)
        AFloatingDamageActor::Spawn(GetWorld(),
            GetActorLocation() + FVector(0.f, 0.f, 50.f), Modified);
}

void ABeastCharacter::EndPlay(EEndPlayReason::Type Reason)
{
    if (UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr)
        Reg->Unregister(this);
    Super::EndPlay(Reason);
}

void ABeastCharacter::Respawn()
{
    GetWorldTimerManager().ClearTimer(WindupTimer);
    GetWorldTimerManager().ClearTimer(ActiveTimer);
    GetWorldTimerManager().ClearTimer(RecoveryTimer);
    AttackPhase = EAttackPhase::None;

    bPendingRespawn = false;
    GridPosition    = SpawnGridPos;
    Hp              = MaxHp;
    AIState         = EEnemyState::Idle;
    AuraComp->Reset();
    const int32 WH = CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld()->Height
                                      : WorldScale::DefaultWorldHeight;
    SetActorLocation(WorldScale::TileToWorld(SpawnGridPos, WH));
}

void ABeastCharacter::StartRespawn(float DelaySeconds)
{
    if (bPendingRespawn) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::StartRespawn", false, "bPendingRespawn", TEXT("")); return; }
    bPendingRespawn = true;
    GetWorldTimerManager().SetTimer(RespawnTimerHandle, this,
        &ABeastCharacter::Respawn, DelaySeconds, false);
}

void ABeastCharacter::ForceRevive()
{
    GetWorldTimerManager().ClearTimer(RespawnTimerHandle);
    bPendingRespawn = false;
    Respawn();
}

void ABeastCharacter::ApplyGravity()
{
    if (!CachedVoxelWorld) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::ApplyGravity", false, "CachedVoxelWorld", TEXT("")); return; }
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::ApplyGravity", false, "TW", TEXT("")); return; }

    int32 Below = GridPosition.Y + 1;

    if (Type == EEnemyType::Heavy)
    {
        bool bSupported = false;
        for (int32 DX = 0; DX <= 1 && !bSupported; ++DX)
            for (int32 DZ = 0; DZ <= 1 && !bSupported; ++DZ)
                if (TW->InBounds(GridPosition.X + DX, Below, GridPosition.Z + DZ) &&
                    TW->GetTile(GridPosition.X + DX, Below, GridPosition.Z + DZ) != EMaterialType::Air)
                    bSupported = true;
        if (!bSupported)
        {
            GridPosition.Y = Below;
            SetActorLocation(WorldScale::TileToWorld(GridPosition, TW->Height));
        }
    }
    else
    {
        if (TW->InBounds(GridPosition.X, Below, GridPosition.Z) &&
            TW->GetTile(GridPosition.X, Below, GridPosition.Z) == EMaterialType::Air)
        {
            GridPosition.Y = Below;
            SetActorLocation(WorldScale::TileToWorld(GridPosition, TW->Height));
        }
    }
}

// ── 擊退（2026-12-24；docs/設定-擊退.md）──────────────────────────────────
bool ABeastCharacter::IsSuperArmored() const { return SpecialStatusComp && SpecialStatusComp->bHasSuperArmor; }

void ABeastCharacter::ApplyKnockbackMotion(FVector2D Dir, float DistanceTiles, float DurationSec, float UpTiles)
{
    if (!IsAlive() || !CachedVoxelWorld) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::ApplyKnockbackMotion", false, "IsAlive_CachedVoxelWorld", TEXT("")); return; }
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::ApplyKnockbackMotion", false, "TW", TEXT("")); return; }
    // 同時有多個擊退只保留剩餘位移較大的，不累加
    if (KnockbackMover.bActive && KnockbackMover.RemainingDistance() >= DistanceTiles) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::ApplyKnockbackMotion", false, "KnockbackMover_bActive_KnockbackMover_RemainingDistance_", TEXT("")); return; }
    KnockbackMover.Start(Dir, DistanceTiles, DurationSec);
    // 硬直：擊退期間＋0.15 秒不能移動與攻擊
    if (SpecialStatusComp)
        SpecialStatusComp->ApplyStatus(MakeUnique<FStaggerStatus>(DurationSec + 0.15f), this);
    // 上揚：先往上抬（Y 減少），遇到固體就停；之後由重力落下
    for (int32 i = 0; i < FMath::RoundToInt(UpTiles); ++i)
    {
        const FGridPos Up(GridPosition.X, GridPosition.Y - 1, GridPosition.Z);
        if (!KnockbackTilePassable(*TW, Up)) { SC_EXIT(AiExit, "ABeastCharacter::ApplyKnockbackMotion", "KnockbackTilePassable_TW_Up"); break; }
        GridPosition = Up;
    }
    SetActorLocation(WorldScale::TileToWorld(GridPosition, TW->Height));
}

void ABeastCharacter::TickKnockback(float DeltaTime)
{
    if (!KnockbackMover.bActive || !IsAlive()) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::TickKnockback", false, "KnockbackMover_bActive_IsAlive", TEXT("")); return; }
    FTileWorld3D* TW = CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld() : nullptr;
    if (!TW) { SC_EXIT(AiExit, "ABeastCharacter::TickKnockback", "TW"); KnockbackMover.bActive = false; return; }
    // 前方格有其他實體也算被擋住（撞實體）；固體或粉末方塊＝撞牆
    UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    ICombatant* HitOther = nullptr;
    const FGridKnockbackMover::FStepResult R = KnockbackMover.Step(DeltaTime, GridPosition,
        [&](const FGridPos& P)
        {
            if (!KnockbackTilePassable(*TW, P)) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::TickKnockback", false, "KnockbackTilePassable_TW_P", TEXT("")); return false; }
            if (Reg)
                if (ICombatant* O = Reg->FindAnyAt(P, this)) { SC_EXIT(AiExit, "ABeastCharacter::TickKnockback", "ICombatant_O_Reg_FindAnyAt_P_this"); HitOther = O; return false; }
            return true;
        });
    if (R.bMoved || R.bBlocked)
    {
        // 擊退後的落下（逐格往下直到有支撐）
        int32 Prev;
        int32 Guard = 0;
        do { Prev = GridPosition.Y; ApplyGravity(); } while (GridPosition.Y != Prev && ++Guard < 64);
        SetActorLocation(WorldScale::TileToWorld(GridPosition, TW->Height));
    }
    if (R.bBlocked)
    {
        // 撞擊傷害：總動能按質量反比分配，與墜落傷害同一套（ImpactDamage.h）；撞牆時對方是無限重的牆
        if (HitOther) FCombatResolver::ResolveCollisionMomentum(*this, HitOther, R.ImpactSpeed, KnockbackMover.Dir);
        else          FCombatResolver::ResolveCollision(*this, nullptr, R.ImpactSpeed);
    }
}

FEntitySnapshot ABeastCharacter::TakeSnapshot() const
{
    FEntitySnapshot Snap;
    Snap.EntityId  = UniqueId;
    Snap.Position  = GridPosition;
    Snap.Hp        = Hp;
    Snap.Mp        = 0.f;
    Snap.bWasAlive = IsAlive();
    return Snap;
}

void ABeastCharacter::RestoreFromSnapshot(const FEntitySnapshot& Snap)
{
    GridPosition = Snap.Position;
    Hp           = Snap.Hp;
    if (Snap.bWasAlive && !IsAlive())
        ForceRevive();
    SetActorLocation(WorldScale::TileToWorld(GridPosition,
        CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld()->Height : WorldScale::DefaultWorldHeight));
}

// 每走 1 遊戲單位所需的秒數（速度＝1÷這個數 單位/秒；原本是「每 tile」，Godot 沒有 Grain 時 1 tile＝1 單位）
float ABeastCharacter::GetBaseMoveInterval() const
{
    switch (Type)
    {
    case EEnemyType::Heavy:  return 0.60f;
    case EEnemyType::Ranged: return 0.45f;
    case EEnemyType::Patrol: return 0.40f;
    default:                 return 0.35f;
    }
}

float ABeastCharacter::GetMoveInterval() const
{
    const float Pen = SpecialStatusComp ? SpecialStatusComp->TotalSpeedPenalty : AuraComp->SpeedPenalty;
    return GetBaseMoveInterval() * (1.f + Pen);
}

float ABeastCharacter::GetAttackInterval() const
{
    float Base;
    switch (Type)
    {
    case EEnemyType::Heavy:  Base = 2.5f; break;
    case EEnemyType::Ranged: Base = 2.2f; break;
    default:                 Base = 1.8f; break;
    }
    // Phase C-7：不動封鎖（結凍/暈眩等）→ 攻擊 interval 設為 FLT_MAX 讓 BT Task 永遠不觸發攻擊
    if (SpecialStatusComp && SpecialStatusComp->bIsImmobilized) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::GetAttackInterval", false, "SpecialStatusComp_SpecialStatusComp_bIsImmobilized", TEXT("")); return TNumericLimits<float>::Max(); }
    // Phase C-7：攻擊速度懲罰（攻速過快 → interval 拉長，即放慢）
    if (SpecialStatusComp && SpecialStatusComp->TotalAttackSpeedPenalty > 0.f)
        Base *= (1.f + SpecialStatusComp->TotalAttackSpeedPenalty);
    return Base;
}

float ABeastCharacter::GetAttackDamage() const
{
    switch (Type)
    {
    case EEnemyType::Heavy:  return 25.f;
    case EEnemyType::Ranged: return Stats.Power;
    default:                 return 8.f;
    }
}

int32 ABeastCharacter::GetAttackRange() const
{
    switch (Type)
    {
    // 遊戲單位（原本寫 3／12／2 tile＝19／75／12 cm，是 Godot 還沒有 Grain 時的數字）
    case EEnemyType::Heavy:  return WorldScale::UnitsI(3.f);
    case EEnemyType::Ranged: return WorldScale::UnitsI(12.f);
    default:                 return WorldScale::UnitsI(2.f);
    }
}

int32 ABeastCharacter::GetDetectRange() const
{
    switch (Type)
    {
    case EEnemyType::Ranged: return WorldScale::UnitsI(30.f);
    case EEnemyType::Patrol: return WorldScale::UnitsI(15.f);
    default:                 return WorldScale::UnitsI(25.f);
    }
}

FString ABeastCharacter::GetDisplayLabel() const
{
    if (Category != ESpawnCategory::Boss && Category != ESpawnCategory::Named) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::GetDisplayLabel", false, "Category_ESpawnCategory_Boss_Category_ESpawnCategory_Nam", TEXT("")); return FString(); }
    return NPCName::Label(Category == ESpawnCategory::Boss ? TEXT("首領") : TEXT("魔獸"), NPCName::ComposeBoss(FCrc::StrCrc32(*GetName())));
}

float ABeastCharacter::GetXpReward() const
{
    switch (Type)
    {
    case EEnemyType::Ranged: return 20.f;
    case EEnemyType::Patrol: return 15.f;
    case EEnemyType::Heavy:  return 40.f;
    default:                 return 10.f;
    }
}

void ABeastCharacter::BeginMeleeAttack(ASkillCreatorCharacter* Target)
{
    if (!IsAlive() || IsCaptureBound() || AttackPhase != EAttackPhase::None || !Target || !Target->IsAlive()) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::BeginMeleeAttack", false, "IsAlive_IsCaptureBound_AttackPhase_EAttackPhase_None_Tar", TEXT("")); return; }
    MeleeTarget = Target;
    AttackPhase = EAttackPhase::WindingUp;
    const float WindupSec = (Type == EEnemyType::Heavy)  ? 0.7f
                          : (Type == EEnemyType::Patrol) ? 0.25f : 0.4f;
    GetWorldTimerManager().SetTimer(WindupTimer, this, &ABeastCharacter::OnWindupEnd, WindupSec, false);
}

void ABeastCharacter::OnWindupEnd()
{
    if (!IsAlive()) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::OnWindupEnd", false, "IsAlive", TEXT("")); return; }
    if (IsCaptureBound()) { SC_EXIT(AiExit, "ABeastCharacter::OnWindupEnd", "IsCaptureBound"); AttackPhase = EAttackPhase::None; return; }
    AttackPhase = EAttackPhase::Active;
    ASkillCreatorCharacter* Target = MeleeTarget.Get();
    ActivityHooks::Emit(this, TEXT("attack_melee"), Target);   // 實體行為事件：近戰出招（攻擊幀）
    if (Target && Target->IsAlive())
    {
        if (GetPosition().ChebyshevDistance(Target->GetPosition()) <= GetAttackRange()
            && !AMirrorImageActor::TryRedirectAttack(GetWorld(), Target))      // 鏡像：1/3 機率打到假身
        {
            FAttackerInfo AtkInfo = FCombatResolver::MakeAttackerInfo(*this);
            AtkInfo.Hit = FCombatResolver::MakeMeleeHit(*this, *Target);   // 命中位置＝攻擊者胸口高度（身體部位；2026-12-26）
            Target->TakePhysicalDamage(GetAttackDamage(), &Stats, this, &AtkInfo);
            // 近戰接觸：玩家 NativeElement → 本體（雙向；攻擊者→玩家由 TakePhysicalDamage 處理）
            if (Target->AuraComp && Target->AuraComp->NativeElement != ESkillElementType::None && AuraComp)
                AuraComp->Apply(Target->AuraComp->NativeElement,
                    UElementalAuraComponent::DefaultAuraDuration, this);
        }
    }
    const float ActiveSec = (Type == EEnemyType::Heavy)  ? 0.3f
                          : (Type == EEnemyType::Patrol) ? 0.15f : 0.2f;
    GetWorldTimerManager().SetTimer(ActiveTimer, this, &ABeastCharacter::OnActiveEnd, ActiveSec, false);
}

void ABeastCharacter::OnActiveEnd()
{
    if (!IsAlive()) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::OnActiveEnd", false, "IsAlive", TEXT("")); return; }
    AttackPhase = EAttackPhase::Recovering;
    const float RecoverySec = (Type == EEnemyType::Heavy)  ? 0.6f
                            : (Type == EEnemyType::Patrol) ? 0.3f : 0.4f;
    GetWorldTimerManager().SetTimer(RecoveryTimer, this, &ABeastCharacter::OnRecoveryEnd, RecoverySec, false);
}

void ABeastCharacter::OnRecoveryEnd()
{
    AttackPhase = EAttackPhase::None;
    MeleeTarget = nullptr;
}

bool ABeastCharacter::IsMovementBlocked() const
{
    if (IsCaptureBound()) { SC_DECISION_CHANGE(AiExit, "ABeastCharacter::IsMovementBlocked", false, "IsCaptureBound", TEXT("")); return true; }
    return SpecialStatusComp && SpecialStatusComp->bIsImmobilized;
}

bool ABeastCharacter::IsNearDeathProtectionDisabled() const { return SpecialStatusComp && SpecialStatusComp->bNoNearDeathProtection; }
float ABeastCharacter::GetStatusHitRatePenalty() const { return SpecialStatusComp ? SpecialStatusComp->TotalHitRatePenalty : 0.f; }
