#include "ASkillCreatorCharacter.h"
#include "DiagLog.h"
#include "StutterNote.h"
#include "UEmotionComponent.h"
#include "UHeldItemComponent.h"
#include "UCharacterAnimInstance.h"
#include "HAL/IConsoleManager.h"
#include "EmotionHooks.h"
#include "ActivityHooks.h"
#include "UWeatherSubsystem.h"
#include "CelestialFx.h"
#include "AbilitySystemComponent.h"
#include "SkillCreatorAttributeSet.h"
#include "APhysicalItemActor.h"
#include "ADebrisActor.h"
#include "UTerrainImpactSubsystem.h"
#include "TerrainFracture.h"
#include "Phenomenon.h"
#include "FCombatResolver.h"
#include "UCombatantRegistrySubsystem.h"
#include "UCharacterStateComponent.h"
#include "UElementalAuraComponent.h"
#include "USpecialStatusComponent.h"
#include "Phenomenon.h"
#include "DropTable.h"
#include "UPhenomenonSubsystem.h"
#include "AMirrorImageActor.h"
#include "GearData.h"
#include "AbnormalStatusEffects.h"
#include "USpellCaster.h"
#include "UInventoryComponent.h"
#include "USurvivalComponent.h"
#include "SpellBaseline.h"
#include "UEquipmentComponent.h"
#include "UCombatStateSubsystem.h"
#include "UGameClockSubsystem.h"
#include "AVoxelWorldActor.h"
#include "UEffectPlayer.h"
#include "NiagaraComponent.h"
#include "EffectIds.h"
#include "Engine/DirectionalLight.h"
#include "Components/LightComponent.h"
#include "TileWorld3D.h"
#include "AEnemyManager.h"
#include "ExecutionContext.h"
#include "USnapshotManager.h"
#include "AEnemy.h"
#include "ABeastCharacter.h"
#include "ANPCCharacter.h"
#include "GridPos.h"
#include "UDroppedItemManager.h"
#include "UEquipmentComponent.h"
#include "ItemRegistry.h"
#include "ItemData.h"
#include "EquipmentSlot.h"
#include "WorldScale.h"
#include "ImpactDamage.h"
#include "CharacterSaveData.h"
#include "AFloatingDamageActor.h"
#include "SpellSaveSystem.h"
#include "ASkillCreatorHUD.h"
#include "PlacementShape.h"
#include "PlacementValidator.h"
#include "PlacedObjectRegistry.h"
#include "PlacedUnit.h"
#include "Kismet/GameplayStatics.h"
#include "MaterialRegistry.h"
// 移動診斷用狀態（放在 .cpp，避免改動 UCLASS 標頭）
static double GLastMoveInputTime = 0.0, GLastMoveDiagTime = 0.0;
static FVector2D GLastMoveAxis = FVector2D::ZeroVector;
static int32 GMoveStarted = 0, GMoveCompleted = 0, GMoveCanceled = 0;
#include "IInteractable.h"
#include "ICollectible.h"
#include "AWeedEntity.h"
#include "AWorldUnit.h"
#include "AForageEntity.h"
#include "UPlantSubsystem.h"
#include "UWalletComponent.h"
#include "UQuestSubsystem.h"
#include "USleepOverlayWidget.h"
#include "ASkillCreatorGameMode.h"
#include "UGameClockSubsystem.h"
#include "BroadcastHooks.h"
#include "UCaptureSubsystem.h"
#include "Engine/Engine.h"
#include "Currency.h"
#include "ForageDef.h"
#include "Engine/OverlapResult.h"
#include "UPotionBagComponent.h"
#include "UMapComponent.h"
#include "UAfterimageFXComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "UGameAssetRegistry.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "DrawDebugHelpers.h"
#include "InputTriggers.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/PlayerController.h"
#include "Math/RotationMatrix.h"
#include "InputCoreTypes.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Components/PrimitiveComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputActionValue.h"
#include "InputModifiers.h"

ASkillCreatorCharacter::ASkillCreatorCharacter()
{
    PrimaryActorTick.bCanEverTick = true;

    // 碰撞膠囊：依 WorldScale 尺度，改 TileSizeCm 自動跟進
    GetCapsuleComponent()->InitCapsuleSize(
        WorldScale::CapsuleRadius,
        WorldScale::CapsuleHalfHeight
    );

    // 移動速度：依 WorldScale 尺度
    GetCharacterMovement()->MaxWalkSpeed  = WorldScale::WalkSpeedCm;
    GetCharacterMovement()->JumpZVelocity = WorldScale::JumpZVelocityCm;
    GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
    // GravityScale 縮放：使「3 tile 跳躍高度」在任意 GrainCurrent 下保持一致（tile 單位）。
    // 不設定 → Grain=16 時有效重力過強，跳躍高度僅 4 cm（物理公式：h = v²/2g）。
    GetCharacterMovement()->GravityScale  = WorldScale::GravityScaleMult;

    // ACharacter 預設 Mesh Z = -88cm；修正為我們的 CapsuleHalfHeight（-100cm @ Grain=16）
    GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -WorldScale::CapsuleHalfHeight));

    // GAS-1：掛載 ASC + AttributeSet（單機，不複製）
    AbilitySystemComp = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComp"));
    AbilitySystemComp->SetIsReplicated(false);
    Attrs = CreateDefaultSubobject<USkillCreatorAttributeSet>(TEXT("AttributeSet"));
    // 網格朝向（2026-12-27 使用者回報「玩家一直朝右」）：我推算過 -180 度，實測朝左；使用者要求再順時針轉 90 度，
    // 所以改成 -90 度。注意 -90 度正是 ACharacter 的預設值，但先前「朝右」的回報當時的條件（鏡頭模式）我沒記錄，
    // 兩次觀察互相對不上，所以這個值仍以下一次實測為準，不要再用推算改。
    // 角色 Actor 本身已跟控制器 Yaw 轉（bUseControllerRotationYaw，見 SetCameraMode），所以網格朝前＝朝鏡頭方向。
    GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
    GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);

    // 鏡頭 rig：臂長與偏移依 WorldScale 尺度
    SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
    SpringArm->SetupAttachment(RootComponent);
    SpringArm->TargetArmLength         = WorldScale::CameraArmLength;
    SpringArm->bUsePawnControlRotation = true;
    SpringArm->SetRelativeLocation(FVector(0.f, 0.f, WorldScale::CameraArmZOffset));

    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
    Camera->bUsePawnControlRotation = false;
    Camera->FieldOfView = 70.f;

    bUseControllerRotationYaw   = true;
    bUseControllerRotationPitch = false;
    bUseControllerRotationRoll  = false;

    StateComp          = CreateDefaultSubobject<UCharacterStateComponent>(TEXT("StateComp"));
    EmotionComp        = CreateDefaultSubobject<UEmotionComponent>(TEXT("EmotionComp"));
    HeldItemComp       = CreateDefaultSubobject<UHeldItemComponent>(TEXT("HeldItemComp"));
    EmotionComp->bPlayerControlled = true;   // 玩家失控時間較短（有緩衝）
    AuraComp           = CreateDefaultSubobject<UElementalAuraComponent>(TEXT("AuraComp"));
    SpecialStatusComp  = CreateDefaultSubobject<USpecialStatusComponent>(TEXT("SpecialStatusComp"));
    SpellCasterComp    = CreateDefaultSubobject<USpellCaster>(TEXT("SpellCasterComp"));
    InventoryComp   = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComp"));
    WalletComp      = CreateDefaultSubobject<UWalletComponent>(TEXT("WalletComp"));
    SurvivalComp    = CreateDefaultSubobject<USurvivalComponent>(TEXT("SurvivalComp"));
    EquipmentComp   = CreateDefaultSubobject<UEquipmentComponent>(TEXT("EquipmentComp"));
    PotionBagComp   = CreateDefaultSubobject<UPotionBagComponent>(TEXT("PotionBagComp"));
    MapComp         = CreateDefaultSubobject<UMapComponent>(TEXT("MapComp"));
    AfterimageComp  = CreateDefaultSubobject<UAfterimageFXComponent>(TEXT("AfterimageComp"));
}

UAbilitySystemComponent* ASkillCreatorCharacter::GetAbilitySystemComponent() const
{
    return AbilitySystemComp;
}

void ASkillCreatorCharacter::BeginPlay()
{
    Super::BeginPlay();

    // ── [FloatDiag] 出生點浮空方塊診斷（2026-12-27）：出生後 3、8、20 秒各列一次玩家周圍 40 格內
    //    所有「可見、帶網格」的元件（類別、Actor 名、網格、座標、與玩家的距離與高度差、可見性），
    //    一次寫齊所有候選（敵人 Cube／NPC／實體物品／掉落碎片／Fixture／高亮方塊／RMC 本體）。
    //    用法：grep "\[FloatDiag\]" SkillCreatorUE5.log；證實原因並修好後再評估移除。
    if (IsLocallyControlled())
    {
        for (const float Delay : {3.f, 8.f, 20.f})
        {
            FTimerHandle H;
            GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, Delay]()
            {
                const FVector P = GetActorLocation();
                const float R = WorldScale::Units(40.f) * WorldScale::TileSizeCm;
                SC_DIAG(FloatDiag, Warn, TEXT("t=%.0fs Player=(%.0f,%.0f,%.0f)公分＝(%.2f,%.2f,%.2f)格 Radius=%.0f公分＝%.1f格（UE 世界座標：X 東西、Y 南北、Z 高度；1 格＝100 公分）"),
                    Delay, P.X, P.Y, P.Z, P.X / 100.f, P.Y / 100.f, P.Z / 100.f, R, R / 100.f);
                int32 N = 0;
                for (TActorIterator<AActor> It(GetWorld()); It; ++It)
                {
                    AActor* A = *It;
                    if (!A || A == this) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::BeginPlay", "A_A_this"); continue; }
                    TInlineComponentArray<UPrimitiveComponent*> Comps; A->GetComponents(Comps);
                    for (UPrimitiveComponent* C : Comps)
                    {
                        if (!C || !C->IsVisible() || C->bHiddenInGame) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::BeginPlay", "C_C_IsVisible_C_bHiddenInGame"); continue; }
                        const FVector L = C->GetComponentLocation();
                        if (FVector::Dist(L, P) > R) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::BeginPlay", "FVector_Dist_L_P_R"); continue; }
                        const FString MeshName = Cast<UStaticMeshComponent>(C) && Cast<UStaticMeshComponent>(C)->GetStaticMesh()
                            ? Cast<UStaticMeshComponent>(C)->GetStaticMesh()->GetPathName() : TEXT("-");
                        if (MeshName == TEXT("-") && !Cast<USkeletalMeshComponent>(C)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::BeginPlay", "MeshName_TEXT_Cast_USkeletalMeshComponent_C"); continue; }
                        SC_DIAG(FloatDiag, Warn, TEXT("  %s / %s / %s mesh=%s loc=(%.0f,%.0f,%.0f)公分＝(%.2f,%.2f,%.2f)格 dist=%.0f公分＝%.2f格 dZ=%.0f公分＝%.2f格 scale=%s"),
                            *A->GetClass()->GetName(), *A->GetName(), *C->GetName(), *MeshName,
                            L.X, L.Y, L.Z, L.X / 100.f, L.Y / 100.f, L.Z / 100.f,
                            FVector::Dist(L, P), FVector::Dist(L, P) / 100.f, L.Z - P.Z, (L.Z - P.Z) / 100.f, *C->GetComponentScale().ToString());
                        ++N;
                    }
                }
                SC_DIAG(FloatDiag, Warn, TEXT("t=%.0fs 共列出 %d 個帶網格元件"), Delay, N);
            }), Delay, false);
        }
    }

    // ── 角色 Mesh + 動畫序列（資產不存在時靜默失敗，等 import_assets.py 執行後生效）──────
    // 先查素材登記表（docs/plan-asset-registry.md AR-E）；查不到才退回舊的寫死路徑
    const UGameAssetRegistry* AssetReg = UGameAssetRegistry::Get();
    USkeletalMesh* SKM = AssetReg ? AssetReg->ResolvePlayerMesh() : nullptr;
    if (!SKM) SKM = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Player/SK_Player.SK_Player"));
    if (SKM)
    {
        GetMesh()->SetSkeletalMesh(SKM);
        GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    }
    auto LoadPlayerAnim = [AssetReg](const TCHAR* Key, const TCHAR* FallbackPath) -> UAnimSequence*
    {
        UAnimSequence* A = AssetReg ? AssetReg->ResolvePlayerAnim(FName(Key)) : nullptr;
        return A ? A : LoadObject<UAnimSequence>(nullptr, FallbackPath);
    };
    Anim_Walk    = LoadPlayerAnim(TEXT("Walk"),    TEXT("/Game/Characters/Player/Anim/AS_Walk.AS_Walk"));
    Anim_Run     = LoadPlayerAnim(TEXT("Run"),     TEXT("/Game/Characters/Player/Anim/AS_Run.AS_Run"));
    Anim_FastRun = LoadPlayerAnim(TEXT("FastRun"), TEXT("/Game/Characters/Player/Anim/AS_FastRun.AS_FastRun"));
    Anim_Punch   = LoadPlayerAnim(TEXT("Punch"),   TEXT("/Game/Characters/Player/Anim/AS_Punch.AS_Punch"));
    // 路線 C（2026-12-31）：有動畫藍圖（scripts/create_player_abp.py 建殼、docs/動作/動畫藍圖做法.md 做圖）就改用動畫藍圖；沒有就維持舊的單一動畫模式，遊戲照常
    if (SKM)
        if (UClass* AbpClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Player/ABP_Player.ABP_Player_C")))
        {
            GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
            GetMesh()->SetAnimInstanceClass(AbpClass);
            bUsingAnimBP = true;
            SC_DIAG(Anim, Info, TEXT("使用動畫藍圖 ABP_Player"));
        }
    ApplyLocomotionAnim();

    if (SpecialStatusComp) SpecialStatusComp->SetOwnerTarget(this);
    if (SurvivalComp)
    {
        SurvivalComp->Bind(this, [this](float Dmg) { TakeDirectDamage(Dmg); });
        SurvivalComp->OnFoodMp = [this](float Mp)
        {
            if (ActiveManaSlots.Num() > 0)
                ActiveManaSlots[0].Current = FMath::Min(ActiveManaSlots[0].Max, ActiveManaSlots[0].Current + Mp);
        };
        SurvivalComp->OnEatInterrupted = [this](const TCHAR* Why)
        {
            BroadcastHooks::Send1(this, TEXT("eat_interrupted"), TEXT("why"), FString(Why));   // 事件播報：系統提示
        };
    }
    CurrentHp = Stats.MaxHpBase;
    CurrentMp = Stats.MaxMpBase;

    // W-6: 初始化預設法力插槽（"gui_dao" = 主法力池，對應 Godot Mp）
    ActiveManaSlots.Reset();
    ActiveManaSlots.Add(FManaSlot(TEXT("gui_dao"), Stats.MaxMpBase, Stats.MpRegenRate));

    RebindWorldSystems();
    SetCameraMode(CameraMode);  // 套用初始模式的 ArmLength / CameraLag / 旋轉設定

    // T-01: 清除跨 PIE session 殘留的全域狀態
    USpellCaster::GetSharedGlobalState()->Reset();

    // B-4: HP/MP 每 0.5s 一跳的 regen 計時器（對應設計文件「每 0.5 秒恢復的量」）
    // 速率單位為「/秒」（Godot CharacterStats.cs），所以每跳應用 rate * 0.5f
    GetWorldTimerManager().SetTimer(RegenTimerHandle, this,
        &ASkillCreatorCharacter::TickRegen, 0.5f, /*bLoop=*/true);

    if (UCombatantRegistrySubsystem* Reg = GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>())
        Reg->Register(this);
}

void ASkillCreatorCharacter::EndPlay(EEndPlayReason::Type Reason)
{
    if (UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr)
        Reg->Unregister(this);
    Super::EndPlay(Reason);
}

void ASkillCreatorCharacter::RebindWorldSystems()
{
    CachedVoxelWorld = AVoxelWorldActor::FindInWorld(GetWorld());

    // 採掘框／進度色塊：登記表兩個 Id（mine_frame、mine_progress）都有材質才改用特效播放器畫（正式版看得到）；
    // 否則保持 VoxelWorld 原本的 DrawDebug 線框。診斷：[EffectPlayer] 開頭的 log。
    if (CachedVoxelWorld)
    {
        UEffectPlayer* Player = UEffectPlayer::Get(this);
        const bool bFrameMat = Player && Player->HasMaterial(FName(EffectId::MineFrame));
        const bool bFillMat = Player && Player->HasMaterial(FName(EffectId::MineProgress));
        SC_DIAG(EffectPlayer, Info, TEXT("採掘特效：播放器=%d 框材質=%d 色塊材質=%d → %s"), Player != nullptr, bFrameMat, bFillMat, (bFrameMat && bFillMat) ? TEXT("用特效播放器") : TEXT("退回 DrawDebug"));
        if (!(bFrameMat && bFillMat))
            CachedVoxelWorld->MineShapeDrawer = nullptr;
        else
        {
            TWeakObjectPtr<ASkillCreatorCharacter> Weak(this);
            CachedVoxelWorld->MineShapeDrawer = [Weak](uint8 Kind, const FVector& Center, const FVector& Extent, const FColor& Color, float Progress, bool bFrame)
            {
                UEffectPlayer* Pl = UEffectPlayer::Get(Weak.Get());
                if (!Pl) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::RebindWorldSystems", false, "Pl", TEXT("")); return; }
                UEffectPlayer::FShapeParams P;
                P.Shape = Kind == 2 ? UEffectPlayer::EShape::Sphere : (Kind == 3 ? UEffectPlayer::EShape::Cylinder : UEffectPlayer::EShape::Box);
                P.Center = Center; P.Extent = Extent; P.Tint = FLinearColor::FromSRGBColor(Color);
                P.Fill = Progress; P.bFrame = bFrame;
                P.EdgeThicknessCm = FMath::Max(0.6f, WorldScale::TileSizeCm * 0.18f);   // 邊粗隨 Grain（一格 tile 的約 18%）；至少 0.6 公分
                Pl->ShowShape(FName(bFrame ? EffectId::MineFrame : EffectId::MineProgress), P);
            };
        }
    }

    // 快取 EnemyManager（關卡可能手動放置或由 GameMode 自動生成）
    CachedEnemyMgr = nullptr;
    for (TActorIterator<AEnemyManager> It(GetWorld()); It; ++It)
    { CachedEnemyMgr = *It; break; }

    // 綁定採掘掉落回呼（從 SkillCreatorRuntime 側接入，避免循環依賴）
    if (CachedVoxelWorld)
    if (FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld())
    {
        TWeakObjectPtr<UWorld>            WeakWorld(GetWorld());
        TWeakObjectPtr<AVoxelWorldActor>  WeakVoxelWorld(CachedVoxelWorld);
        // W-C：樹木倒塌狀態旗標（lambda 共享，防止 BFS→DestroyTile 遞迴觸發二次 BFS）
        TSharedPtr<bool> bInTreeCollapse = MakeShared<bool>(false);

        TW->OnTileDestroyed = [WeakWorld, WeakVoxelWorld, bInTreeCollapse]
            (int32 x, int32 y, int32 z, EMaterialType OldMat, EDestroyReason Reason)
        {
            UWorld* W = WeakWorld.Get();
            if (!W) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::RebindWorldSystems", false, "W", TEXT("")); return; }
            // 特效：方塊破壞碎屑（world_particles；整批挖掘時限流，每 0.12 秒最多一次；位置＝被破壞的格；2027-01-02）
            if (AVoxelWorldActor* FxVW = WeakVoxelWorld.Get())
                if (FTileWorld3D* FxTW = FxVW->GetTileWorld())
                {
                    static double LastTileFx = 0.0;
                    const double FxNow = FPlatformTime::Seconds();
                    if (FxNow - LastTileFx > 0.12)
                    {
                        LastTileFx = FxNow;
                        UEffectPlayer::PlayAt(W, FName(EffectId::WorldParticles), WorldScale::TileToWorld(x, y, z, FxTW->Height));
                    }
                }
            // 任務：挖掘事件（Gather 目標；只算採掘，不算爆炸等）
            if (Reason == EDestroyReason::Mining || Reason == EDestroyReason::ShapeMining)
                if (UQuestSubsystem* QS = UQuestSubsystem::Get(W))
                    if (const UEnum* E = StaticEnum<EMaterialType>()) QS->NotifyGather(FName(*E->GetNameStringByValue(static_cast<int64>(OldMat))));

            // K-5：任何方式摧毀的格子都要通知 Registry（不限完美移除路徑），
            // 對應 Godot Main.cs:404-407 全域 OnTileDestroyed → NotifyDestroyed
            if (AVoxelWorldActor* VW = WeakVoxelWorld.Get())
            {
                VW->GetPlacedRegistry().NotifyDestroyed(FIntVector(x, y, z));
                // W-E：Grass tile 被挖掉，露出正下方的 Dirt_Dry → 開始 180s 回復計時
                if (OldMat == EMaterialType::Grass)
                    VW->NotifyDirtExposed(FIntVector(x, y + 1, z));  // UE5 Y 增大=向下，+1 是正下方
            }

            auto* DropMgr = W->GetSubsystem<UDroppedItemManager>();
            if (!DropMgr) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::RebindWorldSystems", false, "DropMgr", TEXT("")); return; }

            // W-C：採掘樹幹 → BFS 連帶崩塌整棵樹（純 tile 設計，無 TreeActor）
            if (OldMat == EMaterialType::Wood && Reason == EDestroyReason::Mining && !(*bInTreeCollapse))
            {
                if (AVoxelWorldActor* VW = WeakVoxelWorld.Get())
                {
                    if (FTileWorld3D* TileWorld = VW->GetTileWorld())
                    {
                        *bInTreeCollapse = true;

                        // BFS：Root 已是 Air，從 6 方向鄰居找連通 Wood/Leaves
                        TQueue<FIntVector>  BFSQueue;
                        TSet<FIntVector>    Visited;
                        const FIntVector    Root(x, y, z);
                        Visited.Add(Root);

                        static const FIntVector Dirs6[] = {
                            {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}
                        };
                        for (const FIntVector& D : Dirs6)
                        {
                            FIntVector N = Root + D;
                            EMaterialType NM = TileWorld->GetTile(N.X, N.Y, N.Z);
                            if ((NM == EMaterialType::Wood || NM == EMaterialType::Leaves) && !Visited.Contains(N))
                            { Visited.Add(N); BFSQueue.Enqueue(N); }
                        }

                        TArray<FIntVector> ToRemove;
                        while (!BFSQueue.IsEmpty())
                        {
                            FIntVector Cur; BFSQueue.Dequeue(Cur);
                            ToRemove.Add(Cur);
                            for (const FIntVector& D : Dirs6)
                            {
                                FIntVector N = Cur + D;
                                if (Visited.Contains(N)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::RebindWorldSystems", "Visited_Contains_N"); continue; }
                                EMaterialType NM = TileWorld->GetTile(N.X, N.Y, N.Z);
                                if (NM == EMaterialType::Wood || NM == EMaterialType::Leaves)
                                { Visited.Add(N); BFSQueue.Enqueue(N); }
                            }
                        }

                        // DestroyTile 觸發遞迴 OnTileDestroyed → bInTreeCollapse=true → 走一般掉落路徑
                        for (const FIntVector& T : ToRemove)
                            TileWorld->DestroyTile(T.X, T.Y, T.Z, EDestroyReason::Mining);

                        *bInTreeCollapse = false;

                        // 原始採掘格補掉落（本次 callback 不走下方一般路徑）
                        DropMgr->SpawnForReason(x, y, z, OldMat, Reason);
                        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::RebindWorldSystems", "FTileWorld3D_TileWorld_VW_GetTileWorld");
                        return;
                    }
                }
            }

            // 一般掉落路徑（非樹木倒塌，或樹木倒塌期間的遞迴呼叫）
            DropMgr->SpawnForReason(x, y, z, OldMat, Reason);
        };

        // D-3：爆炸聚合回呼 → 按材質批次 spawn ADebrisActor
        TW->OnExplodeComplete = [WeakWorld](FIntVector Center,
                                             const TMap<EMaterialType, int32>& DestroyedByMat)
        {
            UWorld* W = WeakWorld.Get();
            if (!W) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::RebindWorldSystems", false, "W", TEXT("")); return; }
            auto* DropMgr = W->GetSubsystem<UDroppedItemManager>();
            if (!DropMgr) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::RebindWorldSystems", false, "DropMgr", TEXT("")); return; }

            FDebrisParams P;
            P.Reason    = EDestroyReason::Explosion;
            P.Intensity = 1.f;  // 未來由技能強度傳入
            for (const auto& Pair : DestroyedByMat)
                DropMgr->SpawnDebris(Center, Pair.Key, Pair.Value, P);
        };
    }
}

void ASkillCreatorCharacter::FillSaveData(FCharacterSaveData& OutData) const
{
    OutData.Level    = Level;
    OutData.Xp       = Xp;
    OutData.CurrentHp = IsAlive() ? CurrentHp : Stats.MaxHpBase;  // D-1: 死亡時存 MaxHp，不存 0
    OutData.CurrentMp = CurrentMp;

    FGridPos Pos = GetPosition();
    OutData.TilePosition = FIntVector(Pos.X, Pos.Y, Pos.Z);
    OutData.TileGrain    = WorldScale::GrainCurrent;
    OutData.bHasBedSpawn = bHasBedSpawn;
    OutData.BedSpawnTile = BedSpawnTile;
    OutData.BedSpawnWorldId = BedSpawnWorldId;
    OutData.CompanionSpaceData = UTF8_TO_TCHAR(Companion::Serialize(CompanionSpace).c_str());   // 眷屬空間（2027-01-02）
    OutData.BedSpawnGrain = WorldScale::GrainCurrent;

    if (InventoryComp)
    {
        OutData.InventorySlots = InventoryComp->Slots;
        if (WalletComp) WalletComp->FillSave(OutData.WalletCounts);
        if (UQuestSubsystem* QS = UQuestSubsystem::Get(this)) QS->FillSave(OutData.QuestStates);
        OutData.OffhandSlot    = InventoryComp->OffhandSlot;
    }

    if (StateComp)
    {
        OutData.Stamina      = StateComp->Stamina;
        OutData.MentalEnergy = StateComp->MentalEnergy;
        OutData.Mood         = StateComp->Mood;
    }

    OutData.ManaCurrents.Empty();
    for (const FManaSlot& Slot : ActiveManaSlots)
        OutData.ManaCurrents.Add(Slot.ManaTypeKey, Slot.Current);

    if (SpellCasterComp)
        OutData.SpellGroupJson = FSpellSaveSystem::SaveGroupToString(SpellCasterComp->SpellGroups);
}

// ── 床的重生點 ──────────────────────────────────────────────────────────────
void ASkillCreatorCharacter::SetBedSpawn(const FIntVector& BedTile)
{
    bHasBedSpawn = true;
    BedSpawnTile = BedTile;
    BedSpawnWorldId = FString();
    if (const ASkillCreatorGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASkillCreatorGameMode>() : nullptr)
        BedSpawnWorldId = GM->GetCurrentWorldSave().Id;
    BroadcastHooks::Send(this, TEXT("respawn_set"));
}

bool ASkillCreatorCharacter::ResolveBedSpawn(FGridPos& OutTile)
{
    if (!bHasBedSpawn) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ResolveBedSpawn", false, "bHasBedSpawn", TEXT("")); return false; }
    const ASkillCreatorGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASkillCreatorGameMode>() : nullptr;
    FTileWorld3D* TW = CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld() : nullptr;
    const bool bSameWorld = GM && !BedSpawnWorldId.IsEmpty() && GM->GetCurrentWorldSave().Id == BedSpawnWorldId;
    // 床還在嗎（床是 Fixture 格）；不在就失效
    if (!bSameWorld || !TW || TW->GetTile(BedSpawnTile.X, BedSpawnTile.Y, BedSpawnTile.Z) != EMaterialType::Fixture)
    {
        bHasBedSpawn = false;
        BroadcastHooks::Send(this, TEXT("respawn_bed_missing"));
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::ResolveBedSpawn", "bSameWorld_TW_TW_GetTile_BedSpawnTile_X_BedSpawnTile_Y_B");
        return false;
    }
    OutTile = FGridPos(BedSpawnTile.X, BedSpawnTile.Y - 1, BedSpawnTile.Z);   // UE5 的 Y 增大＝向下，所以 −1 是床上方一格
    return true;
}

// ── 睡眠 ───────────────────────────────────────────────────────────────────
bool ASkillCreatorCharacter::TryStartSleep(AActor* Bed, bool bSilentIfDay)
{
    if (bSleeping || !IsAlive() || !GetWorld()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TryStartSleep", false, "bSleeping_IsAlive_GetWorld", TEXT("")); return false; }
    UGameClockSubsystem* Clock = GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UGameClockSubsystem>() : nullptr;
    if (!Clock) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TryStartSleep", false, "Clock", TEXT("")); return false; }
    if (Clock->IsDay())
    {
        if (!bSilentIfDay) BroadcastHooks::Send(this, TEXT("sleep_daytime"));
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TryStartSleep", "Clock_IsDay");
        return false;
    }
    // 附近有敵人睡不著（20 格內）
    for (TActorIterator<AEnemy> It(GetWorld()); It; ++It)
        if (It->IsAlive() && static_cast<float>(It->GetPosition().EuclideanDistance(GetPosition())) <= WorldScale::Units(20.f))
        {
            BroadcastHooks::Send(this, TEXT("sleep_enemy_near"));
            SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TryStartSleep", "It_IsAlive_static_cast_float_It_GetPosition_EuclideanDis");
            return false;
        }
    bSleeping = true;
    SleepHpSnapshot = CurrentHp;
    Clock->TimeScale = UGameClockSubsystem::SleepTimeScale;
    GetCharacterMovement()->DisableMovement();
    PlayAction(TEXT("sleep"));
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        USleepOverlayWidget* W = CreateWidget<USleepOverlayWidget>(PC, USleepOverlayWidget::StaticClass());
        if (W) { W->AddToViewport(70); SleepOverlay = W; }
    }
    return true;
}

void ASkillCreatorCharacter::WakeUp(const FString& Why, bool bSkipNight)
{
    if (!bSleeping) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::WakeUp", false, "bSleeping", TEXT("")); return; }
    bSleeping = false;
    if (UGameClockSubsystem* Clock = GetWorld() && GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UGameClockSubsystem>() : nullptr)
    {
        Clock->TimeScale = 1.f;
        if (bSkipNight) Clock->SkipToMorning();
    }
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    StopAction(TEXT("sleep"));
    if (USleepOverlayWidget* W = SleepOverlay.Get()) W->RemoveFromParent();
    SleepOverlay.Reset();
    BroadcastHooks::Send1(this, TEXT("wake_reason"), TEXT("why"), FString(Why));
}

void ASkillCreatorCharacter::TickSleep(float DeltaTime)
{
    if (!bSleeping) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TickSleep", false, "bSleeping", TEXT("")); return; }
    // 睡眠回復（實際秒）：血量每秒 +3%、體力與精力快速回滿
    CurrentHp = FMath::Min(GetMaxHp(), CurrentHp + GetMaxHp() * 0.03f * DeltaTime);
    SleepHpSnapshot = FMath::Max(SleepHpSnapshot, CurrentHp);
    if (StateComp)
    {
        StateComp->Stamina = FMath::Min(UCharacterStateComponent::MaxStamina, StateComp->Stamina + 20.f * DeltaTime);
        StateComp->MentalEnergy = FMath::Min(UCharacterStateComponent::MaxMentalEnergy, StateComp->MentalEnergy + 15.f * DeltaTime);
    }
    UGameClockSubsystem* Clock = GetWorld() && GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UGameClockSubsystem>() : nullptr;
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (CurrentHp < SleepHpSnapshot - 0.01f) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickSleep", "CurrentHp_SleepHpSnapshot_0_01f"); WakeUp(TEXT("你被驚醒了！"), false); return; }
    if (Clock && Clock->IsDay()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickSleep", "Clock_Clock_IsDay"); WakeUp(TEXT("天亮了，睡醒了。"), false); return; }
    if (PC)
    {
        if (PC->WasInputKeyJustPressed(EKeys::S)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickSleep", "PC_WasInputKeyJustPressed_EKeys_S"); WakeUp(TEXT("一覺睡到天亮。"), true); return; }
        if (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::D) || PC->IsInputKeyDown(EKeys::SpaceBar))
        { WakeUp(TEXT("你起床了。"), false); return; }
    }
}

void ASkillCreatorCharacter::ApplyCharacterSaveData(const FCharacterSaveData& Data)
{
    Level     = Data.Level;
    Xp        = Data.Xp;
    CurrentHp = FMath::Max(1.f, Data.CurrentHp);  // D-1 guard: 防止以 0 HP 載入（Godot Main.cs:355）
    CurrentMp = Data.CurrentMp;

    if (InventoryComp)
    {
        InventoryComp->Slots       = Data.InventorySlots;
        // 存檔的背包格數可能是 0 或與現行不同（舊存檔、空存檔）；補回固定格數，否則撿東西 TryAdd 會越界崩潰（2026-12-27 閃退）
        InventoryComp->Slots.SetNum(UInventoryComponent::TotalSize);
        InventoryComp->OffhandSlot = Data.OffhandSlot;
        if (WalletComp) WalletComp->ApplySave(Data.WalletCounts);
        bHasBedSpawn = Data.bHasBedSpawn && Data.BedSpawnGrain == WorldScale::GrainCurrent;   // Grain 不同＝座標失效
        Companion::Deserialize(std::string(TCHAR_TO_UTF8(*Data.CompanionSpaceData)), CompanionSpace);   // 眷屬空間（舊存檔沒有＝空）
        BedSpawnTile = Data.BedSpawnTile; BedSpawnWorldId = Data.BedSpawnWorldId;
        if (UQuestSubsystem* QS = UQuestSubsystem::Get(this)) QS->ApplySave(Data.QuestStates);

        // 新角色出生贈送（G3，2026-12-27）：背包、副手全空且從沒進過任何世界＝新角色，照 start_new_character 表給物品（資料在 DropTable.cpp）
        bool bAllEmpty = InventoryComp->OffhandSlot.IsEmpty();
        for (const FItemStack& S : InventoryComp->Slots) if (!S.IsEmpty()) { bAllEmpty = false; break; }
        if (bAllEmpty && Data.LastWorldId.IsEmpty())
        {
            FRandomStream Rng(FMath::Rand());
            for (const FRolledDrop& R : FDropTableRegistry::Roll(TEXT("start_new_character"), Rng))
                InventoryComp->TryAdd(R.Item, R.Count);
        }
    }

    if (StateComp)
    {
        StateComp->Stamina      = Data.Stamina;
        StateComp->MentalEnergy = Data.MentalEnergy;
        StateComp->Mood         = Data.Mood;
    }

    for (const TPair<FName, float>& Pair : Data.ManaCurrents)
        if (FManaSlot* Slot = GetManaSlot(Pair.Key))
            Slot->Current = Pair.Value;

    if (SpellCasterComp && !Data.SpellGroupJson.IsEmpty())
        FSpellSaveSystem::LoadGroupFromString(Data.SpellGroupJson, SpellCasterComp->SpellGroups);

    // B-1 + 設計問題1：W-10 基礎能力點存檔→Stats，並計算衍生值
    // 暫定公式：1點肌力 = 20力量（無種族係數，用戶確認）
    Stats.ConstitutionPoints = Data.BasePoint_Physique;
    Stats.StrengthPoints     = Data.BasePoint_Strength;
    Stats.EndurancePoints    = Data.BasePoint_Endurance;
    Stats.AgilityPoints      = Data.BasePoint_Agility;
    Stats.WisdomPoints       = Data.BasePoint_Intellect;
    Stats.CharismaPoints     = Data.BasePoint_Charisma;
    Stats.LuckPoints         = Data.BasePoint_Luck;
    Stats.Strength           = Stats.StrengthPoints * 20.f;

    OnHpChanged.Broadcast(CurrentHp);
}

// 出拳動畫是否還在播（2026-12-27：J 放開時 ReleaseAttack 會立刻把動畫換回走路，出拳只剩一瞬間，所以要讓它播完）
static bool IsPunchAnimPlaying(USkeletalMeshComponent* Mesh, UAnimSequence* Punch)
{
    if (!Mesh || !Punch) { SC_DECISION_CHANGE(CharacterExit, "IsPunchAnimPlaying", false, "Mesh_Punch", TEXT("")); return false; }
    UAnimSingleNodeInstance* SN = Mesh->GetSingleNodeInstance();
    return SN && SN->GetAnimationAsset() == Punch && SN->IsPlaying();
}

void ASkillCreatorCharacter::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    TickKnockback(DeltaTime);
    // [SurfaceDiag]（診斷，確認地面實際材質後再評估移除）每 6 秒：玩家腳下與水平 ±10／±30／±60 tile 處「往下找到的第一個非空氣 tile」的材質，
    // 同時印主光源俯角與強度、天光強度，讓「材質」與「光線」兩邊能對照（tile 座標軸向：X 東西、Y 深度向下、Z 南北）。
    {
        static double GSurfDiagTime = 0.0;
        const double SNow = FPlatformTime::Seconds();
        if (SNow - GSurfDiagTime > 6.0 && CachedVoxelWorld && CachedVoxelWorld->GetTileWorld())
        {
            GSurfDiagTime = SNow;
            FTileWorld3D* STW = CachedVoxelWorld->GetTileWorld();
            const FGridPos SP = WorldScale::WorldToTile(GetActorLocation(), STW->Height);
            const UEnum* SE = StaticEnum<EMaterialType>();
            FString Out;
            const int32 Offs[7][2] = { {0,0}, {10,0}, {-10,0}, {0,10}, {0,-10}, {30,30}, {-60,-60} };
            for (const auto& O : Offs)
            {
                int32 Found = -1; FString Nm = TEXT("無");
                for (int32 Dy = -8; Dy < 200; ++Dy)
                {
                    const EMaterialType M = STW->GetTile(SP.X + O[0], SP.Y + Dy, SP.Z + O[1]);
                    if (M != EMaterialType::Air) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::Tick", "M_EMaterialType_Air"); Found = Dy; Nm = SE ? SE->GetNameStringByValue((int64)M) : FString::FromInt((int32)M); break; }
                }
                Out += FString::Printf(TEXT(" (%+d,%+d):%s@dy%d"), O[0], O[1], *Nm, Found);
            }
            FString Light = TEXT("無主光源");
            for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
            {
                const ULightComponent* LC = It->GetLightComponent();
                Light = FString::Printf(TEXT("主光 俯角=%.1f 強度=%.2f 顏色=(%d,%d,%d)"), It->GetActorRotation().Pitch, LC ? LC->Intensity : -1.f,
                    LC ? LC->LightColor.R : 0, LC ? LC->LightColor.G : 0, LC ? LC->LightColor.B : 0);
                break;
            }
            SC_DIAG(SurfaceDiag, Info, TEXT("玩家tile(%d,%d,%d) 腳下與周圍地表材質:%s | %s"), SP.X, SP.Y, SP.Z, *Out, *Light);
        }
    }
    ActivityHooks::TrackMovement(this, DeltaTime);   // 實體行為事件：開始移動／停下來
    if (IsFlying() && !CanFly()) FlyDown();   // 〔飛翔〕到期：落下

    // 出拳播完後回到移動動畫（出拳期間 ApplyLocomotionAnim 不會覆蓋）
    {
        static bool bWasPunching = false;
        const bool bPunching = IsPunchAnimPlaying(GetMesh(), Anim_Punch);
        if (bWasPunching && !bPunching) ApplyLocomotionAnim();
        bWasPunching = bPunching;
    }

    UpdateBodyTurn(DeltaTime);   // 網格視覺朝向（原地轉身、移動中朝移動方向）

    // 揮擊收尾：出拳播完（或逾時）。動畫沒有進過判定區間＝動畫沒加通知，退回舊的瞬間判定，避免打不到人
    if (Swing.bActive)
    {
        bool bPlaying = false;
        if (!Swing.ActionId.IsNone())   // 動作表路線：看這個動作還在不在播
        {
            const UCharacterAnimInstance* SwingAI = GetMesh() ? Cast<UCharacterAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr;
            bPlaying = SwingAI && SwingAI->IsActionPlaying(Swing.ActionId);
        }
        else bPlaying = IsPunchAnimPlaying(GetMesh(), Anim_Punch);
        const bool bTimeout = (FPlatformTime::Seconds() - Swing.StartTime) > 5.0;   // 空中攻擊動畫長 3.8 秒，逾時放寬到 5 秒
        if (!bPlaying || bTimeout)
        {
            SC_DIAG(MeleeDiag, Info, TEXT("揮擊結束 windowSeen=%d timeout=%d hits=%d"), Swing.bWindowSeen, bTimeout, Swing.HitActors.Num());
            if (!Swing.bWindowSeen)
            {
                SC_DIAG(MeleeDiag, Warn, TEXT("動畫沒有近戰判定區間通知（先跑 scripts\\setup_attack_anims.py），退回舊的瞬間判定"));
                const float H = Swing.Held;
                const bool bWasHeavy = (Swing.Type == EAttackType::Heavy);
                Swing = FSwing();
                if (bWasHeavy) PerformHeavyAttackInstant(); else ReleaseAttackLegacy(H);
            }
            else Swing = FSwing();
        }
    }

    // 診斷：沒有移動輸入卻還在滑行（放開按鍵後還繼續走）時，每 0.4 秒記下所有可能相關的物理與輸入狀態
    {
        UCharacterMovementComponent* CM = GetCharacterMovement();
        const double DNow = FPlatformTime::Seconds();
        if (CM && CM->Velocity.Size2D() > 20.f && (DNow - GLastMoveInputTime) > 0.25 && (DNow - GLastMoveDiagTime) > 0.4)
        {
            GLastMoveDiagTime = DNow;
            APlayerController* DPC2 = Cast<APlayerController>(GetController());
            const FTileWorld3D* DTW = CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld() : nullptr;
            int32 FloorMatId = -1; float FloorSlip = -1.f, FloorSpd = -1.f;
            if (DTW)
            {
                const FGridPos DP = WorldScale::WorldToTile(GetActorLocation(), DTW->Height);
                const EMaterialType FM = DTW->GetTile(DP.X, DP.Y + 1, DP.Z);
                FloorMatId = (int32)FM; FloorSlip = FMaterialRegistry::Get(FM).Slippery; FloorSpd = FMaterialRegistry::Get(FM).SpeedFactor;
            }
            SC_DIAG(MoveDiag, Info, TEXT("無輸入仍滑行 速度=%.0f(2D) 模式=%d 地板命中=%d 地板材質=%d 滑度=%.2f 速度倍率=%.2f | 地面摩擦=%.2f 煞車減速(走)=%.0f 煞車摩擦=%.2f 分離煞車摩擦=%d 空中橫向摩擦=%.2f 空中煞車=%.0f 空中操控=%.2f | 加速度=%s 最後輸入向量=%s 最後移動軸=%s 距上次移動輸入=%.2f秒 | WASD按下=%d%d%d%d 空白=%d | 影格=%.0fms 時間膨脹=%.2f 擊退中=%d 移動狀態=%d"),
                CM->Velocity.Size2D(), (int32)CM->MovementMode.GetValue(), CM->CurrentFloor.bBlockingHit ? 1 : 0, FloorMatId, FloorSlip, FloorSpd,
                CM->GroundFriction, CM->BrakingDecelerationWalking, CM->BrakingFriction, CM->bUseSeparateBrakingFriction ? 1 : 0,
                CM->FallingLateralFriction, CM->BrakingDecelerationFalling, CM->AirControl,
                *CM->GetCurrentAcceleration().ToCompactString(), *GetLastMovementInputVector().ToCompactString(), *GLastMoveAxis.ToString(), DNow - GLastMoveInputTime,
                DPC2 && DPC2->IsInputKeyDown(EKeys::W) ? 1 : 0, DPC2 && DPC2->IsInputKeyDown(EKeys::A) ? 1 : 0, DPC2 && DPC2->IsInputKeyDown(EKeys::S) ? 1 : 0, DPC2 && DPC2->IsInputKeyDown(EKeys::D) ? 1 : 0,
                DPC2 && DPC2->IsInputKeyDown(EKeys::SpaceBar) ? 1 : 0, DeltaTime * 1000.f, CustomTimeDilation * UGameplayStatics::GetGlobalTimeDilation(this),
                bKnockActive ? 1 : 0, (int32)MovementState);
        }
    }

    // W-6: 法力插槽 Tick（slot[0] 同步 Stats 上限與回復率，所有插槽逐幀回復）
    if (ActiveManaSlots.Num() > 0)
    {
        ActiveManaSlots[0].Max      = GetMaxMp();
        ActiveManaSlots[0].RegenRate = Stats.MpRegenRate;
    }
    // MP/HP regen 移至 B-4 TickRegen()（0.5s 計時器）；此處只同步 CurrentMp 供 HUD 讀取
    if (ActiveManaSlots.Num() > 0) CurrentMp = ActiveManaSlots[0].Current;

    // CharacterState Tick（體力、精力、心情）
    bool bInCombat = false;
    if (auto* GI = GetWorld()->GetGameInstance())
    {
        if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
        {
            bInCombat = Sub->bInCombat;
            Sub->Advance(DeltaTime);
        }
        if (auto* Clock = GI->GetSubsystem<UGameClockSubsystem>())
            Clock->Advance(DeltaTime);
    }
    if (bSleeping) TickSleep(DeltaTime);   // 睡眠：回復、醒來條件、按 S 跳過晚上

    // 生存規則（飽足／口渴／氧氣／進食／身體泡水）已移到共用的 USurvivalComponent（2026-12-26，玩家與 NPC 同一套）
    if (SurvivalComp)
    {
        SurvivalComp->TickSurvival(DeltaTime, bInCombat);
        bHeadInWater  = SurvivalComp->bHeadInWater;
        bTorsoInWater = SurvivalComp->bTorsoInWater;
        bLegsInWater  = SurvivalComp->bLegsInWater;
        bEating       = SurvivalComp->bEating;
    }
    if (CurrentHp > GetMaxHp()) CurrentHp = GetMaxHp();   // 內傷讓最大生命變小時夾住現有生命

    // AuraComp->Process 已由 UElementalAuraComponent::TickComponent 自動呼叫（Bug 1 fix）
    ActionBus.Update(DeltaTime);

    ApplyEnvironmentalDamage(DeltaTime);

    // S-3：鎖敵相機追蹤（自動解鎖：死亡/超距離）
    if (LockedTarget)
    {
        const float MaxLockDistCm = WorldScale::TileSizeCm * WorldScale::GrainCurrent * 30.f;
        if (!LockedTarget->IsAlive() ||
            FVector::Dist(GetActorLocation(), LockedTarget->GetActorLocation()) > MaxLockDistCm)
        {
            LockedTarget = nullptr;
        }
        else if (APlayerController* PC = Cast<APlayerController>(GetController()))
        {
            const FVector ToTarget = LockedTarget->GetActorLocation() - GetActorLocation();
            const FRotator Want(PC->GetControlRotation().Pitch, ToTarget.Rotation().Yaw, 0.f);
            PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), Want, DeltaTime, 5.f));
        }
    }
    // 自動鎖定模式：沒有目標時每 0.25 秒找一次（死亡或超距離解除後會自動換下一個）
    if (bAutoLockMode && !LockedTarget && IsAlive())
    {
        AutoLockTimer -= DeltaTime;
        if (AutoLockTimer <= 0.f) { AutoLockTimer = 0.25f; AcquireBestLockTarget(); }
    }

    // 自動拾取玩家周圍掉落物，並在裝備槽空閒時自動穿戴
    if (auto* DropMgr = GetWorld()->GetSubsystem<UDroppedItemManager>())
    {
        TArray<FItemStack> Picked = DropMgr->TryPickupAll(this);
        if (Picked.Num() > 0) ActivityHooks::Emit(this, TEXT("pickup"));   // 實體行為事件：撿起掉落物（一次掃描記一筆）
        for (const FItemStack& S : Picked)
        {
            if (!InventoryComp || S.ItemId == EItemId::None) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::Tick", "InventoryComp_S_ItemId_EItemId_None"); continue; }
            if (FCurrencyRegistry::IsCoin(S.ItemId))   // 貨幣進錢袋，不占背包格（放不下的部分掉回腳邊）
            {
                FRandomStream GoldRng(FMath::Rand());
                const int32 GoldCount = CelestialFx::ScaleCount(S.Count, CelestialFx::Mul(this, TEXT("gold_gain")), GoldRng);   // 星恩：財運亨通
                const int32 Left = WalletComp ? WalletComp->AddCoins(S.ItemId, GoldCount) : GoldCount;
                if (Left > 0 && CachedVoxelWorld && CachedVoxelWorld->GetTileWorld())
                    DropMgr->SpawnDrop(S.ItemId, Left, WorldScale::WorldToTile(GetActorLocation(), CachedVoxelWorld->GetTileWorld()->Height));
                SC_EXIT(CharacterExit, "ASkillCreatorCharacter::Tick", "FCurrencyRegistry_IsCoin_S_ItemId");
                continue;
            }
            int32 SlotIdx = InventoryComp->TryAdd(S.ItemId, S.Count);
            if (SlotIdx >= 0 && EquipmentComp)
            {
                const FItemData& D = FItemRegistry::Get(S.ItemId);
                // 2026-06-23：裝備欄改成 FName 動態欄位，自由欄位判斷直接查 EquippedBySlot
                const bool bFree = !D.EquipSlot.IsNone() && EquipmentComp->GetEquipped(D.EquipSlot) == EItemId::None;
                if (bFree)
                    EquipmentComp->TryEquip(InventoryComp, SlotIdx);
            }
        }
    }

    // 互動系統：每幀追蹤玩家視線，找最近的 IInteractable Actor（docs/plan-item-crafting-system.md §五）
    UpdateInteractableTrace();

    // 採掘高亮：每幀追蹤玩家視線，顯示即將被採掘的整個範圍（不只是中心 1 格）
    if (CachedVoxelWorld)
    {
        bHighlightBlocked = false;
        const TArray<FGridPos> HL = ComputeHighlightTiles();
        CachedVoxelWorld->ShowHighlight(HL, bHighlightBlocked, MineVisual.Orange);   // 手上的力不夠時線框畫紅色；匹配低時偏橘
        // 進度色塊（從形狀中心往外擴散；2027-01-02）＋變橘／變紅時的原因提示
        if (MineVisual.bActive && !MineVisual.bBlocked && MineVisual.Progress > 0.f)
            CachedVoxelWorld->ShowMiningProgress(MineVisual.MinCell, MineVisual.MaxCell, MineVisual.Kind, MineVisual.Progress, MineVisual.Orange);
        // 採掘提示（事件播報：系統提示）：只在「提示內容或目標改變」時發一次，不每幀洗版（同 Id 另有 3 秒冷卻）
        {
            const int32 HintKey = MineVisual.HintId.IsNone() ? 0 : static_cast<int32>(HashCombine(GetTypeHash(MineVisual.HintId), GetTypeHash(MineVisual.HintArg)));
            if (HintKey != LastMineHintKey)
            {
                LastMineHintKey = HintKey;
                if (HintKey != 0) BroadcastHooks::Send1(this, MineVisual.HintId, MineVisual.HintId == TEXT("mine_blocked") ? TEXT("mat") : TEXT("pct"), MineVisual.HintArg);
            }
        }
    }

    // 放置冷卻：每幀減算（對應 Godot Main.cs _process 中 PlaceCooldown 每幀倒數，不依賴右鍵是否按住）
    if (PlaceCooldown > 0.f)
        PlaceCooldown -= DeltaTime;

    // ── F2：座標偵錯 overlay（對應 Godot Main.cs:1023-1031）──────────
    if (bDebugCoordEnabled && GEngine)
    {
        const FGridPos TilePos  = GetPosition();
        const FVector  WorldPos = GetActorLocation();

        APlayerController* DbgPC = Cast<APlayerController>(GetController());
        float MX = 0.f, MY = 0.f;
        if (DbgPC) DbgPC->GetMousePosition(MX, MY);

        // 鏡頭前方 5 格瞄準格（對應 Godot _player.MouseGridPos）
        FGridPos LookTile = TilePos;
        if (DbgPC && CachedVoxelWorld)
        {
            FVector CamLoc; FRotator CamRot;
            DbgPC->GetPlayerViewPoint(CamLoc, CamRot);
            const FVector LookWorld = CamLoc + CamRot.Vector() * WorldScale::GeCm(0.3f);   // 鏡頭前方探測點 0.3 格（原 5 tile）
            const int32 TH = CachedVoxelWorld->GetTileWorld()
                           ? CachedVoxelWorld->GetTileWorld()->Height : WorldScale::DefaultWorldHeight;
            LookTile = WorldScale::WorldToTile(LookWorld, TH);
        }

        // 視角模式名稱（對應 Godot _camera3d.Mode）
        const TCHAR* ModeStr = TEXT("?");
        switch (CameraMode) {
            case ECameraMode::ThirdPerson:  ModeStr = TEXT("第三人稱"); break;
            case ECameraMode::FirstPerson:  ModeStr = TEXT("第一人稱"); break;
            case ECameraMode::Isometric:    ModeStr = TEXT("等角視角"); break;
            case ECameraMode::SideScroll2D: ModeStr = TEXT("橫向2D"); break; // 對應 Godot CameraMode.SideScroll2D，原始碼/文件從未出現「2.5D」這個說法
        }

        // 羅盤方向（對應 Godot ddx/ddy）
        const float Yaw = GetControlRotation().Yaw;
        const float Canon = FMath::Fmod(Yaw + 360.f, 360.f);
        const TCHAR* DirStr =
            (Canon < 45.f || Canon >= 315.f) ? TEXT("北") :
            (Canon < 135.f)                  ? TEXT("東") :
            (Canon < 225.f)                  ? TEXT("南") : TEXT("西");

        const float ArmLen = SpringArm ? SpringArm->TargetArmLength : 0.f;

        GEngine->AddOnScreenDebugMessage(9901, 0.f, FColor::Green, FString::Printf(
            TEXT("[偵錯 F2]\n")
            TEXT("視角:   %s\n")
            TEXT("螢幕:   (%.0f, %.0f) px\n")
            TEXT("世界:   (%.1f, %.1f, %.1f)\n")
            TEXT("瞄準格: (%d, %d, %d)\n")
            TEXT("玩家格: (%d, %d, %d)\n")
            TEXT("方向:   %s  (yaw %.1f°)\n")
            TEXT("彈簧臂: %.0f cm"),
            ModeStr, MX, MY,
            WorldPos.X, WorldPos.Y, WorldPos.Z,
            LookTile.X, LookTile.Y, LookTile.Z,
            TilePos.X, TilePos.Y, TilePos.Z,
            DirStr, Yaw, ArmLen));
    }

    // ── F4：生存速率偵錯 overlay ──────────────────────────────────────
    if (bDebugSurvivalEnabled && StateComp && GEngine)
    {
        GEngine->AddOnScreenDebugMessage(9902, 0.f, FColor::Orange,
            FString::Printf(
                TEXT("[偵錯 F4] 體力:%.1f  精力:%.1f  心情:%.1f\n  HP:%.1f/%.1f  MP:%.1f"),
                StateComp->Stamina, StateComp->MentalEnergy, StateComp->Mood,
                CurrentHp, Stats.MaxHpBase, CurrentMp));
    }

    // S-2 蓄力計時
    if (bChargingAttack)
        AttackChargeTimer = FMath::Min(AttackChargeTimer + DeltaTime, MaxChargeTime);

    // 緩降：下落速度超過 3× 步行速度時限制終端速度（待平衡：觸發高度/速度閾值）
    if (GetCharacterMovement()->IsFalling())
    {
        FVector Vel = GetVelocity();
        // 終端速度 40 格/秒（WalkSpeed×10）：重力 30 格/s² 下舊上限 12 格/秒會把摔傷壓到約 5 點（2026-12-25）
        const float MaxFallSpeed = WorldScale::WalkSpeedCm * 10.f;
        if (Vel.Z < -MaxFallSpeed)
        {
            Vel.Z = -MaxFallSpeed;
            GetCharacterMovement()->Velocity = Vel;
        }
    }

    // W-G：雜草 random tick
    TickWeedGrowth(DeltaTime);
}

float ASkillCreatorCharacter::TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent,
    AController* EventInstigator, AActor* DamageCauser)
{
    // 暫時套用物理防禦管線（B-1g）；B-3 完整管線用 TakePhysicalDamage/TakeEnergyDamage
    float Modified     = DamageAmount * (1.f + AuraComp->DamageTakenBonus);
    float Defense      = Stats.PhysicalDefense * (1.f - AuraComp->DefensePenalty);
    float AfterDef     = FMath::Max(0.f, Modified - Defense);
    float Final        = FMath::Max(0.f, AfterDef - Stats.PhysicalDamageReduction);
    TakeDirectDamage(Final);
    return Final;
}

// B-3：物理傷害管線（S-4 彈反/防禦 → 防禦/減傷 → 暴擊判定 → 命中/閃避）
// 對應 Godot 設計文件 base value system.txt 第 24-29 行物理 2 步公式
// ── ICombatant 方法 ─────────────────────────────────────────────────────────

UElementalAuraComponent* ASkillCreatorCharacter::GetAuraComp() const { return AuraComp; }

void ASkillCreatorCharacter::ApplyFinalDamage(float FinalDmg)
{
    TakeDirectDamage(FinalDmg);
    // 受擊動作只掛在戰鬥管線命中（不掛 TakeDirectDamage：生存、持續傷害、異常狀態每跳都會走它，會一直播）。
    // 防禦中已在 TakePhysicalDamage 播 guard_hit，不蓋掉；存活才播；單次傷害達最大生命 20% 以上算重受擊（門檻【待決定】）
    if (FinalDmg > 0.f && CurrentHp > 0.f && !IsGuarding())
        PlayAction(FinalDmg >= GetMaxHp() * 0.2f ? FName(TEXT("hit_heavy")) : FName(TEXT("hit_light")));
}

float ASkillCreatorCharacter::GetStatusDefensePenalty()   const
{
    return SpecialStatusComp ? SpecialStatusComp->TotalDefensePenalty   : AuraComp->DefensePenalty;
}
float ASkillCreatorCharacter::GetStatusEnergyDefensePenalty() const { return SpecialStatusComp ? SpecialStatusComp->TotalEnergyDefensePenalty : 0.f; }
float ASkillCreatorCharacter::GetStatusDamageTakenBonus() const
{
    return SpecialStatusComp ? SpecialStatusComp->TotalDamageTakenBonus : AuraComp->DamageTakenBonus;
}
bool  ASkillCreatorCharacter::IsInvincible()           const { return SpecialStatusComp && SpecialStatusComp->bIsInvincible; }
float ASkillCreatorCharacter::GetStatusAttackPenalty() const { return SpecialStatusComp ? SpecialStatusComp->TotalAttackPenalty : 0.f; }
bool  ASkillCreatorCharacter::HasBasicElemResistance() const { return SpecialStatusComp && SpecialStatusComp->bHasBasicElemResistance; }

void ASkillCreatorCharacter::ApplyElementalAuraImmediate(ESkillElementType Elem, float Duration)
{
    if (AuraComp) AuraComp->ApplyImmediate(Elem, Duration, this);
}

void ASkillCreatorCharacter::TakePhysicalDamage(float PhysAtk, const FCharacterStats* Atk, AActor* Attacker, const FAttackerInfo* AttackerInfo)
{
    // S-4 防禦/彈反判定（先於命中/閃避計算）
    if (IsGuarding())
    {
        if (bInParryWindow)
        {
            // 彈反成功：完全無傷 + 震暈近戰攻擊者 3 秒
            bInParryWindow = false;
            GetWorldTimerManager().ClearTimer(ParryWindowTimer);
            if (ABeastCharacter* BeastAtk = Cast<ABeastCharacter>(Attacker))
                if (BeastAtk->AuraComp)
                    BeastAtk->AuraComp->ApplyFreeze(3.f, BeastAtk);
            OnParrySuccess.Broadcast(Attacker);
            SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TakePhysicalDamage", "bInParryWindow");
            return;
        }
        // 防禦中但彈反窗口已過：50% 物理傷害
        PhysAtk *= 0.5f;
        PlayAction(TEXT("guard_hit"));   // 防禦時被打的動作（動作表沒有動畫時回 false，不影響傷害）
    }

    if (!FCombatResolver::TakePhysicalDamage(*this, PhysAtk, Atk, AttackerInfo))
        { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TakePhysicalDamage", "FCombatResolver_TakePhysicalDamage_this_PhysAtk_Atk_Atta"); return; }

    // 元素接觸：攻擊者 NativeElement → 玩家；玩家防具 Element → 攻擊者
    if (AuraComp)
    {
        // 攻擊者帶有 NativeElement（Beast/NPC 屬性）→ 施加到玩家
        if (ABeastCharacter* Beast = Cast<ABeastCharacter>(Attacker))
        {
            if (Beast->AuraComp && Beast->AuraComp->NativeElement != ESkillElementType::None)
                AuraComp->ApplyImmediate(Beast->AuraComp->NativeElement,
                    UElementalAuraComponent::DefaultAuraDuration, this);
        }
        else if (ANPCCharacter* NPC = Cast<ANPCCharacter>(Attacker))
        {
            if (NPC->AuraComp && NPC->AuraComp->NativeElement != ESkillElementType::None)
                AuraComp->ApplyImmediate(NPC->AuraComp->NativeElement,
                    UElementalAuraComponent::DefaultAuraDuration, this);
        }

        // 裝備防具/飾品元素 → 攻擊者（「碰到我等於碰到這個元素」）
        if (EquipmentComp && Attacker)
        {
            auto ApplyArmorElem = [&](FName Slot)
            {
                EItemId Id = EquipmentComp->GetEquipped(Slot);
                if (Id == EItemId::None) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TakePhysicalDamage", false, "Id_EItemId_None", TEXT("")); return; }
                ESkillElementType Elem = FItemRegistry::Get(Id).Element;
                if (Elem == ESkillElementType::None) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TakePhysicalDamage", false, "Elem_ESkillElementType_None", TEXT("")); return; }
                if (ABeastCharacter* B = Cast<ABeastCharacter>(Attacker))
                    B->AuraComp->ApplyImmediate(Elem, UElementalAuraComponent::DefaultAuraDuration, B);
                else if (ANPCCharacter* N = Cast<ANPCCharacter>(Attacker))
                    N->AuraComp->ApplyImmediate(Elem, UElementalAuraComponent::DefaultAuraDuration, N);
            };
            ApplyArmorElem(FName("Armor"));
            ApplyArmorElem(FName("Accessory"));
        }
    }
}

void ASkillCreatorCharacter::TakeEnergyDamage(float EnergyAtk, FName ManaTypeKey, const FCharacterStats* Atk, const FAttackerInfo* AttackerInfo)
{
    FCombatResolver::TakeEnergyDamage(*this, EnergyAtk, ManaTypeKey, Atk, AttackerInfo);
}

void ASkillCreatorCharacter::TakeElementalDamage(float ElemAtk, ESkillElementType Element, bool bEnergyDefenseApplies, const FCharacterStats* Atk, const FAttackerInfo* AttackerInfo)
{
    FCombatResolver::TakeElementalDamage(*this, ElemAtk, Element, bEnergyDefenseApplies, Atk, AttackerInfo);
}

// B-4：HP/MP 0.5s regen（速率單位為「/秒」，每跳 × 0.5f）
void ASkillCreatorCharacter::TickRegen()
{
    if (!IsAlive()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TickRegen", false, "IsAlive", TEXT("")); return; }

    const bool bNoHeal = IsHealingBlocked();   // 飢餓：自然回血也無效
    if (!bNoHeal && Stats.HpRegenRate > 0.f && CurrentHp < GetMaxHp())
        CurrentHp = FMath::Min(GetMaxHp(), CurrentHp + Stats.HpRegenRate * 0.5f * HealingMultiplier() * EmotionHooks::Mods(this).HpRegenMul
                                                   * ((SpecialStatusComp && SpecialStatusComp->HasStatus(AbnormalStatusId::Poison)) ? 0.5f : 1.f));   // 內傷：回血 −50%、最大生命 −10%；中毒：自然回復 ×0.5（2026-12-26）

    for (FManaSlot& Slot : ActiveManaSlots)
        Slot.Current = FMath::Min(Slot.Max, Slot.Current + Slot.RegenRate * 0.5f * EmotionHooks::Mods(this).MpRegenMul);
}

void ASkillCreatorCharacter::TakeDirectDamage(float Amount)
{
    if (CurrentHp <= 0.f)
    {
        SC_DIAG(HpDiag, Warn, TEXT("TakeDirectDamage 被略過：生命已是 %.1f（傷害=%.1f）｜IsAlive=%d"), CurrentHp, Amount, IsAlive() ? 1 : 0);
        return;
    }

    // DamageShield 攔截：可能將傷害歸零或縮減
    float Final = ActionBus.DispatchPlayerDamage(Amount);
    const float HpBefore = CurrentHp;

    CurrentHp = FMath::Max(0.f, CurrentHp - Final);
    SC_DIAG(HpDiag, Warn, TEXT("受傷：原始=%.1f 護盾後=%.1f｜生命 %.1f→%.1f／上限 %.1f｜無敵=%d｜位置Z=%.0fcm 垂直速度=%.0fcm/s 移動模式=%d"),
        Amount, Final, HpBefore, CurrentHp, GetMaxHp(), IsInvincible() ? 1 : 0, GetActorLocation().Z, GetVelocity().Z, (int32)GetCharacterMovement()->MovementMode);
    OnHpChanged.Broadcast(CurrentHp);

    // 跳出的傷害數字：持續傷害（脫水、飢餓、中毒…）每次只有 0.1～0.5，原本每次都跳一個 %.0f 的「0」（顯示與實際扣血對不上），
    // 一秒跳十幾個。小於 1 的傷害先累積，滿 1 點才跳一個（顯示累積值），數字加總＝實際扣的血。
    static float PendingDamageNumber = 0.f;
    if (Final > 0.f)
    {
        PendingDamageNumber += Final;
        if (Final >= 1.f || PendingDamageNumber >= 1.f)
        {
            AFloatingDamageActor::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 50.f), PendingDamageNumber);
            PendingDamageNumber = 0.f;
        }
    }

    if (auto* GI = GetWorld()->GetGameInstance())
        if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
        {
            Sub->OnPlayerTookDamage(Final);
            Sub->OnHit.Broadcast(GetPosition(), Final, true);
        }

    if (CurrentHp <= 0.f)
    {
        // DeathGuard 攔截：取消死亡，保留 1 HP
        const bool bGuard = ActionBus.DispatchPlayerDeath();
        SC_DIAG(HpDiag, Warn, TEXT("生命歸零：DeathGuard 攔截=%d → %s｜OnCharacterDied 綁定=%d"), bGuard ? 1 : 0, bGuard ? TEXT("取消死亡保留 1 點") : TEXT("廣播死亡"), OnCharacterDied.IsBound() ? 1 : 0);
        if (bGuard)
        {
            CurrentHp = 1.f;
            OnHpChanged.Broadcast(CurrentHp);
        }
        else
        {
            PlayAction(TEXT("death"));   // 死亡動作（播完停在最後一格；動作表沒有動畫時回 false）
            OnCharacterDied.Broadcast();
        }
    }
}

FEntitySnapshot ASkillCreatorCharacter::TakeSnapshot() const
{
    FEntitySnapshot Snap;
    Snap.EntityId      = FEntitySnapshot::PlayerEntityId;
    Snap.Position      = GetPosition();
    Snap.Hp            = CurrentHp;
    Snap.Mp            = CurrentMp;
    Snap.bWasAlive     = IsAlive();
    Snap.bHasCharStats = true;
    Snap.CharStats     = Stats;
    return Snap;
}

void ASkillCreatorCharacter::RestoreFromSnapshot(const FEntitySnapshot& Snap)
{
    CurrentHp = Snap.Hp;
    CurrentMp = Snap.Mp;
    if (Snap.bHasCharStats)
        Stats = Snap.CharStats;
    if (ActiveManaSlots.Num() > 0)
        ActiveManaSlots[0].Current = CurrentMp;
    OnHpChanged.Broadcast(CurrentHp);
    const int32 WorldH = CachedVoxelWorld
        ? CachedVoxelWorld->GetTileWorld()->Height
        : WorldScale::DefaultWorldHeight;
    SetActorLocation(WorldScale::TileToWorld(Snap.Position, WorldH));
}

bool ASkillCreatorCharacter::OccupiesTile(FGridPos Pos) const
{
    return InBodyBox(GetPosition(), Pos, WorldScale::PlayerW / 2, WorldScale::PlayerH / 2, WorldScale::PlayerH / 2);
}

FBodyBoxTile ASkillCreatorCharacter::GetBodyBoxTile() const
{
    // 身體方盒（tile 空間浮點）：腳底＝膠囊底部（蹲下時膠囊縮短，腳底仍在地上）；寬與高取自「目前姿勢」的部位表（做法 A：
    // 站與蹲各一張，部位方盒直接用格寫）。滑鏟、翻滾、飛行目前沿用站立表（待補，見 docs/設定-身體部位.md §十）。
    int32 WorldH = WorldScale::DefaultWorldHeight;
    if (CachedVoxelWorld)
        if (FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld()) WorldH = TW->Height;
    FBodyBoxTile B;
    B.bValid = true;
    const FVector C = WorldScale::WorldToTileF(GetActorLocation(), WorldH);
    const float CapHalfTiles = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() / WorldScale::TileSizeCm;
    B.FeetTile    = FVector(C.X, C.Y + CapHalfTiles, C.Z);
    const FBodyPartTable& Tab = GetBodyPartTable();
    B.WidthTiles  = Tab.WidthUnits  * static_cast<float>(WorldScale::GrainCurrent);
    B.HeightTiles = Tab.HeightUnits * static_cast<float>(WorldScale::GrainCurrent);
    const FVector F = GetActorForwardVector();
    B.FacingXZ = FVector2D(F.X, F.Y);
    return B;
}

FName ASkillCreatorCharacter::GetBodyPostureId() const
{
    if (MovementState == EPlayerMovementState::Sliding) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::GetBodyPostureId", false, "MovementState_EPlayerMovementState_Sliding", TEXT("")); return BodyPostureId::Slide; }
    return (bIsCrouched || MovementState == EPlayerMovementState::Crouching) ? BodyPostureId::Crouch : BodyPostureId::Stand;
}

float ASkillCreatorCharacter::GetEquipmentPhysicalDefenseForPart(FName PartId, float YFracInPart) const
{
    // 防具分部位（你已定 2026-12-26）：直接加、不乘係數；沒穿的部位＝0。與 NPC 共用 UEquipmentComponent 的實作
    return EquipmentComp ? EquipmentComp->GetPartPhysicalDefense(PartId, YFracInPart) : 0.f;
}

FGridPos ASkillCreatorCharacter::GetPosition() const
{
    int32 WorldH = WorldScale::DefaultWorldHeight;
    if (CachedVoxelWorld)
        if (FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld())
            WorldH = TW->Height;
    return WorldScale::WorldToTile(GetActorLocation(), WorldH);
}

void ASkillCreatorCharacter::ApplyEnvironmentalDamage(float DeltaTime)
{
    if (CurrentHp <= 0.f || !CachedVoxelWorld) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ApplyEnvironmentalDamage", false, "CurrentHp_0_f_CachedVoxelWorld", TEXT("")); return; }
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ApplyEnvironmentalDamage", false, "TW", TEXT("")); return; }

    const FGridPos Pos = WorldScale::WorldToTile(GetActorLocation(), TW->Height);
    const EMaterialType CurTileMat  = TW->GetTile(Pos.X, Pos.Y, Pos.Z);     // 身體所在格
    const EMaterialType FloorMat    = TW->GetTile(Pos.X, Pos.Y + 1, Pos.Z); // 腳下格（UE5 Y-down）
    const FMaterialData  CurData    = TW->GetEffectiveMaterialData(Pos.X, Pos.Y, Pos.Z);   // 含臨時覆蓋（汙濁等）
    const FMaterialData& FloorData  = FMaterialRegistry::Get(FloorMat);

    // 原有 DPS（Fire/Lava 接觸傷害）
    float Dps = 0.f;
    if (CurTileMat == EMaterialType::Fire)  Dps = AEnemyManager::FireDps;
    else if (CurTileMat == EMaterialType::Lava) Dps = AEnemyManager::LavaDps;
    if (Dps > 0.f) TakeDirectDamage(Dps * DeltaTime);

    // P-12: ContactEffect — 材質接觸元素效果（帶 1 秒冷卻，避免每幀重疊施加）
    if (AuraComp && CurData.ContactEffect != EContactEffect::None)
    {
        ESkillElementType ContactElem = ESkillElementType::None;
        switch (CurData.ContactEffect)
        {
            case EContactEffect::Burning:     ContactElem = ESkillElementType::Fire;    break;
            case EContactEffect::Wet:         ContactElem = ESkillElementType::Water;   break;
            case EContactEffect::Poison:      ContactElem = ESkillElementType::Poison;  break;
            case EContactEffect::Electric:    ContactElem = ESkillElementType::Thunder; break;
            case EContactEffect::Frozen:      ContactElem = ESkillElementType::Ice;     break;
            case EContactEffect::Radioactive: ContactElem = ESkillElementType::Poison;  break;
            default: break;
        }
        if (ContactElem != ESkillElementType::None)
            AuraComp->Apply(ContactElem, 3.f, this);
    }

    // 蒸氣暴露（沸騰反應的實體效果）：碰到蒸氣附加「視線遮蔽：霧」，身處蒸氣每 2 秒 +1 層燒傷
    if (SpecialStatusComp)
        SpecialStatusComp->TickSteamExposure(CurTileMat == EMaterialType::Steam, DeltaTime);
    if (SpecialStatusComp)
        SpecialStatusComp->TickFogContact(CurData.ContactEffect == EContactEffect::FogVision, DeltaTime);   // 霧氣（Mist）

    // P-13/P-14/P-15: 僅在非飛行狀態下修改地面移速與摩擦
    if (!IsFlying())
    {
        // P-13: SpeedFactor（腳下材質）× P-14: (1−Stickyness)（身體所在液體阻尼）
        float SpeedMult = FloorData.SpeedFactor * (1.f - CurData.Stickyness);
        if (bLegsInWater && !bTorsoInWater) SpeedMult *= WadeSpeedMult;   // 涉水：只有腿在水裡（2026-12-26）；軀幹也在水裡＝游泳，已由身體所在格的黏滯涵蓋
        float BaseSpeed = WorldScale::WalkSpeedCm;
        switch (MovementState)
        {
            case EPlayerMovementState::Sprinting:      BaseSpeed = WorldScale::WalkSpeedCm * 2.f;  break;
            case EPlayerMovementState::SuperSprinting: BaseSpeed = WorldScale::WalkSpeedCm * 4.f;  break;
            case EPlayerMovementState::Rolling:        BaseSpeed = WorldScale::WalkSpeedCm * 1.5f; break;
            case EPlayerMovementState::Sliding:        BaseSpeed = WorldScale::WalkSpeedCm * 2.f;  break;
            default: break;
        }
        // Bug 2 fix: 套用特殊狀態的移速懲罰（元素 + 異常狀態合算）
        const float StatusSpeedPen = SpecialStatusComp ? SpecialStatusComp->TotalSpeedPenalty : 0.f;
        float WeatherMul = 1.f;   // 天氣：降雪、暴風雪、沙塵暴變慢（只有暴露在外才算；2027-01-01）
        if (UWorld* WWld = GetWorld()) if (const UWeatherSubsystem* WS = WWld->GetSubsystem<UWeatherSubsystem>()) WeatherMul = WS->GetMoveSpeedMul();
        const float FinalSpeed = FMath::Max(0.f, BaseSpeed * SpeedMult * (1.f - StatusSpeedPen) * EmotionHooks::Mods(this).MoveMul * WeatherMul * CelestialFx::Mul(this, TEXT("move_speed")));   // 情緒的移速修飾（2026-12-31）
        GetCharacterMovement()->MaxWalkSpeed = FinalSpeed;
        // P-15: Slippery（腳下材質）→ 地面摩擦係數（8.0 = 預設急停；0 = 完全無摩擦）
        GetCharacterMovement()->GroundFriction = 8.f * (1.f - FloorData.Slippery);
    }

    // Bug 2 fix: 無法移動（結凍/感電）→ MaxWalkSpeed 歸零
    if (SpecialStatusComp && SpecialStatusComp->bIsImmobilized)
        GetCharacterMovement()->MaxWalkSpeed = 0.f;

    // Phase 1-C: GlobalGravityScale 接入 CharacterMovement
    // GravityScale = GravityScaleMult（tile 尺度倍率）× GlobalGravityScale（全局重力場）
    // JumpZVelocity ∝ sqrt(g) 維持 tile 單位跳高不變（h = v²/2g → v ∝ sqrt(g)）
    {
        const float G = WorldScale::GlobalGravityScale;
        GetCharacterMovement()->GravityScale  = WorldScale::GravityScaleMult * G;
        GetCharacterMovement()->JumpZVelocity = WorldScale::JumpZVelocityCm * FMath::Sqrt(FMath::Max(0.01f, G));
    }
}

FManaSlot* ASkillCreatorCharacter::GetManaSlot(FName Key)
{
    for (FManaSlot& Slot : ActiveManaSlots)
        if (Slot.ManaTypeKey == Key) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::GetManaSlot", false, "Slot_ManaTypeKey_Key", TEXT("")); return &Slot; }
    return nullptr;
}

void ASkillCreatorCharacter::GainXp(float Amount)
{
    Amount *= CelestialFx::Mul(this, TEXT("skill_exp"));   // 星恩：燈塔指引、究明垂象（2027-01-01）
    Xp += Amount;
    while (Xp >= (float)XpRequired(Level))
    {
        Xp -= (float)XpRequired(Level);
        ++Level;
        UEffectPlayer::PlayAttached(this, FName(EffectId::LevelUp), GetRootComponent());   // 特效：升級（2027-01-02）
    }
}

FString ASkillCreatorCharacter::GetTierName(int32 InLevel)
{
    if (InLevel < 10) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::GetTierName", false, "InLevel_10", TEXT("")); return TEXT("煉氣"); }
    if (InLevel < 20) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::GetTierName", false, "InLevel_20", TEXT("")); return TEXT("築基"); }
    if (InLevel < 35) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::GetTierName", false, "InLevel_35", TEXT("")); return TEXT("化形"); }
    if (InLevel < 50) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::GetTierName", false, "InLevel_50", TEXT("")); return TEXT("金丹"); }
    if (InLevel < 65) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::GetTierName", false, "InLevel_65", TEXT("")); return TEXT("元嬰"); }
    if (InLevel < 80) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::GetTierName", false, "InLevel_80", TEXT("")); return TEXT("出竅"); }
    if (InLevel < 100) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::GetTierName", false, "InLevel_100", TEXT("")); return TEXT("散仙"); }
    return TEXT("真仙");
}

void ASkillCreatorCharacter::SetupPlayerInputComponent(UInputComponent* PlayerIC)
{
    Super::SetupPlayerInputComponent(PlayerIC);
    UEnhancedInputComponent* EIC = CastChecked<UEnhancedInputComponent>(PlayerIC);

    // ── 建立 InputActions（純 C++，不需要 .uasset）────────────────────────
    auto MakeBool = [this](FName Name) -> UInputAction*
    {
        UInputAction* IA = NewObject<UInputAction>(this, Name);
        IA->ValueType = EInputActionValueType::Boolean;
        return IA;
    };

    UInputAction* IA_Jump      = MakeBool(TEXT("Jump"));
    UInputAction* IA_Mine      = MakeBool(TEXT("Mine"));
    UInputAction* IA_PrimaryTap = MakeBool(TEXT("PrimaryTap"));
    UInputAction* IA_Place     = MakeBool(TEXT("Place"));
    UInputAction* IA_SpellU    = MakeBool(TEXT("SpellU"));
    UInputAction* IA_SpellI    = MakeBool(TEXT("SpellI"));
    UInputAction* IA_SpellO    = MakeBool(TEXT("SpellO"));
    UInputAction* IA_SpellP    = MakeBool(TEXT("SpellP"));
    UInputAction* IA_Camera    = MakeBool(TEXT("ToggleCamera"));
    UInputAction* IA_DbgTrace  = MakeBool(TEXT("DebugTrace"));
    UInputAction* IA_SnapTake  = MakeBool(TEXT("SnapshotTake"));
    UInputAction* IA_SnapApply = MakeBool(TEXT("SnapshotApply"));
    UInputAction* IA_DbgPaint    = MakeBool(TEXT("DbgPaint"));
    UInputAction* IA_DbgCoord    = MakeBool(TEXT("DbgCoord"));
    UInputAction* IA_DbgSurvival = MakeBool(TEXT("DbgSurvival"));

    UInputAction* IA_Move = NewObject<UInputAction>(this, TEXT("IA_Move"));
    IA_Move->ValueType = EInputActionValueType::Axis2D;

    UInputAction* IA_Look = NewObject<UInputAction>(this, TEXT("IA_Look"));
    IA_Look->ValueType = EInputActionValueType::Axis2D;

    // ── 建立 InputMappingContext ──────────────────────────────────────────
    DefaultIMC = NewObject<UInputMappingContext>(this, TEXT("IMC_Default"));
    UInputMappingContext* IMC = DefaultIMC;

    // WASD：W=+Y(前), S=-Y(後), D=+X(右), A=-X(左)
    {   // W → FVector2D(0,+1)
        FEnhancedActionKeyMapping& M = IMC->MapKey(IA_Move, EKeys::W);
        UInputModifierSwizzleAxis* Sw = NewObject<UInputModifierSwizzleAxis>(IMC);
        Sw->Order = EInputAxisSwizzle::YXZ;
        M.Modifiers.Add(Sw);
    }
    {   // S → FVector2D(0,-1)
        FEnhancedActionKeyMapping& M = IMC->MapKey(IA_Move, EKeys::S);
        UInputModifierSwizzleAxis* Sw = NewObject<UInputModifierSwizzleAxis>(IMC);
        Sw->Order = EInputAxisSwizzle::YXZ;
        M.Modifiers.Add(Sw);
        UInputModifierNegate* Neg = NewObject<UInputModifierNegate>(IMC);
        M.Modifiers.Add(Neg);
    }
    IMC->MapKey(IA_Move, EKeys::D);  // D → FVector2D(+1,0)
    {   // A → FVector2D(-1,0)
        FEnhancedActionKeyMapping& M = IMC->MapKey(IA_Move, EKeys::A);
        UInputModifierNegate* Neg = NewObject<UInputModifierNegate>(IMC);
        M.Modifiers.Add(Neg);
    }

    // 滑鼠視角：MouseX→X, MouseY→Y
    IMC->MapKey(IA_Look, EKeys::MouseX);
    {
        // 2026-06-22 修正上下反向：原始 EKeys::MouseY 滑鼠往上移動時數值是負的（螢幕座標
        // Y 往下為正），但 AddControllerPitchInput()（PlayerController.h:1567 doc comment
        // 寫明「正值 = look up」）要正值才會往上看，沒加 Negate 會變成滑鼠往上、鏡頭往下，
        // 使用者實測回報「游標上下相反」。
        FEnhancedActionKeyMapping& M = IMC->MapKey(IA_Look, EKeys::MouseY);
        UInputModifierSwizzleAxis* Sw = NewObject<UInputModifierSwizzleAxis>(IMC);
        Sw->Order = EInputAxisSwizzle::YXZ;
        M.Modifiers.Add(Sw);
        UInputModifierNegate* Neg = NewObject<UInputModifierNegate>(IMC);
        M.Modifiers.Add(Neg);
    }

    // 其他按鍵
    IMC->MapKey(IA_Jump,      EKeys::SpaceBar);

    // 左鍵 Tap/Hold 雙軸分派（docs/plan-item-crafting-system.md §衝突3）：同一顆鍵綁兩個
    // Action，靠不同 Trigger 互斥——長按 0.2s 後 IA_Mine 才開始連續觸發（採礦），
    // 0.2s 內放開則 IA_PrimaryTap 觸發一次（攻擊/道具），兩者實務上不會同時生效。
    {
        FEnhancedActionKeyMapping& M = IMC->MapKey(IA_Mine, EKeys::LeftMouseButton);
        UInputTriggerHold* Hold = NewObject<UInputTriggerHold>(IMC);
        Hold->HoldTimeThreshold = 0.2f;
        Hold->bIsOneShot = false; // 門檻後持續觸發，採礦進度才能每幀累加
        M.Triggers.Add(Hold);
    }
    {
        FEnhancedActionKeyMapping& M = IMC->MapKey(IA_PrimaryTap, EKeys::LeftMouseButton);
        UInputTriggerTap* Tap = NewObject<UInputTriggerTap>(IMC);
        Tap->TapReleaseTimeThreshold = 0.2f;
        M.Triggers.Add(Tap);
    }

    IMC->MapKey(IA_Place,     EKeys::RightMouseButton);
    IMC->MapKey(IA_SpellU,    EKeys::U);
    IMC->MapKey(IA_SpellI,    EKeys::I);
    IMC->MapKey(IA_SpellO,    EKeys::O);
    IMC->MapKey(IA_SpellP,    EKeys::P);
    // Ctrl 短按（≤0.2s）→ 視角切換；長按（Ctrl+滾輪縮放）不觸發，避免與縮放衝突
    {
        FEnhancedActionKeyMapping& M = IMC->MapKey(IA_Camera, EKeys::LeftControl);
        UInputTriggerTap* Tap = NewObject<UInputTriggerTap>(IMC);
        // 閾值放寬到 0.4s（原 0.2s 太短，人類 tap 平均 150~300ms，容錯空間不足）
        Tap->TapReleaseTimeThreshold = 0.4f;
        M.Triggers.Add(Tap);
    }
    IMC->MapKey(IA_DbgTrace,  EKeys::F3);
    IMC->MapKey(IA_SnapTake,  EKeys::F5);
    IMC->MapKey(IA_SnapApply, EKeys::F6);
    IMC->MapKey(IA_DbgPaint,    EKeys::F1);
    IMC->MapKey(IA_DbgCoord,    EKeys::F2);
    IMC->MapKey(IA_DbgSurvival, EKeys::F4);

    // ── 注冊 MappingContext ───────────────────────────────────────────────
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
        if (auto* Sub = PC->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
            Sub->AddMappingContext(IMC, 0);

    // ── 綁定 Actions ─────────────────────────────────────────────────────
    EIC->BindAction(IA_Move, ETriggerEvent::Triggered,  this, &ASkillCreatorCharacter::Move);
    EIC->BindActionInstanceLambda(IA_Move, ETriggerEvent::Started,   [](const FInputActionInstance&) { ++GMoveStarted;   SC_DIAG(MoveDiag, Info, TEXT("IA_Move Started   (累計 開始=%d 結束=%d 取消=%d)"), GMoveStarted, GMoveCompleted, GMoveCanceled); });
    EIC->BindActionInstanceLambda(IA_Move, ETriggerEvent::Completed, [](const FInputActionInstance&) { ++GMoveCompleted; SC_DIAG(MoveDiag, Info, TEXT("IA_Move Completed (累計 開始=%d 結束=%d 取消=%d)"), GMoveStarted, GMoveCompleted, GMoveCanceled); });
    EIC->BindActionInstanceLambda(IA_Move, ETriggerEvent::Canceled,  [](const FInputActionInstance&) { ++GMoveCanceled;  SC_DIAG(MoveDiag, Info, TEXT("IA_Move Canceled  (累計 開始=%d 結束=%d 取消=%d)"), GMoveStarted, GMoveCompleted, GMoveCanceled); });
    EIC->BindAction(IA_Look, ETriggerEvent::Triggered,  this, &ASkillCreatorCharacter::Look);
    // Space 長按大跳：短按=普通跳，長按≥0.1s 放開後追加向上衝量（plan-player-actions.md §B）
    EIC->BindAction(IA_Jump,  ETriggerEvent::Started,    this, &ASkillCreatorCharacter::OnJumpStarted);
    EIC->BindAction(IA_Jump,  ETriggerEvent::Completed,  this, &ASkillCreatorCharacter::OnJumpReleased);
    EIC->BindAction(IA_Mine,  ETriggerEvent::Triggered,  this, &ASkillCreatorCharacter::OnMine);
    EIC->BindAction(IA_Mine,  ETriggerEvent::Completed,  this, &ASkillCreatorCharacter::OnMineReleased);
    EIC->BindAction(IA_Mine,  ETriggerEvent::Canceled,   this, &ASkillCreatorCharacter::OnMineReleased);
    EIC->BindAction(IA_PrimaryTap, ETriggerEvent::Triggered, this, &ASkillCreatorCharacter::OnPrimaryTap);
    EIC->BindAction(IA_Place, ETriggerEvent::Triggered,  this, &ASkillCreatorCharacter::OnPlace);
    EIC->BindAction(IA_Place, ETriggerEvent::Completed,  this, &ASkillCreatorCharacter::OnPlaceReleased);
    EIC->BindAction(IA_Place, ETriggerEvent::Canceled,   this, &ASkillCreatorCharacter::OnPlaceReleased);

    EIC->BindAction(IA_SpellU, ETriggerEvent::Started, this, &ASkillCreatorCharacter::HandleSpellInput);
    EIC->BindAction(IA_SpellI, ETriggerEvent::Started, this, &ASkillCreatorCharacter::HandleSpellInput);
    EIC->BindAction(IA_SpellO, ETriggerEvent::Started, this, &ASkillCreatorCharacter::HandleSpellInput);
    EIC->BindAction(IA_SpellP, ETriggerEvent::Started, this, &ASkillCreatorCharacter::HandleSpellInput);

    // Tap trigger 的完成時機是 Triggered（key released within threshold），不是 Started（key pressed）
    EIC->BindAction(IA_Camera,    ETriggerEvent::Triggered, this, &ASkillCreatorCharacter::OnToggleCameraMode);
    EIC->BindAction(IA_DbgTrace,  ETriggerEvent::Started, this, &ASkillCreatorCharacter::OnDebugTrace);
    EIC->BindAction(IA_SnapTake,  ETriggerEvent::Started, this, &ASkillCreatorCharacter::OnDebugSnapshotTake);
    EIC->BindAction(IA_SnapApply, ETriggerEvent::Started, this, &ASkillCreatorCharacter::OnDebugSnapshotApply);
    EIC->BindAction(IA_DbgPaint,    ETriggerEvent::Started, this, &ASkillCreatorCharacter::OnDebugPaint);
    EIC->BindAction(IA_DbgCoord,    ETriggerEvent::Started, this, &ASkillCreatorCharacter::OnDebugCoord);
    EIC->BindAction(IA_DbgSurvival, ETriggerEvent::Started, this, &ASkillCreatorCharacter::OnDebugSurvival);
}

void ASkillCreatorCharacter::Move(const FInputActionValue& Value)
{
    if (!Controller) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::Move", false, "Controller", TEXT("")); return; }
    const FVector2D Axis = Value.Get<FVector2D>();
    GLastMoveInputTime = FPlatformTime::Seconds();
    GLastMoveAxis = Axis;

    if (IsFlying())
    {
        // 飛行模式：WASD 沿鏡頭朝向（含 Pitch）全向移動
        const FRotator FullRot = GetControlRotation();
        if (Axis.Y != 0.f) AddMovementInput(FRotationMatrix(FullRot).GetUnitAxis(EAxis::X), Axis.Y);
        if (Axis.X != 0.f) AddMovementInput(FRotationMatrix(FullRot).GetUnitAxis(EAxis::Y), Axis.X);
    }
    else
    {
        // 固定鏡頭模式（Isometric/SideScroll：bUsePawnControlRotation=false）用春臂實際 Yaw，
        // 避免 GetControlRotation().Yaw 因滑鼠移動偏離視覺鏡頭固定方向（45°/90°）。
        const float YawDeg = SpringArm->bUsePawnControlRotation
            ? GetControlRotation().Yaw
            : SpringArm->GetComponentRotation().Yaw;
        const FRotator YawOnly(0.f, YawDeg, 0.f);
        if (Axis.Y != 0.f) AddMovementInput(FRotationMatrix(YawOnly).GetUnitAxis(EAxis::X), Axis.Y);
        if (Axis.X != 0.f) AddMovementInput(FRotationMatrix(YawOnly).GetUnitAxis(EAxis::Y), Axis.X);
    }
}

void ASkillCreatorCharacter::Look(const FInputActionValue& Value)
{
    const FVector2D Axis = Value.Get<FVector2D>();
    AddControllerYawInput(Axis.X);
    AddControllerPitchInput(Axis.Y);
}

void ASkillCreatorCharacter::MoveForward(float Value)
{
    if (Value == 0.f || !Controller) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::MoveForward", false, "Value_0_f_Controller", TEXT("")); return; }
    const FRotator YawOnly(0, GetControlRotation().Yaw, 0);
    AddMovementInput(FRotationMatrix(YawOnly).GetUnitAxis(EAxis::X), Value);
}

void ASkillCreatorCharacter::MoveRight(float Value)
{
    if (Value == 0.f || !Controller) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::MoveRight", false, "Value_0_f_Controller", TEXT("")); return; }
    const FRotator YawOnly(0, GetControlRotation().Yaw, 0);
    AddMovementInput(FRotationMatrix(YawOnly).GetUnitAxis(EAxis::Y), Value);
}

// ── Camera Mode ──────────────────────────────────────────────────────────

static FCameraModeParams DefaultParamsFor(ECameraMode Mode)
{
    FCameraModeParams P;
    switch (Mode)
    {
        case ECameraMode::ThirdPerson:
            P.ArmLength = 600.f; P.PitchDeg = -15.f; P.bUsePawnControlRotation = true;
            break;
        case ECameraMode::FirstPerson:
            P.ArmLength = 0.f;   P.PitchDeg = 0.f;   P.bUsePawnControlRotation = true;
            break;
        case ECameraMode::Isometric:
            P.ArmLength = 1200.f; P.PitchDeg = -55.f; P.bUsePawnControlRotation = false;
            P.FixedYawDeg = 45.f;
            // Godot CameraController.cs:164-171 ApplyProjection()：Isometric 用正交投影。
            P.bOrthographic = true; P.OrthoWidth = 900.f;
            break;
        case ECameraMode::SideScroll2D:
            // 對應 Godot CameraController.cs:219-226：相機在 -Z 側直接朝 +Z 看玩家，
            // Pitch=0（沒有俯角，純水平側視才是真 2D），加正交投影——2026-06-22 修正：
            // 原本 PitchDeg=-10 帶俯角、又是透視投影，兩個原因疊加讓 2D 視角看起來像
            // 「2.5D」（有透視深度線索 + 微俯角讓人看到地面延伸）。
            P.ArmLength = 900.f; P.PitchDeg = 0.f; P.bUsePawnControlRotation = false;
            P.FixedYawDeg = 90.f;
            P.bOrthographic = true; P.OrthoWidth = 900.f;
            break;
        default: break;
    }
    return P;
}

void ASkillCreatorCharacter::SetCameraMode(ECameraMode NewMode)
{
    CameraMode = NewMode;

    FCameraModeParams Params = DefaultParamsFor(NewMode);
    if (FCameraModeParams* P = CameraPresets.Find(NewMode))
        Params = *P;

    SpringArm->TargetArmLength           = Params.ArmLength;
    SpringArm->bUsePawnControlRotation   = Params.bUsePawnControlRotation;

    // Bug 1 修復：各視角設定角色朝向模式
    // 第三/一人稱：bUseControllerRotationYaw=true → 角色 Actor 跟著控制器 Yaw 轉（朝向鏡頭方向）
    // 等角/橫向：bOrientRotationToMovement=true → 角色朝向移動方向（鏡頭固定，跟鼠標旋轉無關）
    const bool bFollowController = (NewMode == ECameraMode::ThirdPerson || NewMode == ECameraMode::FirstPerson);
    bUseControllerRotationYaw = bFollowController;
    GetCharacterMovement()->bOrientRotationToMovement = !bFollowController;

    // Bug 2 修復：第三人稱啟用鏡頭位置 lag，讓角色跳躍時在畫面上有視覺位移感
    // （若 lag=0，鏡頭與角色同步升降，角色在畫面中看似不動只有地面下移）
    SpringArm->bEnableCameraLag = (NewMode == ECameraMode::ThirdPerson);
    SpringArm->CameraLagSpeed   = 4.f;

    // 對應 Godot CameraController.cs:164-171 ApplyProjection()。
    Camera->SetProjectionMode(Params.bOrthographic
        ? ECameraProjectionMode::Orthographic
        : ECameraProjectionMode::Perspective);
    if (Params.bOrthographic)
        Camera->SetOrthoWidth(Params.OrthoWidth);

    if (NewMode == ECameraMode::FirstPerson)
    {
        // 一人稱：將 SpringArm 移到頭部位置（眼高 = 128cm ≒ 兩格）
        SpringArm->SetRelativeLocation(FVector(0.f, 0.f, 128.f));
        SpringArm->SetRelativeRotation(FRotator::ZeroRotator);
    }
    else if (Params.bUsePawnControlRotation)
    {
        SpringArm->SetRelativeLocation(FVector(0.f, 0.f, 64.f));
        SpringArm->SetRelativeRotation(FRotator(Params.PitchDeg, 0.f, 0.f));
    }
    else
    {
        SpringArm->SetRelativeLocation(FVector(0.f, 0.f, 64.f));
        SpringArm->SetWorldRotation(FRotator(Params.PitchDeg, Params.FixedYawDeg, 0.f));
    }
}

void ASkillCreatorCharacter::CycleCameraMode()
{
    const ECameraMode Next = static_cast<ECameraMode>(
        (static_cast<uint8>(CameraMode) + 1) % 4);
    SetCameraMode(Next);
}

// ── Jump ────────────────────────────────────────────────────────────────

void ASkillCreatorCharacter::OnJumpStarted()
{
    StutterNote::Event(TEXT("跳躍"));
    if (SpecialStatusComp && SpecialStatusComp->bIsImmobilized) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnJumpStarted", false, "SpecialStatusComp_SpecialStatusComp_bIsImmobilized", TEXT("")); return; }
    JumpPressedTime = GetWorld()->GetTimeSeconds();
    ActivityHooks::Emit(this, TEXT("jump"));

    // P-17: JumpFactor — 讀腳下材質的跳躍倍數（只在剛起跳時生效，空中二段跳不再重算）
    float TileJumpFactor = 1.0f;
    if (!GetCharacterMovement()->IsFalling() && CachedVoxelWorld)
    {
        if (FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld())
        {
            const FGridPos Pos = WorldScale::WorldToTile(GetActorLocation(), TW->Height);
            TileJumpFactor = FMaterialRegistry::Get(TW->GetTile(Pos.X, Pos.Y + 1, Pos.Z)).JumpFactor;
        }
    }

    if (GetCharacterMovement()->IsFalling() && JumpCount < MaxJumpCount)
    {
        // 二段跳：給予額外向上衝量（0.9x JumpZVelocity）
        ++JumpCount;
        LaunchCharacter(FVector(0.f, 0.f, GetCharacterMovement()->JumpZVelocity * WorldScale::DoubleJumpVelocityMult), false, true);
        PlayAction(TEXT("jump_start"));   // 二段跳也播起跳動作（動作表沒有動畫時回 false）
    }
    else if (!GetCharacterMovement()->IsFalling())
    {
        ++JumpCount;
        // 臨時縮放 JumpZVelocity，Jump() 讀取後立刻還原（不影響後續空中物理）
        const float OrigZ = GetCharacterMovement()->JumpZVelocity;
        // 跛行：跳躍高度 −50%（高度 ∝ v²，所以速度乘 √(1−懲罰)）
        const float LimpJump = SpecialStatusComp ? FMath::Sqrt(FMath::Max(0.f, 1.f - SpecialStatusComp->TotalJumpPenalty)) : 1.f;
        GetCharacterMovement()->JumpZVelocity = OrigZ * TileJumpFactor * LimpJump;
        Jump();
        GetCharacterMovement()->JumpZVelocity = OrigZ;
        PlayAction(TEXT("jump_start"));
    }
}

void ASkillCreatorCharacter::OnJumpReleased()
{
    StopJumping();
    const float HoldDuration = GetWorld()->GetTimeSeconds() - JumpPressedTime;
    // 0.1~0.5s 按住範圍：線性插值至最多 1.5x JumpZVelocity 額外衝量
    const float Alpha = FMath::Clamp((HoldDuration - 0.1f) / 0.4f, 0.f, 1.f);
    const float Bonus = Alpha * WorldScale::JumpZVelocityCm * 1.5f;
    if (Bonus > 0.f && GetMovementComponent()->IsFalling())
        LaunchCharacter(FVector(0.f, 0.f, Bonus), false, false);
}

// ── 擊退（2026-12-24；docs/設定-擊退.md）──────────────────────────────────
bool ASkillCreatorCharacter::IsSuperArmored() const { return SpecialStatusComp && SpecialStatusComp->bHasSuperArmor; }

void ASkillCreatorCharacter::ApplyKnockbackMotion(FVector2D Dir, float DistanceTiles, float DurationSec, float UpTiles)
{
    if (!IsAlive()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ApplyKnockbackMotion", false, "IsAlive", TEXT("")); return; }
    // 同時有多個擊退只保留剩餘位移較大的，不累加
    if (bKnockActive)
    {
        const float Remaining = KnockDistance * (1.f - Knockback::Progress(KnockElapsed / FMath::Max(KnockDuration, 0.01f)));
        if (Remaining >= DistanceTiles) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ApplyKnockbackMotion", false, "Remaining_DistanceTiles", TEXT("")); return; }
    }
    FVector2D N = Dir.GetSafeNormal();
    if (N.IsNearlyZero()) N = FVector2D(1.0, 0.0);
    KnockDirWorld = FVector(N.X, N.Y, 0.0);       // 格座標 X→世界 X、格座標 Z→世界 Y
    KnockDistance = DistanceTiles;
    KnockDuration = FMath::Max(DurationSec, 0.01f);
    KnockElapsed  = 0.f;
    KnockDone     = 0.f;
    bKnockActive  = true;
    PlayAction(TEXT("knockback"));   // 被擊退動作（動作表沒有動畫時回 false）
    // 上揚：給一個能抬高 UpTiles 格的向上初速（v = √(2·g·h)，g 取角色移動元件的有效重力）
    if (UpTiles >= 1.f)
    {
        const float G = FMath::Abs(GetCharacterMovement()->GetGravityZ());
        LaunchCharacter(FVector(0.f, 0.f, FMath::Sqrt(2.f * G * UpTiles * WorldScale::TileSizeCm)), false, false);
    }
}

void ASkillCreatorCharacter::TickKnockback(float DeltaTime)
{
    if (!bKnockActive || !IsAlive()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TickKnockback", false, "bKnockActive_IsAlive", TEXT("")); return; }
    KnockElapsed += DeltaTime;
    const float X      = FMath::Clamp(KnockElapsed / KnockDuration, 0.f, 1.f);
    const float Travel = KnockDistance * Knockback::Progress(X);
    const float DeltaTiles = Travel - KnockDone;
    KnockDone = Travel;
    if (DeltaTiles > 0.f)
    {
        FHitResult Hit;
        AddActorWorldOffset(KnockDirWorld * (DeltaTiles * WorldScale::TileSizeCm), /*bSweep=*/true, &Hit);
        if (Hit.bBlockingHit)
        {
            // 撞擊傷害：只取垂直於碰撞面的速度分量（與墜落傷害同一套 ImpactDamage）
            const float Speed = Knockback::SpeedTilesPerSec(KnockDistance, KnockDuration, KnockElapsed);
            const float Vn    = Speed * FMath::Abs(static_cast<float>(FVector::DotProduct(KnockDirWorld, Hit.ImpactNormal)));
            FCombatResolver::ResolveCollision(*this, nullptr, Vn);   // 撞牆：對方是無限重的牆
            bKnockActive = false;
            SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickKnockback", "Hit_bBlockingHit");
            return;
        }
        // 撞實體：身體所在格有其他實體 → 總動能按質量反比分配給雙方，擊退停止
        if (UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr)
        {
            if (ICombatant* Other = Reg->FindAnyAt(GetPosition(), this))
            {
                const float Speed = Knockback::SpeedTilesPerSec(KnockDistance, KnockDuration, KnockElapsed);
                FCombatResolver::ResolveCollisionMomentum(*this, Other, Speed, FVector2D(KnockDirWorld.X, KnockDirWorld.Y));
                bKnockActive = false;
                SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickKnockback", "ICombatant_Other_Reg_FindAnyAt_GetPosition_this");
                return;
            }
        }
    }
    if (X >= 1.f) bKnockActive = false;
}

void ASkillCreatorCharacter::Landed(const FHitResult& Hit)
{
    // P-16: Restitution — 在 Super 之前讀落下速度（Super 之後移動元件才清零 Z 速）
    const float FallSpeedZ = FMath::Abs(GetCharacterMovement()->Velocity.Z);
    {
        const float DiagSpeedTiles = ImpactDamage::CmPerSecToTilesPerSec(FallSpeedZ, WorldScale::TileSizeCm);
        SC_DIAG(HpDiag, Warn, TEXT("落地：垂直速度=%.0fcm/s（%.1f 格/秒）→ 預估墜落傷害=%.1f｜移動狀態=%d（飛行=%d）快速下落攻擊=%d｜生命=%.1f／%.1f 無敵=%d 質量=%.1f"),
            FallSpeedZ, ImpactDamage::ToUnitSpeed(DiagSpeedTiles), ImpactDamage::FallDamage(GetEffectiveMass(), DiagSpeedTiles),
            (int32)MovementState, MovementState == EPlayerMovementState::Flying ? 1 : 0, bFastFallAttack ? 1 : 0, CurrentHp, GetMaxHp(), IsInvincible() ? 1 : 0, GetEffectiveMass());
    }

    Super::Landed(Hit);
    JumpCount = 0;

    // 墜落傷害（docs/設定-擊退.md §六）：撞擊動能 ½mv²，v＝落地前的下落速度（格/秒）；真實傷害。
    // 飛行狀態不算；取消飛行後落地照算（2026-12-24 使用者決定：要讓玩家自己注意，泰拉瑞亞也是這樣），
    // 取消飛行只讓重力接手，所以傷害隨落下高度增加。
    // K 與安全閾值是暫代值（ImpactDamage.h）。
    const bool bWasFastFallAttack = bFastFallAttack;
    bFastFallAttack = false;
    if (MovementState != EPlayerMovementState::Flying && !bWasFastFallAttack && FallSpeedZ > 1.f)
    {
        const float SpeedTiles = ImpactDamage::CmPerSecToTilesPerSec(FallSpeedZ, WorldScale::TileSizeCm);
        const float FallDmg    = ImpactDamage::FallDamage(GetEffectiveMass(), SpeedTiles);
        FCombatResolver::DealImpactDamage(*this, FallDmg);   // 套無敵與增傷，不吃防禦（真實傷害）
    }

    // 落地動作：下落速度夠大才播（小台階不播）；飛行、翻滾、滑行中落地不播。門檻 400 cm/s【待決定】
    if (FallSpeedZ > 400.f && IsAlive()
        && MovementState != EPlayerMovementState::Flying
        && MovementState != EPlayerMovementState::Rolling
        && MovementState != EPlayerMovementState::Sliding)
        PlayAction(TEXT("land"));

    if (MovementState == EPlayerMovementState::Flying) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::Landed", false, "MovementState_EPlayerMovementState_Flying", TEXT("")); return; }
    if (MovementState == EPlayerMovementState::Rolling
     || MovementState == EPlayerMovementState::Sliding) return;
    if (!IsFlying() && MovementState != EPlayerMovementState::Grounded
                    && MovementState != EPlayerMovementState::Sprinting
                    && MovementState != EPlayerMovementState::SuperSprinting
                    && MovementState != EPlayerMovementState::Guarding
                    && MovementState != EPlayerMovementState::Crouching)
    {
        MovementState = EPlayerMovementState::Grounded;
        ApplyMovementState();
    }

    // P-16: Restitution — 腳下材質反彈（FallSpeedZ 在 Super 之前已讀取）
    if (FallSpeedZ > 1.f && CachedVoxelWorld)
    {
        if (FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld())
        {
            const FGridPos Pos = WorldScale::WorldToTile(GetActorLocation(), TW->Height);
            const float Restitution = FMaterialRegistry::Get(TW->GetTile(Pos.X, Pos.Y + 1, Pos.Z)).Restitution;
            if (Restitution > 0.f)
                LaunchCharacter(FVector(0.f, 0.f, FallSpeedZ * Restitution), false, true);
        }
    }
}

// ── S-1 移動狀態機 ────────────────────────────────────────────────────────

void ASkillCreatorCharacter::ApplyMovementState()
{
    // 離開蹲伏/滑鏟狀態時取消蹲伏
    const bool bNeedsCrouch = (MovementState == EPlayerMovementState::Crouching
                             || MovementState == EPlayerMovementState::Sliding);
    if (bIsCrouched && !bNeedsCrouch) UnCrouch();

    // 特效：狀態型（防禦盾、飛行拖尾、疾跑拖尾）——狀態改變時換掉附著的特效（2027-01-02；沒素材靜默略過）
    {
        static TWeakObjectPtr<UNiagaraComponent> StateFx;
        static FName StateFxId;
        FName Want = NAME_None;
        switch (MovementState)
        {
            case EPlayerMovementState::Guarding:       Want = FName(EffectId::GuardShield); break;
            case EPlayerMovementState::Flying:
            case EPlayerMovementState::FastFlying:     Want = FName(EffectId::FlyTrail); break;
            case EPlayerMovementState::Sprinting:
            case EPlayerMovementState::SuperSprinting: Want = FName(EffectId::SprintTrail); break;
            default: break;
        }
        if (Want != StateFxId || !StateFx.IsValid())
        {
            if (UNiagaraComponent* Old = StateFx.Get()) Old->Deactivate();
            StateFx.Reset();
            StateFxId = Want;
            if (!Want.IsNone())
                if (UEffectPlayer* Pl = UEffectPlayer::Get(this))
                {
                    UEffectPlayer::FPlayParams P; P.AttachTo = GetRootComponent(); P.bPersistent = true;
                    P.Scale = (MovementState == EPlayerMovementState::FastFlying || MovementState == EPlayerMovementState::SuperSprinting) ? 1.5f : 1.f;
                    StateFx = Pl->Play(Want, P);
                }
        }
    }

    switch (MovementState)
    {
        case EPlayerMovementState::Grounded:
        case EPlayerMovementState::Guarding:
            GetCharacterMovement()->MaxWalkSpeed = WorldScale::WalkSpeedCm;
            break;
        case EPlayerMovementState::Sprinting:
            GetCharacterMovement()->MaxWalkSpeed = WorldScale::WalkSpeedCm * 2.f;
            break;
        case EPlayerMovementState::SuperSprinting:
            GetCharacterMovement()->MaxWalkSpeed = WorldScale::WalkSpeedCm * 4.f;
            break;
        case EPlayerMovementState::Flying:
            GetCharacterMovement()->MaxFlySpeed = WorldScale::WalkSpeedCm * 2.5f;
            break;
        case EPlayerMovementState::FastFlying:
            GetCharacterMovement()->MaxFlySpeed = WorldScale::WalkSpeedCm * 5.f;
            break;
        case EPlayerMovementState::Crouching:
            GetCharacterMovement()->MaxWalkSpeedCrouched = WorldScale::WalkSpeedCm * 0.5f;
            if (!bIsCrouched) Crouch();
            break;
        case EPlayerMovementState::Rolling:
            GetCharacterMovement()->MaxWalkSpeed = WorldScale::WalkSpeedCm * 1.5f;
            break;
        case EPlayerMovementState::Sliding:
            GetCharacterMovement()->MaxWalkSpeed = WorldScale::WalkSpeedCm * 2.f;
            if (!bIsCrouched) Crouch();
            break;
    }
    ApplyLocomotionAnim();
}

void ASkillCreatorCharacter::StartSprint()
{
    if (SpecialStatusComp && SpecialStatusComp->bBlocksSprintRoll && !IsFlying()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::StartSprint", false, "SpecialStatusComp_SpecialStatusComp_bBlocksSprintRoll_Is", TEXT("")); return; }
    if (IsFlying())
    {
        if (MovementState != EPlayerMovementState::FastFlying)
        {
            MovementState = EPlayerMovementState::FastFlying;
            ApplyMovementState();
        }
    }
    else if (MovementState == EPlayerMovementState::Grounded
          || MovementState == EPlayerMovementState::Crouching)
    {
        if (IsCrouching()) EndCrouch();
        MovementState = EPlayerMovementState::Sprinting;
        ApplyMovementState();
        // 長按 1 秒後升級至超速
        GetWorldTimerManager().SetTimer(SprintTimer, FTimerDelegate::CreateLambda([this]()
        {
            if (MovementState == EPlayerMovementState::Sprinting)
            {
                MovementState = EPlayerMovementState::SuperSprinting;
                ApplyMovementState();
            }
        }), 1.f, false);
    }
}

void ASkillCreatorCharacter::EndSprint()
{
    GetWorldTimerManager().ClearTimer(SprintTimer);
    if (MovementState == EPlayerMovementState::Sprinting
     || MovementState == EPlayerMovementState::SuperSprinting)
    {
        MovementState = EPlayerMovementState::Grounded;
        ApplyMovementState();
    }
    else if (MovementState == EPlayerMovementState::FastFlying)
    {
        MovementState = EPlayerMovementState::Flying;
        ApplyMovementState();
    }
}

bool ASkillCreatorCharacter::CanFly() const
{
    return bNaturalFlight || (SpecialStatusComp && SpecialStatusComp->bGrantsFlight);
}

void ASkillCreatorCharacter::ToggleFlight()
{
    if (!IsFlying() && !CanFly()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ToggleFlight", false, "IsFlying_CanFly", TEXT("")); return; }
    if (IsFlying())
    {
        MovementState = EPlayerMovementState::Grounded;
        GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        GetCharacterMovement()->GravityScale = WorldScale::GravityScaleMult;
        ApplyMovementState();
    }
    else
    {
        // 允許從任意狀態（空中或地面）進入飛行，避免 K 在跳躍同幀按下時 IsFalling() 尚未更新而靜默失敗。
        MovementState = EPlayerMovementState::Flying;
        GetCharacterMovement()->SetMovementMode(MOVE_Flying);
        GetCharacterMovement()->GravityScale = 0.f;
        ApplyMovementState();
    }
}

void ASkillCreatorCharacter::FlyDown()
{
    if (!IsFlying()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::FlyDown", false, "IsFlying", TEXT("")); return; }
    MovementState = EPlayerMovementState::Grounded;
    GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    GetCharacterMovement()->GravityScale = WorldScale::GravityScaleMult;
    // 2026-12-24 使用者決定：取消飛行只讓重力接手（原本一按就給 3× 步行速度的向下衝量＝終端速度，
    // 加上墜落傷害會一按必死）。落地速度由實際下落高度決定，傷害隨高度增加。
}

// ── S-3 鎖敵 ─────────────────────────────────────────────────────────────

void ASkillCreatorCharacter::ToggleAutoLockMode()
{
    bAutoLockMode = !bAutoLockMode;
    AutoLockTimer = 0.f;
    if (bAutoLockMode) AcquireBestLockTarget();   // 立刻試著鎖一次
    else LockedTarget = nullptr;                  // 關閉時解除目前的鎖定
    BroadcastHooks::Send(this, bAutoLockMode ? TEXT("autolock_on") : TEXT("autolock_off"));
}

bool ASkillCreatorCharacter::TryToggleLockTarget()
{
    if (LockedTarget) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TryToggleLockTarget", "LockedTarget"); LockedTarget = nullptr; return true; }
    return AcquireBestLockTarget();
}

bool ASkillCreatorCharacter::AcquireBestLockTarget()
{
    if (!CachedEnemyMgr) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::AcquireBestLockTarget", false, "CachedEnemyMgr", TEXT("")); return false; }

    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::AcquireBestLockTarget", false, "PC", TEXT("")); return false; }

    int32 VX = 0, VY = 0;
    PC->GetViewportSize(VX, VY);
    const FVector2D ScreenCenter(VX * 0.5f, VY * 0.5f);
    const float MaxDistCm = WorldScale::TileSizeCm * WorldScale::GrainCurrent * 25.f; // 25 遊戲單位

    AEnemy* Best     = nullptr;
    float   BestScore = FLT_MAX;

    for (AEnemy* E : CachedEnemyMgr->GetEnemies())
    {
        if (!E || !E->IsAlive()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::AcquireBestLockTarget", "E_E_IsAlive"); continue; }
        const float Dist = FVector::Dist(GetActorLocation(), E->GetActorLocation());
        if (Dist > MaxDistCm) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::AcquireBestLockTarget", "Dist_MaxDistCm"); continue; }

        FVector2D SP;
        if (!PC->ProjectWorldLocationToScreen(E->GetActorLocation(), SP)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::AcquireBestLockTarget", "PC_ProjectWorldLocationToScreen_E_GetActorLocation_SP"); continue; }

        // 距離分數 + 螢幕中心偏移分數（各佔一半）
        const float Score = Dist / MaxDistCm + FVector2D::Distance(SP, ScreenCenter) / 500.f;
        if (Score < BestScore) { BestScore = Score; Best = E; }
    }

    LockedTarget = Best;
    return Best != nullptr;
}

void ASkillCreatorCharacter::SwitchToNextLockTarget()
{
    if (!CachedEnemyMgr) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::SwitchToNextLockTarget", false, "CachedEnemyMgr", TEXT("")); return; }
    const float MaxDistCm = WorldScale::TileSizeCm * WorldScale::GrainCurrent * 25.f;

    TArray<AEnemy*> Valid;
    for (AEnemy* E : CachedEnemyMgr->GetEnemies())
    {
        if (E && E->IsAlive() && FVector::Dist(GetActorLocation(), E->GetActorLocation()) <= MaxDistCm)
            Valid.Add(E);
    }
    if (Valid.IsEmpty()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::SwitchToNextLockTarget", "Valid_IsEmpty"); LockedTarget = nullptr; return; }

    const int32 Cur = Valid.IndexOfByKey(LockedTarget.Get());
    LockedTarget = Valid[(Cur + 1) % Valid.Num()];
}

// ── S-2 攻擊框架（骨架）──────────────────────────────────────────────────

void ASkillCreatorCharacter::PerformLightAttack()
{
    if (!IsAlive() || !CachedEnemyMgr) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformLightAttack", false, "IsAlive_CachedEnemyMgr", TEXT("")); return; }

    // 傷害基底：20 × 熱鍵欄武器 AtkMult（對應 Godot SpellCaster.cs:128 meleeDmg = 20f * AtkMult）
    const FItemStack& ActiveWpn = InventoryComp ? InventoryComp->GetActiveItem() : FItemStack{};
    const bool bIsWeapon  = !ActiveWpn.IsEmpty() && FItemRegistry::Get(ActiveWpn.ItemId).bIsWeapon;
    const float AtkMult   = bIsWeapon ? FItemRegistry::Get(ActiveWpn.ItemId).AtkMult : 1.f;
    const float PhysAtk   = FMath::Max(20.f * AtkMult, Stats.Strength);
    const float GameUnit = WorldScale::TileSizeCm * WorldScale::GrainCurrent;
    const FVector Center = GetActorLocation() + GetActorForwardVector() * GameUnit * 1.5f;

    auto* GI  = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    auto* Sub = GI ? GI->GetSubsystem<UCombatStateSubsystem>() : nullptr;

    AMirrorImageActor::DestroyInRadius(GetWorld(), Center, GameUnit, this);   // 打到鏡像假身：假身消失
    const FAttackerInfo PlayerAtkInfo = FCombatResolver::MakeAttackerInfo(*this);  // 攻擊力懲罰＋身上元素併入克制
    const float PitchUpRad = FMath::DegreesToRadians(FRotator::NormalizeAxis(GetControlRotation().Pitch));   // 往上瞄打頭、往下瞄打腿（身體部位；2026-12-26）
    for (AEnemy* E : CachedEnemyMgr->GetEnemies())
    {
        if (!E || !E->IsAlive()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::PerformLightAttack", "E_E_IsAlive"); continue; }
        if (FVector::Dist(Center, E->GetActorLocation()) <= GameUnit)
        {
            FAttackerInfo HitInfo = PlayerAtkInfo; HitInfo.Hit = FCombatResolver::MakeMeleeHit(*this, *E, PitchUpRad);
            E->TakePhysicalDamage(PhysAtk, &Stats, nullptr, &HitInfo);
            if (Sub) Sub->OnPlayerDealtDamage(PhysAtk);
            OnAttackHit.Broadcast(EAttackType::Light, E);
        }
    }
}

// ── Panel / Debug Key Handlers ──────────────────────────────────────────

void ASkillCreatorCharacter::OnToggleCameraMode()
{
    CycleCameraMode();
}

void ASkillCreatorCharacter::OnDebugTrace()
{
    FSpellGlobalState& Globals = USpellCaster::GetSharedGlobalState().Get();
    Globals.bTraceMode = !Globals.bTraceMode;
    if (GEngine)
        GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Yellow,
            FString::Printf(TEXT("[F3] TraceMode: %s"),
                Globals.bTraceMode ? TEXT("ON") : TEXT("OFF")));
}

void ASkillCreatorCharacter::OnDebugSnapshotTake()
{
    auto* GI   = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    auto* Snap = GI ? GI->GetSubsystem<USnapshotManager>() : nullptr;
    if (!Snap) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnDebugSnapshotTake", false, "Snap", TEXT("")); return; }

    static const TArray<AEnemy*> NoEnemies;
    const TArray<AEnemy*>& Enemies = CachedEnemyMgr ? CachedEnemyMgr->GetEnemies() : NoEnemies;
    Snap->TakeSnapshot(this, Enemies, CachedVoxelWorld);
    if (GEngine)
        GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Green,
            FString::Printf(TEXT("[F5] 快照已儲存（堆疊深度 %d）"), Snap->StackDepth()));
}

void ASkillCreatorCharacter::OnDebugSnapshotApply()
{
    auto* GI   = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    auto* Snap = GI ? GI->GetSubsystem<USnapshotManager>() : nullptr;
    if (!Snap) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnDebugSnapshotApply", false, "Snap", TEXT("")); return; }

    static const TArray<AEnemy*> NoEnemies;
    const TArray<AEnemy*>& Enemies = CachedEnemyMgr ? CachedEnemyMgr->GetEnemies() : NoEnemies;
    bool bOk = Snap->ApplyLatest(this, Enemies, CachedVoxelWorld);
    if (GEngine)
        GEngine->AddOnScreenDebugMessage(-1, 3.f, bOk ? FColor::Green : FColor::Red,
            bOk ? TEXT("[F6] 快照已還原") : TEXT("[F6] 無快照可還原"));
}

// ── F1/F2/F4 開發者工具（對應 Godot TogglePaint/DebugCoord/DebugSurvival）─────

void ASkillCreatorCharacter::OnDebugPaint()
{
    bDebugPaintEnabled = !bDebugPaintEnabled;

    APlayerController* PC = Cast<APlayerController>(GetController());
    if (ASkillCreatorHUD* HUD = PC ? Cast<ASkillCreatorHUD>(PC->GetHUD()) : nullptr)
        HUD->ToggleDebugPaint();

    if (GEngine)
        GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Yellow,
            bDebugPaintEnabled
                ? TEXT("[F1] 畫筆模式 ON（左鍵塗材質 / 右鍵清除）")
                : TEXT("[F1] 畫筆模式 OFF"));
}

void ASkillCreatorCharacter::OnDebugCoord()
{
    bDebugCoordEnabled = !bDebugCoordEnabled;
    if (!bDebugCoordEnabled && GEngine)
        GEngine->RemoveOnScreenDebugMessage(9901);
}

void ASkillCreatorCharacter::OnDebugSurvival()
{
    bDebugSurvivalEnabled = !bDebugSurvivalEnabled;
    if (!bDebugSurvivalEnabled && GEngine)
        GEngine->RemoveOnScreenDebugMessage(9902);
}

// ── Spell Input ─────────────────────────────────────────────────────────

void ASkillCreatorCharacter::HandleSpellInput()
{
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::HandleSpellInput", false, "PC", TEXT("")); return; }

    // J+U 重攻擊：U 觸發時若 J 已蓄力 ≥ HeavyAttackMinCharge → 重攻（阻斷施法）
    if (PC->IsInputKeyDown(EKeys::U) && bChargingAttack && AttackChargeTimer >= HeavyAttackMinCharge)
    {
        PerformHeavyAttack();
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::HandleSpellInput", "PC_IsInputKeyDown_EKeys_U_bChargingAttack_AttackChargeTi");
        return;
    }

    if (!SpellCasterComp) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::HandleSpellInput", false, "SpellCasterComp", TEXT("")); return; }

    const bool bU = PC->IsInputKeyDown(EKeys::U);
    const bool bI = PC->IsInputKeyDown(EKeys::I);
    const bool bO = PC->IsInputKeyDown(EKeys::O);
    const bool bP = PC->IsInputKeyDown(EKeys::P);

    // Longest combination takes priority (matches Godot InputBindings logic)
    int32 Slot = -1;
    if      (bU && bI && bO && bP) Slot = 9;
    else if (bI && bO && bP)       Slot = 8;
    else if (bU && bI && bO)       Slot = 7;
    else if (bO && bP)             Slot = 6;
    else if (bI && bO)             Slot = 5;
    else if (bU && bI)             Slot = 4;
    else if (bP)                   Slot = 3;
    else if (bO)                   Slot = 2;
    else if (bI)                   Slot = 1;
    else if (bU)                   Slot = 0;

    if (Slot >= 0)
    {
        // Phase C-1：封技/結凍/石化/暈眩/麻痺/極度恐懼 → 阻斷施法
        if (SpecialStatusComp && SpecialStatusComp->bCannotCastSkills) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::HandleSpellInput", false, "SpecialStatusComp_SpecialStatusComp_bCannotCastSkills", TEXT("")); return; }
        SpellCasterComp->TryCastSlot(Slot);
    }
}

// ── Mining / Placement ──────────────────────────────────────────────────
// 對應 Godot Main.cs:1197-1287（採掘/放置主迴圈）+ PlayerController.cs:430-471（TickMining）。

void ASkillCreatorCharacter::OnMine()
{
    StutterNote::Event(TEXT("挖掘"));
    if (bEating) { SC_DECISION_CHANGE(MineDecision, "OnMine", false, "Eating", TEXT("")); return; }   // 吃東西時手被占用
    // 持有道具時，長按也是使用道具（覆寫採礦），docs/plan-item-crafting-system.md §衝突3。
    // rising-edge 防止長按期間每幀重複使用（同 bRightMouseWasPressed 同款防重複機制）。
    if (InventoryComp)
    {
        const FItemStack& Active = InventoryComp->GetActiveItem();
        if (!Active.IsEmpty() && FItemRegistry::Get(Active.ItemId).bIsConsumable)
        {
            if (!bMineWasPressed) { bMineWasPressed = true; UseConsumable(); }
            SC_DECISION_CHANGE(MineDecision, "OnMine", false, "HoldingConsumable", TEXT("物品=%d"), (int32)Active.ItemId);
            return;
        }
    }

    if (!CachedVoxelWorld) { SC_DECISION_CHANGE(MineDecision, "OnMine", false, "NoVoxelWorld", TEXT("")); CancelMining(); CancelCollect(); return; }
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) { SC_DECISION_CHANGE(MineDecision, "OnMine", false, "NoTileWorld", TEXT("")); CancelMining(); CancelCollect(); return; }
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC) { SC_DECISION_CHANGE(MineDecision, "OnMine", false, "NoController", TEXT("")); CancelMining(); CancelCollect(); return; }

    // W-D：採集分流 — 在 tile raycast 之前先找最近的 ICollectible Entity
    // （範圍 = WorldScale::MiningRangeTiles tiles 球形 overlap；Entity 優先於 tile）
    {
        const float CollectRangeCm = WorldScale::MiningRangeTiles * WorldScale::TileSizeCm;
        TArray<FOverlapResult> Overlaps;
        FCollisionQueryParams QParams;
        QParams.AddIgnoredActor(this);
        GetWorld()->OverlapMultiByChannel(Overlaps,
            GetActorLocation(), FQuat::Identity,
            ECC_WorldDynamic,
            FCollisionShape::MakeSphere(CollectRangeCm),
            QParams);

        AActor* NearestCollectible = nullptr;
        float   NearestDist        = FLT_MAX;
        for (const FOverlapResult& R : Overlaps)
        {
            AActor* A = R.GetActor();
            if (!A || !A->Implements<UCollectible>()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnMine", "A_A_Implements_UCollectible"); continue; }
            if (!Cast<ICollectible>(A)->CanBeCollected(PC)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnMine", "Cast_ICollectible_A_CanBeCollected_PC"); continue; }
            const float D = FVector::Dist(GetActorLocation(), A->GetActorLocation());
            if (D < NearestDist) { NearestDist = D; NearestCollectible = A; }
        }

        // 雜草與採集植物已改成 ISM 實例（UPlantSubsystem），不是 Actor，另外查最近的；兩邊取較近者
        // 2027-01-02：改成「對準才採」。原本身邊 12 公尺內只要有一棵雜草就永遠走採集、return，挖不到地形（ui40 實測：挖掘×24 次/3 秒，沒有 [MineSwing]、動作=None）。
        // 現在只有視線上（半徑 45cm 內）、且沒被更近的地形擋住的植物才算；沒對準就繼續往下挖地形。
        UPlantSubsystem* PlantSys = GetWorld()->GetSubsystem<UPlantSubsystem>();
        FPlantRef PlantRef; float PlantDist = FLT_MAX;
        bool bPlant = false;
        if (PlantSys)
        {
            FVector AimLoc; FRotator AimRot;
            PC->GetPlayerViewPoint(AimLoc, AimRot);
            const FVector AimDir = AimRot.Vector();
            const FRaycastResult3D AimHit = TW->Raycast(WorldScale::WorldToTileF(AimLoc, TW->Height), WorldScale::DirToVoxel(AimDir), static_cast<float>(WorldScale::MiningRangeTiles));
            const float TerrainCm = AimHit.bHit ? AimHit.Distance * WorldScale::TileSizeCm : CollectRangeCm;
            float Along = 0.f;
            if (PlantSys->FindAlongRay(AimLoc, AimDir, FMath::Min(CollectRangeCm, TerrainCm + 30.f), 45.f, PlantRef, Along))
            {
                PlantDist = Along;
                bPlant = PlantDist < NearestDist;
            }
        }

        if (bPlant)
        {
            CancelMining();
            if (CollectPlant != PlantRef)
            {
                CollectPlant    = PlantRef;
                CollectTarget.Reset();
                CollectProgress = 0.f;
            }
            CollectProgress += GetWorld()->GetDeltaSeconds();
            if (CollectProgress >= CollectFixedTime)
            {
                PlantSys->Collect(PlantRef, PC);
                CancelCollect();
            }
            SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnMine", "bPlant");
            return;
        }
        if (NearestCollectible)
        {
            CancelMining();
            if (CollectTarget.Get() != NearestCollectible)
            {
                CollectTarget   = NearestCollectible;
                CollectPlant    = FPlantRef();
                CollectProgress = 0.f;
            }
            CollectProgress += GetWorld()->GetDeltaSeconds();
            if (CollectProgress >= CollectFixedTime)
            {
                Cast<ICollectible>(NearestCollectible)->Collect(PC);
                CancelCollect();
            }
            SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnMine", "NearestCollectible");
            return;
        }
        CancelCollect();
    }

    FVector CamLoc;
    FRotator CamRot;
    PC->GetPlayerViewPoint(CamLoc, CamRot);
    const FVector CamDir = CamRot.Vector();

    const FVector TileStart = WorldScale::WorldToTileF(CamLoc, TW->Height);
    const FVector VoxDir    = WorldScale::DirToVoxel(CamDir);

    // Godot Main.cs:1012 Raycast 最遠 50 game-units；UE5 tile 換算後應至少到 MiningRangeTiles。
    // 舊值 10.f tiles = 62.5cm，遠小於 MiningRangeTiles(192 tiles=12m)，玩家完全採不到任何方塊。
    FRaycastResult3D Hit = TW->Raycast(TileStart, VoxDir, static_cast<float>(WorldScale::MiningRangeTiles));
    if (!Hit.bHit) { SC_DECISION_CHANGE(MineDecision, "OnMine", false, "RayMiss", TEXT("射程格=%d 起點=(%.1f,%.1f,%.1f) 方向=(%.2f,%.2f,%.2f)"), (int32)WorldScale::MiningRangeTiles, TileStart.X, TileStart.Y, TileStart.Z, VoxDir.X, VoxDir.Y, VoxDir.Z); CancelMining(); return; }

    // 採掘距離限制（Godot PlayerController.cs:42 MiningRange => BodyH * 6f）
    const FGridPos PlayerPos = GetPosition();
    const FGridPos TargetPos(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z);
    if (PlayerPos.EuclideanDistance(TargetPos) > static_cast<float>(WorldScale::MiningRangeTiles))
    {
        SC_DECISION_CHANGE(MineDecision, "OnMine", false, "OutOfRange", TEXT("距離格=%.1f 上限=%d"), PlayerPos.EuclideanDistance(TargetPos), (int32)WorldScale::MiningRangeTiles);
        CancelMining();
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnMine", "PlayerPos_EuclideanDistance_TargetPos_static_cast_float_");
        return;
    }

    // K-12：F1 畫筆模式——左鍵立即塗 HUD->ActivePaintMaterial（取代採掘），不消耗
    // MiningProgress/工具判定。對應 Godot Main.cs:569-583 材質按鈕意圖（Godot 本身
    // 該處理器只是 GD.Print stub，UE5 版本改為真正落地塗繪）。
    if (bDebugPaintEnabled)
    {
        if (ASkillCreatorHUD* HUD = Cast<ASkillCreatorHUD>(PC->GetHUD()))
        {
            for (const FIntVector& Off : FPlacementShape::GetOffsets(EPlacementShape::Cube, HUD->PaintBrushRadius))
                TW->SetTile(Hit.HitCell.X + Off.X, Hit.HitCell.Y + Off.Y, Hit.HitCell.Z + Off.Z,
                            HUD->ActivePaintMaterial);
        }
        SC_DECISION_CHANGE(MineDecision, "OnMine", false, "DebugPaintMode", TEXT(""));
        return;
    }

    // ── 漸進式採掘（2027-01-02 重寫；docs/plan-採掘系統.md）──────────────
    // 採掘時間 ＝ 基準時間 × 硬度 ÷ (工具挖掘效率 × 匹配係數) × 體積^0.5；形狀內取最難挖的那格；
    // 範圍內只要有一格採集力不夠（鎬力／斧力／鑽力），整個形狀變紅、不能採掘。進度 0～1，放開就歸零（OnMineReleased）。
    const EMaterialType TargetMat = TW->GetTile(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z);
    const FMaterialData& MatData  = FMaterialRegistry::Get(TargetMat);
    if (!MatData.bIsMineable) { SC_DECISION_CHANGE(MineDecision, "OnMine", false, "NotMineable", TEXT("材質=%s 格=(%d,%d,%d)"), *UEnum::GetValueAsString(TargetMat), Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z); CancelMining(); return; }

    MiningAdapter::FMineEval Ev;
    {
        const bool bEvalOk = EvaluateMineAt(Hit.HitCell, Ev);
        if (!bEvalOk || Ev.R.bBlocked)
        {
            if (bEvalOk) { SC_DECISION_CHANGE(MineDecision, "OnMine", false, "ToolTooWeakOrBlocked", TEXT("材質=%s 格=(%d,%d,%d)"), *UEnum::GetValueAsString(TargetMat), Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z); }
            else { SC_DECISION_CHANGE(MineDecision, "OnMine", false, "EvaluateFailed", TEXT("材質=%s 格=(%d,%d,%d)"), *UEnum::GetValueAsString(TargetMat), Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z); }
            CancelMining(); return;
        }
    }
    SC_DECISION_CHANGE(MineDecision, "OnMine", true, "Mining", TEXT("材質=%s 格=(%d,%d,%d) 進度=%.2f"), *UEnum::GetValueAsString(TargetMat), Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z, MiningProgress);

    // 換目標、換工具、改形狀或大小 → 重置進度
    int32 MineShapeKey = 0;
    if (const ASkillCreatorHUD* KH = PC->GetHUD<ASkillCreatorHUD>()) MineShapeKey = static_cast<int32>(KH->ActiveShape) * 1000 + FMath::RoundToInt(KH->PlaceSize * 10.f) + (KH->bPerfectRemove ? 100000 : 0);
    const int32 NewKey = static_cast<int32>(HashCombine(HashCombine(GetTypeHash(static_cast<int32>(InventoryComp ? InventoryComp->GetActiveItem().ItemId : EItemId::None)),
                                                 GetTypeHash(static_cast<int32>(MineShapeKey))), GetTypeHash(Ev.PerfectUnitId)));
    if (!MiningTarget.IsSet() || MiningTarget.GetValue() != Hit.HitCell || MiningKey != NewKey)
    {
        MiningTarget   = Hit.HitCell;
        MiningKey      = NewKey;
        MiningProgress = 0.f;
    }

    MiningProgress += GetWorld()->GetDeltaSeconds() / FMath::Max(0.01f, Ev.TimeSec());
    // 採掘揮動（動畫藍圖路線）：砍木頭或樹葉播 chop，其餘播 mine；上一下還沒播完不重播。沒有動畫時 PlayAction 回 false，維持原樣。
    if (bUsingAnimBP && GetMesh())
        if (UCharacterAnimInstance* SwingAI = Cast<UCharacterAnimInstance>(GetMesh()->GetAnimInstance()))
            if (!SwingAI->IsActionPlaying())
            {
                // 揮動速率跟採掘秒數連動（docs/plan-採掘系統.md §十三 方案 B）：倍率＝動作原長 ÷ 採掘秒數，夾在 Min～Max 之間；
                // 秒數很短就揮快一點、很長就揮慢一點，超出範圍的部分靠連續重播吸收。每一下開始時決定，中途秒數變了要到下一下才生效。
                static TAutoConsoleVariable<float> CVarSwingRateMin(TEXT("Mining.SwingRateMin"), 0.7f, TEXT("採掘揮動速率倍率下限"));
                static TAutoConsoleVariable<float> CVarSwingRateMax(TEXT("Mining.SwingRateMax"), 1.6f, TEXT("採掘揮動速率倍率上限（1＝不依秒數調整時把 Min／Max 都設 1）"));
                const FName SwingId = (TargetMat == EMaterialType::Wood || TargetMat == EMaterialType::Leaves) ? FName(TEXT("chop")) : FName(TEXT("mine"));
                const float SwingLen = SwingAI->GetActionLengthSec(SwingId);
                float SwingRate = 1.f;
                if (SwingLen > KINDA_SMALL_NUMBER)
                    SwingRate = FMath::Clamp(SwingLen / FMath::Max(0.05f, Ev.TimeSec()), CVarSwingRateMin.GetValueOnGameThread(), FMath::Max(CVarSwingRateMin.GetValueOnGameThread(), CVarSwingRateMax.GetValueOnGameThread()));
                SC_DIAG(MineSwing, Info, TEXT("%s 動作長 %.2f 秒、採掘 %.2f 秒 → 速率 %.2f"), *SwingId.ToString(), SwingLen, Ev.TimeSec(), SwingRate);
                PlayAction(SwingId, SwingRate);
            }
    if (MiningProgress < 1.f) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnMine", false, "MiningProgress_1_f", TEXT("")); return; }

    CancelMining();
    ActivityHooks::Emit(this, TEXT("mine"));   // 實體行為事件：挖掉一塊（中心格挖穿才記，不逐格記）
    float PickP = 0.f, AxeP = 0.f, DrillP = 0.f;   // 採集力（進度走完時全部格子都通過 Evaluate 的檢查，這裡只是沿用原本的逐格保險判斷）
    if (InventoryComp) InventoryComp->GetActiveHarvestPowers(PickP, AxeP, DrillP);

    // 讀取 HUD 的形狀/完美移除設定（N 鍵 ShapeMenuWidget 設定；預設 Cube + 1 格，
    // 對應 Godot Main.cs:71-72 _activeShape=Cube / _shapeRadius=PlayerH/6）
    EPlacementShape Shape = EPlacementShape::Cube;
    float Radius = 1.f;   // 大小（格），對齊格線
    bool  bPerfectRemove = true;
    if (ASkillCreatorHUD* HUD = Cast<ASkillCreatorHUD>(PC->GetHUD()))
    {
        Shape  = HUD->ActiveShape;
        Radius = HUD->PlaceSize;
        bPerfectRemove = HUD->bPerfectRemove;
    }

    // K-5：完美移除分流（對應 Main.cs:1203-1225）。採掘前先查目標格是否屬於某個
    // PlacedUnit；若是且開啟完美移除，整個 Unit 的剩餘格子一起摧毀，不做形狀採掘。
    FPlacedObjectRegistry& Registry = CachedVoxelWorld->GetPlacedRegistry();
    FPlacedUnit* HitUnit = bPerfectRemove ? Registry.FindAtTile(Hit.HitCell) : nullptr;

    if (HitUnit)
    {
        TArray<FIntVector> Remaining = HitUnit->Tiles.Array();
        const int32 UnitId = HitUnit->PlacedUnitId;
        Registry.Unregister(UnitId);  // 對應 Main.cs:1218 RemoveUnit（先於摧毀，避免 NotifyDestroyed 競爭）
        for (const FIntVector& P : Remaining)
            if (TW->GetTile(P.X, P.Y, P.Z) != EMaterialType::Air
                && FMaterialRegistry::CanHarvest(TW->GetTile(P.X, P.Y, P.Z), PickP, AxeP, DrillP))
                TW->DestroyTile(P.X, P.Y, P.Z, EDestroyReason::ShapeMining);
    }
    else
    {
        // 一般形狀採掘路線（世界原生 tile 或完美移除關閉；對應 Main.cs:1228-1235）
        TW->DestroyTile(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z, EDestroyReason::ShapeMining);
        int32 DiagShapeCells = 1, DiagAir = 0, DiagCant = 0;
        for (const FIntVector& Off : FPlacementShape::GetAlignedOffsets(Shape, Radius, Hit.HitCell))
        {
            if (Off == FIntVector::ZeroValue) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnMine", "Off_FIntVector_ZeroValue"); continue; }
            ++DiagShapeCells;
            const int32 tx = Hit.HitCell.X + Off.X;
            const int32 ty = Hit.HitCell.Y + Off.Y;
            const int32 tz = Hit.HitCell.Z + Off.Z;
            if (TW->GetTile(tx, ty, tz) == EMaterialType::Air) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnMine", "TW_GetTile_tx_ty_tz_EMaterialType_Air"); ++DiagAir; continue; }
            if (FMaterialRegistry::CanHarvest(TW->GetTile(tx, ty, tz), PickP, AxeP, DrillP))
                TW->DestroyTile(tx, ty, tz, EDestroyReason::ShapeMining);
            else ++DiagCant;
        }
        SC_DIAG(MineDiag, Warn, TEXT("形狀共 %d 格：本來就是空氣（可能是還沒載入的區塊）=%d 採集力不夠=%d 實際挖掉=%d"), DiagShapeCells, DiagAir, DiagCant, DiagShapeCells - DiagAir - DiagCant);
    }

    {
        const int32 NonAir = 0;
        (void)NonAir;
        SC_DIAG(MineDiag, Warn, TEXT("挖掉一次：形狀=%d 邊長=%.2f 格（約 %.0f tile）｜中心tile=(%d,%d,%d) 材質=%d｜完美移除單元=%d｜玩家tile=(%d,%d,%d)｜採集力 鎬=%.1f 斧=%.1f 鑽=%.1f"),
            (int32)Shape, Radius, Radius * WorldScale::GrainCurrent, Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z, (int32)TargetMat, HitUnit ? 1 : 0,
            PlayerPos.X, PlayerPos.Y, PlayerPos.Z, PickP, AxeP, DrillP);
    }
    // 整個形狀採掘只 spawn 1 個掉落物（對應 Main.cs:1238；ShapeMining 在
    // UDroppedItemManager::SpawnForReason 已不再 per-tile 生成，這裡顯式呼叫一次）
    if (UWorld* W = GetWorld())
        if (UDroppedItemManager* DropMgr = W->GetSubsystem<UDroppedItemManager>())
            DropMgr->SpawnForReason(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z, TargetMat, EDestroyReason::Mining);
}

// 2027-01-02：評估「以 Center 為中心、目前採掘形狀」這一次採掘（高亮與實際採掘共用）
bool ASkillCreatorCharacter::EvaluateMineAt(const FIntVector& Center, MiningAdapter::FMineEval& Out) const
{
    Out = MiningAdapter::FMineEval();
    if (!CachedVoxelWorld) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::EvaluateMineAt", false, "CachedVoxelWorld", TEXT("")); return false; }
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!TW || !PC) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::EvaluateMineAt", false, "TW_PC", TEXT("")); return false; }
    EPlacementShape Shape = EPlacementShape::Cube;
    float Radius = 1.f;
    bool bPerfectRemove = true;
    if (const ASkillCreatorHUD* HUD = PC->GetHUD<ASkillCreatorHUD>())
    {
        Shape = HUD->ActiveShape; Radius = HUD->PlaceSize; bPerfectRemove = HUD->bPerfectRemove;
    }
    float SpeedMul = 1.f;   // 採掘疲勞（3 層各 0.3，上限 0.9）
    if (SpecialStatusComp && SpecialStatusComp->TotalMiningSpeedPenalty > 0.f)
        SpeedMul = 1.f - FMath::Clamp(SpecialStatusComp->TotalMiningSpeedPenalty, 0.f, 0.9f);
    return MiningAdapter::Evaluate(TW, &CachedVoxelWorld->GetPlacedRegistry(), Center, Shape, Radius, bPerfectRemove, InventoryComp, SpeedMul, Out);
}

bool ASkillCreatorCharacter::ThrowCaptureDevice(int32 HotbarIdx, EItemId ItemId)
{
    UCaptureSubsystem* CS = GetWorld() ? GetWorld()->GetSubsystem<UCaptureSubsystem>() : nullptr;
    return CS && CS->Throw(this, HotbarIdx, ItemId);
}

// Mining.Dump：列出準心目標的採掘資料
void ASkillCreatorCharacter::DumpMiningTarget() const
{
    APlayerController* PC = Cast<APlayerController>(GetController());
    FTileWorld3D* TW = CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld() : nullptr;
    if (!PC || !TW) { SC_DIAG(Mining, Info, TEXT("沒有世界或控制器")); return; }
    FVector CamLoc; FRotator CamRot; PC->GetPlayerViewPoint(CamLoc, CamRot);
    const FRaycastResult3D Hit = TW->Raycast(WorldScale::WorldToTileF(CamLoc, TW->Height), WorldScale::DirToVoxel(CamRot.Vector()), static_cast<float>(WorldScale::MiningRangeTiles));
    if (!Hit.bHit) { SC_DIAG(Mining, Info, TEXT("準心沒有對準方塊")); return; }
    const Mining::FToolInfo Tl = InventoryComp ? InventoryComp->GetActiveMiningTool() : Mining::FToolInfo();
    float PickP = 0.f, AxeP = 0.f, DrillP = 0.f;
    if (InventoryComp) InventoryComp->GetActiveHarvestPowers(PickP, AxeP, DrillP);
    MiningAdapter::FMineEval Ev;
    const bool bOk = EvaluateMineAt(Hit.HitCell, Ev);
    const EMaterialType M = TW->GetTile(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z);
    SC_DIAG(Mining, Info, TEXT("目標 (%d,%d,%d) 材質 %s　工具種類 %d 效率 %.2f　採集力 鎬%.2f 斧%.2f 鑽%.2f　格數 %d 體積 %.2f 格³　最難挖格硬度 %.2f 匹配 %.2f　%s　時間 %.2f 秒　SpeedScale %.2f　進度 %.0f%%"),
        Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z, *UEnum::GetValueAsString(M), static_cast<int32>(Tl.Kind), Tl.Efficiency, PickP, AxeP, DrillP,
        Ev.R.Cells, Ev.R.VolumeGrains, Ev.R.WorstHardness, Ev.R.WorstMatch, bOk ? (Ev.R.bBlocked ? TEXT("【採集力不足，不能採】") : TEXT("可採")) : TEXT("無法評估"),
        Ev.TimeSec(), MiningAdapter::GlobalSpeedScale(), MiningProgress * 100.f);
}

// 對應 Godot Main.cs:2935-2968 ComputeHighlightTiles()：算出這次按下去真正會被摧毀的
// 整個 tile 集合，過濾條件跟 OnMine() 完全對齊（不可挖/工具等級不足/超出範圍/滑鼠在
// 熱鍵欄上一律不顯示），不是隨便 raycast 打到什麼就顯示什麼。
TArray<FGridPos> ASkillCreatorCharacter::ComputeHighlightTiles() const
{
    MineVisual = FMineVisual();   // 沒有目標時色塊與提示都關掉
    if (!CachedVoxelWorld) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ComputeHighlightTiles", false, "CachedVoxelWorld", TEXT("")); return {}; }
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ComputeHighlightTiles", false, "TW", TEXT("")); return {}; }
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ComputeHighlightTiles", false, "PC", TEXT("")); return {}; }

    FVector CamLoc; FRotator CamRot;
    PC->GetPlayerViewPoint(CamLoc, CamRot);
    FRaycastResult3D Hit = TW->Raycast(
        WorldScale::WorldToTileF(CamLoc, TW->Height),
        WorldScale::DirToVoxel(CamRot.Vector()),
        static_cast<float>(WorldScale::MiningRangeTiles));
    if (!Hit.bHit) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ComputeHighlightTiles", false, "Hit_bHit", TEXT("")); return {}; }

    const FGridPos Target(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z);
    if (GetPosition().EuclideanDistance(Target) > static_cast<float>(WorldScale::MiningRangeTiles))
        { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::ComputeHighlightTiles", "GetPosition_EuclideanDistance_Target_static_cast_float_W"); return {}; }

    const EMaterialType TargetMat = TW->GetTile(Target.X, Target.Y, Target.Z);
    const FMaterialData& MatData  = FMaterialRegistry::Get(TargetMat);
    if (!MatData.bIsMineable) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ComputeHighlightTiles", false, "MatData_bIsMineable", TEXT("")); return {}; }

    // 2027-01-02：整個形狀一起評估——範圍內只要有一格採集力不夠，整個形狀變紅（不能採）；色塊顏色看匹配係數（橘）
    MiningAdapter::FMineEval Ev;
    if (!EvaluateMineAt(Hit.HitCell, Ev)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ComputeHighlightTiles", false, "EvaluateMineAt_Hit_HitCell_Ev", TEXT("")); return {}; }
    bHighlightBlocked = Ev.R.bBlocked;
    {
        FMineVisual& V = MineVisual;
        V.bActive = true; V.Kind = static_cast<uint8>(Ev.Kind); V.MinCell = Ev.MinCell; V.MaxCell = Ev.MaxCell;
        V.Orange = Ev.R.bBlocked ? 0.f : Mining::OrangeAmount(Ev.R.WorstMatch);
        V.bBlocked = Ev.R.bBlocked;
        V.Progress = (MiningTarget.IsSet() && MiningTarget.GetValue() == Hit.HitCell) ? FMath::Clamp(MiningProgress, 0.f, 1.f) : 0.f;
        if (Ev.R.bBlocked) { V.HintId = TEXT("mine_blocked"); V.HintArg = Ev.BlockedMatName; }
        else if (V.Orange > 0.f) { V.HintId = TEXT("mine_slow"); V.HintArg = FString::FromInt(FMath::RoundToInt(Ev.R.WorstMatch * 100.f)); }
    }
    TArray<FGridPos> All = Ev.Tiles;   // [0]＝中心格
    if (Ev.R.bBlocked) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ComputeHighlightTiles", false, "Ev_R_bBlocked", TEXT("")); return All; }

    return All;   // 完美移除的放置物整體，或形狀內所有非空格（Evaluate 已處理）
}

// 互動系統（docs/plan-item-crafting-system.md §五）：每幀對準心方向做 LineTrace，
// 找最近實作 IInteractable 的 Actor。跟 tile raycast（TW->Raycast）是兩條平行的判定
// 路徑：這個是 UE5 物理查詢，找的是寶箱/工作臺這類獨立 Actor，不是 tile。
void ASkillCreatorCharacter::UpdateInteractableTrace()
{
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UpdateInteractableTrace", "PC"); CachedInteractable = nullptr; return; }

    FVector CamLoc; FRotator CamRot;
    PC->GetPlayerViewPoint(CamLoc, CamRot);
    const float RangeCm = static_cast<float>(WorldScale::InteractRangeTiles) * WorldScale::TileSizeCm;

    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(InteractTrace), false, this);
    const bool bHit = GetWorld()->LineTraceSingleByChannel(
        Hit, CamLoc, CamLoc + CamRot.Vector() * RangeCm, ECC_Visibility, Params);

    AActor* Found = nullptr;
    if (bHit && Hit.GetActor() && Hit.GetActor()->GetClass()->ImplementsInterface(UInteractable::StaticClass()))
        Found = Hit.GetActor();

    // NPC 後備判定（2026-12-26；2026-12-28 修正）：NPC 是 APawn、沒有保證會被 Visibility 射線打到（目前 NPC 網格是空的，
    // 只有膠囊），所以改成「視線射線離 NPC 膠囊中軸線（腳到頭）的最近距離 ≤ 判定半徑」就算對準。
    // 舊版只量「膠囊中心再往上抬半個身高」那一點，且射程從鏡頭算起、半徑只有 0.75 格：瞄身體下半或 NPC 擠在一起時全部落空。
    // 現在：沿中軸線取多個取樣點；射程＝互動距離＋鏡頭臂長（鏡頭在玩家後方），並另外要求玩家本人離 NPC 不超過互動距離＋1 格。
    if (!Found)
    {
        const FVector Dir = CamRot.Vector();
        const float HitRadius = FMath::Max(WorldScale::Units(0.75f) * WorldScale::TileSizeCm, 75.f);
        // 2026-12-29：鏡頭到玩家的實際距離會依視角模式（Tab 四種）變動，不等於固定的 CameraArmLength。
        // 實測 log：NPC 離玩家 500 公分、偏離視線僅 17，但沿視線 1118 公分（鏡頭離玩家約 660 公分）> 舊射程 900，被誤判為太遠。
        // 射程改成「互動距離＋鏡頭到玩家的實際距離」，玩家本人離 NPC 的距離仍由 PlayerRange 限制。
        const float CamToPlayer = FVector::Dist(CamLoc, GetActorLocation());
        const float CamRange  = RangeCm + FMath::Max(WorldScale::CameraArmLength, CamToPlayer);
        const float PlayerRange = RangeCm + WorldScale::Units(1.f) * WorldScale::TileSizeCm;
        float BestAlong = CamRange;
        for (TActorIterator<ANPCCharacter> It(GetWorld()); It; ++It)
        {
            ANPCCharacter* N = *It;
            if (!N->IsAlive() || !N->Behavior.bInteractable) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UpdateInteractableTrace", "N_IsAlive_N_Behavior_bInteractable"); continue; }
            if (FVector::Dist(N->GetActorLocation(), GetActorLocation()) > PlayerRange) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UpdateInteractableTrace", "FVector_Dist_N_GetActorLocation_GetActorLocation_PlayerR"); continue; }
            const float HH = WorldScale::CapsuleHalfHeight;   // NPC 是 APawn、沒有膠囊元件：用與玩家相同的身高
            for (int32 k = 0; k <= 4; ++k)
            {
                const FVector P = N->GetActorLocation() + FVector(0.f, 0.f, HH * (k - 2) / 2.f);
                const FVector ToN = P - CamLoc;
                const float Along = FVector::DotProduct(ToN, Dir);
                if (Along < 0.f || Along > BestAlong) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UpdateInteractableTrace", "Along_0_f_Along_BestAlong"); continue; }
                if ((ToN - Dir * Along).Size() > HitRadius) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UpdateInteractableTrace", "ToN_Dir_Along_Size_HitRadius"); continue; }
                BestAlong = Along;
                Found = N;
                break;
            }
        }
    }

    CachedInteractable = Found;
    if (Found)
    {
        const FBox Bounds = Found->GetComponentsBoundingBox();
        DrawDebugBox(GetWorld(), Bounds.GetCenter(), Bounds.GetExtent(), FQuat::Identity,
                     FColor::Green, false, 0.05f, 0, 1.5f);
    }
}

void ASkillCreatorCharacter::OnPlace()
{
    StutterNote::Event(TEXT("放置"));
    if (bEating) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "bEating", TEXT("")); return; }
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "PC", TEXT("")); return; }

    // 互動優先判定（docs/plan-item-crafting-system.md §衝突1）：準心對著的是
    // IInteractable Actor（寶箱/工作臺）時，右鍵＝互動，不繼續走放置流程。
    if (AActor* Interactable = CachedInteractable.Get())
    {
        SC_DIAG(InteractDiag, Info, TEXT("右鍵互動：目標=%s 類別=%s"), *Interactable->GetName(), *Interactable->GetClass()->GetName());
        ActivityHooks::Emit(this, TEXT("interact"), Interactable);   // 實體行為事件：互動（NPC、寶箱、工作臺、床…都走這裡）
        IInteractable::Execute_Interact(Interactable, this);
        if (!Cast<ANPCCharacter>(Interactable) && !bSleeping) PlayAction(TEXT("interact"));   // 寶箱、工作臺：按按鈕的動作；跟 NPC 講話不播，睡著了（床）改播 sleep
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnPlace", "AActor_Interactable_CachedInteractable_Get");
        return;
    }
    // 沒對準任何可互動目標：列出附近 NPC 的狀態，方便判斷「為什麼點不到」（座標＝UE 世界公分，也印格；X東西 Y南北 Z高）
    {
        FVector CamLoc; FRotator CamRot;
        PC->GetPlayerViewPoint(CamLoc, CamRot);
        const FVector Dir = CamRot.Vector();
        const float Range = static_cast<float>(WorldScale::InteractRangeTiles) * WorldScale::TileSizeCm;
        SC_DIAG(InteractDiag, Info, TEXT("右鍵沒有互動目標：玩家=(%.0f,%.0f,%.0f)公分 鏡頭=(%.0f,%.0f,%.0f) 視線=(%.2f,%.2f,%.2f) 互動距離=%.0f公分＝%.1f格 吃東西中=%d"),
               GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z, CamLoc.X, CamLoc.Y, CamLoc.Z, Dir.X, Dir.Y, Dir.Z,
               Range, Range / (WorldScale::TileSizeCm * WorldScale::GrainCurrent), bEating ? 1 : 0);
        int32 Listed = 0;
        for (TActorIterator<ANPCCharacter> It(GetWorld()); It && Listed < 8; ++It)
        {
            ANPCCharacter* N = *It;
            const FVector ToN = N->GetActorLocation() - CamLoc;
            const float Along = FVector::DotProduct(ToN, Dir);
            const float Perp = (ToN - Dir * Along).Size();
            const float DPlayer = FVector::Dist(N->GetActorLocation(), GetActorLocation());
            if (DPlayer > 2000.f) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnPlace", "DPlayer_2000_f"); continue; }
            ++Listed;
            SC_DIAG(InteractDiag, Info, TEXT("  NPC %s 名稱=「%s」位置=(%.0f,%.0f,%.0f)｜離玩家 %.0f公分 沿視線 %.0f 偏離視線 %.0f｜活著=%d 可互動=%d 狀態=%d 敵意=%d 網格=%d 根元件碰撞=%d"),
                   *N->GetName(), *N->Identity.Name, N->GetActorLocation().X, N->GetActorLocation().Y, N->GetActorLocation().Z,
                   DPlayer, Along, Perp, N->IsAlive() ? 1 : 0, N->Behavior.bInteractable ? 1 : 0, (int32)N->GetNPCState(), (int32)N->Disposition,
                   (N->MeshComp && N->MeshComp->GetSkeletalMeshAsset()) ? 1 : 0,
                   Cast<UPrimitiveComponent>(N->GetRootComponent()) ? (int32)Cast<UPrimitiveComponent>(N->GetRootComponent())->GetCollisionEnabled() : -1);
        }
        FHitResult H;
        FCollisionQueryParams Pm(SCENE_QUERY_STAT(InteractDiagTrace), false, this);
        const bool bH = GetWorld()->LineTraceSingleByChannel(H, CamLoc, CamLoc + Dir * (Range + WorldScale::CameraArmLength), ECC_Visibility, Pm);
        SC_DIAG(InteractDiag, Info, TEXT("視線射線（Visibility）命中=%d 對象=%s 距離=%.0f 附近NPC數=%d"), bH ? 1 : 0, bH && H.GetActor() ? *H.GetActor()->GetName() : TEXT("-"), bH ? H.Distance : -1.f, Listed);
    }

    if (!CachedVoxelWorld || !InventoryComp) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "CachedVoxelWorld_InventoryComp", TEXT("")); return; }
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "TW", TEXT("")); return; }

    // 放置節流：_holdToPlace=true 時 0.12 秒節流連放，false 時 rising-edge
    // （對應 Main.cs:1250-1255）。HUD->bHoldToPlace 預設 false（rising-edge），
    // Enhanced Input 的 Triggered 事件每幀觸發，故節流邏輯需要角色自己持有計時器。
    ASkillCreatorHUD* HUD = Cast<ASkillCreatorHUD>(PC->GetHUD());
    const bool bHoldToPlace = HUD && HUD->bHoldToPlace;

    if (bHoldToPlace)
    {
        if (PlaceCooldown > 0.f) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "PlaceCooldown_0_f", TEXT("")); return; }
    }
    else
    {
        if (bRightMouseWasPressed) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "bRightMouseWasPressed", TEXT("")); return; }
        bRightMouseWasPressed = true;
    }

    FVector CamLoc;
    FRotator CamRot;
    PC->GetPlayerViewPoint(CamLoc, CamRot);

    const FVector TileStart = WorldScale::WorldToTileF(CamLoc, TW->Height);
    const FVector VoxDir    = WorldScale::DirToVoxel(CamRot.Vector());

    // 2026-12-27：射線距離原本寫死 10 tile（Grain 6 時只有約 1.7 格，指到稍遠的面就「放不了」且沒有任何提示；
    // 挖掘用的是 MiningRangeTiles）。改成跟挖掘同一個距離。後面還有逐格的距離檢查。
    FRaycastResult3D Hit = TW->Raycast(TileStart, VoxDir, static_cast<float>(WorldScale::MiningRangeTiles));
    if (!Hit.bHit)
    {
        SC_DIAG(PlaceDiag, Info, TEXT("放置失敗：射線沒命中任何格子（射線距離 %d tile＝%.1f 格）"), WorldScale::MiningRangeTiles, WorldScale::MiningRangeTiles / static_cast<float>(WorldScale::GrainCurrent));
        return;
    }

    // K-12：F1 畫筆模式——右鍵清除（設為 Air），不消耗物品/不走放置驗證
    if (bDebugPaintEnabled)
    {
        if (HUD)
            for (const FIntVector& Off : FPlacementShape::GetOffsets(EPlacementShape::Cube, HUD->PaintBrushRadius))
                TW->SetTile(Hit.HitCell.X + Off.X, Hit.HitCell.Y + Off.Y, Hit.HitCell.Z + Off.Z,
                            EMaterialType::Air);
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnPlace", "bDebugPaintEnabled");
        return;
    }

    // 取熱鍵格目前選中的物品
    const int32 Idx = InventoryComp->ActiveHotbarIndex;
    if (!InventoryComp->Slots.IsValidIndex(Idx)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "InventoryComp_Slots_IsValidIndex_Idx", TEXT("")); return; }
    const FItemStack& Stack = InventoryComp->Slots[Idx];
    if (Stack.IsEmpty()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "Stack_IsEmpty", TEXT("")); return; }

    const FItemData& Data = FItemRegistry::Get(Stack.ItemId);

    // 桶子（鐵桶、水桶、岩漿桶、泥桶；你已定，2026-12-25）：
    //  空鐵桶右鍵對著靜水／岩漿／泥 → 撈取形狀範圍內同種格子，變成水桶／岩漿桶／泥桶（流動水不能撈）；
    //  滿桶右鍵對著面 → 在形狀範圍內的空氣格倒出該材質（水倒出成靜水），變回空鐵桶。
    //  範圍沿用形狀選單的形狀與半徑（容量的算法是我補的，待確認）；還沒做：以實體物品丟出＝灑出並變回鐵桶。
    if (Stack.ItemId == EItemId::ToolIronBucket || Stack.ItemId == EItemId::ToolWaterBucket
        || Stack.ItemId == EItemId::ToolLavaBucket || Stack.ItemId == EItemId::ToolMudBucket)
    {
        EPlacementShape BShape = EPlacementShape::Cube; float BRadius = 1.f;
        if (HUD) { BShape = HUD->ActiveShape; BRadius = HUD->PlaceSize; }
        const FGridPos BPlayer = GetPosition();
        if (Stack.ItemId == EItemId::ToolIronBucket)
        {
            const EMaterialType Target = TW->GetTile(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z);
            EItemId Full = EItemId::None;
            if (Target == EMaterialType::Water_Still)    Full = EItemId::ToolWaterBucket;
            else if (Target == EMaterialType::Lava)      Full = EItemId::ToolLavaBucket;
            else if (Target == EMaterialType::Mud)       Full = EItemId::ToolMudBucket;
            if (Full == EItemId::None) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "Full_EItemId_None", TEXT("")); return; }
            if (BPlayer.EuclideanDistance(FGridPos(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z)) > static_cast<float>(WorldScale::MiningRangeTiles)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "BPlayer_EuclideanDistance_FGridPos_Hit_HitCell_X_Hit_Hit", TEXT("")); return; }
            TW->SetTile(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z, EMaterialType::Air);
            for (const FIntVector& Off : FPlacementShape::GetAlignedOffsets(BShape, BRadius, Hit.HitCell))
                if (Off != FIntVector::ZeroValue && TW->GetTile(Hit.HitCell.X + Off.X, Hit.HitCell.Y + Off.Y, Hit.HitCell.Z + Off.Z) == Target)
                    TW->SetTile(Hit.HitCell.X + Off.X, Hit.HitCell.Y + Off.Y, Hit.HitCell.Z + Off.Z, EMaterialType::Air);
            InventoryComp->Slots[Idx] = FItemStack(Full, 1);
        }
        else
        {
            const EMaterialType Pour = Stack.ItemId == EItemId::ToolWaterBucket ? EMaterialType::Water_Still
                                     : Stack.ItemId == EItemId::ToolLavaBucket  ? EMaterialType::Lava : EMaterialType::Mud;
            const FIntVector Center = Hit.HitCell + Hit.FaceNormal;
            if (BPlayer.EuclideanDistance(FGridPos(Center.X, Center.Y, Center.Z)) > static_cast<float>(WorldScale::MiningRangeTiles)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "BPlayer_EuclideanDistance_FGridPos_Center_X_Center_Y_Cen", TEXT("")); return; }
            if (TW->GetTile(Center.X, Center.Y, Center.Z) != EMaterialType::Air) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "TW_GetTile_Center_X_Center_Y_Center_Z_EMaterialType_Air", TEXT("")); return; }
            TW->SetTile(Center.X, Center.Y, Center.Z, Pour);
            for (const FIntVector& Off : FPlacementShape::GetAlignedOffsets(BShape, BRadius, Center))
                if (Off != FIntVector::ZeroValue && TW->GetTile(Center.X + Off.X, Center.Y + Off.Y, Center.Z + Off.Z) == EMaterialType::Air)
                    TW->SetTile(Center.X + Off.X, Center.Y + Off.Y, Center.Z + Off.Z, Pour);
            InventoryComp->Slots[Idx] = FItemStack(EItemId::ToolIronBucket, 1);
        }
        return;
    }

    if (!Data.bIsPlaceable || (Data.PlaceAs == EMaterialType::Air && Data.PlaceAsActor == nullptr))
    {
        SC_DIAG(PlaceDiag, Info, TEXT("放置失敗：手上物品 id=%d 不可放置（bIsPlaceable=%d PlaceAs=%d 有放置Actor=%d）"),
            (int32)Stack.ItemId, Data.bIsPlaceable ? 1 : 0, (int32)Data.PlaceAs, Data.PlaceAsActor ? 1 : 0);
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnPlace", "Data_bIsPlaceable_Data_PlaceAs_EMaterialType_Air_Data_Pl");
        return;
    }

    // 放置中心 = 命中面法線方向的相鄰格（對應 Main.cs:1262 MouseGridPos + MouseFaceNormal）
    const FIntVector PlaceCenter = Hit.HitCell + Hit.FaceNormal;
    const FGridPos PlayerPos = GetPosition();
    FPlacedObjectRegistry& Registry = CachedVoxelWorld->GetPlacedRegistry();

    // 不可塑形可放置物（寶箱/工作臺等，docs/plan-item-crafting-system.md §四、六、七）：
    // 固定單一 Actor，不吃形狀選單，永遠只放一格。
    if (Data.PlaceAsActor != nullptr)
    {
        const FGridPos CenterGrid(PlaceCenter.X, PlaceCenter.Y, PlaceCenter.Z);
        if (IsTileOccupiedByEntity(PlaceCenter)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "IsTileOccupiedByEntity_PlaceCenter", TEXT("")); return; }
        if (PlayerPos.EuclideanDistance(CenterGrid) > static_cast<float>(WorldScale::MiningRangeTiles)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "PlayerPos_EuclideanDistance_CenterGrid_static_cast_float", TEXT("")); return; }
        if (!FPlacementValidator::CanPlace(*TW, { PlaceCenter }, EMaterialType::Fixture, &Registry)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPlace", false, "FPlacementValidator_CanPlace_TW_PlaceCenter_EMaterialTyp", TEXT("")); return; }

        const FVector SpawnLoc = WorldScale::TileToWorld(CenterGrid, TW->Height);
        if (AActor* Placed = GetWorld()->SpawnActor<AActor>(Data.PlaceAsActor, FTransform(SpawnLoc)))
        {
            if (AWorldUnit* Unit = Cast<AWorldUnit>(Placed)) Unit->AnchorTile = PlaceCenter;   // 記下所在格（床的重生點要用）
            // Fixture：純粹標記占用，不可採、不影響 Greedy Meshing（Actor 自己有 mesh）
            TW->SetTile(PlaceCenter.X, PlaceCenter.Y, PlaceCenter.Z, EMaterialType::Fixture);

            FPlacedUnit FixtureUnit;
            FixtureUnit.Material = EMaterialType::Fixture;
            FixtureUnit.Tiles.Add(PlaceCenter);
            Registry.Register(FixtureUnit);

            InventoryComp->Consume(Idx, 1);
            PlaceCooldown = 0.12f;
        }
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnPlace", "Data_PlaceAsActor_nullptr");
        return;
    }

    EPlacementShape Shape = EPlacementShape::Cube;
    float Radius = 1.f;   // 大小（格），對齊格線
    if (HUD)
    {
        Shape  = HUD->ActiveShape;
        Radius = HUD->PlaceSize;
    }

    TArray<FIntVector> PlacedTiles;
    int32 SkipOccupied = 0, SkipRange = 0, SkipInvalid = 0, Tried = 0;
    for (const FIntVector& Off : FPlacementShape::GetAlignedOffsets(Shape, Radius, PlaceCenter))
    {
        const FIntVector P = PlaceCenter + Off;
        const FGridPos PGrid(P.X, P.Y, P.Z);
        ++Tried;

        // 玩家/敵人佔用格不可放置（對應 Main.cs:1270 !OccupiedByEntity(p)）
        if (IsTileOccupiedByEntity(P)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnPlace", "IsTileOccupiedByEntity_P"); ++SkipOccupied; continue; }

        // 每格距離限制（對應 Main.cs:1271 _player.Position.DistanceTo(p) <= MiningRange）
        if (PlayerPos.EuclideanDistance(PGrid) > static_cast<float>(WorldScale::MiningRangeTiles)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnPlace", "PlayerPos_EuclideanDistance_PGrid_static_cast_float_Worl"); ++SkipRange; continue; }

        // 每格放置合法性（對應 Main.cs:1272 PlacementValidator.CanPlace；K-5：補上 Registry
        // 避免疊放到既有 PlacedUnit 上）
        if (!FPlacementValidator::CanPlace(*TW, { P }, Data.PlaceAs, &Registry)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnPlace", "FPlacementValidator_CanPlace_TW_P_Data_PlaceAs_Registry"); ++SkipInvalid; continue; }

        TW->SetTile(P.X, P.Y, P.Z, Data.PlaceAs);
        PlacedTiles.Add(P);
    }

    if (PlacedTiles.Num() == 0)
    {
        SC_DIAG(PlaceDiag, Info, TEXT("放置失敗：命中格(%d,%d,%d) 法線(%d,%d,%d) 放置中心(%d,%d,%d)｜形狀格數=%d 被玩家或敵人佔用=%d 超出距離=%d 不合法(CanPlace)=%d｜物品 id=%d 材質=%d"),
            Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z, Hit.FaceNormal.X, Hit.FaceNormal.Y, Hit.FaceNormal.Z,
            PlaceCenter.X, PlaceCenter.Y, PlaceCenter.Z, Tried, SkipOccupied, SkipRange, SkipInvalid, (int32)Stack.ItemId, (int32)Data.PlaceAs);
    }
    if (PlacedTiles.Num() > 0)
    {
        ActivityHooks::Emit(this, TEXT("place_block"));   // 實體行為事件：放置方塊
        PlayAction(TEXT("place"));                         // 放置動作（已有 PlaceCooldown 0.12 秒間隔；動作表沒有動畫時回 false）
        // K-5：登記為一個 PlacedUnit，供之後「完美移除」整體判定（對應 Main.cs:1280）
        FPlacedUnit Unit;
        Unit.Material = Data.PlaceAs;
        Unit.Tiles.Append(PlacedTiles);
        Registry.Register(Unit);

        // 只消耗 1 個物品，不管形狀放了多少格（對應 Main.cs:1281）
        InventoryComp->Consume(Idx, 1);
        PlaceCooldown = 0.12f; // 對應 Main.cs:1282
    }
}

// 對應 Godot Main.cs:1654 OccupiedByEntity（玩家/敵人佔用格不可放置）。
// 玩家檢查刻意補上 Z 比對：Godot 該函式只比 X/Y（2D→3D 遷移殘留，Main.cs:1656-1658
// 沒有 e.Position.Z 那種精確比對，會把同 X/Y 不同 Z 層的格子誤判為玩家佔用）；
// UE5 世界原生 3D，沿用會在多層地形放置時誤擋鄰層格子，故補 Pos.Z == PP.Z。
bool ASkillCreatorCharacter::IsTileOccupiedByEntity(const FIntVector& Pos) const
{
    const FGridPos PP = GetPosition();
    if (Pos.X >= PP.X && Pos.X < PP.X + WorldScale::PlayerW &&
        Pos.Y >= PP.Y && Pos.Y < PP.Y + WorldScale::PlayerH &&
        Pos.Z == PP.Z)
        return true;

    if (CachedEnemyMgr)
    {
        for (const AEnemy* E : CachedEnemyMgr->GetEnemies())
        {
            if (!E || !E->IsAlive()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::IsTileOccupiedByEntity", "E_E_IsAlive"); continue; }
            const FGridPos EP = E->GetPosition();
            const int32 EW = (E->Type == EEnemyType::Heavy) ? 2 : 1;
            const int32 EH = (E->Type == EEnemyType::Heavy) ? 2 : 1;
            if (Pos.X >= EP.X && Pos.X < EP.X + EW &&
                Pos.Y >= EP.Y - (EH - 1) && Pos.Y <= EP.Y &&
                Pos.Z == EP.Z)
                return true;
        }
    }
    return false;
}

// 滑鼠左鍵鬆開 / 輸入中斷：取消採掘進度（對應 Main.cs:1244-1247 else 分支）
void ASkillCreatorCharacter::OnMineReleased()
{
    bMineWasPressed = false;
    CancelMining();
}

// 短按左鍵：bIsConsumable 物品＝使用道具；其餘（含空手/工具）＝攻擊（docs/plan-item-crafting-system.md
// §衝突3 開放問題 Q3：攻擊判定屬於 plan-player-actions.md §E 攻擊框架範疇，這裡先留 stub，
// 不阻塞本計畫其餘部分，等該文件的攻擊框架決策確定後再接上真正的傷害判定）。
void ASkillCreatorCharacter::OnPrimaryTap()
{
    if (bEating) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPrimaryTap", false, "bEating", TEXT("")); return; }
    if (!InventoryComp || bIsCarrying) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::OnPrimaryTap", false, "InventoryComp_bIsCarrying", TEXT("")); return; }
    const FItemStack& Active = InventoryComp->GetActiveItem();
    if (!Active.IsEmpty() && FItemRegistry::Get(Active.ItemId).bIsConsumable)
    {
        UseConsumable();
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::OnPrimaryTap", "Active_IsEmpty_FItemRegistry_Get_Active_ItemId_bIsConsum");
        return;
    }
    // 攻擊 stub：bIsWeapon 物品之後接 Strength*AtkMult 傷害公式，見 plan-player-actions.md
}

// 使用道具（左鍵長按/短按共用，docs/plan-item-crafting-system.md §衝突3 開放問題 Q4：
// 「道具」子分類規格沒有舉例，效果系統留待規格補充後設計，這裡先消耗 1 個並佔位）
void ASkillCreatorCharacter::UseConsumable()
{
    if (!InventoryComp || bEating) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::UseConsumable", false, "InventoryComp_bEating", TEXT("")); return; }
    const int32 Idx = InventoryComp->ActiveHotbarIndex;
    if (!InventoryComp->Slots.IsValidIndex(Idx) || InventoryComp->Slots[Idx].IsEmpty()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::UseConsumable", false, "InventoryComp_Slots_IsValidIndex_Idx_InventoryComp_Slots", TEXT("")); return; }

    const EItemId ItemId = InventoryComp->Slots[Idx].ItemId;

    // 打火石（你已定）：瞄準可燃方塊→點燃；瞄準其他方塊的空氣面→在那一格放 1 格火；水中無效；不消耗、不限耐久
    if (ItemId == EItemId::ToolFlintSteel)
    {
        FTileWorld3D* TW = CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld() : nullptr;
        APlayerController* PC = Cast<APlayerController>(GetController());
        if (!TW || !PC) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::UseConsumable", false, "TW_PC", TEXT("")); return; }
        FVector CamLoc; FRotator CamRot;
        PC->GetPlayerViewPoint(CamLoc, CamRot);
        const FRaycastResult3D Hit = TW->Raycast(
            WorldScale::WorldToTileF(CamLoc, TW->Height),
            WorldScale::DirToVoxel(CamRot.Vector()),
            static_cast<float>(WorldScale::MiningRangeTiles));
        if (!Hit.bHit) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::UseConsumable", false, "Hit_bHit", TEXT("")); return; }
        const EMaterialType Target = TW->GetTile(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z);
        const FMaterialData& TD = FMaterialRegistry::Get(Target);
        if (TD.bFlammable || TD.AutoignitionTemp >= 0.f)
        {
            TW->IgniteMaterial(Hit.HitCell.X, Hit.HitCell.Y, Hit.HitCell.Z);
        }
        else
        {
            const FIntVector F = Hit.HitCell + Hit.FaceNormal;
            if (TW->GetTile(F.X, F.Y, F.Z) == EMaterialType::Air)
                TW->SetTile(F.X, F.Y, F.Z, EMaterialType::Fire, static_cast<uint8>(WorldScale::CaTicks(static_cast<float>(FMath::RandRange(30, 90)))));
        }
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UseConsumable", "ItemId_EItemId_ToolFlintSteel");
        return;
    }

    // 捕捉道具（2027-01-02）：捆繩、網——沿準心丟出，命中生物才開始判定（docs/plan-生物捕捉系統.md）
    if (!FItemRegistry::Get(ItemId).CaptureDeviceId.IsNone())
    {
        ThrowCaptureDevice(Idx, ItemId);
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UseConsumable", "FItemRegistry_Get_ItemId_CaptureDeviceId_IsNone");
        return;
    }

    // 炸藥（2026-12-27）：丟出實體物品，3 秒引信後在落點小爆炸（火元素）；引信期間被撿起＝拆除（不爆炸）
    if (ItemId == EItemId::ConsumableBomb)
    {
        APlayerController* PC = Cast<APlayerController>(GetController());
        if (!PC || !GetWorld()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::UseConsumable", false, "PC_GetWorld", TEXT("")); return; }
        FVector CamLoc; FRotator CamRot;
        PC->GetPlayerViewPoint(CamLoc, CamRot);
        const FVector Dir = CamRot.Vector();
        const FVector SpawnPos = GetActorLocation() + GetActorForwardVector() * WorldScale::GeCm(0.75f);
        APhysicalItemActor* Bomb = GetWorld()->SpawnActor<APhysicalItemActor>(APhysicalItemActor::StaticClass(), SpawnPos, FRotator::ZeroRotator);
        if (!Bomb) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::UseConsumable", false, "Bomb", TEXT("")); return; }
        InventoryComp->Consume(Idx, 1);
        constexpr float BombThrowSpeedUnits = 8.f;   // 格/秒【我補的】
        constexpr float BombFuseSeconds     = 3.f;   // 【我補的】
        Bomb->Init(ItemId, 1, Dir * WorldScale::GeCm(BombThrowSpeedUnits) + FVector(0.f, 0.f, WorldScale::GeCm(2.f)));
        TWeakObjectPtr<ASkillCreatorCharacter> WeakSelf(this);
        TWeakObjectPtr<APhysicalItemActor> WeakBomb(Bomb);
        if (UPhenomenonSubsystem* Ph = UPhenomenonSubsystem::Get(this))
        {
            Ph->ScheduleAfter(BombFuseSeconds, [WeakSelf, WeakBomb]()
            {
                ASkillCreatorCharacter* Self = WeakSelf.Get();
                APhysicalItemActor* B = WeakBomb.Get();
                if (!Self || !B || !Self->CachedVoxelWorld) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::UseConsumable", false, "Self_B_Self_CachedVoxelWorld", TEXT("")); return; }
                FTileWorld3D* TW = Self->CachedVoxelWorld->GetTileWorld();
                UPhenomenonSubsystem* Ph2 = UPhenomenonSubsystem::Get(Self);
                if (!TW || !Ph2) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UseConsumable", "TW_Ph2"); B->Destroy(); return; }
                const FGridPos P = WorldScale::WorldToTile(B->GetActorLocation(), TW->Height);
                B->Destroy();
                Ph2->Explode(P, Phenomenon::EExplosionTier::Small, TArray<ESkillElementType>{ ESkillElementType::Fire });
            });
        }
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UseConsumable", "ItemId_EItemId_ConsumableBomb");
        return;
    }

    const FItemData& FoodData = FItemRegistry::Get(ItemId);
    if (FoodData.bIsFood && StateComp)
    {
        if (bEating) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::UseConsumable", false, "bEating", TEXT("")); return; }
        // 食物（2026-12-25 你定）：飽足已滿（＝100）不能再吃，提示「吃不下」，不消耗
        if (StateComp->Hunger >= UCharacterStateComponent::MaxHunger)
        {
            BroadcastHooks::Send(this, TEXT("eat_full"));
            SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UseConsumable", "StateComp_Hunger_UCharacterStateComponent_MaxHunger");
            return;
        }
        // 開始吃：固定 1 秒，結束時才消耗與生效（USurvivalComponent::FinishEat）
        if (SurvivalComp && SurvivalComp->BeginEat(Idx, /*bRequireActiveHotbar=*/true)) { bEating = true; PlayAction(TEXT("eat")); }
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UseConsumable", "FoodData_bIsFood_StateComp");
        return;
    }

    InventoryComp->Consume(Idx, 1);
    if (FItemRegistry::Get(ItemId).bIsPotion) PlayAction(TEXT("drink"));   // 藥水＝喝

    // 物品元素：施加到使用者自身 AuraComp（藥水/食物的元素效果）
    if (AuraComp)
    {
        const ESkillElementType ItemElem = FItemRegistry::Get(ItemId).Element;
        if (ItemElem != ESkillElementType::None)
            AuraComp->ApplyImmediate(ItemElem, UElementalAuraComponent::DefaultAuraDuration, this);
    }
}

// ── 食用規則已移到 USurvivalComponent（2026-12-26）──

// 滑鼠右鍵鬆開：重置 rising-edge 狀態，讓下次按下能再次觸發放置（對應 Main.cs:1255 _rightWasPressed）
void ASkillCreatorCharacter::OnPlaceReleased()
{
    bRightMouseWasPressed = false;
}

// ── S-4 防禦/彈反 ───────────────────────────────────────────────────────────

void ASkillCreatorCharacter::PerformGuard()
{
    if (bEating) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformGuard", false, "bEating", TEXT("")); return; }
    if (SpecialStatusComp && SpecialStatusComp->bBlocksGuard) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformGuard", false, "SpecialStatusComp_SpecialStatusComp_bBlocksGuard", TEXT("")); return; }
    if (!IsAlive() || IsFlying()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformGuard", false, "IsAlive_IsFlying", TEXT("")); return; }
    MovementState = EPlayerMovementState::Guarding;
    ApplyMovementState();
    bInParryWindow = true;
    // 6 幀窗口（@ 60fps ≈ 100ms）；窗口結束後仍處於 Guarding 但不再彈反
    GetWorldTimerManager().SetTimer(ParryWindowTimer,
        FTimerDelegate::CreateLambda([this]() { bInParryWindow = false; }),
        ParryWindowSec, false);
}

void ASkillCreatorCharacter::EndGuard()
{
    if (!IsGuarding()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::EndGuard", false, "IsGuarding", TEXT("")); return; }
    GetWorldTimerManager().ClearTimer(ParryWindowTimer);
    bInParryWindow = false;
    MovementState = EPlayerMovementState::Grounded;
    ApplyMovementState();
}

// ── S-8 後撤衝量（接口） ────────────────────────────────────────────────────

void ASkillCreatorCharacter::PerformBackDash()
{
    if (!IsAlive()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformBackDash", false, "IsAlive", TEXT("")); return; }
    // 後撤衝量：4× 步行速度，覆寫 XY 並保留 Z 慣性
    const FVector Back     = -GetActorForwardVector();
    const float   DashSpd  = WorldScale::WalkSpeedCm * 4.f;
    LaunchCharacter(Back * DashSpd, true, false);
    PlayAction(TEXT("backdash"));
    // S-8 殘影 FX（stub — 實作後在 SpawnAfterimage 裡生成半透明網格）
    if (AfterimageComp)
        AfterimageComp->SpawnAfterimage(GetActorLocation(), Back, 0.3f);
}

// ── S-2 完整攻擊框架 ───────────────────────────────────────────────────────

void ASkillCreatorCharacter::StartChargingAttack()
{
    if (!IsAlive() || IsGuarding() || bIsCarrying) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::StartChargingAttack", false, "IsAlive_IsGuarding_bIsCarrying", TEXT("")); return; }
    if (SpecialStatusComp && SpecialStatusComp->bIsImmobilized) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::StartChargingAttack", false, "SpecialStatusComp_SpecialStatusComp_bIsImmobilized", TEXT("")); return; }
    bChargingAttack  = true;
    AttackChargeTimer = 0.f;
    UEffectPlayer::PlayAttached(this, FName(EffectId::ChargeLoop), GetRootComponent());   // 特效：蓄力中（循環型，依登記表時間停；2027-01-02）
    if (PlayAction(TEXT("attack_basic"))) { /* 動畫藍圖路線 */ }
    else if (Anim_Punch && GetMesh())
    {
        GetMesh()->SetAnimation(Anim_Punch);
        GetMesh()->Play(false);
    }
}

void ASkillCreatorCharacter::ReleaseAttack()
{
    if (!bChargingAttack) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ReleaseAttack", false, "bChargingAttack", TEXT("")); return; }
    const float Held = AttackChargeTimer;
    bChargingAttack  = false;
    AttackChargeTimer = 0.f;

    if (TryBeginSwing(Held)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ReleaseAttack", false, "TryBeginSwing_Held", TEXT("")); return; }
    ReleaseAttackLegacy(Held);
}

// 新流程：把這次揮擊登記起來並重播出拳動畫（蓄力設計不變：按住＝前搖，放開才出拳）。
// 傷害公式與擊退跟舊的 ReleaseAttack 相同，只是改在動畫判定區間內、手骨球掃到敵人時才結算。
bool ASkillCreatorCharacter::TryBeginSwing(float Held, bool bHeavy)
{
    if (!IsAlive() || !CachedEnemyMgr || !GetMesh()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TryBeginSwing", false, "IsAlive_CachedEnemyMgr_GetMesh", TEXT("")); return false; }
    const FItemStack& AW = InventoryComp ? InventoryComp->GetActiveItem() : FItemStack{};
    const float AtkMult  = (!AW.IsEmpty() && FItemRegistry::Get(AW.ItemId).bIsWeapon) ? FItemRegistry::Get(AW.ItemId).AtkMult : 1.f;

    // 特效：揮砍拖尾（輕攻／蓄力放開＝slash_light，重攻＝slash_heavy；沒素材靜默略過）
    UEffectPlayer::PlayAt(this, FName(bHeavy ? EffectId::SlashHeavy : EffectId::SlashLight),
        GetActorLocation() + GetActorForwardVector() * WorldScale::TileSizeCm * WorldScale::GrainCurrent * 0.8f + FVector(0.f, 0.f, 20.f), 1.f, GetActorRotation());

    Swing = FSwing();
    Swing.bActive   = true;
    Swing.Held      = Held;
    Swing.StartTime = FPlatformTime::Seconds();
    if (bHeavy)   // J+U 重攻：傷害同舊 PerformHeavyAttack（2.5× 基礎）
    {
        Swing.Type    = EAttackType::Heavy;
        Swing.PhysAtk = FMath::Max(50.f * AtkMult, Stats.Strength * 2.5f);
    }
    else if (Held < LightAttackMaxCharge)
    {
        Swing.Type    = EAttackType::Light;
        Swing.PhysAtk = FMath::Max(20.f * AtkMult, Stats.Strength);   // 同 PerformLightAttack
    }
    else
    {
        Swing.Type        = EAttackType::Charged;
        Swing.ChargeRatio = FMath::Clamp((Held - LightAttackMaxCharge) / (MaxChargeTime - LightAttackMaxCharge), 0.f, 1.f);
        Swing.PhysAtk     = FMath::Lerp(20.f, 80.f, Swing.ChargeRatio) * AtkMult;   // 同舊蓄力攻
    }
    // 攻擊動作統一走動作表（2027-01-02 使用者要求）：空中＝attack_air；輕攻＝attack_light；蓄力放開＝attack_heavy。
    // 武器類別變體（例 attack_light.sword）由 PlayAction 內的 FindForWeapon 自動選。動作沒有動畫（PlayAction 回 false）才退回舊的 Punch 單一動畫。
    // 傷害判定區間來自動畫上的通知（scripts/setup_attack_anims.py 依 asset/data/attack_anim_setup.json 自動加）；沒加通知會退回舊的瞬間判定。
    const bool bAirborne = GetCharacterMovement() && GetCharacterMovement()->IsFalling();
    const FName ActId = bAirborne ? FName(TEXT("attack_air")) : (Swing.Type == EAttackType::Light ? FName(TEXT("attack_light")) : FName(TEXT("attack_heavy")));
    if (bUsingAnimBP && PlayAction(ActId))
    {
        Swing.ActionId = ActId;
        SC_DIAG(MeleeDiag, Info, TEXT("揮擊登記 action=%s type=%d held=%.2f atk=%.1f charge=%.2f 空中=%d"),
            *ActId.ToString(), static_cast<int32>(Swing.Type), Held, Swing.PhysAtk, Swing.ChargeRatio, bAirborne ? 1 : 0);
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TryBeginSwing", "bUsingAnimBP_PlayAction_ActId");
        return true;
    }
    if (!Anim_Punch) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TryBeginSwing", "Anim_Punch"); Swing = FSwing(); return false; }
    GetMesh()->SetAnimation(Anim_Punch);
    GetMesh()->SetPosition(0.f, false);
    GetMesh()->Play(false);
    SC_DIAG(MeleeDiag, Info, TEXT("揮擊登記 type=%d held=%.2f atk=%.1f charge=%.2f punchLen=%.2f（舊的 Punch 路線）"),
        static_cast<int32>(Swing.Type), Held, Swing.PhysAtk, Swing.ChargeRatio, Anim_Punch->GetPlayLength());
    return true;
}

void ASkillCreatorCharacter::MeleeWindowBegin(FName BoneName, float RadiusUnits, float WindowSeconds)
{
    if (!Swing.bActive) { SC_DIAG(MeleeDiag, Detail, TEXT("區間開始但沒有登記的揮擊（略過）")); return; }
    const float GameUnit = WorldScale::TileSizeCm * WorldScale::GrainCurrent;
    // 蓄力越滿球越大（輕攻 1×、蓄滿 2×；沿用舊蓄力攻半徑 1~2.5 的方向）【待決定】
    Swing.RadiusCm    = RadiusUnits * GameUnit * FMath::Lerp(1.f, 2.f, Swing.ChargeRatio) * (Swing.Type == EAttackType::Heavy ? 1.5f : 1.f);   // 重攻球 1.5×（舊瞬間判定範圍也是輕攻的 1.5×）
    Swing.Bone        = BoneName;
    // 手上是長條形近戰武器（且有模型）→ 改用「握把→劍尖」線段判定，半徑＝武器粗細（至少 0.12 格）；其他情況維持手骨球
    Swing.bBlade = false;
    {
        FVector B, T; float Thick = 0.f;
        if (HeldItemComp && HeldItemComp->GetMeleeSegment(B, T, Thick))
        {
            Swing.bBlade   = true;
            Swing.RadiusCm = FMath::Max(Thick, GameUnit * 0.12f) * FMath::Lerp(1.f, 2.f, Swing.ChargeRatio) * (Swing.Type == EAttackType::Heavy ? 1.5f : 1.f);
            Swing.PrevBase = B; Swing.PrevTip = T;
            SC_DIAG(MeleeDiag, Info, TEXT("劍尖判定 武器=%s 線段長=%.0fcm(%.2f格) 半徑=%.1fcm(%.2f格) 武器粗細=%.1fcm"),
                *HeldItemComp->GetGrip().Id.ToString(), FVector::Dist(B, T), FVector::Dist(B, T) / GameUnit, Swing.RadiusCm, Swing.RadiusCm / GameUnit, Thick);
        }
        else
            SC_DIAG(MeleeDiag, Info, TEXT("手骨球判定（沒有可用的武器線段：空手、非長條武器或沒有模型）握法類別=%s"),
                HeldItemComp ? *HeldItemComp->GetGrip().Id.ToString() : TEXT("無元件"));
    }
    if (Swing.Type == EAttackType::Heavy && GetMesh() && GetMesh()->GetBoneIndex(BoneName) != INDEX_NONE)
    {
        const FVector ImpactAt = Swing.bBlade ? Swing.PrevTip : GetMesh()->GetBoneLocation(BoneName, EBoneSpaces::WorldSpace);
        ImpactTerrainMelee(ImpactAt, FMath::Max(Swing.RadiusCm, GameUnit * 1.0f), Knockback::HeavyAttackP, /*bLarge=*/false);   // 重攻擊可破壞地形（同舊做法）
    }
    Swing.bWindowSeen = true;
    Swing.bInWindow   = true;
    Swing.bHavePrev   = false;
    SC_DIAG(MeleeDiag, Info, TEXT("區間開始 bone=%s radius=%.1fcm(%.2f格) window=%.2fs boneFound=%d"),
        *BoneName.ToString(), Swing.RadiusCm, Swing.RadiusCm / GameUnit, WindowSeconds,
        GetMesh() && GetMesh()->GetBoneIndex(BoneName) != INDEX_NONE);
}

void ASkillCreatorCharacter::MeleeWindowTick(float DeltaSeconds)
{
    if (!Swing.bActive || !Swing.bInWindow || !GetMesh() || !GetWorld() || !CachedEnemyMgr) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::MeleeWindowTick", false, "Swing_bActive_Swing_bInWindow_GetMesh_GetWorld_CachedEne", TEXT("")); return; }

    // ── 劍尖判定：沿「握把→劍尖」線段掃膠囊。一幀內武器會轉過一個角度，所以把上一幀到這一幀拆成幾個子步驟，各做一次膠囊重疊，避免揮太快穿過敵人 ──
    FVector CurBase, CurTip; float CurThick = 0.f;
    if (Swing.bBlade && HeldItemComp && HeldItemComp->GetMeleeSegment(CurBase, CurTip, CurThick))
    {
        const FVector B0 = Swing.bHavePrev ? Swing.PrevBase : CurBase;
        const FVector T0 = Swing.bHavePrev ? Swing.PrevTip  : CurTip;
        Swing.PrevBase = CurBase; Swing.PrevTip = CurTip; Swing.bHavePrev = true;

        const FVector D0 = T0 - B0, D1 = CurTip - CurBase;
        const float   L0 = D0.Size(), L1 = D1.Size();
        if (L0 < 1.f || L1 < 1.f) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::MeleeWindowTick", false, "L0_1_f_L1_1_f", TEXT("")); return; }
        const float TipTravel = FVector::Dist(T0, CurTip);
        const int32 Steps = FMath::Clamp(FMath::CeilToInt(TipTravel / FMath::Max(Swing.RadiusCm, 1.f)), 1, 10);
        const FQuat Q0 = FQuat::FindBetweenNormals(FVector::UpVector, D0 / L0);
        const FQuat Q1 = FQuat::FindBetweenNormals(FVector::UpVector, D1 / L1);

        FCollisionQueryParams Q(SCENE_QUERY_STAT(MeleeBlade), false, this);
        const FAttackerInfo PlayerAtkInfo = FCombatResolver::MakeAttackerInfo(*this);
        auto* GI  = GetWorld()->GetGameInstance();
        auto* Sub = GI ? GI->GetSubsystem<UCombatStateSubsystem>() : nullptr;
        const float FeetZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        int32 Overlapped = 0, NewHits = 0, Dups = 0, NonEnemy = 0;
        for (int32 s = 1; s <= Steps; ++s)
        {
            const float A = static_cast<float>(s) / Steps;
            const FVector Base = FMath::Lerp(B0, CurBase, A);
            const float   Len  = FMath::Lerp(L0, L1, A);
            const FQuat   Rot  = FQuat::Slerp(Q0, Q1, A);
            const FVector Tip  = Base + Rot.RotateVector(FVector::UpVector) * Len;
            const FVector Mid  = (Base + Tip) * 0.5f;
            AMirrorImageActor::DestroyInRadius(GetWorld(), Mid, Len * 0.5f + Swing.RadiusCm, this);   // 打到鏡像假身：假身消失
            TArray<FOverlapResult> Ov;
            GetWorld()->OverlapMultiByObjectType(Ov, Mid, Rot, FCollisionObjectQueryParams(ECC_Pawn),
                FCollisionShape::MakeCapsule(Swing.RadiusCm, Len * 0.5f + Swing.RadiusCm), Q);
            Overlapped += Ov.Num();
            for (const FOverlapResult& O : Ov)
            {
                AEnemy* E = Cast<AEnemy>(O.GetActor());
                if (!E || !E->IsAlive()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::MeleeWindowTick", "E_E_IsAlive"); ++NonEnemy; continue; }
                if (Swing.HitActors.Contains(E)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::MeleeWindowTick", "Swing_HitActors_Contains_E"); ++Dups; continue; }
                Swing.HitActors.Add(E);
                ++NewHits;
                // 命中點：線段上離目標中心最近的點，再貼到目標碰撞體表面（Z 決定打到頭、身體還是腿）
                const FVector Seg = Tip - Base;
                const float   T   = FMath::Clamp(FVector::DotProduct(E->GetActorLocation() - Base, Seg) / FMath::Max(Seg.SizeSquared(), 1.f), 0.f, 1.f);
                FVector Pt = Base + Seg * T;
                if (UPrimitiveComponent* PC = O.GetComponent()) { FVector OnBody; if (PC->GetClosestPointOnCollision(Pt, OnBody) >= 0.f) Pt = OnBody; }
                FAttackerInfo HitInfo = PlayerAtkInfo;
                HitInfo.Hit = FCombatResolver::MakeMeleeHitAtPoint(*this, *E, Pt, FeetZ);
                E->TakePhysicalDamage(Swing.PhysAtk, &Stats, nullptr, &HitInfo);
                if (Sub) Sub->OnPlayerDealtDamage(Swing.PhysAtk);
                if (Swing.Type == EAttackType::Charged) ApplyMeleeKnockback(E, Knockback::ChargedAttackP(Swing.ChargeRatio));
                else if (Swing.Type == EAttackType::Heavy) ApplyMeleeKnockback(E, Knockback::HeavyAttackP);
                OnAttackHit.Broadcast(Swing.Type, E);
                SC_DIAG(MeleeDiag, Info, TEXT("劍尖命中 %s 點=(%.0f,%.0f,%.0f) 高於腳底=%.0fcm 線段位置=%.2f 子步驟=%d/%d 傷害=%.1f"),
                    *E->GetName(), Pt.X, Pt.Y, Pt.Z, Pt.Z - FeetZ, T, s, Steps, Swing.PhysAtk);
            }
        }
        if (Overlapped > 0)   // 節流：只在有東西被掃到時才印
            SC_DIAG(MeleeDiag, Info, TEXT("劍尖掃描 握把=(%.0f,%.0f,%.0f) 劍尖=(%.0f,%.0f,%.0f) 尖端位移=%.0fcm 子步驟=%d 掃到=%d 新命中=%d 重複=%d 非敵人=%d"),
                CurBase.X, CurBase.Y, CurBase.Z, CurTip.X, CurTip.Y, CurTip.Z, TipTravel, Steps, Overlapped, NewHits, Dups, NonEnemy);
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::MeleeWindowTick", "Swing_bBlade_HeldItemComp_HeldItemComp_GetMeleeSegment_C");
        return;
    }
    if (Swing.bBlade) { Swing.bBlade = false; Swing.bHavePrev = false; SC_DIAG(MeleeDiag, Warn, TEXT("揮擊途中武器線段失效（換了武器？），改用手骨球")); }

    if (GetMesh()->GetBoneIndex(Swing.Bone) == INDEX_NONE) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::MeleeWindowTick", false, "GetMesh_GetBoneIndex_Swing_Bone_INDEX_NONE", TEXT("")); return; }
    const FVector Cur = GetMesh()->GetBoneLocation(Swing.Bone, EBoneSpaces::WorldSpace);
    const FVector Prev = Swing.bHavePrev ? Swing.PrevPos : Cur;
    Swing.PrevPos = Cur; Swing.bHavePrev = true;

    AMirrorImageActor::DestroyInRadius(GetWorld(), Cur, Swing.RadiusCm, this);   // 打到鏡像假身：假身消失

    FCollisionQueryParams Q(SCENE_QUERY_STAT(MeleeWindow), false, this);
    TArray<FHitResult> Hits;
    GetWorld()->SweepMultiByObjectType(Hits, Prev, Cur, FQuat::Identity,
        FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Swing.RadiusCm), Q);

    const FAttackerInfo PlayerAtkInfo = FCombatResolver::MakeAttackerInfo(*this);
    auto* GI  = GetWorld()->GetGameInstance();
    auto* Sub = GI ? GI->GetSubsystem<UCombatStateSubsystem>() : nullptr;
    const float FeetZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    int32 NewHits = 0, Dups = 0, NonEnemy = 0;
    for (const FHitResult& H : Hits)
    {
        AEnemy* E = Cast<AEnemy>(H.GetActor());
        if (!E || !E->IsAlive()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::MeleeWindowTick", "E_E_IsAlive"); ++NonEnemy; continue; }
        if (Swing.HitActors.Contains(E)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::MeleeWindowTick", "Swing_HitActors_Contains_E"); ++Dups; continue; }
        Swing.HitActors.Add(E);
        ++NewHits;
        // 命中點＝球與目標的接觸點（沒有就用球心）；換成目標腳底以上高度後丟進現有部位表
        const FVector Pt = (H.bBlockingHit && !H.ImpactPoint.IsZero()) ? FVector(H.ImpactPoint) : Cur;
        FAttackerInfo HitInfo = PlayerAtkInfo;
        HitInfo.Hit = FCombatResolver::MakeMeleeHitAtPoint(*this, *E, Pt, FeetZ);
        E->TakePhysicalDamage(Swing.PhysAtk, &Stats, nullptr, &HitInfo);
        if (Sub) Sub->OnPlayerDealtDamage(Swing.PhysAtk);
        if (Swing.Type == EAttackType::Charged) ApplyMeleeKnockback(E, Knockback::ChargedAttackP(Swing.ChargeRatio));
        else if (Swing.Type == EAttackType::Heavy) ApplyMeleeKnockback(E, Knockback::HeavyAttackP);
        OnAttackHit.Broadcast(Swing.Type, E);
        SC_DIAG(MeleeDiag, Info, TEXT("命中 %s 點=(%.0f,%.0f,%.0f) 高於腳底=%.0fcm 傷害=%.1f"),
            *E->GetName(), Pt.X, Pt.Y, Pt.Z, Pt.Z - FeetZ, Swing.PhysAtk);
    }
    // 節流：只在有東西被掃到時才印（避免每幀洗版）
    if (Hits.Num() > 0)
        SC_DIAG(MeleeDiag, Info, TEXT("掃描 手=(%.0f,%.0f,%.0f) 掃到=%d 新命中=%d 重複=%d 非敵人=%d"),
            Cur.X, Cur.Y, Cur.Z, Hits.Num(), NewHits, Dups, NonEnemy);
}

void ASkillCreatorCharacter::MeleeWindowEnd()
{
    if (!Swing.bActive) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::MeleeWindowEnd", false, "Swing_bActive", TEXT("")); return; }
    Swing.bInWindow = false;
    SC_DIAG(MeleeDiag, Info, TEXT("區間結束 本次命中目標數=%d"), Swing.HitActors.Num());
}

void ASkillCreatorCharacter::ReleaseAttackLegacy(float Held)
{
    if (Held < LightAttackMaxCharge)
    {
        PerformLightAttack();
    }
    else
    {
        // 蓄力攻：傷害 = 20~80 × AtkMult，線性插值；半徑 1~2.5 遊戲單位
        if (!IsAlive() || !CachedEnemyMgr) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ReleaseAttackLegacy", false, "IsAlive_CachedEnemyMgr", TEXT("")); return; }
        const float ChargeRatio = FMath::Clamp((Held - LightAttackMaxCharge) / (MaxChargeTime - LightAttackMaxCharge), 0.f, 1.f);
        const FItemStack& AW2 = InventoryComp ? InventoryComp->GetActiveItem() : FItemStack{};
        const float AtkMult   = (!AW2.IsEmpty() && FItemRegistry::Get(AW2.ItemId).bIsWeapon)
                                    ? FItemRegistry::Get(AW2.ItemId).AtkMult : 1.f;
        const float PhysAtk   = FMath::Lerp(20.f, 80.f, ChargeRatio) * AtkMult;
        const float GameUnit  = WorldScale::TileSizeCm * WorldScale::GrainCurrent;
        const float Radius    = FMath::Lerp(GameUnit, GameUnit * 2.5f, ChargeRatio);
        const FVector Center  = GetActorLocation() + GetActorForwardVector() * GameUnit * 1.5f;

        auto* GI  = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
        auto* Sub = GI ? GI->GetSubsystem<UCombatStateSubsystem>() : nullptr;

        AMirrorImageActor::DestroyInRadius(GetWorld(), Center, Radius, this);
        ImpactTerrainMelee(Center, Radius, Knockback::ChargedAttackP(ChargeRatio), /*bLarge=*/ChargeRatio >= 0.5f);   // 蓄力攻擊預設可破壞地形（2026-12-29）
        const FAttackerInfo PlayerAtkInfo = FCombatResolver::MakeAttackerInfo(*this);  // 攻擊力懲罰＋身上元素併入克制
    const float PitchUpRad = FMath::DegreesToRadians(FRotator::NormalizeAxis(GetControlRotation().Pitch));   // 往上瞄打頭、往下瞄打腿（身體部位；2026-12-26）
        for (AEnemy* E : CachedEnemyMgr->GetEnemies())
        {
            if (!E || !E->IsAlive()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::ReleaseAttackLegacy", "E_E_IsAlive"); continue; }
            if (FVector::Dist(Center, E->GetActorLocation()) <= Radius)
            {
                FAttackerInfo HitInfo = PlayerAtkInfo; HitInfo.Hit = FCombatResolver::MakeMeleeHit(*this, *E, PitchUpRad);
            E->TakePhysicalDamage(PhysAtk, &Stats, nullptr, &HitInfo);
                if (Sub) Sub->OnPlayerDealtDamage(PhysAtk);
                ApplyMeleeKnockback(E, Knockback::ChargedAttackP(ChargeRatio), /*bInterrupts=*/true);   // 蓄力攻擊擊退 3~12 格
                OnAttackHit.Broadcast(EAttackType::Charged, E);
            }
        }
    }
    ApplyLocomotionAnim();
}

// 近戰擊退：方向＝由玩家指向目標（水平），擊退力 P 走通用公式（質量、抗擊退、霸體）。
void ASkillCreatorCharacter::ApplyMeleeKnockback(ICombatant* Target, float P, bool bInterrupts)
{
    if (!Target || P <= 0.f || !Target->IsAlive()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ApplyMeleeKnockback", false, "Target_P_0_f_Target_IsAlive", TEXT("")); return; }
    AActor* TA = Target->AsActor();
    if (!TA) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ApplyMeleeKnockback", false, "TA", TEXT("")); return; }
    const FVector D = TA->GetActorLocation() - GetActorLocation();
    FKnockbackSpec Spec;
    Spec.Dir = FVector2D(D.X, D.Y);              // 世界 X→格座標 X、世界 Y→格座標 Z
    Spec.ForceLevel = P;
    Spec.bInterruptsCasting = bInterrupts;
    FCombatResolver::ApplyKnockback(*Target, Spec);
}

void ASkillCreatorCharacter::ImpactTerrainMelee(const FVector& CenterCm, float RadiusCm, float Force, bool bLarge)
{
    UWorld* W = GetWorld();
    AVoxelWorldActor* VW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
    UTerrainImpactSubsystem* TI = UTerrainImpactSubsystem::Get(W);
    if (!VW || !TI) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ImpactTerrainMelee", false, "VW_TI", TEXT("")); return; }
    const FGridPos C = WorldScale::WorldToTile(CenterCm, VW->WorldHeight);
    TerrainFracture::FImpact I;
    I.Center    = FIntVector(C.X, C.Y, C.Z);
    const FVector F = GetActorForwardVector();
    I.Direction = FVector(F.X, -F.Z, F.Y);   // UE 世界 → tile 座標（X→X、Z→-Y、Y→Z）
    I.Force     = Force;
    I.FormId    = TerrainFracture::FFormRegistry::Impact();
    const int32 RadiusTiles = FMath::Max(1, FMath::RoundToInt(RadiusCm * 0.75f / WorldScale::TileSizeCm));
    TI->SubmitVolume(I, RadiusTiles, Phenomenon::ExplosionStrength(bLarge ? Phenomenon::EExplosionTier::Large : Phenomenon::EExplosionTier::Small));
}

void ASkillCreatorCharacter::PerformHeavyAttack()
{
    bChargingAttack   = false;
    AttackChargeTimer = 0.f;
    if (!IsAlive() || !CachedEnemyMgr) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformHeavyAttack", false, "IsAlive_CachedEnemyMgr", TEXT("")); return; }
    // 統一成手骨球判定區間（2027-01-02 使用者要求）；沒有攻擊動畫或沒有判定區間才退回瞬間判定
    if (TryBeginSwing(0.f, /*bHeavy=*/true)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformHeavyAttack", false, "TryBeginSwing_0_f_bHeavy_true", TEXT("")); return; }
    PerformHeavyAttackInstant();
}

void ASkillCreatorCharacter::PerformHeavyAttackInstant()
{
    bChargingAttack   = false;
    AttackChargeTimer = 0.f;
    if (!IsAlive() || !CachedEnemyMgr) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformHeavyAttackInstant", false, "IsAlive_CachedEnemyMgr", TEXT("")); return; }

    // 重攻：2.5× 基礎，範圍 1.5× 普通輕攻
    const FItemStack& AW3 = InventoryComp ? InventoryComp->GetActiveItem() : FItemStack{};
    const float AtkMult   = (!AW3.IsEmpty() && FItemRegistry::Get(AW3.ItemId).bIsWeapon)
                                ? FItemRegistry::Get(AW3.ItemId).AtkMult : 1.f;
    const float PhysAtk   = FMath::Max(50.f * AtkMult, Stats.Strength * 2.5f);
    const float GameUnit = WorldScale::TileSizeCm * WorldScale::GrainCurrent;
    const FVector Center = GetActorLocation() + GetActorForwardVector() * GameUnit * 1.5f;
    const float Radius   = GameUnit * 1.5f;

    auto* GI  = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    auto* Sub = GI ? GI->GetSubsystem<UCombatStateSubsystem>() : nullptr;

    AMirrorImageActor::DestroyInRadius(GetWorld(), Center, Radius, this);
    ImpactTerrainMelee(Center, Radius, Knockback::HeavyAttackP, /*bLarge=*/false);   // 重攻擊預設可破壞地形（2026-12-29）
    const FAttackerInfo PlayerAtkInfo = FCombatResolver::MakeAttackerInfo(*this);  // 攻擊力懲罰＋身上元素併入克制
    const float PitchUpRad = FMath::DegreesToRadians(FRotator::NormalizeAxis(GetControlRotation().Pitch));   // 往上瞄打頭、往下瞄打腿（身體部位；2026-12-26）
    for (AEnemy* E : CachedEnemyMgr->GetEnemies())
    {
        if (!E || !E->IsAlive()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::PerformHeavyAttackInstant", "E_E_IsAlive"); continue; }
        if (FVector::Dist(Center, E->GetActorLocation()) <= Radius)
        {
            FAttackerInfo HitInfo = PlayerAtkInfo; HitInfo.Hit = FCombatResolver::MakeMeleeHit(*this, *E, PitchUpRad);
            E->TakePhysicalDamage(PhysAtk, &Stats, nullptr, &HitInfo);
            if (Sub) Sub->OnPlayerDealtDamage(PhysAtk);
            ApplyMeleeKnockback(E, Knockback::HeavyAttackP);                  // 重攻擊擊退 5 格
            OnAttackHit.Broadcast(EAttackType::Heavy, E);
        }
    }
}

// ── 身體轉向（第三人稱）──
// 事實（2027-01-02 用 Blender 量 Mixamo 轉身動作）：Turn90Left／Right 與 Quick180Turn 的動畫本身會把身體轉 ∓90／180 度、髖部位移只有 0.1 公尺；
// 走、跑動畫不轉。所以動畫播放期間，畫面上的朝向＝網格朝向＋動畫自帶的旋轉；動畫結束那一刻，動畫的旋轉會消失，
// 必須同時把同樣的角度加進網格朝向，畫面才不會彈回去（淡出階段用混合權重補：補的量＝Δ×(1−權重)）。
namespace
{
    TAutoConsoleVariable<int32> CVarBodyTurn(TEXT("Anim.BodyTurn"), 1, TEXT("第三人稱網格視覺朝向與鏡頭脫鉤（原地轉身、移動中朝移動方向）。1＝開、0＝關（網格永遠朝鏡頭）"));
    TAutoConsoleVariable<float> CVarBodyTurnThreshold(TEXT("Anim.BodyTurnThreshold"), 70.f, TEXT("站著轉鏡頭時，身體偏離鏡頭超過幾度才原地轉身（度）"));
    TAutoConsoleVariable<float> CVarBodyTurnMoveRate(TEXT("Anim.BodyTurnMoveRate"), 540.f, TEXT("走動時網格轉向移動方向的速度（度／秒）"));
    bool IsTurnActionId(FName A) { return A == TEXT("turn_left_90") || A == TEXT("turn_right_90") || A == TEXT("turn_180"); }
    bool IsLocoActionId(FName A) { return A == TEXT("stop_run") || A == TEXT("stop_walk") || A == TEXT("start_sprint"); }
    TAutoConsoleVariable<float> CVarLocoStartStop(TEXT("Anim.LocoStartStop"), 1.f, TEXT("1＝移動煞停／衝刺起步播動作"));
    TAutoConsoleVariable<float> CVarSprintLean(TEXT("Anim.SprintLean"), 10.f, TEXT("疾跑時身體前傾角度（度）；超速為 1.6 倍；0＝關閉"));
    // 煞停素材自己會把身體轉掉（2027-01-02 用 scripts/anim/probe_turn_yaw.py 量：Run To Stop 0.93 秒內轉 UE 偏航 +46.5°，Stop Walking 裁到 1.2 秒最多 +12°，Idle To Sprint −49°）。
    // 動畫淡出時旋轉一下消失，畫面上身體就閃回原朝向。下面是每 10% 進度的素材偏航（UE 偏航，正＝向右；＝−Blender 量測值），播放時用 Comp 反向抵消。
    // 素材用 make_inplace.py（已加釘住髖部偏航）重新轉檔、匯入 UE 之後，素材不再轉，這個補償要關掉：把 Anim.LocoYawComp 預設改 0。
    TAutoConsoleVariable<float> CVarLocoYawComp(TEXT("Anim.LocoYawComp"), 1.f, TEXT("1＝煞停動作播放時反向補償素材自帶的身體旋轉；素材已釘住偏航後設 0"));
    float LocoClipYawDeg(FName Id, float Ratio)
    {
        static const float RunY[11]  = { 0.f, 9.2f, 19.1f, 20.5f, 21.0f, 24.7f, 28.4f, 34.8f, 41.0f, 43.7f, 46.5f };
        static const float WalkY[11] = { 0.f, 2.3f, 4.4f, 9.8f, 12.0f, 11.4f, 9.1f, 8.2f, 4.9f, 2.1f, 0.5f };
        static const float SprintY[11] = { 0.f, -9.9f, -19.8f, -19.2f, -29.3f, -42.1f, -48.9f, -43.6f, -37.3f, -32.6f, -33.9f };   // Idle To Sprint 轉 UE 偏航 −49°（向左）
        const float* Tbl = Id == TEXT("stop_run") ? RunY : (Id == TEXT("stop_walk") ? WalkY : (Id == TEXT("start_sprint") ? SprintY : nullptr));
        if (!Tbl) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformHeavyAttackInstant", false, "Tbl", TEXT("")); return 0.f; }
        const float X = FMath::Clamp(Ratio, 0.f, 1.f) * 10.f;
        const int32 I = FMath::Min(static_cast<int32>(X), 9);
        return FMath::Lerp(Tbl[I], Tbl[I + 1], X - I);
    }
    TAutoConsoleVariable<float> CVarStopRunSpeed(TEXT("Anim.StopRunSpeed"), 520.f, TEXT("停下前最高速超過此值（cm/s）播跑步煞停，否則播走路煞停（走路 400）"));
}

void ASkillCreatorCharacter::UpdateBodyTurn(float Dt)
{
    USkeletalMeshComponent* M = GetMesh();
    if (!M) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::UpdateBodyTurn", false, "M", TEXT("")); return; }
    UCharacterAnimInstance* AI = Cast<UCharacterAnimInstance>(M->GetAnimInstance());
    const float ActorYaw = GetActorRotation().Yaw;
    const float YawDelta = bBodyHaveLastYaw ? FRotator::NormalizeAxis(ActorYaw - BodyLastActorYaw) : 0.f;
    BodyLastActorYaw = ActorYaw; bBodyHaveLastYaw = true;
    if (!IsAlive() || bSleeping) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::UpdateBodyTurn", false, "IsAlive_bSleeping", TEXT("")); return; }

    const bool bEnabled = CVarBodyTurn.GetValueOnGameThread() != 0 && bUsingAnimBP && AI && CameraMode == ECameraMode::ThirdPerson;
    if (!bEnabled)
    {
        if (BodyTurn.bActive && AI) AI->StopAction(BodyTurn.Action, 0.f);
        BodyTurn = FBodyTurn();
        if (!FMath::IsNearlyZero(BodyYawOffset)) { BodyYawOffset = 0.f; M->SetRelativeRotation(FRotator(0.f, -90.f, 0.f)); }
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UpdateBodyTurn", "bEnabled");
        return;
    }

    BodyYawOffset = FRotator::NormalizeAxis(BodyYawOffset - YawDelta);   // 鏡頭（Actor）轉了，身體留在原地，所以偏移反向加

    const FVector V = GetVelocity();
    const float Speed = FVector(V.X, V.Y, 0.f).Size();
    const bool bMoving = Speed > 30.f;
    const float VelYaw = bMoving ? FRotator::NormalizeAxis(FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X)) - ActorYaw) : 0.f;   // 移動方向相對鏡頭
    const bool bGrounded = GetCharacterMovement() && !GetCharacterMovement()->IsFalling();
    // 這些情況身體一律面向鏡頭：攻擊蓄力、揮擊、防禦、正在播其他動作（施法、受擊、吃喝、採掘…）
    const bool bFront = IsGuarding() || bChargingAttack || Swing.bActive || (AI->bActionPlaying && !IsTurnActionId(AI->CurrentAction) && !IsLocoActionId(AI->CurrentAction));
    const float Thresh = CVarBodyTurnThreshold.GetValueOnGameThread();

    // 起步／煞停（2027-01-02）：動畫已把髖部位移釘在原地（make_inplace.py），位置仍由移動元件決定
    {
        const bool bLocoPlaying = AI->bActionPlaying && IsLocoActionId(AI->CurrentAction);
        if (Speed > 80.f) LocoPeakSpeed = FMath::Max(LocoPeakSpeed, Speed);
        if (bLocoPlaying && Speed > 150.f) AI->StopAction(AI->CurrentAction, 0.15f);   // 又動起來了：煞停動作讓位給跑步
        if (CVarLocoStartStop.GetValueOnGameThread() != 0.f && bGrounded && !bFront && !Swing.bActive)
        {
            if (LocoPrevSpeed > 150.f && Speed < 40.f && LocoPeakSpeed > 150.f && !AI->bActionPlaying)
            {
                const FName Id = LocoPeakSpeed > CVarStopRunSpeed.GetValueOnGameThread() ? FName(TEXT("stop_run")) : FName(TEXT("stop_walk"));
                const bool bOk = PlayAction(Id);
                SC_DIAG(LocoDiag, Info, TEXT("煞停 動作=%s 成功=%d 停前最高速=%.0f cm/s（%.1f 格/秒）"), *Id.ToString(), bOk, LocoPeakSpeed, LocoPeakSpeed / 100.f);
            }
            else if (LocoPrevSpeed < 40.f && Speed > 120.f && (MovementState == EPlayerMovementState::Sprinting || IsSuperSprinting()) && !AI->bActionPlaying)
            {
                const bool bOk = PlayAction(TEXT("start_sprint"));
                SC_DIAG(LocoDiag, Info, TEXT("衝刺起步 成功=%d 速度=%.0f"), bOk, Speed);
            }
        }
        if (Speed < 40.f) LocoPeakSpeed = 0.f;
        LocoPrevSpeed = Speed;
    }
    // 衝刺前傾：疾跑 CVar 角度、超速 1.6 倍；空中與其他動作播放時慢慢回正
    {
        const float LeanMax = CVarSprintLean.GetValueOnGameThread();
        float Target = 0.f;
        if (bGrounded && bMoving && !bFront && !Swing.bActive && !IsGuarding())
            Target = IsSuperSprinting() ? LeanMax * 1.6f : (MovementState == EPlayerMovementState::Sprinting ? LeanMax : 0.f);
        LocoLean = FMath::FInterpTo(LocoLean, Target, Dt, 8.f);
        const double NowL = FPlatformTime::Seconds();
        if (LeanMax > 0.f && NowL - LocoDiagLast > 3.0 && (Target > 0.f || LocoLean > 0.5f))
        { LocoDiagLast = NowL; SC_DIAG(LocoDiag, Info, TEXT("前傾 目前=%.1f° 目標=%.1f° 速度=%.0f 疾跑=%d 超速=%d"), LocoLean, Target, Speed, MovementState == EPlayerMovementState::Sprinting, IsSuperSprinting()); }
    }
    auto Approach = [&](float Target, float Rate)
    {
        const float D = FRotator::NormalizeAxis(Target - BodyYawOffset);
        BodyYawOffset = FRotator::NormalizeAxis(BodyYawOffset + FMath::Clamp(D, -Rate * Dt, Rate * Dt));
    };

    FName State = TEXT("idle");
    float Comp = 0.f;   // 轉身動作淡出時補上的角度
    if (BodyTurn.bActive)
    {
        State = TEXT("turning");
        if (bMoving || bFront || !bGrounded)   // 被打斷：動畫轉到哪、網格就補到哪，然後立刻停掉動畫
        {
            const float Ratio = AI->GetActionPositionRatio();
            BodyYawOffset = FRotator::NormalizeAxis(BodyYawOffset + BodyTurn.DeltaDeg * Ratio);
            SC_DIAG(TurnDiag, Info, TEXT("轉身被打斷 動作=%s 進度=%.2f 移動=%d 面向鏡頭=%d 落地=%d → 偏移改為 %.1f"),
                *BodyTurn.Action.ToString(), Ratio, bMoving, bFront, bGrounded, BodyYawOffset);
            AI->StopAction(BodyTurn.Action, 0.f);
            BodyTurn = FBodyTurn();
            State = TEXT("turn_cancelled");
        }
        else if (!AI->IsActionPlaying(BodyTurn.Action))   // 播完：動畫的旋轉消失，同一刻加進網格朝向
        {
            BodyYawOffset = FRotator::NormalizeAxis(BodyYawOffset + BodyTurn.DeltaDeg);
            SC_DIAG(TurnDiag, Info, TEXT("轉身完成 動作=%s 補 %.0f 度 → 偏移 %.1f（理想接近 0）"), *BodyTurn.Action.ToString(), BodyTurn.DeltaDeg, BodyYawOffset);
            BodyTurn = FBodyTurn();
            State = TEXT("turn_done");
        }
        else if (AI->GetActionPositionRatio() > 0.5f)   // 淡出階段：動畫的旋轉隨權重消失，網格補上同樣的量，畫面朝向連續
            Comp = BodyTurn.DeltaDeg * (1.f - AI->GetActionBlendWeight());
    }
    if (!BodyTurn.bActive)
    {
        if (bFront)            { State = TEXT("front");  Approach(0.f, 1440.f); }
        else if (bMoving)      { State = TEXT("moving"); Approach(VelYaw, CVarBodyTurnMoveRate.GetValueOnGameThread()); }
        else if (bGrounded && FMath::Abs(BodyYawOffset) > Thresh)   // 站著、鏡頭轉太多：原地轉身
        {
            // 三個動作的身體自帶旋轉（UE 偏航，正＝向右）：左 90＝−90、右 90＝+90、180＝+180；挑轉完後剩餘偏移最小的
            struct FCand { const TCHAR* Id; float D; };
            static const FCand Cands[] = { { TEXT("turn_left_90"), -90.f }, { TEXT("turn_right_90"), 90.f }, { TEXT("turn_180"), 180.f } };
            const FCand* Best = nullptr; float BestErr = 1e9f;
            for (const FCand& C : Cands)
            {
                if (!AI->HasAnimFor(C.Id)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::UpdateBodyTurn", "AI_HasAnimFor_C_Id"); continue; }
                const float Err = FMath::Abs(FRotator::NormalizeAxis(BodyYawOffset + C.D));
                if (Err < BestErr) { BestErr = Err; Best = &C; }
            }
            if (Best && AI->PlayAction(Best->Id))
            {
                BodyTurn.bActive = true; BodyTurn.Action = Best->Id; BodyTurn.DeltaDeg = Best->D;
                State = TEXT("turn_start");
                SC_DIAG(TurnDiag, Info, TEXT("開始原地轉身 動作=%s 身體自帶旋轉=%.0f 目前偏移=%.1f 轉完預期剩餘=%.1f"), Best->Id, Best->D, BodyYawOffset, BestErr);
            }
            else { State = TEXT("idle_noanim"); Approach(0.f, 360.f); }   // 沒有轉身動畫（或登記表還沒有）：直接平滑轉回
        }
    }
    // 煞停／衝刺起步（stop_run／stop_walk／start_sprint）播放中：素材自帶的身體旋轉用 Comp 反向抵消（轉身動作自己有補償，不走這裡）
    if (!BodyTurn.bActive && CVarLocoYawComp.GetValueOnGameThread() != 0.f && AI->bActionPlaying && IsLocoActionId(AI->CurrentAction))
    {
        const float Ratio = AI->GetActionPositionRatio(), W = AI->GetActionBlendWeight();
        const float ClipYaw = LocoClipYawDeg(AI->CurrentAction, Ratio);
        Comp = -ClipYaw * W;
        static double LastLocoComp = 0.0;
        const double NowC = FPlatformTime::Seconds();
        if (NowC - LastLocoComp > 0.15)
        {
            LastLocoComp = NowC;
            SC_DIAG(LocoDiag, Info, TEXT("煞停補償 動作=%s 進度=%.2f 權重=%.2f 素材偏航=%.1f 補償=%.1f｜身體偏移=%.1f 速度=%.0f 移動方向(相對鏡頭)=%.1f 面向鏡頭=%d"),
                *AI->CurrentAction.ToString(), Ratio, W, ClipYaw, Comp, BodyYawOffset, Speed, VelYaw, bFront);
        }
    }
    M->SetRelativeRotation(FRotator(-LocoLean, -90.f + BodyYawOffset + Comp, 0.f));   // Pitch 負＝向前傾（網格面向父座標 +X、繞父座標 Y 軸轉）

    // 診斷：狀態改變或每秒一次（只在偏移不為 0 或狀態不是 idle 時）
    const double Now = FPlatformTime::Seconds();
    if (State != BodyDiagState || (Now - BodyDiagLast > 1.0 && (State != TEXT("idle") || !FMath::IsNearlyZero(BodyYawOffset, 0.5f))))
    {
        BodyDiagState = State; BodyDiagLast = Now;
        SC_DIAG(TurnDiag, Info, TEXT("狀態=%s 偏移=%.1f 補償=%.1f Actor偏航=%.1f 速度=%.0f 移動方向(相對鏡頭)=%.1f 面向鏡頭=%d 落地=%d 轉身動作=%s 進度=%.2f 權重=%.2f 動畫=左%d右%d180_%d 門檻=%.0f"),
            *State.ToString(), BodyYawOffset, Comp, ActorYaw, Speed, VelYaw, bFront, bGrounded,
            *BodyTurn.Action.ToString(), AI->GetActionPositionRatio(), AI->GetActionBlendWeight(),
            AI->HasAnimFor(TEXT("turn_left_90")), AI->HasAnimFor(TEXT("turn_right_90")), AI->HasAnimFor(TEXT("turn_180")), Thresh);
    }
}

void ASkillCreatorCharacter::CancelAttack()
{
    Swing = FSwing();   // 被打斷：這次揮擊作廢，不再結算傷害
    bChargingAttack   = false;
    AttackChargeTimer = 0.f;
    ApplyLocomotionAnim();
}

bool ASkillCreatorCharacter::PlayAction(FName ActionId, float PlayRateMul)
{
    // 特效：動作 → 特效 Id（2027-01-02；沒素材靜默略過）。拖尾型（疾跑）先播一次，持續版等之後補。
    {
        static const TMap<FName, const TCHAR*> ActionFx = {
            { FName(TEXT("roll")), EffectId::RollAfterimage }, { FName(TEXT("slide")), EffectId::SlideDust },
            { FName(TEXT("backdash")), EffectId::Backdash }, { FName(TEXT("start_sprint")), EffectId::SprintTrail },
            { FName(TEXT("jump_start")), EffectId::JumpRing }, { FName(TEXT("land")), EffectId::LandDust },
            { FName(TEXT("guard_hit")), EffectId::ParrySpark }, { FName(TEXT("death")), EffectId::DeathFade },
            { FName(TEXT("cast_start")), EffectId::CastWindup }, { FName(TEXT("cast_release")), EffectId::ChargeRelease },
            { FName(TEXT("sleep")), EffectId::SleepWake },
            // 2027-01-02 第二輪：煞停、採掘揮動、射擊、施法變體、倒地（揮拳、劍技的揮砍特效在 TryBeginSwing 播，這裡不重複）
            { FName(TEXT("stop_run")), EffectId::SlideDust }, { FName(TEXT("stop_walk")), EffectId::SlideDust },
            { FName(TEXT("mine")), EffectId::MineDebris }, { FName(TEXT("chop")), EffectId::MineDebris }, { FName(TEXT("tool_dig")), EffectId::MineDebris },
            { FName(TEXT("bow_shoot")), EffectId::ProjMuzzle }, { FName(TEXT("gun_fire")), EffectId::ProjMuzzle },
            { FName(TEXT("cast_area")), EffectId::CastWindup }, { FName(TEXT("cast_buff")), EffectId::CastWindup },
            { FName(TEXT("cast_form_chop")), EffectId::FormChop }, { FName(TEXT("cast_form_smash")), EffectId::FormSmash },
            { FName(TEXT("cast_form_fan")), EffectId::FormFanBlast }, { FName(TEXT("cast_form_whirl")), EffectId::FormWhirlwind },
            { FName(TEXT("fall_down")), EffectId::LandDust } };
        if (const TCHAR* const* Fx = ActionFx.Find(ActionId))
            UEffectPlayer::PlayAt(this, FName(*Fx), GetActorLocation() - FVector(0.f, 0.f, GetSimpleCollisionHalfHeight() * 0.9f), 1.f, GetActorRotation());
    }
    ActivityHooks::Emit(this, ActionId);   // 實體行為事件：不論有沒有動畫，「做了這個動作」都記（docs/plan-實體行為事件.md）
    if (!bUsingAnimBP || !GetMesh()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PlayAction", false, "bUsingAnimBP_GetMesh", TEXT("")); return false; }
    UCharacterAnimInstance* AI = Cast<UCharacterAnimInstance>(GetMesh()->GetAnimInstance());
    return AI && AI->PlayAction(ActionId, PlayRateMul);
}

void ASkillCreatorCharacter::StopAction(FName ActionId)
{
    if (!bUsingAnimBP || !GetMesh()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::StopAction", false, "bUsingAnimBP_GetMesh", TEXT("")); return; }
    if (UCharacterAnimInstance* AI = Cast<UCharacterAnimInstance>(GetMesh()->GetAnimInstance())) AI->StopAction(ActionId);
}

void ASkillCreatorCharacter::ApplyLocomotionAnim()
{
    if (!GetMesh() || bUsingAnimBP) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ApplyLocomotionAnim", false, "GetMesh_bUsingAnimBP", TEXT("")); return; }
    if (IsPunchAnimPlaying(GetMesh(), Anim_Punch)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ApplyLocomotionAnim", false, "IsPunchAnimPlaying_GetMesh_Anim_Punch", TEXT("")); return; }
    UAnimSequence* Seq = IsSuperSprinting() ? Anim_FastRun
                       : (MovementState == EPlayerMovementState::Sprinting) ? Anim_Run
                       : Anim_Walk;
    if (!Seq) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::ApplyLocomotionAnim", false, "Seq", TEXT("")); return; }
    GetMesh()->SetAnimation(Seq);
    GetMesh()->Play(true);
}

// ── S-1 擴展移動狀態 ──────────────────────────────────────────────────────

void ASkillCreatorCharacter::PerformCrouch()
{
    if (IsFlying() || IsRolling() || IsSliding() || IsCrouching()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformCrouch", false, "IsFlying_IsRolling_IsSliding_IsCrouching", TEXT("")); return; }
    PreActionState = MovementState;
    MovementState  = EPlayerMovementState::Crouching;
    ApplyMovementState();
}

void ASkillCreatorCharacter::EndCrouch()
{
    if (!IsCrouching()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::EndCrouch", false, "IsCrouching", TEXT("")); return; }
    MovementState = EPlayerMovementState::Grounded;
    ApplyMovementState();
}

void ASkillCreatorCharacter::PerformRoll()
{
    if (SpecialStatusComp && SpecialStatusComp->bBlocksSprintRoll) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformRoll", false, "SpecialStatusComp_SpecialStatusComp_bBlocksSprintRoll", TEXT("")); return; }
    if (!IsAlive() || IsFlying() || IsRolling() || IsSliding()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformRoll", false, "IsAlive_IsFlying_IsRolling_IsSliding", TEXT("")); return; }
    if (SpecialStatusComp && SpecialStatusComp->bIsImmobilized) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformRoll", false, "SpecialStatusComp_SpecialStatusComp_bIsImmobilized", TEXT("")); return; }
    PreActionState = MovementState;
    MovementState  = EPlayerMovementState::Rolling;
    ApplyMovementState();
    PlayAction(TEXT("roll"));   // 動作表還沒有翻滾動畫時回 false，不影響原本的衝量與無敵幀

    // 0.3 秒無敵幀（DamageShield "Cancel"）
    ActionBus.RegisterFilter(TEXT("DamageShield"), TEXT("Cancel"), false, 0.3f, 0.f);

    // 前衝衝量
    LaunchCharacter(GetActorForwardVector() * WorldScale::WalkSpeedCm * 2.f, false, false);

    // 0.5 秒後恢復
    GetWorldTimerManager().SetTimer(RollTimer, FTimerDelegate::CreateLambda([this]()
    {
        if (!IsRolling()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformRoll", false, "IsRolling", TEXT("")); return; }
        MovementState = PreActionState;
        ApplyMovementState();
    }), 0.5f, false);
}

void ASkillCreatorCharacter::PerformSlide()
{
    if (!IsAlive() || IsFlying() || IsRolling() || IsSliding()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformSlide", false, "IsAlive_IsFlying_IsRolling_IsSliding", TEXT("")); return; }
    if (SpecialStatusComp && SpecialStatusComp->bIsImmobilized) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::PerformSlide", false, "SpecialStatusComp_SpecialStatusComp_bIsImmobilized", TEXT("")); return; }
    PreActionState = MovementState;
    MovementState  = EPlayerMovementState::Sliding;
    ApplyMovementState();
    PlayAction(TEXT("slide"));

    // 沿當前方向給予大衝量（維持疾跑慣性）
    LaunchCharacter(GetActorForwardVector() * WorldScale::WalkSpeedCm * 4.f, true, false);

    // 1 秒後自動結束（或主動按 X Released）
    GetWorldTimerManager().SetTimer(RollTimer, FTimerDelegate::CreateLambda([this]()
    {
        EndSlide();
    }), 1.0f, false);
}

void ASkillCreatorCharacter::EndSlide()
{
    if (!IsSliding()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::EndSlide", false, "IsSliding", TEXT("")); return; }
    GetWorldTimerManager().ClearTimer(RollTimer);
    MovementState = EPlayerMovementState::Grounded;
    ApplyMovementState();
}

void ASkillCreatorCharacter::StartFastFall()
{
    if (IsFlying()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::StartFastFall", "IsFlying"); FlyDown(); return; }
    if (!GetCharacterMovement()->IsFalling()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::StartFastFall", false, "GetCharacterMovement_IsFalling", TEXT("")); return; }
    bFastFallAttack = true;   // 快速墜落算攻擊，這次落地不計墜落傷害
    LaunchCharacter(FVector(0.f, 0.f, -WorldScale::WalkSpeedCm * 3.f), false, true);
}

// =====================================================// W-G：雜草 random tick（MC 機制）
// 每 GameTick，對 loaded chunk 取 3 次隨機樣本，10% 機率在 Grass+Air 上生成雜草 Entity
// 自限：ActiveWeedTiles 防重複；雜草 Actor 自毀後同步清除此 Set
// =====================================================
void ASkillCreatorCharacter::TickWeedGrowth(float DeltaTime)
{
    if (!CachedVoxelWorld) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", false, "CachedVoxelWorld", TEXT("")); return; }
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", false, "TW", TEXT("")); return; }

    const auto& Chunks = TW->GetActiveChunks();
    if (Chunks.IsEmpty()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", false, "Chunks_IsEmpty", TEXT("")); return; }

    constexpr int32 S             = WorldScale::ChunkSize;
    constexpr int32 SamplesPerTick = 3;    // MC：每 section 每 tick 3 次

    // 2027-01-02：雜草／採集植物原本沒有總數上限也不分遠近（3000 秒長玩看到 StaticMeshComponent 982 個、每個是獨立 Actor 且每幀 Tick）。
    // 改成只在玩家附近一圈內長、總數有上限；離開範圍太遠的雜草（不含採集植物）定期清掉，走回來會重新長。
    // 數字是【我補的】，可用 CVar 調：World.WeedMax（0＝不限，舊行為）、World.WeedRadius（格）。
    static TAutoConsoleVariable<int32> CVarWeedMax(TEXT("World.WeedMax"), 200, TEXT("雜草＋採集植物總數上限（0＝不限）"));
    static TAutoConsoleVariable<float> CVarWeedRadius(TEXT("World.WeedRadius"), 40.f, TEXT("雜草只在玩家水平距離幾格內生長；超過 1.5 倍會被清掉（格）"));
    const int32 WeedMax = CVarWeedMax.GetValueOnGameThread();
    const float WeedRadiusCm = WorldScale::GeCm(FMath::Max(1.f, CVarWeedRadius.GetValueOnGameThread()));
    const FVector PlayerLoc = GetActorLocation();
    UPlantSubsystem* Plants = GetWorld()->GetSubsystem<UPlantSubsystem>();
    if (!Plants) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", false, "Plants", TEXT("")); return; }
    {
        static double LastWeedPrune = 0.0;
        const double WNow = FPlatformTime::Seconds();
        if (WNow - LastWeedPrune > 3.0)
        {
            LastWeedPrune = WNow;
            const int32 Pruned = Plants->PruneWeedsFar(PlayerLoc, WeedRadiusCm * 1.5f);
            SC_DIAG(WeedDiag, Info, TEXT("植物實例 %d 棵（本輪清掉遠處雜草 %d 棵）｜上限=%d 半徑=%.0f 格"), Plants->Num(), Pruned, WeedMax, CVarWeedRadius.GetValueOnGameThread());
        }
    }
    if (WeedMax > 0 && Plants->Num() >= WeedMax) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", false, "WeedMax_0_Plants_Num_WeedMax", TEXT("")); return; }

    // 用累加器實現「每 GameTick 而非每 DeltaTime」一次（對應 MC 每遊戲刻觸發）
    // GameClock 沒有引用，這裡用 DeltaTime 直接每幀跑（低頻 sampling，影響不大）

    // 從所有已加載的 chunk 中，等機率隨機取樣 SamplesPerTick 次
    const int32 ChunkCount = Chunks.Num();
    uint32 Seed = (uint32)(GFrameCounter ^ (uint64)this);
    auto RandU = [&]() -> uint32 { return Seed = Seed * 1664525u + 1013904223u; };

    for (int32 s = 0; s < SamplesPerTick; ++s)
    {
        // 取隨機 chunk
        int32 ChunkIdx = (int32)(RandU() % (uint32)ChunkCount);
        int32 Cur = 0;
        FIntVector CC = FIntVector::ZeroValue;
        for (const auto& Pair : Chunks)
        {
            if (Cur++ == ChunkIdx) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", "Cur_ChunkIdx"); CC = Pair.Key; break; }
        }

        // 在該 chunk 內取隨機 XZ 座標，掃描地表（向下找 Grass）
        const int32 lx = (int32)(RandU() % (uint32)S);
        const int32 lz = (int32)(RandU() % (uint32)S);
        const int32 wx = CC.X * S + lx;
        const int32 wz = CC.Z * S + lz;
        // 只在玩家附近一圈內長（水平距離；tile 轉公分：X→X、Z→Y，與下方生成位置一致）
        if (FVector::DistSquared2D(FVector(wx * WorldScale::TileSizeCm, wz * WorldScale::TileSizeCm, 0.f), PlayerLoc) > FMath::Square(WeedRadiusCm)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", "FVector_DistSquared2D_FVector_wx_WorldScale_TileSizeCm_w"); continue; }

        // 找 chunk 內的 Grass tile（Y 由上往下掃，找第一個 Grass）
        int32 SurfaceY = -1;
        for (int32 wy = CC.Y * S; wy < (CC.Y + 1) * S; ++wy)
        {
            if (TW->GetTile(wx, wy, wz) == EMaterialType::Grass)
            {
                // 確認正上方是 Air
                if (TW->GetTile(wx, wy - 1, wz) == EMaterialType::Air)
                {
                    SurfaceY = wy;
                    SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", "TW_GetTile_wx_wy_1_wz_EMaterialType_Air");
                    break;
                }
            }
        }
        if (SurfaceY < 0) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", "SurfaceY_0"); continue; }

        // 採集植物（G1，2026-12-27）：每種 FForageDef 各自用千分率判定；長在 Grass 上的先擲（野莓叢約雜草的 1/10）
        {
            const FIntVector ForageTile(wx, SurfaceY, wz);
            if (!Plants->HasTile(ForageTile))
                for (const FForageDef& FD : FForageRegistry::All())
                {
                    if (FD.GrowOn != EMaterialType::Grass) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", "FD_GrowOn_EMaterialType_Grass"); continue; }
                    if (static_cast<int32>(RandU() % 1000u) >= FD.DensityPer1000) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", "static_cast_int32_RandU_1000u_FD_DensityPer1000"); continue; }
                    const FVector FLoc(wx * WorldScale::TileSizeCm, wz * WorldScale::TileSizeCm, (TW->Height - SurfaceY) * WorldScale::TileSizeCm);
                    Plants->AddPlant(FD.Id, ForageTile, FLoc);
                    break;   // 同一格只長一種
                }
            if (Plants->HasTile(ForageTile)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", "Plants_HasTile_ForageTile"); continue; }
        }

        // 10% 成功率
        if ((RandU() % 10) != 0) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", "RandU_10_0"); continue; }

        // 防重複
        const FIntVector WeedTile(wx, SurfaceY, wz);
        if (Plants->HasTile(WeedTile)) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::TickWeedGrowth", "Plants_HasTile_WeedTile"); continue; }

        // 生成 AWeedEntity（世界位置 = tile XZ × TileSizeCm，Z = (WorldHeight - SurfaceY) × TileSizeCm）
        const float PosX = wx * WorldScale::TileSizeCm;
        const float PosY = wz * WorldScale::TileSizeCm;
        const float PosZ = (TW->Height - SurfaceY) * WorldScale::TileSizeCm;
        const FVector SpawnLoc(PosX, PosY, PosZ);

        Plants->AddPlant(UPlantSubsystem::KindWeed, WeedTile, SpawnLoc);
    }
}

void ASkillCreatorCharacter::OnWeedDestroyed(AActor* DestroyedActor)
{
    if (const AWorldUnit* Unit = Cast<AWorldUnit>(DestroyedActor))   // 雜草與採集植物共用
        ActiveWeedTiles.Remove(Unit->AnchorTile);
}

// ── G-4 拿取狀態 ──────────────────────────────────────────────────────────

void ASkillCreatorCharacter::BeginCarry(AActor* Target)
{
    if (SpecialStatusComp && SpecialStatusComp->bIsImmobilized) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::BeginCarry", false, "SpecialStatusComp_SpecialStatusComp_bIsImmobilized", TEXT("")); return; }
    IPhysicalPickable* P = Cast<APhysicalItemActor>(Target);
    if (!P) P = Cast<ADebrisActor>(Target);
    if (!P || !P->IsPickable()) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::BeginCarry", false, "P_P_IsPickable", TEXT("")); return; }
    bIsCarrying = true;
    CarriedActor = Target;
    PlayAction(TEXT("carry"));   // 搬運姿勢（動作庫的 Carrying 是單次播放，持續搬運的循環姿勢之後再處理）
    ActivityHooks::Emit(this, TEXT("pickup"), Target);   // 實體行為事件：拿起物件
    P->OnCarried(this);
}

void ASkillCreatorCharacter::EndCarry(FVector ThrowVelocityCms)
{
    // 手傷：投擲距離 −50%（距離 ∝ v²，所以速度乘 √(1−懲罰)）
    if (SpecialStatusComp && SpecialStatusComp->TotalThrowPenalty > 0.f)
        ThrowVelocityCms *= FMath::Sqrt(FMath::Max(0.f, 1.f - SpecialStatusComp->TotalThrowPenalty));
    if (!CarriedActor.IsValid())
    {
        bIsCarrying = false;
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::EndCarry", "CarriedActor_IsValid");
        return;
    }
    IPhysicalPickable* P = Cast<APhysicalItemActor>(CarriedActor.Get());
    if (!P) P = Cast<ADebrisActor>(CarriedActor.Get());
    if (P) P->OnReleased(ThrowVelocityCms);
    if (ThrowVelocityCms.SizeSquared() > 1.f) PlayAction(TEXT("throw_item"));   // 有投擲速度＝丟出；輕放不播
    else StopAction(TEXT("carry"));
    bIsCarrying  = false;
    CarriedActor = nullptr;
}

AActor* ASkillCreatorCharacter::FindNearestPickable() const
{
    const float PickupRadiusCm = WorldScale::Units(1.5f) * WorldScale::TileSizeCm;   // 1.5 遊戲單位（與掉落物 PickupRadius 一致；原本 3 tile＝19 cm）
    TArray<AActor*> Overlaps;
    GetOverlappingActors(Overlaps);
    AActor* Best = nullptr;
    float BestDist = PickupRadiusCm;
    for (AActor* A : Overlaps)
    {
        // 支援所有實作 IPhysicalPickable 的類別（APhysicalItemActor / ADebrisActor）
        IPhysicalPickable* P = Cast<APhysicalItemActor>(A);
        if (!P) P = Cast<ADebrisActor>(A);
        if (!P || !P->IsPickable()) { SC_EXIT(CharacterExit, "ASkillCreatorCharacter::FindNearestPickable", "P_P_IsPickable"); continue; }
        const float D = FVector::Dist(GetActorLocation(), A->GetActorLocation());
        if (D < BestDist) { BestDist = D; Best = A; }
    }
    return Best;
}

bool ASkillCreatorCharacter::IsHealingBlocked() const { return SpecialStatusComp && SpecialStatusComp->bBlocksHealing; }
float ASkillCreatorCharacter::HealingMultiplier() const { return SpecialStatusComp ? 1.f - SpecialStatusComp->TotalHealingPenalty : 1.f; }
float ASkillCreatorCharacter::GetMaxHp() const { return Stats.MaxHpBase * (SpecialStatusComp ? 1.f - SpecialStatusComp->TotalMaxHpPenalty : 1.f); }

bool ASkillCreatorCharacter::IsNearDeathProtectionDisabled() const { return SpecialStatusComp && SpecialStatusComp->bNoNearDeathProtection; }
float ASkillCreatorCharacter::GetStatusHitRatePenalty() const { return SpecialStatusComp ? SpecialStatusComp->TotalHitRatePenalty : 0.f; }

bool ASkillCreatorCharacter::HasMagneticItem() const
{
    if (!InventoryComp) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::HasMagneticItem", false, "InventoryComp", TEXT("")); return false; }
    for (const FItemStack& S : InventoryComp->Slots)
        if (!S.IsEmpty() && Phenomenon::IsMagneticItem(S.ItemId)) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::HasMagneticItem", false, "S_IsEmpty_Phenomenon_IsMagneticItem_S_ItemId", TEXT("")); return true; }
    return !InventoryComp->OffhandSlot.IsEmpty() && Phenomenon::IsMagneticItem(InventoryComp->OffhandSlot.ItemId);
}

float ASkillCreatorCharacter::GetEffectiveMass() const
{
    return Stats.Mass + (EquipmentComp ? EquipmentComp->GetTotalEquipmentMass() : 0.f);
}

float ASkillCreatorCharacter::GetMaxMp() const
{
    return Stats.MaxMpBase + (EquipmentComp ? EquipmentComp->GetTotalMpBonus() : 0.f);
}

float ASkillCreatorCharacter::GetEquipmentPhysicalDefense() const
{
    return EquipmentComp ? EquipmentComp->GetAveragePhysicalDefense() : 0.f;
}


void ASkillCreatorCharacter::SpellBaseline() { ::SpellBaseline::Run(this); }

// ── ISpellCasterHost（施法器解耦 步驟 1）────────────────────────────────
// 每個函式原樣搬自 USpellCaster.cpp／SpellHost/*.cpp 的舊寫法，行為不變。
FVector ASkillCreatorCharacter::HostAimDir() const
{
    // B-3：取攝影機前向作瞄準方向（USpellCaster.cpp:164-168 的舊寫法）
    if (const APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        FVector CLoc; FRotator CRot;
        PC->GetPlayerViewPoint(CLoc, CRot);
        SC_EXIT(CharacterExit, "ASkillCreatorCharacter::HostAimDir", "const_APlayerController_PC_Cast_APlayerController_GetCon");
        return CRot.Vector();
    }
    return GetActorForwardVector();
}

float ASkillCreatorCharacter::HostAimPitchRad() const
{
    return FMath::DegreesToRadians(FRotator::NormalizeAxis(GetControlRotation().Pitch));   // USpellCaster.cpp:335
}

bool ASkillCreatorCharacter::HostCannotUseMana() const
{
    return SpecialStatusComp && SpecialStatusComp->bCannotUseMP;   // USpellCaster.cpp:118
}

bool ASkillCreatorCharacter::HostTryConsumeMana(const TMap<FName, float>& CostByType, float TotalIfUnbound)
{
    // USpellCaster.cpp:122-145 原樣搬入：依 ManaTypeKey 分配，先全部驗證再原子扣除；無綁定時回退第 0 槽
    if (CostByType.IsEmpty())
    {
        FManaSlot* Def = ActiveManaSlots.Num() > 0 ? &ActiveManaSlots[0] : nullptr;
        if (!Def || Def->Current < TotalIfUnbound) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::HostTryConsumeMana", false, "Def_Def_Current_TotalIfUnbound", TEXT("")); return false; }
        Def->Current -= TotalIfUnbound;
    }
    else
    {
        for (const auto& [Key, Cost] : CostByType)
        {
            const FManaSlot* MS = GetManaSlot(Key);
            if (!MS || MS->Current < Cost) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::HostTryConsumeMana", false, "MS_MS_Current_Cost", TEXT("")); return false; }
        }
        for (const auto& [Key, Cost] : CostByType)
            GetManaSlot(Key)->Current -= Cost;
    }
    if (ActiveManaSlots.Num() > 0)
        CurrentMp = ActiveManaSlots[0].Current;
    return true;
}

float ASkillCreatorCharacter::HostGetStamina() const { return StateComp ? StateComp->Stamina : 0.f; }
float ASkillCreatorCharacter::HostGetMaxStamina() const { return UCharacterStateComponent::MaxStamina; }
void ASkillCreatorCharacter::HostRestoreStamina(float Amount) { if (StateComp) StateComp->RestoreStamina(FMath::Max(0.f, Amount)); }
void ASkillCreatorCharacter::HostOnChant(bool bBegin, bool bSucceeded)
{
    if (bBegin) PlayAction(TEXT("cast_start"));                      // 有詠唱的技能：詠唱視窗開啟時播施法前搖
    else if (!bSucceeded) StopAction(TEXT("cast_start"));            // 詠唱取消：停掉前搖；通過的話接著播 cast_release 會自然蓋過
}

void ASkillCreatorCharacter::HostOnSpellCast() { PlayAction(TEXT("cast_release")); }   // 施法出手動作；動作表沒有動畫時回 false，不影響施法

void ASkillCreatorCharacter::HostRefundMana(float Amount)
{
    // SpellHostStats.cpp:50-61 的 RefundMp
    if (ActiveManaSlots.Num() > 0)
    {
        FManaSlot& Slot = ActiveManaSlots[0];
        Slot.Current = FMath::Min(Slot.Max, Slot.Current + Amount);
        CurrentMp = Slot.Current;
    }
    else
        CurrentMp = FMath::Min(100.f, CurrentMp + Amount);
}

ESkillElementType ASkillCreatorCharacter::HostWeaponElement() const
{
    // USpellCaster.cpp:219-226
    if (!EquipmentComp) { SC_DECISION_CHANGE(CharacterExit, "ASkillCreatorCharacter::HostWeaponElement", false, "EquipmentComp", TEXT("")); return ESkillElementType::None; }
    const EItemId WepId = EquipmentComp->GetEquipped(FName("Weapon"));
    return WepId != EItemId::None ? FItemRegistry::Get(WepId).Element : ESkillElementType::None;
}

