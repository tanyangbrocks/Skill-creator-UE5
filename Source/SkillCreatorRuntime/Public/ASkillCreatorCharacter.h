#pragma once
#include "CoreMinimal.h"
#include "MiningAdapter.h"
#include "CompanionSpace.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "AWeedEntity.h"
#include "UPlantSubsystem.h"

struct FInputActionValue;
#include "ICreature.h"
#include "IElementalTarget.h"
#include "IPhysicalPickable.h"
#include "ISnapshottable.h"
#include "ICombatant.h"
#include "ISpellCasterHost.h"
#include "Knockback.h"
#include "CharacterStats.h"
#include "ActionBus.h"
#include "SkillCameraTypes.h"
#include "ManaSlot.h"
#include "AttackTypes.h"
#include "CreatureTypes.h"
#include "ASkillCreatorCharacter.generated.h"

// S-1：玩家移動狀態機
UENUM(BlueprintType)
enum class EPlayerMovementState : uint8
{
    Grounded       UMETA(DisplayName="地面"),
    Sprinting      UMETA(DisplayName="疾跑"),
    SuperSprinting UMETA(DisplayName="超速"),
    Flying         UMETA(DisplayName="飛行"),
    FastFlying     UMETA(DisplayName="疾飛"),
    Guarding       UMETA(DisplayName="防禦"),
    Crouching      UMETA(DisplayName="蹲"),
    Rolling        UMETA(DisplayName="翻滾"),
    Sliding        UMETA(DisplayName="滑鏟"),
};

class UCharacterStateComponent;
class UElementalAuraComponent;
class USpecialStatusComponent;
class USpellCaster;
class USpringArmComponent;
class UCameraComponent;
class UInventoryComponent;
class UEquipmentComponent;
class USurvivalComponent;
class AVoxelWorldActor;
class AEnemyManager;
class AEnemy;
struct FCharacterSaveData;
class UPotionBagComponent;
class UMapComponent;
class UAfterimageFXComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHpChanged, float, NewHp);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnCharacterDied);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnParrySuccess, AActor*);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnAttackHit, EAttackType, AActor*);

// 玩家角色（對應 Godot PlayerController.cs 角色層）。
// EntityId 固定 -1；HP/MP 從 Stats 初始化。
// 施法（SpellCaster）M-5；庫存 → M-7；生存系統 → M-7。
class UAbilitySystemComponent;
class USkillCreatorAttributeSet;

UCLASS()
class SKILLCREATORRUNTIME_API ASkillCreatorCharacter
    : public ACharacter
    , public ICreature
    , public ICombatant
    , public ISpellCasterHost
    , public IElementalTarget
    , public ISnapshottable
    , public IAbilitySystemInterface
{
    GENERATED_BODY()
public:
    ASkillCreatorCharacter();

    // ── GAS ───────────────────────────────────────────────────────
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
    TObjectPtr<UAbilitySystemComponent> AbilitySystemComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
    TObjectPtr<USkillCreatorAttributeSet> Attrs;

    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

    // ── 基礎數值 ──────────────────────────────────────────────────
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Stats")
    FCharacterStats Stats;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Stats")
    float CurrentHp = 100.f;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Stats")
    float CurrentMp = 100.f;

    // W-10: 等級系統
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Level")
    int32 Level = 1;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Level")
    float Xp = 0.f;

    // 升級所需 XP（等級 × 100，對應 Godot XpRequired）
    static int32 XpRequired(int32 InLevel) { return InLevel * 100; }

    // 當前境界名稱（對應 Godot GetTierName）
    static FString GetTierName(int32 InLevel);

    // W-6: 多重法力插槽；slot[0]（"gui_dao"）與 CurrentMp 保持同步（向後相容）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Stats")
    TArray<FManaSlot> ActiveManaSlots;

    // 依 ManaTypeKey 查找插槽；找不到回傳 nullptr
    FManaSlot* GetManaSlot(FName Key);

    // ── 組件 ──────────────────────────────────────────────────────
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera")
    TObjectPtr<USpringArmComponent> SpringArm;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera")
    TObjectPtr<UCameraComponent> Camera;

    // ── 攝影機模式（對應 Godot CameraController.cs）──────────────────
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera")
    ECameraMode CameraMode = ECameraMode::ThirdPerson;

    // 各模式參數（可覆寫預設值）
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera")
    TMap<ECameraMode, FCameraModeParams> CameraPresets;

    // 切換至下一個攝影機模式（循環）
    UFUNCTION(BlueprintCallable, Category="Camera")
    void CycleCameraMode();

    // 切換至指定模式並套用
    UFUNCTION(BlueprintCallable, Category="Camera")
    void SetCameraMode(ECameraMode NewMode);

    // ── S-1 移動狀態機 ────────────────────────────────────────────
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Movement")
    EPlayerMovementState MovementState = EPlayerMovementState::Grounded;

    // Z 按住：疾跑（2x）；長按 1s → 超速（4x）；飛行中：切換疾飛
    void StartSprint();
    void EndSprint();
    // K（空中）：進入/退出飛行（MOVE_Flying，重力=0）
    void ToggleFlight();
    // 飛行資格（2026-12-28）：原本就能飛（bNaturalFlight，目前預設開，維持原本玩家隨時可以按 K 飛的測試行為）或身上有〔飛翔〕增益
    // 要讓玩家平常不能飛、只能靠〔飛翔〕：把 bNaturalFlight 改成 false（待你決定）
    UPROPERTY(EditAnywhere, Category="Movement") bool bNaturalFlight = true;
    bool CanFly() const;
    // X（飛行中 or 空中）：取消飛行 / 快速墜落；地面：蹲/翻滾/滑鏟
    void FlyDown();
    void StartFastFall();
    void PerformCrouch();
    void EndCrouch();
    void PerformRoll();
    void PerformSlide();
    void EndSlide();

    bool IsFlying() const
    {
        return MovementState == EPlayerMovementState::Flying
            || MovementState == EPlayerMovementState::FastFlying;
    }
    // 動作（路線 C，docs/plan-角色動作與手持.md P2）：用動畫藍圖＋動畫實例時，動作都走 PlayAction；沒有動畫藍圖或登記表還沒有該動畫就回 false，呼叫端退回舊做法
    bool bUsingAnimBP = false;
    bool PlayAction(FName ActionId, float PlayRateMul = 1.f);
    void StopAction(FName ActionId);
    bool IsCrouching()      const { return MovementState == EPlayerMovementState::Crouching; }
    bool IsRolling()        const { return MovementState == EPlayerMovementState::Rolling; }
    bool IsSliding()        const { return MovementState == EPlayerMovementState::Sliding; }
    bool IsSuperSprinting() const { return MovementState == EPlayerMovementState::SuperSprinting; }

    // ── S-3 鎖敵 ──────────────────────────────────────────────────
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
    TObjectPtr<AEnemy> LockedTarget;

    // E：開關「自動鎖定模式」（2026-12-27 你定；預設關閉）。開啟後沒有目標時會自動鎖定最合適的敵人（又近又靠近畫面中心），
    // 目標死亡或超距離就自動換下一個；再按一次 E 關閉並解除目前的鎖定。Tab 仍可在敵人之間切換。
    bool bAutoLockMode = false;
    float AutoLockTimer = 0.f;
    void ToggleAutoLockMode();
    // 找最合適的目標並鎖上（25 格內、畫面看得到；距離與畫面中心各佔一半分數）；找不到回 false
    bool AcquireBestLockTarget();
    bool TryToggleLockTarget();   // 舊的手動鎖定開關（E 已改綁自動鎖定模式，保留給其他呼叫）
    // Tab：循環切換至下一個有效目標
    void SwitchToNextLockTarget();
    bool IsLockingTarget() const { return LockedTarget != nullptr; }

    // ── S-4 防禦/彈反 ────────────────────────────────────────────
    // X 長按（地面）：進入 Guarding 狀態；X+J（6 幀窗口）＝彈反
    // 彈反成功：完全無傷 + 凍結近戰攻擊者 3 秒（AuraComp->ApplyFreeze）
    // 防禦中但彈反窗口已過：承受 50% 物理傷害
    void PerformGuard();
    void EndGuard();
    bool IsGuarding() const { return MovementState == EPlayerMovementState::Guarding; }

    // S-8 接口：L 鍵後撤衝量 + 殘影 FX（AfterimageComp stub）
    void PerformBackDash();

    // 彈反成功事件（HUD / 音效 / VFX 接收；AActor* = 被彈反的攻擊者）
    FOnParrySuccess OnParrySuccess;

    // ── S-2 完整攻擊框架 ──────────────────────────────────────────
    // J IE_Pressed → StartChargingAttack；IE_Released → ReleaseAttack（輕攻 or 蓄力攻）
    // J+U（J 已蓄力 ≥0.3s）→ PerformHeavyAttack；H / 被打斷 → CancelAttack
    void StartChargingAttack();
    void ReleaseAttack();
    void ReleaseAttackLegacy(float Held);              // 舊的放開即判定（沒有出拳動畫或動畫沒有判定區間時的退路）
    bool TryBeginSwing(float Held, bool bHeavy = false);                   // 新流程：登記揮擊並播出拳；成功回 true
    void PerformHeavyAttack();
    void PerformHeavyAttackInstant();                 // 舊的 J+U 瞬間判定（沒有攻擊動畫或動畫沒有判定區間時的退路）
    // 重攻擊／蓄力攻擊預設可破壞地形（2026-12-29 你定案；plan-terrain-fracture.md §七）：送地形衝擊事件（形式＝衝擊，方向＝面向）。
    // Strength 分級：true＝大（蓄力過半）、false＝小。地形半徑取攻擊半徑的 0.75（我補的，待確認）。
    void ImpactTerrainMelee(const FVector& CenterCm, float RadiusCm, float Force, bool bLarge);
    void CancelAttack();
    bool  IsChargingAttack() const { return bChargingAttack; }
    float GetChargeTime()    const { return AttackChargeTimer; }

    // 攻擊命中事件（HUD/VFX/拼刀系統接收）
    FOnAttackHit OnAttackHit;

    // 保留供 SpellCaster Contact 觸發呼叫
    void PerformLightAttack();

    // ── 動畫通知攻擊判定（docs/plan-動畫通知攻擊判定.md 階段 1）──────────────
    // 放開 J → 記下這次揮擊（輕攻／蓄力攻）並播出拳動畫；動畫上的「近戰判定區間」通知呼叫下面三個函式，
    // 區間內每幀用手骨位置做球掃描，打到才傷害。動畫上沒有通知區間時，出拳播完會退回舊的瞬間判定。
    void MeleeWindowBegin(FName BoneName, float RadiusUnits, float WindowSeconds);
    void MeleeWindowTick(float DeltaSeconds);
    void MeleeWindowEnd();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UCharacterStateComponent> StateComp;

    // 情緒（2026-12-31，docs/設定-情緒系統.md；主角與 NPC 共用）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<class UEmotionComponent> EmotionComp;

    // 手持物品（2026-12-31，docs/plan-角色動作與手持.md P1；與 NPC 共用）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<class UHeldItemComponent> HeldItemComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UElementalAuraComponent> AuraComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<USpecialStatusComponent> SpecialStatusComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<USpellCaster> SpellCasterComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UInventoryComponent> InventoryComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UEquipmentComponent> EquipmentComp;

    // 錢袋（貨幣專用欄，不占背包格；2026-12-27）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<class UWalletComponent> WalletComp;

    // 共用生存系統（飽足／口渴／氧氣／進食／身體泡水；玩家與 NPC 同一個組件）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<USurvivalComponent> SurvivalComp;

    // S-6 接口（stub — 藥水袋系統完成後子類覆寫）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UPotionBagComponent> PotionBagComp;

    // S-7 接口（stub — 地圖系統完成後子類覆寫）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UMapComponent> MapComp;

    // S-8 接口（stub — 殘影 FX 系統完成後子類覆寫）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UAfterimageFXComponent> AfterimageComp;

    // ── 事件 ──────────────────────────────────────────────────────
    UPROPERTY(BlueprintAssignable, Category="Events")
    FOnHpChanged OnHpChanged;

    UPROPERTY(BlueprintAssignable, Category="Events")
    FOnCharacterDied OnCharacterDied;

    // ── ActionBus（DamageShield / DeathGuard 攔截，DeltaTime 計時，pause-aware）──
    FActionBus ActionBus;

    // ── 拿取狀態（G-4）────────────────────────────────────────────────
    // 獨立 bool：可疊加在任意 MovementState 上（走路、蹲伏、飛行均可拿取）
    bool bIsCarrying = false;
    TWeakObjectPtr<AActor> CarriedActor;  // 實作 IPhysicalPickable 的 Actor

    bool IsCarrying() const { return bIsCarrying && CarriedActor.IsValid(); }
    void BeginCarry(AActor* Target);
    void EndCarry(FVector ThrowVelocityCms);

    // 搜尋周圍最近可撿取物（G-5 用）
    AActor* FindNearestPickable() const;

    // ── 戰鬥 API ──────────────────────────────────────────────────
    // UI-2: 讓 InputSettingsWidget 取得 IMC 進行鍵位重綁
    UFUNCTION(BlueprintPure, Category="Input")
    class UInputMappingContext* GetDefaultMappingContext() const { return DefaultIMC; }

    UFUNCTION(BlueprintCallable, Category="Combat")
    void GainXp(float Amount);

    UFUNCTION(BlueprintCallable, Category="Combat")
    bool IsAliveChar() const { return IsAlive(); }
    float GetBodyYawOffset() const { return BodyYawOffset; }   // 網格相對 Actor（＝鏡頭）的偏航偏移（度）；瞄準偏移用
    bool IsSleeping() const { return bSleeping; }

    // 重新尋找並綁定 AVoxelWorldActor / AEnemyManager（GameMode 在 GameFlow 選好世界、
    // 延後生成 AVoxelWorldActor 之後呼叫；BeginPlay 當下世界可能還不存在）
    UFUNCTION(BlueprintCallable, Category="World")
    void RebindWorldSystems();

    // 套用玩家在 UGameFlowWidget 選定角色的存檔進度，取代 BeginPlay 當下
    // 灌入的預設數值（GameMode::StartGameplayWithWorld 選好角色後呼叫）。
    // 非 UFUNCTION：FCharacterSaveData 未標記 BlueprintType，且目前只有
    // C++ 呼叫端，不需要 Blueprint 曝露。
    // ── 睡眠（2026-12-27；仿泰拉瑞亞）：右鍵床→夜晚才睡得著；睡眠時時間 ×8；畫面提示，按 S 跳到隔天清晨 ──
    // 床的重生點：右鍵床立刻設定（不用等晚上）；死亡重生時優先回到床邊
    bool        bHasBedSpawn = false;
    FIntVector  BedSpawnTile = FIntVector::ZeroValue;   // 床所在格（tile）
    FString     BedSpawnWorldId;
    void SetBedSpawn(const FIntVector& BedTile);
    // 重生位置：有效就回傳 true 並給出床旁格（床上方一格）；床被拆、換世界或 Grain 不同則失效並清掉
    bool ResolveBedSpawn(FGridPos& OutTile);
    bool bSleeping = false;
    bool TryStartSleep(AActor* Bed, bool bSilentIfDay = false);   // bSilentIfDay：白天不顯示「睡不著」（床的右鍵白天只設重生點）
    void WakeUp(const FString& Why, bool bSkipNight);
    void TickSleep(float DeltaTime);
    float SleepHpSnapshot = 0.f;
    TWeakObjectPtr<class USleepOverlayWidget> SleepOverlay;

    void ApplyCharacterSaveData(const FCharacterSaveData& Data);

    // 把目前執行期狀態（Hp/Mp/Level/Xp/Position/Inventory/State/ManaCurrents）
    // 寫回 OutData。OutData 的 Id/CharacterName 由呼叫方事先填好（這裡不改動）。
    void FillSaveData(FCharacterSaveData& OutData) const;

    // ── ICombatant ────────────────────────────────────────────────
    virtual FCharacterStats&       GetStats()       override { return Stats; }
    virtual const FCharacterStats& GetStats() const override { return Stats; }
    virtual ECreatureKind          GetCreatureKind() const override { return ECreatureKind::Player; }
    virtual bool                   IsHostile()       const override { return false; }
    virtual bool                   OccupiesTile(FGridPos Pos) const override;   // 身體方盒：寬 1 格、高 2 格（中心＝膠囊中心）
    virtual UElementalAuraComponent* GetAuraComp()   const override;
    virtual AActor*                AsActor()                override { return this; }
    virtual IElementalTarget*      AsElementalTarget()      override { return this; }
    virtual void                   ApplyFinalDamage(float FinalDmg) override;
    virtual float GetStatusDefensePenalty()   const override;
    virtual float GetStatusEnergyDefensePenalty() const override;
    virtual float GetStatusDamageTakenBonus() const override;
    virtual bool  IsInvincible()              const override;
    virtual float GetStatusAttackPenalty()    const override;
    virtual bool  HasBasicElemResistance()    const override;

    bool IsEnemy() const { return false; }

    // ── ICreature + ICombatant（同名 override 同時滿足兩介面）───────
    virtual int32    GetCreatureId() const override { return -1; }
    virtual FGridPos GetPosition()   const override;
    virtual float    GetHp()         const override { return CurrentHp; }
    virtual float    GetMaxHp()      const override;   // 基礎最大生命 ×(1−內傷的最大生命懲罰)（定義在 .cpp）
    virtual bool     IsAlive()       const override { return CurrentHp > 0.f; }

    // ── 傷害管線（B-3；ICombatant override）──────────────────────
    // TakePhysicalDamage：加 S-4 彈反/元素接觸 pre/post；其餘靠 FCombatResolver
    virtual void TakePhysicalDamage(float PhysAtk, const FCharacterStats* Atk = nullptr, AActor* Attacker = nullptr, const FAttackerInfo* AttackerInfo = nullptr) override;
    virtual void TakeEnergyDamage(float EnergyAtk, FName ManaTypeKey, const FCharacterStats* Atk = nullptr, const FAttackerInfo* AttackerInfo = nullptr) override;
    virtual void TakeElementalDamage(float ElemAtk, ESkillElementType Element, bool bEnergyDefenseApplies = false, const FCharacterStats* Atk = nullptr, const FAttackerInfo* AttackerInfo = nullptr) override;
    // 擊退（2026-12-24；docs/設定-擊退.md）：用角色移動掃掠位移，遇到碰撞就停下並算撞擊傷害
    virtual void ApplyKnockbackMotion(FVector2D Dir, float DistanceTiles, float DurationSec, float UpTiles) override;
    virtual bool IsSuperArmored() const override;

    // ── ISpellCasterHost（施法器解耦 步驟 1：全部委派給既有成員，行為不變）────────
    virtual AActor*      HostActor() override { return this; }
    virtual ICombatant&  HostCombatant() override { return *this; }
    virtual FVector      HostForward() const override { return GetActorForwardVector(); }
    virtual FVector      HostAimDir() const override;
    virtual float        HostAimPitchRad() const override;
    virtual FRotator     HostRotation() const override { return GetActorRotation(); }
    virtual int32        HostLevel() const override { return Level; }
    virtual bool         HostCannotUseMana() const override;
    virtual bool         HostTryConsumeMana(const TMap<FName, float>& CostByType, float TotalIfUnbound) override;
    virtual void         HostRefundMana(float Amount) override;
    virtual float        HostGetHp() const override { return CurrentHp; }
    virtual float        HostGetMp() const override { return CurrentMp; }
    virtual float        HostGetMaxMp() const override { return GetMaxMp(); }
    virtual float        HostGetManaOf(FName Key) const override
    {
        if (Key.IsNone()) return CurrentMp;
        for (const FManaSlot& S : ActiveManaSlots) if (S.ManaTypeKey == Key) return S.Current;
        return 0.f;   // 沒有這個能量類別的槽
    }
    virtual float        HostGetMaxHpBase() const override { return Stats.MaxHpBase; }
    virtual float        HostGetStamina() const override;
    virtual float        HostGetMaxStamina() const override;
    virtual void         HostRestoreStamina(float Amount) override;
    virtual void         HostOnSpellCast() override;
    virtual void         HostOnChant(bool bBegin, bool bSucceeded) override;
    virtual void         HostTakeSelfDamage(float Amount) override { TakeDirectDamage(Amount); }
    virtual void         HostTeleportTo(const FVector& WorldLoc, const FRotator& Rot) override { TeleportTo(WorldLoc, Rot); }
    virtual void         HostSetLocation(const FVector& WorldLoc) override { SetActorLocation(WorldLoc, false, nullptr, ETeleportType::TeleportPhysics); }   // 原 USpellCaster.cpp:925 的呼叫參數
    virtual FActionBus&  HostActionBus() override { return ActionBus; }
    virtual ESkillElementType HostWeaponElement() const override;
    virtual const UInventoryComponent* HostInventory() const override { return InventoryComp.Get(); }
    virtual UAbilitySystemComponent* HostAbilitySystem() const override { return GetAbilitySystemComponent(); }

    // ── IElementalTarget ──────────────────────────────────────────
    virtual int32 GetEntityId()              const override { return -1; }
    virtual FCharacterStats* GetStatsMutable() override { return &Stats; }   // 臨時強化用
    virtual void  TakeDirectDamage(float Amount)   override;
    virtual void  ApplyElementalAuraImmediate(ESkillElementType Elem, float Duration) override;

    // ── ISnapshottable ────────────────────────────────────────────
    virtual FEntitySnapshot TakeSnapshot()                              const override;
    virtual void            RestoreFromSnapshot(const FEntitySnapshot&)       override;

    // ── UE5 overrides ─────────────────────────────────────────────
    virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent,
        AController* EventInstigator, AActor* DamageCauser) override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaTime) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void Landed(const FHitResult& Hit) override;

private:
    void Move(const FInputActionValue& Value);
    void Look(const FInputActionValue& Value);
    void MoveForward(float Value);
    void MoveRight(float Value);
    void HandleSpellInput();

    // 環境傷害：站在 Fire/Lava tile 時每幀扣血
    void ApplyEnvironmentalDamage(float DeltaTime);

    // B-4: HP/MP 0.5s regen 計時器（對應設計文件「每 0.5 秒恢復一次」）
    void TickRegen();
    bool  IsHealingBlocked() const;
    float HealingMultiplier() const;   // 1 − 內傷的回血懲罰（2026-12-26）
    // 身體各部位是否泡在水裡（2026-12-26；docs/設定-身體部位.md §六）：頭→氧氣、軀幹→游泳、腿→涉水
    // （2026-12-26 起規則在共用的 USurvivalComponent；這三個旗標是每幀從組件複製過來的唯讀鏡像，涉水減速等舊程式還在讀）
    bool  bHeadInWater = false, bTorsoInWater = false, bLegsInWater = false;
    static constexpr float WadeSpeedMult = 0.8f;   // 涉水（只有腿在水裡）移速倍率【我補的，待確認】；軀幹也在水裡＝游泳，沿用水材質的黏滯（Stickyness 0.3＝×0.7）   // 飢餓期間回血無效（定義在 .cpp，避免標頭需要 USpecialStatusComponent 完整型別）
    FTimerHandle RegenTimerHandle;

    // S-4 防禦/彈反計時器（6 幀 @ 60fps ≈ 100ms）
    static constexpr float ParryWindowSec = 6.f / 60.f;
    bool bInParryWindow = false;
    // 空中按 X 的「快速墜落」算攻擊（下砸），這一次落地不算墜落傷害（2026-12-24 使用者決定）
    bool bFastFallAttack = false;
    // 擊退狀態（ApplyKnockbackMotion 設定，TickKnockback 推進）
    bool    bKnockActive  = false;
    FVector KnockDirWorld = FVector::ZeroVector;   // 世界座標水平方向（格座標 X→世界 X、格座標 Z→世界 Y）
    float   KnockDistance = 0.f;                   // 總位移（格）
    float   KnockDuration = 0.f;
    float   KnockElapsed  = 0.f;
    float   KnockDone     = 0.f;                   // 已換算過的位移（格）
    void    TickKnockback(float DeltaTime);
    void    ApplyMeleeKnockback(ICombatant* Target, float P, bool bInterrupts = false);   // bInterrupts：蓄力攻擊才會打斷對方施放中的技能
public:   // 擊殺回血（AEnemyManager）要呼叫
    virtual void RestoreHp(float Amount) override
    {
        if (CurrentHp <= 0.f) return;
        if (IsHealingBlocked()) return;   // 飢餓：所有回血無效
        CurrentHp = FMath::Min(GetMaxHp(), CurrentHp + FMath::Max(0.f, Amount) * HealingMultiplier());   // 內傷：回血效果 −50%
        OnHpChanged.Broadcast(CurrentHp);
    }
public:
    virtual USpecialStatusComponent* GetSpecialStatusComp() const override { return SpecialStatusComp; }
private:
    virtual bool IsNearDeathProtectionDisabled() const override;
    virtual bool HasMagneticItem() const override;
    virtual float GetEquipmentPhysicalDefense() const override;
    virtual float GetEquipmentPhysicalDefenseForPart(FName PartId, float YFrac) const override;   // 頭盔→頭、鎧甲→軀幹與臂、褲子→腿上半、鞋子→腿下半
    virtual FBodyBoxTile GetBodyBoxTile() const override;
    virtual FName GetBodyPostureId() const override;   // 滑鏟→Slide、蹲下→Crouch，其餘→Stand（翻滾、飛行、倒地待補）
    virtual float GetEffectiveMass() const override;
    // 法力上限＝基礎＋裝備 MP 加成（2026-12-25）
public:
    float GetMaxMp() const;   // HUD、SpellHostStats 也要讀
private:
    virtual float GetStatusHitRatePenalty() const override;
    virtual FVector2D GetKnockbackVelocity() const override
    {
        if (!bKnockActive) return FVector2D::ZeroVector;
        const float V = Knockback::SpeedTilesPerSec(KnockDistance, KnockDuration, KnockElapsed);
        return FVector2D(KnockDirWorld.X, KnockDirWorld.Y) * V;
    }
    virtual void CancelKnockbackMotion() override { bKnockActive = false; }
    FTimerHandle ParryWindowTimer;

    // S-2 攻擊蓄力狀態
    bool  bChargingAttack   = false;

    // 目前這次揮擊（放開 J 時登記；區間內由手骨球掃描判定）
    struct FSwing
    {
        bool        bActive      = false;
        bool        bWindowSeen  = false;     // 動畫有沒有進過判定區間（沒進過＝動畫沒加通知，退回舊判定）
        bool        bInWindow    = false;
        EAttackType Type         = EAttackType::Light;
        FName       ActionId;                 // 這次揮擊播的動作表動作（attack_light／attack_heavy／attack_air）；NAME_None＝舊的 Punch 單一動畫路線
        float       PhysAtk      = 0.f;
        float       ChargeRatio  = 0.f;       // 蓄力攻 0~1；輕攻 0
        float       Held         = 0.f;
        double      StartTime    = 0.0;
        FName       Bone;
        float       RadiusCm     = 0.f;
        bool        bHavePrev    = false;
        FVector     PrevPos      = FVector::ZeroVector;
        bool        bBlade       = false;     // true＝用手上武器的「握把→劍尖」線段判定；false＝手骨球（空手、弓槍盾工具等）
        FVector     PrevBase     = FVector::ZeroVector;
        FVector     PrevTip      = FVector::ZeroVector;
        TSet<TWeakObjectPtr<AActor>> HitActors;   // 同一次揮擊同一目標只算一次
    } Swing;
    // ── 身體轉向（第三人稱；2027-01-02）：角色 Actor 永遠等於鏡頭方向（玩法、攻擊、施法都看它），這裡只讓「網格的視覺朝向」與鏡頭脫鉤 ──
    // BodyYawOffset＝網格朝向相對 Actor 的角度（度，正＝偏右）。站著轉鏡頭：偏超過門檻才播原地轉身；走動時朝移動方向；攻擊、防禦、施法等一律面向鏡頭。
    struct FBodyTurn { bool bActive = false; FName Action; float DeltaDeg = 0.f; };   // 轉身動作：DeltaDeg＝動畫自帶的身體旋轉
    void  UpdateBodyTurn(float Dt);
    float BodyYawOffset = 0.f;
    float BodyLastActorYaw = 0.f;
    bool  bBodyHaveLastYaw = false;
    FBodyTurn BodyTurn;
    double BodyDiagLast = 0.0;
    FName  BodyDiagState;
    // 起步／煞停動作與衝刺前傾
    float LocoPeakSpeed = 0.f;     // 最近一段移動的最高水平速度（cm/s），停下來時用來分煞停種類
    float LocoPrevSpeed = 0.f;
    float LocoLean = 0.f;          // 目前前傾角（度，正＝向前）
    double LocoDiagLast = 0.0;
    float AttackChargeTimer = 0.f;
    static constexpr float LightAttackMaxCharge = 0.5f;   // < 此秒數 = 輕攻
    static constexpr float HeavyAttackMinCharge = 0.3f;   // J+U 重攻最小蓄力（待平衡）
    static constexpr float MaxChargeTime        = 2.0f;   // 蓄力上限（待平衡）

    // S-1 移動擴展
    static constexpr int32 MaxJumpCount = 2;
    int32 JumpCount = 0;
    EPlayerMovementState PreActionState = EPlayerMovementState::Grounded;
    FTimerHandle RollTimer;
    FTimerHandle SprintTimer;

    // ── 面板 / 偵錯按鍵處理 ──────────────────────────────────────
    // 2026-06-19 稽核：原本這裡還有 OnOpenInventory/OnOpenEquipment/OnOpenCharacterPanel
    // 透過 Enhanced Input 把 Z/X/C 也綁了一份，但只會印 GEngine 偵錯文字，跟
    // ASkillCreatorPlayerController 用 legacy BindKey 綁的同一批鍵（呼叫 HUD 真正開關
    // 面板）同時觸發——玩家按一次鍵同時看到面板開關又被洗一堆偵錯文字。已刪除這份重複
    // 綁定，Z/X/C 的真正行為統一由 PlayerController 端負責。
    void OnToggleCameraMode();
    void OnDebugTrace();
    void OnDebugSnapshotTake();
    void OnDebugSnapshotApply();
    void OnMine();
    void OnPlace();
    void OnMineReleased();
    void OnPlaceReleased();

    // 左鍵 Tap/Hold 雙軸分派（docs/plan-item-crafting-system.md §衝突3）：
    // 短按＝OnPrimaryTap（攻擊/道具），長按＝沿用 OnMine（採礦/道具）。
    // bIsConsumable 物品覆寫兩者，都變成使用道具；長按時用 rising-edge 防止每幀重複使用。
    void OnPrimaryTap();
public:
    // 施法器解耦的改前改後比對（docs/plan-spellcaster-decouple.md 步驟 0）：主控台輸入 SpellBaseline
    UFUNCTION(Exec) void SpellBaseline();
private:
    bool bMineWasPressed = false;
    void UseConsumable();
    // 食用（2026-12-25 你定）：固定 1 秒；期間可做不需要用手的動作（移動、跳躍、閃避等），
    // 用手的動作（採掘、放置、攻擊、防禦、再使用道具）被擋。吃的「動作」（動畫）之後加，時間固定 1 秒。
    // 進食規則已移到共用的 USurvivalComponent（玩家與 NPC 同一套）；bEating 是每幀從組件複製的鏡像，供「吃東西時手被占用」的判斷讀
    bool  bEating   = false;

    // 放置目標格是否被玩家/敵人佔據（對應 Main.cs:1654 OccupiedByEntity）
    bool IsTileOccupiedByEntity(const FIntVector& Pos) const;

    // ── 採掘狀態（對應 Godot PlayerController.cs MiningTarget/MiningProgress）──
    // 漸進式採掘：換目標重置進度；達到材質 Hardness 才真正摧毀中心格。
    TOptional<FIntVector> MiningTarget;
    float                 MiningProgress = 0.f;
    void CancelMining() { MiningTarget.Reset(); MiningProgress = 0.f; }

    // ── W-D：採集狀態（Entity 採集，固定 0.5s）────────────────────────────
    // 不同於採掘：對象是世界中的可採集 Actor（AWeedEntity 等），無材質硬度，固定時間。
    static constexpr float CollectFixedTime = 0.5f;
    TWeakObjectPtr<AActor> CollectTarget;
    FPlantRef              CollectPlant;   // 雜草／採集植物改成 ISM 實例（UPlantSubsystem），用句柄而不是 Actor
    float                  CollectProgress = 0.f;
    void CancelCollect() { CollectTarget.Reset(); CollectPlant = FPlantRef(); CollectProgress = 0.f; }

    // ── W-G：雜草 random tick（MC 機制，每 GameTick 對 loaded chunk 取樣）──
    // 避免依賴 AVoxelWorldActor → AWeedEntity（循環依賴 VoxelWorld→Runtime），
    // 改放在 Runtime 層的角色 Tick 裡統一執行。
    void TickWeedGrowth(float DeltaTime);

    UFUNCTION()
    void OnWeedDestroyed(AActor* DestroyedActor);

    float WeedTickAccum = 0.f;
    TSet<FIntVector> ActiveWeedTiles;  // 已存在雜草的 tile，防重複

    // ── 放置節流狀態（對應 Godot Main.cs _placeCooldown/_rightWasPressed）──
    float PlaceCooldown          = 0.f;
    bool  bRightMouseWasPressed  = false;

    // Space 長按大跳（plan-player-actions.md §B）
    void OnJumpStarted();
    void OnJumpReleased();
    float JumpPressedTime = -1.f;

    // S-1：根據 MovementState 設定對應速度
    void ApplyMovementState();

    // F1/F2/F4 開發者工具（對應 Godot TogglePaint/DebugCoord/DebugSurvival）
    bool bDebugPaintEnabled    = false;
    bool bDebugCoordEnabled    = false;
    bool bDebugSurvivalEnabled = false;
    void OnDebugPaint();
    void OnDebugCoord();
    void OnDebugSurvival();

    // ── 角色動畫（AnimationSingleNode，BeginPlay 載入；資產不存在時靜默忽略）──────
    UPROPERTY() TObjectPtr<UAnimSequence> Anim_Walk;
    UPROPERTY() TObjectPtr<UAnimSequence> Anim_Run;
    UPROPERTY() TObjectPtr<UAnimSequence> Anim_FastRun;
    UPROPERTY() TObjectPtr<UAnimSequence> Anim_Punch;
    void ApplyLocomotionAnim();

    UPROPERTY() TObjectPtr<AVoxelWorldActor>    CachedVoxelWorld;
    UPROPERTY() TObjectPtr<AEnemyManager>       CachedEnemyMgr;

    // UI-2: 供 UInputSettingsWidget 讀取以實現鍵位重綁
    UPROPERTY() TObjectPtr<class UInputMappingContext> DefaultIMC;

    // 互動系統（docs/plan-item-crafting-system.md §五）：每幀 Tick 更新，OnPlace() 互動優先判定使用
    UPROPERTY() TWeakObjectPtr<AActor> CachedInteractable;
    void UpdateInteractableTrace();

    // 採掘高亮（2026-06-23 修正）：算出這次按下去真正會被摧毀的整個 tile 集合（中心格
    // 放在 [0]），對應 Godot Main.cs:2935 ComputeHighlightTiles()。空陣列＝不顯示高亮
    // （不可挖/工具等級不足/超出採礦範圍/滑鼠在熱鍵欄上時皆回傳空，原版 UE5 完全沒做
    // 這些過濾，只要 raycast 打到東西就一律顯示）。
    TArray<FGridPos> ComputeHighlightTiles() const;
    // ComputeHighlightTiles 的附帶結果：true＝手上的採集力不夠，高亮畫紅色
    mutable bool bHighlightBlocked = false;

    // 眷屬空間（2027-01-02；docs/plan-生物捕捉系統.md §七）：捕到的 NPC、獸、小生物；預設容量 100；存檔 CompanionSpaceData
public:   // UCaptureSubsystem 要讀寫（雲端寫成 private 沒編過）
    Companion::FSpace CompanionSpace;
private:
    // 沿準心丟出捕捉道具（UseConsumable 呼叫）；成功丟出回 true（已消耗一個）
    bool ThrowCaptureDevice(int32 HotbarIdx, EItemId ItemId);

    // 採掘（2027-01-02；docs/plan-採掘系統.md）：評估這次採掘、除錯、進度色塊資料
    bool EvaluateMineAt(const FIntVector& Center, MiningAdapter::FMineEval& Out) const;
    struct FMineVisual
    {
        bool bActive = false, bBlocked = false;
        float Progress = 0.f;      // 0～1
        float Orange = 0.f;        // 0＝青色（匹配最高）、1＝橘色（匹配低）
        uint8 Kind = 1;            // Mining::ShapeKind
        FIntVector MinCell = FIntVector::ZeroValue, MaxCell = FIntVector::ZeroValue;
        FName HintId;              // 變橘或變紅時的提示訊息 Id（mine_slow／mine_blocked；事件播報）
        FString HintArg;           // 提示的參數（材質名稱或匹配百分比）
    };
    mutable FMineVisual MineVisual;
    int32 MiningKey = 0;           // 工具／形狀／大小改變就重置進度
    int32 LastMineHintKey = 0;     // 上一次發出的採掘提示（內容或目標改變才再發）

public:
    void DumpMiningTarget() const;   // console：Mining.Dump
};
