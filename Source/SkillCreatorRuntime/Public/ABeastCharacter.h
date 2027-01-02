#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "AbilitySystemInterface.h"
#include "ICreature.h"
#include "IElementalTarget.h"
#include "ISnapshottable.h"
#include "ICombatant.h"
#include "GridPos.h"
#include "SnapshotTypes.h"
#include "ActionBus.h"
#include "CharacterStats.h"
#include "AttackTypes.h"
#include "CreatureTypes.h"
#include "ICapturable.h"
#include "GridKnockbackMover.h"
#include "ABeastCharacter.generated.h"

class UAbilitySystemComponent;
class USkillCreatorAttributeSet;
class UElementalAuraComponent;
class USpecialStatusComponent;
class AVoxelWorldActor;
class ASkillCreatorCharacter;

// 戰鬥型態（魔獸底下目前定義的四種，不同 EBeastKind 可定義自己的型態集合）
UENUM(BlueprintType)
enum class EEnemyType : uint8
{
    Melee   UMETA(DisplayName="近戰"),
    Ranged  UMETA(DisplayName="遠程"),
    Patrol  UMETA(DisplayName="巡邏"),
    Heavy   UMETA(DisplayName="重裝"),
};

UENUM(BlueprintType)
enum class EEnemyState : uint8
{
    Idle,
    Chase,
    Attack,
};

// 生成分類（Common=通用敵人；Area=區域敵人；Named/Boss=特殊）
// 概念上對應「敵人標籤底下的細分」，與 ECreatureKind 正交
UENUM(BlueprintType)
enum class ESpawnCategory : uint8
{
    Common  UMETA(DisplayName="通用"),
    Area    UMETA(DisplayName="區域"),
    Named   UMETA(DisplayName="命名"),
    Boss    UMETA(DisplayName="Boss"),
};

// 「獸」類生物的基底類別（對應舊 AEnemy，現在是完整的生物概念）。
// ECreatureKind = Beast；EBeastKind 決定白/魔/靈/妖；EHostility 決定是否帶「敵人」標籤。
// 現有所有戰鬥型態（Melee/Ranged/Patrol/Heavy）先歸類為 EBeastKind::Magic（魔獸），
// 未來可透過切換 BeastKind 擴充白獸、靈獸、妖獸分支。
UCLASS()
class SKILLCREATORRUNTIME_API ABeastCharacter
    : public APawn
    , public ICreature
    , public ICombatant
    , public IElementalTarget
    , public ISnapshottable
    , public IAbilitySystemInterface
    , public ICapturable
{
    GENERATED_BODY()
public:
    ABeastCharacter();

    // ── GAS ───────────────────────────────────────────────────────
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
    TObjectPtr<UAbilitySystemComponent> AbilitySystemComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
    TObjectPtr<USkillCreatorAttributeSet> Attrs;

    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

    // ── 種類標籤 ──────────────────────────────────────────────────
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Creature")
    EBeastKind BeastKind = EBeastKind::Magic;

    // 敵人標籤（動態：可在 Neutral ↔ Hostile 間切換）
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Creature")
    EHostility Hostility = EHostility::Hostile;

    bool IsEnemy() const { return Hostility == EHostility::Hostile; }
    virtual ECreatureKind GetCreatureKind() const override { return ECreatureKind::Beast; }

    // ── 戰鬥型態 ──────────────────────────────────────────────────
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Beast")
    EEnemyType  Type     = EEnemyType::Melee;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Beast")
    ESpawnCategory Category = ESpawnCategory::Common;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Beast")
    float Hp    = 50.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Beast")
    float MaxHp = 50.f;

    // 能量（P1.5）：目前只供技能讀取（entity 屬性 mp／maxmp）。預設 0，不自動回復、不被消耗；
    // 之後要做敵人施法再加規則。各敵人類別可自行設定上限。
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Beast")
    float Mp    = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Beast")
    float MaxMp = 0.f;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Beast")
    FGridPos GridPosition;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Beast")
    FGridPos SpawnGridPos;

    // NAV-2: 路徑快取（UBTTask_MoveOnGrid 讀寫）
    TArray<FGridPos> CachedPath;
    int32            PathStep   = 0;
    float            MoveAccum  = 0.f;   // 移動時間累積（GridMove::ConsumeSteps；遊戲單位/秒計速）
    FGridPos         CachedGoal;
    bool             bPathDirty = true;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Beast")
    EEnemyState AIState = EEnemyState::Idle;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Beast")
    uint8 WandsToFire = 1;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Beast")
    int32 FacingX = 1;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Beast")
    int32 FacingZ = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stats")
    FCharacterStats Stats;

    // ── 組件 ──────────────────────────────────────────────────────
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UElementalAuraComponent> AuraComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<USpecialStatusComponent> SpecialStatusComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<AVoxelWorldActor> CachedVoxelWorld;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<class UStaticMeshComponent> MeshComp;

    // 生物造型（FMobMeshRegistry，鍵 "Beast_" + 戰鬥型態名，見 docs/plan-模型補齊.md）。
    // 登記表找不到時保持顯示 MeshComp 的方塊，不會變成空模型。碰撞仍用 MeshComp。
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<class USkeletalMeshComponent> BodyMesh;

    void ApplyMobMesh();

    FActionBus ActionBus;

    // ── 戰鬥參數 ──────────────────────────────────────────────────
    float GetBaseMoveInterval() const;
    float GetMoveInterval()     const;
    float GetAttackInterval()   const;
    float GetAttackDamage()     const;
    int32 GetAttackRange()      const;
    int32 GetDetectRange()      const;
    float GetXpReward()         const;
    // 顯示名字：Boss／命名魔獸才有（【首領】吞噬者格羅姆）；一般魔獸回空字串。名字以實體名為種子隨機組合（資料池在 NPCNaming.cpp）
    FString GetDisplayLabel() const;

    // ── ICombatant ────────────────────────────────────────────────
    virtual FCharacterStats&       GetStats()       override { return Stats; }
    virtual const FCharacterStats& GetStats() const override { return Stats; }
    virtual bool                   IsHostile()      const override { return Hostility == EHostility::Hostile; }
    virtual float                  GetEntityMp()    const override { return Mp; }
    virtual float                  GetEntityMaxMp() const override { return MaxMp; }
    // 技能強制位移（原 SpellHostEntity.cpp 的 MoveEntity 做法：直接設格座標與 Actor 位置）
    virtual void                   ForceMoveToTile(FGridPos NewPos) override
    {
        GridPosition = NewPos;
        SetActorLocation(FVector((float)NewPos.X, (float)NewPos.Y, (float)NewPos.Z));
    }
    virtual bool                   OccupiesTile(FGridPos Pos) const override;
    virtual FBodyBoxTile           GetBodyBoxTile() const override;
    virtual const FBodyPartTable&  GetBodyPartTable() const override;           // 人型表依體型縮放（一般 1×1 格、重型 2×2 格）             // 身體部位用（位置＝腳下那格，身體往上長）
    virtual UElementalAuraComponent* GetAuraComp()  const override;
    virtual AActor*                AsActor()               override { return this; }
    virtual IElementalTarget*      AsElementalTarget()     override { return this; }
    virtual void                   ApplyFinalDamage(float FinalDmg) override { TakeDamageAmount(FinalDmg); }
    virtual void                   RestoreHp(float Amount) override { if (Hp > 0.f) Hp = FMath::Min(MaxHp, Hp + FMath::Max(0.f, Amount)); }
    virtual USpecialStatusComponent* GetSpecialStatusComp() const override { return SpecialStatusComp; }
    virtual bool IsNearDeathProtectionDisabled() const override;
    virtual float GetStatusHitRatePenalty() const override;
    virtual float GetStatusDefensePenalty()   const override;
    virtual float GetStatusEnergyDefensePenalty() const override;
    virtual float GetStatusDamageTakenBonus() const override;
    virtual bool  IsInvincible()              const override;
    virtual float GetStatusAttackPenalty()    const override;
    virtual bool  HasBasicElemResistance()    const override;

    // ── 傷害管線（B-3；ICombatant override，FCombatResolver 統一公式）──
    virtual void TakePhysicalDamage(float PhysAtk, const FCharacterStats* Atk = nullptr, AActor* Attacker = nullptr, const FAttackerInfo* AttackerInfo = nullptr) override;
    virtual void TakeEnergyDamage(float EnergyAtk, FName ManaTypeKey, const FCharacterStats* Atk = nullptr, const FAttackerInfo* AttackerInfo = nullptr) override;
    virtual void TakeElementalDamage(float ElemAtk, ESkillElementType Element, bool bEnergyDefenseApplies = false, const FCharacterStats* Atk = nullptr, const FAttackerInfo* AttackerInfo = nullptr) override;
    // ── 擊退（2026-12-24；docs/設定-擊退.md）──
    virtual void ApplyKnockbackMotion(FVector2D Dir, float DistanceTiles, float DurationSec, float UpTiles) override;
    virtual bool IsSuperArmored() const override;
    void TickKnockback(float DeltaTime);
    virtual FVector2D GetKnockbackVelocity() const override
    {
        return KnockbackMover.bActive
            ? KnockbackMover.Dir * Knockback::SpeedTilesPerSec(KnockbackMover.Distance, KnockbackMover.Duration, KnockbackMover.Elapsed)
            : FVector2D::ZeroVector;
    }
    virtual void CancelKnockbackMotion() override { KnockbackMover.bActive = false; }
    bool IsKnockedBack() const { return KnockbackMover.bActive; }
    // 不能移動（結凍、暈眩、硬直等行動封鎖）：AI 移動節點用
    bool IsMovementBlocked() const;
    FGridKnockbackMover KnockbackMover;
    virtual void ApplyElementalAuraImmediate(ESkillElementType Elem, float Duration) override;


    // ── 捕捉（2027-01-02；docs/plan-生物捕捉系統.md）：ICapturable ──
    virtual Capture::Target GetCaptureTarget() const override { return Capture::Target::Beast; }
    virtual bool            IsCapturable() const override { return bCapturable; }
    virtual FName           GetCaptureSpeciesId() const override;
    virtual FString         GetCaptureDisplayName() const override;
    virtual float           GetCaptureHpFrac() const override { return GetMaxHp() > 0.f ? GetHp() / GetMaxHp() : 1.f; }
    virtual float           GetCaptureLimit() const override;
    virtual float           GetCaptureBonusPct() const override { return CaptureBonusPct; }
    virtual FName           GetCaptureCurveId() const override;
    virtual bool            IsCaptureAsleep() const override { return false; }
    virtual void            OnCaptureBegin(float Seconds) override;
    virtual void            OnCaptureFailed(AActor* Capturer) override;
    virtual void            OnCaptureSucceeded(AActor* Capturer) override;
    virtual void            FillCompanionRecord(Companion::FRecord& Out) const override;
    virtual AActor*         GetCaptureActor() override { return this; }
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Capture") bool  bCapturable = true;        // 資料可關（劇情關鍵、Boss）
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Capture") float CaptureBonusPct = 0.f;     // 個體捕捉判定加成（±%）
    double CaptureBoundUntil = 0.0;                                                                   // 被捆住到這個世界秒數為止（定身）
    bool IsCaptureBound() const { return GetWorld() && GetWorld()->GetTimeSeconds() < CaptureBoundUntil; }   // 被捆住期間不能移動、不能攻擊（2027-01-02）
    FTimerHandle CaptureHostileTimer;
    // 獸階級 Id（tier_1…tier_8；資料在 Capture::Tiers()）；空＝依戰鬥型態與生成分類預設（近戰／遠程＝初級、巡邏＝中級、重裝＝高級、Boss＝領主）
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Capture") FName TierId;
    FName GetTierId() const;

    // ── 生命週期 ──────────────────────────────────────────────────
    void TakeDamageAmount(float Amount);
    void ForceDespawn() { Hp = 0.f; }
    void Respawn();
    void StartRespawn(float DelaySeconds = 8.f);
    void TickRespawn(float /*DeltaTime*/) {}
    void ForceRevive();
    void ApplyGravity();
    void ApplyBodyColor();

    // ── S-2 攻擊框架（Melee）───────────────────────────────────
    EAttackPhase AttackPhase = EAttackPhase::None;
    void BeginMeleeAttack(ASkillCreatorCharacter* Target);

    // ── ISnapshottable ────────────────────────────────────────────
    virtual FEntitySnapshot TakeSnapshot()                              const override;
    virtual void            RestoreFromSnapshot(const FEntitySnapshot&)       override;

    // ── ICreature + ICombatant（同名 override 同時滿足兩介面）───────
    virtual int32    GetCreatureId() const override { return UniqueId; }
    virtual FGridPos GetPosition()   const override { return GridPosition; }
    virtual float    GetHp()         const override { return Hp; }
    virtual float    GetMaxHp()      const override { return MaxHp; }
    virtual bool     IsAlive()       const override { return Hp > 0.f; }

    // ── IElementalTarget ──────────────────────────────────────────
    virtual int32 GetEntityId()              const override { return UniqueId; }
    virtual FCharacterStats* GetStatsMutable() override { return &Stats; }   // 臨時強化用
    virtual void  TakeDirectDamage(float Amount)   override { TakeDamageAmount(Amount); }

    // I-9：Patrol 巡邏方向
    int32 PatrolDir = 1;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
    int32         UniqueId        = 0;
    static int32  NextId;
    bool          bPendingRespawn = false;
    FTimerHandle  RespawnTimerHandle;

    TWeakObjectPtr<ASkillCreatorCharacter> MeleeTarget;
    FTimerHandle WindupTimer;
    FTimerHandle ActiveTimer;
    FTimerHandle RecoveryTimer;
    void OnWindupEnd();
    void OnActiveEnd();
    void OnRecoveryEnd();
};
