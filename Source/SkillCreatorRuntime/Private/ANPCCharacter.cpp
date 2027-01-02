#include "ANPCCharacter.h"
#include "StutterNote.h"
#include "BroadcastHooks.h"
#include "CelestialFx.h"

void ANPCCharacter::AddAffection(float Delta)
{
    if (Delta > 0.f) Delta *= CelestialFx::Mul(this, TEXT("npc_favor"));   // 只調整「獲得」的好感（魅惑之夜 +15%；背叛之夜 −20%）
    Stats.Affection = FMath::Clamp(Stats.Affection + Delta, -100.f, 100.f);
}
#include "UEmotionComponent.h"
#include "UHeldItemComponent.h"
#include "EmotionHooks.h"
#include "ActivityHooks.h"
#include "UChainSubsystem.h"
#include "USpellCaster.h"
#include "UWalletComponent.h"
#include "ImpactDamage.h"
#include "AbilitySystemComponent.h"
#include "SkillCreatorAttributeSet.h"
#include "FCombatResolver.h"
#include "UCombatantRegistrySubsystem.h"
#include "UElementalAuraComponent.h"
#include "USpecialStatusComponent.h"
#include "ContactEffects.h"
#include "AbnormalStatusEffects.h"
#include "AVoxelWorldActor.h"
#include "AEnemyManager.h"
#include "TileWorld3D.h"
#include "WorldScale.h"
#include "AFloatingDamageActor.h"
#include "UNPCMemoryComponent.h"
#include "UNPCPerceptionComponent.h"
#include "UNPCIdentityGeneratorSubsystem.h"
#include "FWorldInterfaceAdapter.h"
#include "UMobMeshRegistry.h"
#include "FPromptBuilder.h"
#include "FNPCResponseParser.h"
#include "UNPCBrainSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "ANPCAIController.h"
#include "ASkillCreatorCharacter.h"
#include "UInventoryComponent.h"
#include "UNPCDialogueWidget.h"
#include "UNPCMenuWidget.h"
#include "UCharacterStateComponent.h"
#include "USurvivalComponent.h"
#include "UEquipmentComponent.h"
#include "ItemRegistry.h"
#include "MaterialRegistry.h"
#include "NPCSpellTemplates.h"
#include "NPCInteract.h"
#include "Trade.h"
#include "NPCNaming.h"
#include "UDroppedItemManager.h"
#include "UQuestSubsystem.h"
#include "Components/BillboardComponent.h"
#include "Engine/Texture2D.h"
#include "UGameClockSubsystem.h"
#include "Currency.h"
#include "UInventoryComponent.h"
#include "SpellDescriptionGenerator.h"
#include "AbilityPointCalculator.h"
#include "ASpellProjectile.h"
#include "USpellCaster.h"
#include "FCombatResolver.h"
#include "AttackerInfo.h"
#include "ElementType.h"
#include "DiagLog.h"
int32 ANPCCharacter::NextId = 1;

ANPCCharacter::ANPCCharacter()
{
    PrimaryActorTick.bCanEverTick = true;

    MeshComp = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("MeshComp"));
    SetRootComponent(MeshComp);
    MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    MeshComp->SetCollisionObjectType(ECC_Pawn);
    MeshComp->SetCastShadow(true);

    MemoryComp        = CreateDefaultSubobject<UNPCMemoryComponent>(TEXT("MemoryComp"));
    PerceptionComp    = CreateDefaultSubobject<UNPCPerceptionComponent>(TEXT("PerceptionComp"));
    AuraComp          = CreateDefaultSubobject<UElementalAuraComponent>(TEXT("AuraComp"));
    SpecialStatusComp = CreateDefaultSubobject<USpecialStatusComponent>(TEXT("SpecialStatusComp"));
    StateComp         = CreateDefaultSubobject<UCharacterStateComponent>(TEXT("StateComp"));
    EmotionComp       = CreateDefaultSubobject<UEmotionComponent>(TEXT("EmotionComp"));
    HeldItemComp      = CreateDefaultSubobject<UHeldItemComponent>(TEXT("HeldItemComp"));
    SurvivalComp      = CreateDefaultSubobject<USurvivalComponent>(TEXT("SurvivalComp"));
    InventoryComp     = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComp"));
    WalletComp        = CreateDefaultSubobject<UWalletComponent>(TEXT("WalletComp"));
    MarkerComp        = CreateDefaultSubobject<UBillboardComponent>(TEXT("QuestMarker"));
    MarkerComp->SetupAttachment(RootComponent);
    MarkerComp->SetHiddenInGame(true);   // 有任務標記時才顯示
    EquipmentComp     = CreateDefaultSubobject<UEquipmentComponent>(TEXT("EquipmentComp"));
    SpellCasterComp   = CreateDefaultSubobject<USpellCaster>(TEXT("SpellCasterComp"));
    SpellCasterComp->SetHost(this);   // 施法器認介面不認玩家（施法器解耦 步驟 4）
    AbilitySystemComp = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComp"));
    AbilitySystemComp->SetIsReplicated(false);
    Attrs             = CreateDefaultSubobject<USkillCreatorAttributeSet>(TEXT("AttributeSet"));

    // BP_NPCAIController.uasset 尚未建立（需在 Editor 手動建立後賦值），
    // Cook 時 ConstructorHelpers 找不到資產會觸發 CDO Error 使打包失敗。
    // 預設指向純 C++ 版，等 BP 子類建立後可在 Editor 覆寫 AIControllerClass。
    AIControllerClass = ANPCAIController::StaticClass();

    UniqueId = NextId++;
}

UAbilitySystemComponent* ANPCCharacter::GetAbilitySystemComponent() const
{
    return AbilitySystemComp;
}

void ANPCCharacter::BeginPlay()
{
    Super::BeginPlay();
    if (SpecialStatusComp) SpecialStatusComp->SetOwnerTarget(this);
    if (SurvivalComp) SurvivalComp->Bind(this, [this](float Dmg) { ApplySurvivalDamage(Dmg); });

    ApplyMeshFromRegistry();   // 身分（種族）還沒好之前先用通用人型，不留空模型；身分到手後會再換

    CachedVoxelWorld = AVoxelWorldActor::FindInWorld(GetWorld());
    for (TActorIterator<AEnemyManager> It(GetWorld()); It; ++It) { CachedEnemyMgr = *It; break; }

    // IWorldInterface 接通（docs/plan-base-npc-system.md §四，解開 M-NPC-3 遺留缺口）
    WorldAdapter = new FWorldInterfaceAdapter(CachedVoxelWorld, CachedEnemyMgr);
    if (PerceptionComp) PerceptionComp->SetWorldInterface(WorldAdapter);

    if (CachedVoxelWorld)
        SpawnGridPos = GridPosition = WorldScale::WorldToTile(GetActorLocation(), CachedVoxelWorld->WorldHeight);

    if (UCombatantRegistrySubsystem* Reg = GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>())
        Reg->Register(this);
}

void ANPCCharacter::EndPlay(EEndPlayReason::Type Reason)
{
    if (UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr)
        Reg->Unregister(this);
    if (PerceptionComp) PerceptionComp->SetWorldInterface(nullptr);
    delete WorldAdapter;
    WorldAdapter = nullptr;
    Super::EndPlay(Reason);
}

void ANPCCharacter::InitializeIdentity(FName InNPCId, FName SubtypeId_In)
{
    Identity.NPCId = InNPCId;

    // 行為資料（FNPCBehaviorRegistry；查不到用預設）：血量、反擊冷卻、昏迷、物品格
    SubtypeId = SubtypeId_In;
    Behavior  = FNPCBehaviorRegistry::Get(SubtypeId_In);
    MaxHp = Behavior.MaxHp;
    Hp    = Behavior.MaxHp;
    HostileCooldownDuration = Behavior.HostileCooldownSec;
    bUnconscious = Behavior.bStartsUnconscious;
    // 生存數值隨機起始（飽足、口渴 60～100），免得同時出生的 NPC 同時餓、同時渴
    if (StateComp)
    {
        StateComp->Hunger = FMath::FRandRange(60.f, UCharacterStateComponent::MaxHunger);
        StateComp->Thirst = FMath::FRandRange(60.f, UCharacterStateComponent::MaxThirst);
    }
    MaxMp = Behavior.MaxMp; Mp = MaxMp;
    ManaPoolCurrent.Reset();
    for (const FNPCManaPoolDef& P : Behavior.ManaPools) ManaPoolCurrent.Add(P.ManaKey, P.Max);   // 分池：每池從滿開始
    RecomputeMpSummary();
    UNPCIdentityGeneratorSubsystem* Gen = UNPCIdentityGeneratorSubsystem::Get(this);
    EnsureName();   // 先給一個名字（沒有大腦、身份還沒生成好時也有名字）
    if (!Gen) { SC_EXIT(AiExit, "ANPCCharacter::InitializeIdentity", "Gen"); ApplyLoadout(InNPCId); return; }

    FOnIdentityReady OnReady;
    OnReady.BindLambda([this](const FNPCIdentity& Loaded)
    {
        Identity = Loaded;
        EnsureName();   // 生成的身份沒有名字（或生成失敗）就用隨機組合
        ApplyMeshFromRegistry();
        ApplyLoadout(Identity.NPCId);   // 身分到手後才發物品與技能（之後可依種族、身份等固有設定調整抽取）
    });
    Gen->LoadOrGenerate(InNPCId, SubtypeId_In, OnReady);
}

void ANPCCharacter::ApplyMeshFromRegistry()
{
    // 用 RaceId 查表；找不到（素材還沒準備好）時保持目前狀態（裸 SkeletalMeshComponent，
    // 沒有指定 Mesh 不會顯示任何東西，但不會 crash），跟 AVoxelWorldActor 的
    // 「Registry 找不到 fallback 到 VoxelMaterial」同一個容錯精神——這裡沒有預設骨架網格
    // 可以 fallback（專案目前完全沒有任何骨骼模型資產，見 docs/plan-base-npc-system.md
    // §四「附帶發現」），所以只能保持不可見，等真正的模型資產進來再生效。
    FMobMeshResolved Resolved = FMobMeshRegistry::Find(Identity.RaceId);
    // 這個種族沒有自己的登記：退到通用人型（docs/plan-模型補齊.md），NPC 不會是空模型
    if (!Resolved.IsValid()) Resolved = FMobMeshRegistry::Find(TEXT("Humanoid"));
    if (!Resolved.IsValid() || !MeshComp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::ApplyMeshFromRegistry", false, "Resolved_IsValid_MeshComp", TEXT("")); return; }

    MeshComp->SetSkeletalMesh(Resolved.Mesh);
    if (Resolved.Material) MeshComp->SetMaterial(0, Resolved.Material);
    if (Resolved.AnimBPClass) MeshComp->SetAnimInstanceClass(Resolved.AnimBPClass);
}

// ── ICombatant 方法 ─────────────────────────────────────────────────────────

UElementalAuraComponent* ANPCCharacter::GetAuraComp() const { return AuraComp; }

// B-3 管線：FCombatResolver 統一公式 → ApplyFinalDamage → TakeDamageAmount
void ANPCCharacter::TakePhysicalDamage(float PhysAtk, const FCharacterStats* Atk, AActor* Attacker, const FAttackerInfo* AttackerInfo)
{
    NoteAttacker(Attacker);
    FCombatResolver::TakePhysicalDamage(*this, PhysAtk, Atk, AttackerInfo);
}

void ANPCCharacter::TakeEnergyDamage(float EnergyAtk, FName ManaTypeKey, const FCharacterStats* Atk, const FAttackerInfo* AttackerInfo)
{
    FCombatResolver::TakeEnergyDamage(*this, EnergyAtk, ManaTypeKey, Atk, AttackerInfo);
}

void ANPCCharacter::TakeElementalDamage(float ElemAtk, ESkillElementType Element, bool bEnergyDefenseApplies, const FCharacterStats* Atk, const FAttackerInfo* AttackerInfo)
{
    FCombatResolver::TakeElementalDamage(*this, ElemAtk, Element, bEnergyDefenseApplies, Atk, AttackerInfo);
}

float ANPCCharacter::GetStatusDefensePenalty()   const
{
    return SpecialStatusComp ? SpecialStatusComp->TotalDefensePenalty   : AuraComp->DefensePenalty;
}
float ANPCCharacter::GetStatusEnergyDefensePenalty() const { return SpecialStatusComp ? SpecialStatusComp->TotalEnergyDefensePenalty : 0.f; }
float ANPCCharacter::GetStatusDamageTakenBonus() const
{
    return SpecialStatusComp ? SpecialStatusComp->TotalDamageTakenBonus : AuraComp->DamageTakenBonus;
}
bool  ANPCCharacter::IsInvincible()           const { return SpecialStatusComp && SpecialStatusComp->bIsInvincible; }
float ANPCCharacter::GetStatusAttackPenalty() const { return SpecialStatusComp ? SpecialStatusComp->TotalAttackPenalty : 0.f; }
bool  ANPCCharacter::HasBasicElemResistance() const { return SpecialStatusComp && SpecialStatusComp->bHasBasicElemResistance; }

void ANPCCharacter::ApplyElementalAuraImmediate(ESkillElementType Elem, float Duration)
{
    if (AuraComp) AuraComp->ApplyImmediate(Elem, Duration, this);
}

void ANPCCharacter::TakeDamageAmount(float Amount, bool bReact)
{
    if (!IsAlive()) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TakeDamageAmount", false, "IsAlive", TEXT("")); return; }
    Amount = ActionBus.DispatchPlayerDamage(Amount);  // 傷害護盾/DeathGuard 攔截
    {
        // 切磋中不會死：HP 最低停在 20%（2026-12-27）
        const float SparFloor = bSparring ? MaxHp * Spar::EndHpFraction : 0.f;
        Hp = Hp > SparFloor ? FMath::Max(SparFloor, Hp - Amount) : Hp;
    }
    if (Amount <= 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TakeDamageAmount", false, "Amount_0_f", TEXT("")); return; }
    if (Hp <= 0.f && !bLootDropped) { DropAllLoot(); Disband(); }   // 打死會掉落身上所有物品

    AFloatingDamageActor::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 50.f), Amount);

    if (!bReact) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TakeDamageAmount", false, "bReact", TEXT("")); return; }

    // 被攻擊 → 依行為資料反應（Fight：轉敵對反擊；Flee：逃跑一段時間；None：不反應）。
    // docs/plan-base-npc-system.md §五「反擊後的恢復」
    EndTalk();   // 受傷即結束對話
    if (SurvivalComp && SurvivalComp->bEating) SurvivalComp->CancelEat(nullptr);   // 吃到一半被打斷
    if (bSparring) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TakeDamageAmount", false, "bSparring", TEXT("")); return; }
    switch (Behavior.OnHurt)
    {
    case ENPCHurtReaction::Fight:
        Disposition = ENPCDisposition::Hostile;
        HostileCooldownRemaining = HostileCooldownDuration;
        break;
    case ENPCHurtReaction::Flee:
        FleeRemaining = Behavior.HostileCooldownSec;
        break;
    case ENPCHurtReaction::None:
        break;
    }
    if (MemoryComp)
        MemoryComp->AddMemoryEvent(ENPCMemoryCategory::Observe, TEXT("被玩家攻擊"), /*bPermanent=*/false);
}

// 固有身份帶的東西（一定程度隨機）：先給固定物品，再依行為資料的抽取規則從池子抽物品與技能。
// 種子＝NPC Id 的 CRC，所以同一個 NPC 每次出現抽到同一組（存檔不需要另外記）。
void ANPCCharacter::ApplyLoadout(FName NPCId)
{
    FRandomStream Rng(static_cast<int32>(FCrc::StrCrc32(*NPCId.ToString())));

    // 依權重從候選抽一個索引；候選空回 INDEX_NONE
    auto PickWeighted = [&Rng](const TArray<float>& Weights) -> int32
    {
        float Total = 0.f;
        for (float W : Weights) Total += FMath::Max(0.f, W);
        if (Total <= 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::ApplyLoadout", false, "Total_0_f", TEXT("")); return INDEX_NONE; }
        float R = Rng.FRand() * Total;
        for (int32 i = 0; i < Weights.Num(); ++i)
        {
            R -= FMath::Max(0.f, Weights[i]);
            if (R <= 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::ApplyLoadout", false, "R_0_f", TEXT("")); return i; }
        }
        return Weights.Num() - 1;
    };

    if (InventoryComp)
    {
        for (const TPair<EItemId, int32>& It : Behavior.StartItems) InventoryComp->TryAdd(It.Key, It.Value);
        for (const FNPCLoadoutPick& Pk : Behavior.ItemPicks)
        {
            if (Rng.FRand() > Pk.Chance) { SC_EXIT(AiExit, "ANPCCharacter::ApplyLoadout", "Rng_FRand_Pk_Chance"); continue; }
            TArray<FNPCItemPoolEntry> Cand = FNPCItemPoolRegistry::Get(Pk.PoolId);
            for (int32 n = 0; n < Pk.Count && Cand.Num() > 0; ++n)
            {
                TArray<float> W; for (const FNPCItemPoolEntry& E : Cand) W.Add(E.Weight);
                const int32 Idx = PickWeighted(W);
                if (Idx == INDEX_NONE) { SC_EXIT(AiExit, "ANPCCharacter::ApplyLoadout", "Idx_INDEX_NONE"); break; }
                InventoryComp->TryAdd(Cand[Idx].Item, Cand[Idx].Count);
                Cand.RemoveAt(Idx);
            }
        }
        // 可裝備的（防具）自動穿上；武器留在熱鍵欄並設為手持
        if (EquipmentComp)
            for (int32 i = 0; i < InventoryComp->Slots.Num(); ++i)
                if (!InventoryComp->Slots[i].IsEmpty() && !FItemRegistry::Get(InventoryComp->Slots[i].ItemId).EquipSlot.IsNone())
                    EquipmentComp->TryEquip(InventoryComp, i);
        for (int32 i = 0; i < UInventoryComponent::HotbarSize && i < InventoryComp->Slots.Num(); ++i)
            if (!InventoryComp->Slots[i].IsEmpty() && FItemRegistry::Get(InventoryComp->Slots[i].ItemId).bIsWeapon)
            { InventoryComp->ActiveHotbarIndex = i; break; }
    }

    // 技能組合：從範本池抽，範本是面板能組出來的 FSpellArray（FNPCSpellTemplates::Validate 保證）
    SpellTemplateIds.Reset(); Spells.Reset();
    for (const FNPCLoadoutPick& Pk : Behavior.SpellPicks)
    {
        if (Rng.FRand() > Pk.Chance) { SC_EXIT(AiExit, "ANPCCharacter::ApplyLoadout", "Rng_FRand_Pk_Chance"); continue; }
        TArray<FName> Cand = FNPCSpellTemplates::Pool(Pk.PoolId);
        for (int32 n = 0; n < Pk.Count && Cand.Num() > 0; ++n)
        {
            const int32 Idx = Rng.RandRange(0, Cand.Num() - 1);
            if (const FNPCSpellTemplate* T = FNPCSpellTemplates::Find(Cand[Idx]))
            {
                SpellTemplateIds.Add(T->Id);
                Spells.Add(T->Spell);
            }
            Cand.RemoveAt(Idx);
        }
    }

    // 商人初始現金＝庫存總價值 × CashFactor（2026-12-27；不夠就只收付得起的）
    if (WalletComp && !Behavior.MerchantId.IsNone() && InventoryComp)
        if (const FMerchantDef* MD = FMerchantRegistry::Find(Behavior.MerchantId))
        {
            int64 Stock = 0;
            for (const FItemStack& S : InventoryComp->Slots) if (!S.IsEmpty()) Stock += ItemPrice::BaseVP(S.ItemId) * S.Count;
            WalletComp->Wallet.AddVP(TradePrice::InitialCash(Stock, MD->CashFactor));
        }
    // 隨身現金（個人交易用，2026-12-27）：【我補的】20～120 VP 的銅錢；同一個 NPC 每次一樣（用同一個種子）
    if (WalletComp && WalletComp->TotalVP() == 0)
        WalletComp->Wallet.AddVP(Rng.RandRange(20, 120));
}

FString ANPCCharacter::DescribeSpells() const
{
    FString Out;
    for (const FSpellArray& S : Spells)
        Out += FSpellDescriptionGenerator::GenerateStructured(S) + TEXT("\n");
    return Out;
}

float ANPCCharacter::GetWeaponAtkMult() const
{
    if (!InventoryComp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetWeaponAtkMult", false, "InventoryComp", TEXT("")); return 1.f; }
    const FItemStack Held = InventoryComp->GetActiveItem();
    if (Held.IsEmpty()) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetWeaponAtkMult", false, "Held_IsEmpty", TEXT("")); return 1.f; }
    const FItemData& D = FItemRegistry::Get(Held.ItemId);
    return D.bIsWeapon ? D.AtkMult : 1.f;
}

ESkillElementType ANPCCharacter::GetWeaponElement() const
{
    if (!InventoryComp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetWeaponElement", false, "InventoryComp", TEXT("")); return ESkillElementType::None; }
    const FItemStack Held = InventoryComp->GetActiveItem();
    if (Held.IsEmpty()) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetWeaponElement", false, "Held_IsEmpty", TEXT("")); return ESkillElementType::None; }
    const FItemData& D = FItemRegistry::Get(Held.ItemId);
    return D.bIsWeapon ? D.Element : ESkillElementType::None;
}

// 施放技能（2026-12-27 施法器解耦 步驟 4 起改走 USpellCaster）：容器與積木與玩家完全相同（投射物、接觸、區域、召喚、含積木的直接施放…）。
// 這裡只保留 NPC 自己的 AI 條件：法力、冷卻、距離、狀態；扣法力與實際施放都在 USpellCaster::TryCast（透過 ISpellCasterHost 介面）。
bool ANPCCharacter::TryCastSpell(int32 Index, ASkillCreatorCharacter* Target)
{
    if (IsCaptureBound()) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TryCastSpell", false, "IsCaptureBound", TEXT("")); return false; }
    if (!Spells.IsValidIndex(Index) || !Target || !Target->IsAlive() || !IsAlive() || SpellCooldown > 0.f || !CachedVoxelWorld || !SpellCasterComp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TryCastSpell", false, "Spells_IsValidIndex_Index_Target_Target_IsAlive_IsAlive_", TEXT("")); return false; }
    if (SpecialStatusComp && (SpecialStatusComp->bCannotUseMP || SpecialStatusComp->bIsImmobilized)) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TryCastSpell", false, "SpecialStatusComp_SpecialStatusComp_bCannotUseMP_Special", TEXT("")); return false; }
    const FSpellArray& S = Spells[Index];
    if (!FNPCSpellTemplates::IsExecutableByNPC(S)) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TryCastSpell", false, "FNPCSpellTemplates_IsExecutableByNPC_S", TEXT("")); return false; }
    if (!HasMana(FAbilityPointCalculator::CalculateSlotCostByType(S), FAbilityPointCalculator::CalculateMpCost(S))) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TryCastSpell", false, "HasMana_FAbilityPointCalculator_CalculateSlotCostByType_", TEXT("")); return false; }

    const FGridPos Tp = Target->GetPosition();
    const float Dist = static_cast<float>(GridPosition.EuclideanDistance(Tp));
    // 接觸＝近戰範圍 3 格（同玩家 USpellCaster::MeleeRange）；其餘容器用行為資料的施法距離
    const float MaxDist = (S.Container == EContainerType::Contact) ? static_cast<float>(WorldScale::UnitsI(3.f)) : WorldScale::Units(Behavior.SpellRangeUnits);
    if (Dist > MaxDist) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TryCastSpell", false, "Dist_MaxDist", TEXT("")); return false; }

    SpellAimTile = Tp; bHasSpellAim = true;
    if (!SpellCasterComp->TryCast(S, USpellCaster::CompileSpell(S))) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TryCastSpell", false, "SpellCasterComp_TryCast_S_USpellCaster_CompileSpell_S", TEXT("")); return false; }
    SpellCooldown = FMath::Max(0.3f, S.CastDelay);
    return true;
}

bool ANPCCharacter::HostCannotUseMana() const
{
    return SpecialStatusComp && SpecialStatusComp->bCannotUseMP;
}

int32 ANPCCharacter::GetSpellLevel() const
{
    // 身份優先：Identity.Role 在「身份→等級」表裡有就用它，查不到才用行為資料的預設
    const FName Key = Identity.Role.IsEmpty() ? NAME_None : FName(*Identity.Role);
    return FNPCSpellLevelTable::Find(Key, Behavior.FallbackSpellLevel);
}

FVector ANPCCharacter::HostAimDir() const
{
    if (bHasSpellAim)
    {
        FVector Dir(SpellAimTile.X - GridPosition.X, SpellAimTile.Y - GridPosition.Y, SpellAimTile.Z - GridPosition.Z);
        if (!Dir.IsNearlyZero()) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::HostAimDir", false, "Dir_IsNearlyZero", TEXT("")); return Dir.GetSafeNormal(); }
    }
    return GetActorForwardVector();
}

void ANPCCharacter::RecomputeMpSummary()
{
    if (Behavior.ManaPools.IsEmpty()) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::RecomputeMpSummary", false, "Behavior_ManaPools_IsEmpty", TEXT("")); return; }
    float Cur = 0.f, Max = 0.f;
    for (const FNPCManaPoolDef& P : Behavior.ManaPools) { Cur += ManaPoolCurrent.FindRef(P.ManaKey); Max += P.Max; }
    Mp = Cur; MaxMp = Max;
}

// 分池時：每個消耗類型都要有對應的池且夠用；沒有分類消耗（TotalIfUnbound）就用第一個池。單池：總額比 Mp。
bool ANPCCharacter::HasMana(const TMap<FName, float>& CostByType, float TotalIfUnbound) const
{
    if (Behavior.ManaPools.IsEmpty())
    {
        float Total = 0.f;
        for (const auto& Pair : CostByType) Total += Pair.Value;
        if (CostByType.IsEmpty()) Total = TotalIfUnbound;
        SC_EXIT(AiExit, "ANPCCharacter::HasMana", "Behavior_ManaPools_IsEmpty");
        return Mp >= Total;
    }
    if (CostByType.IsEmpty())
        { SC_EXIT(AiExit, "ANPCCharacter::HasMana", "CostByType_IsEmpty"); return ManaPoolCurrent.FindRef(Behavior.ManaPools[0].ManaKey) >= TotalIfUnbound; }
    for (const auto& Pair : CostByType)
    {
        const float* Cur = ManaPoolCurrent.Find(Pair.Key);
        if (!Cur || *Cur < Pair.Value) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::HasMana", false, "Cur_Cur_Pair_Value", TEXT("")); return false; }
    }
    return true;
}

bool ANPCCharacter::HostTryConsumeMana(const TMap<FName, float>& CostByType, float TotalIfUnbound)
{
    if (!HasMana(CostByType, TotalIfUnbound)) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::HostTryConsumeMana", false, "HasMana_CostByType_TotalIfUnbound", TEXT("")); return false; }
    LastManaPaid.Reset();
    if (Behavior.ManaPools.IsEmpty())
    {
        float Total = 0.f;
        for (const auto& Pair : CostByType) Total += Pair.Value;
        if (CostByType.IsEmpty()) Total = TotalIfUnbound;
        Mp -= Total;
        LastManaPaid.Add(NAME_None, Total);
        SC_EXIT(AiExit, "ANPCCharacter::HostTryConsumeMana", "Behavior_ManaPools_IsEmpty");
        return true;
    }
    if (CostByType.IsEmpty())
    {
        const FName K = Behavior.ManaPools[0].ManaKey;
        ManaPoolCurrent.FindOrAdd(K) -= TotalIfUnbound;
        LastManaPaid.Add(K, TotalIfUnbound);
    }
    else
        for (const auto& Pair : CostByType)
        {
            ManaPoolCurrent.FindOrAdd(Pair.Key) -= Pair.Value;
            LastManaPaid.Add(Pair.Key, Pair.Value);
        }
    RecomputeMpSummary();
    return true;
}

void ANPCCharacter::HostRefundMana(float Amount)
{
    Amount = FMath::Max(0.f, Amount);
    if (Behavior.ManaPools.IsEmpty()) { SC_EXIT(AiExit, "ANPCCharacter::HostRefundMana", "Behavior_ManaPools_IsEmpty"); Mp = FMath::Min(MaxMp, Mp + Amount); return; }
    // 分池：按最近一次各池實際扣的比例退回，每池不超過自己的上限
    float PaidTotal = 0.f;
    for (const auto& Pair : LastManaPaid) PaidTotal += Pair.Value;
    if (PaidTotal <= 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::HostRefundMana", false, "PaidTotal_0_f", TEXT("")); return; }
    for (const FNPCManaPoolDef& P : Behavior.ManaPools)
        if (const float* Paid = LastManaPaid.Find(P.ManaKey))
        {
            float& Cur = ManaPoolCurrent.FindOrAdd(P.ManaKey);
            Cur = FMath::Min(P.Max, Cur + Amount * (*Paid / PaidTotal));
        }
    RecomputeMpSummary();
}

void ANPCCharacter::HostTeleportTo(const FVector& WorldLoc, const FRotator& Rot)
{
    SetActorLocationAndRotation(WorldLoc, Rot, false, nullptr, ETeleportType::TeleportPhysics);
    GridPosition = WorldScale::WorldToTile(WorldLoc, CachedVoxelWorld && CachedVoxelWorld->GetTileWorld() ? CachedVoxelWorld->GetTileWorld()->Height : WorldScale::DefaultWorldHeight);
}

void ANPCCharacter::HostSetLocation(const FVector& WorldLoc)
{
    SetActorLocation(WorldLoc, false, nullptr, ETeleportType::TeleportPhysics);
    GridPosition = WorldScale::WorldToTile(WorldLoc, CachedVoxelWorld && CachedVoxelWorld->GetTileWorld() ? CachedVoxelWorld->GetTileWorld()->Height : WorldScale::DefaultWorldHeight);
}

bool ANPCCharacter::TryAutoCast(ASkillCreatorCharacter* Target)
{
    if (Spells.IsEmpty() || SpellCooldown > 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TryAutoCast", false, "Spells_IsEmpty_SpellCooldown_0_f", TEXT("")); return false; }
    // 從隨機起點輪流試，第一個條件都符合的就放
    const int32 Start = FMath::RandRange(0, Spells.Num() - 1);
    for (int32 i = 0; i < Spells.Num(); ++i)
        if (TryCastSpell((Start + i) % Spells.Num(), Target)) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TryAutoCast", false, "TryCastSpell_Start_i_Spells_Num_Target", TEXT("")); return true; }
    return false;
}

void ANPCCharacter::TickChainReaction(float DeltaTime)
{
    UChainSubsystem* CS = UChainSubsystem::Get(this);
    if (!CS || Spells.IsEmpty() || Behavior.ChainChance <= 0.f || !IsAlive() || bUnconscious || bSparring
        || Disposition != ENPCDisposition::Hostile || !CS->GetStack().IsOpen())
    {
        ChainSeenLayerId = 0; bChainRolled = false;   // 沒有連鎖可以反應：下次看到新的層重新計
        return;
    }
    const FChainStack& Stack = CS->GetStack();
    const FChainLayer& Top = Stack.GetLayers().Last();
    if (!Top.bOwnerIsPlayer) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TickChainReaction", false, "Top_bOwnerIsPlayer", TEXT("")); return; }
    if (Top.Id != ChainSeenLayerId)                // 新的一層：開始計反應時間
    {
        ChainSeenLayerId = Top.Id;
        bChainRolled = false;
        ChainReactTimer = FMath::Max(0.f, Behavior.ChainReactionSec) * FMath::FRandRange(0.8f, 1.4f);
    }
    if (bChainRolled) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TickChainReaction", false, "bChainRolled", TEXT("")); return; }
    ChainReactTimer -= DeltaTime;
    if (ChainReactTimer > 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TickChainReaction", false, "ChainReactTimer_0_f", TEXT("")); return; }
    bChainRolled = true;
    if (FMath::FRand() >= Behavior.ChainChance) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TickChainReaction", false, "FMath_FRand_Behavior_ChainChance", TEXT("")); return; }
    // 找出宣告的那個玩家
    ASkillCreatorCharacter* Opp = nullptr;
    for (TActorIterator<ASkillCreatorCharacter> It(GetWorld()); It; ++It)
        if (It->IsAlive() && UChainSubsystem::KeyOf(*It) == Top.OwnerKey) { SC_EXIT(AiExit, "ANPCCharacter::TickChainReaction", "It_IsAlive_UChainSubsystem_KeyOf_It_Top_OwnerKey"); Opp = *It; break; }
    if (!Opp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TickChainReaction", false, "Opp", TEXT("")); return; }
    const bool bOk = TryChainReaction(Opp);
    SC_DIAG(NPCChain, Info, TEXT("%s 看到「%s」（堆疊 %d 層，窗口剩 %.2f 秒）：%s"), *GetName(), *Top.DisplayName, Stack.Depth(), Stack.WindowRemaining(), bOk ? TEXT("連鎖了") : TEXT("沒有可用的反制（沒法力、冷卻、太遠或沒有宣告型／無效化技能）"));
}

bool ANPCCharacter::TryChainReaction(ASkillCreatorCharacter* Opponent)
{
    // 優先帶〔無效化〕的技能，其次宣告型技能；法力、冷卻、距離交給 TryCastSpell 判斷
    TArray<int32> Negators, Declarers;
    for (int32 i = 0; i < Spells.Num(); ++i)
    {
        if (!Spells[i].IsValid()) { SC_EXIT(AiExit, "ANPCCharacter::TryChainReaction", "Spells_i_IsValid"); continue; }
        if (USpellCaster::CanNegateChain(Spells[i])) Negators.Add(i);
        else if (Spells[i].ActivationType == EAbilityActivationType::Declare) Declarers.Add(i);
    }
    for (const TArray<int32>* Group : { &Negators, &Declarers })
    {
        if (Group->IsEmpty()) { SC_EXIT(AiExit, "ANPCCharacter::TryChainReaction", "Group_IsEmpty"); continue; }
        const int32 Start = FMath::RandRange(0, Group->Num() - 1);
        for (int32 k = 0; k < Group->Num(); ++k)
            if (TryCastSpell((*Group)[(Start + k) % Group->Num()], Opponent)) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TryChainReaction", false, "TryCastSpell_Group_Start_k_Group_Num_Opponent", TEXT("")); return true; }
    }
    return false;
}

void ANPCCharacter::ApplySurvivalDamage(float Amount)
{
    if (!IsAlive() || Amount <= 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::ApplySurvivalDamage", false, "IsAlive_Amount_0_f", TEXT("")); return; }
    Hp = FMath::Max(0.f, Hp - Amount);
}

float ANPCCharacter::GetAttackPower() const
{
    // 基礎攻擊力 × 手持武器倍率（與玩家「攻擊力＝力量×武器倍率」同一個概念）
    return (Stats.Power > 0.f ? Stats.Power : Behavior.AttackPower) * GetWeaponAtkMult();
}

float ANPCCharacter::GetEquipmentPhysicalDefense() const
{
    return EquipmentComp ? EquipmentComp->GetAveragePhysicalDefense() : 0.f;
}

float ANPCCharacter::GetEquipmentPhysicalDefenseForPart(FName PartId, float YFracInPart) const
{
    return EquipmentComp ? EquipmentComp->GetPartPhysicalDefense(PartId, YFracInPart) : 0.f;
}

// 生存需求與危險（每 0.5 秒重算；AI 只讀旗標）。規則與玩家共用 USurvivalComponent，這裡只決定「NPC 何時去吃、去喝、躲」
void ANPCCharacter::UpdateNeeds()
{
    bWantsEat = false; bWantsDrink = false; bInDanger = false; AvoidDir = FIntPoint(0, 0);
    if (!IsAlive() || !SurvivalComp || !StateComp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::UpdateNeeds", false, "IsAlive_SurvivalComp_StateComp", TEXT("")); return; }

    // 吃：飽足低於門檻 → 吃有 FoodSatiety 的；口渴低於門檻且有可喝的食物（FoodThirst）→ 優先吃它
    EatPickSlot = -1;
    if (!SurvivalComp->bEating)
    {
        if (SurvivalComp->NeedsWater(Behavior.DrinkBelow)) EatPickSlot = SurvivalComp->FindFoodSlot(/*bWantDrink=*/true);
        if (EatPickSlot < 0 && SurvivalComp->NeedsFood(Behavior.EatBelow)) EatPickSlot = SurvivalComp->FindFoodSlot(false);
    }
    bWantsEat = SurvivalComp->bEating || (EatPickSlot >= 0 && StateComp->Hunger < UCharacterStateComponent::MaxHunger);

    // 喝：口渴低於門檻且沒有可喝的物品 → 去水邊；回到 95 以上才停
    const bool bThirsty = SurvivalComp->NeedsWater(Behavior.DrinkBelow);
    const bool bDrinkingNow = bWantsDrinkLatch && StateComp->Thirst < 95.f;
    bWantsDrinkLatch = bThirsty || bDrinkingNow;
    bWantsDrink = bWantsDrinkLatch && SurvivalComp->FindFoodSlot(true) < 0;

    // 危險：以自己為中心、半徑 R 的 8 個方向各取一點＋自己腳下；危險＝火／岩漿／有 DangerFlags 的地板
    if (CachedVoxelWorld)
        if (FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld())
        {
            auto Bad = [TW](int32 X, int32 Y, int32 Z) -> bool
            {
                const EMaterialType M = TW->GetTile(X, Y, Z);
                if (M == EMaterialType::Fire || M == EMaterialType::Lava) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::UpdateNeeds", false, "M_EMaterialType_Fire_M_EMaterialType_Lava", TEXT("")); return true; }
                return FMaterialRegistry::Get(TW->GetTile(X, Y + 1, Z)).DangerFlags != 0;
            };
            const int32 R = FMath::Max(2, WorldScale::UnitsI(0.25f));   // 0.25 格（只防「快踩到了」，不是遠距雷達）
            FIntPoint Away(0, 0);
            const FGridPos P = GridPosition;
            if (Bad(P.X, P.Y, P.Z)) bInDanger = true;
            for (int32 dx = -1; dx <= 1; ++dx)
                for (int32 dz = -1; dz <= 1; ++dz)
                {
                    if (dx == 0 && dz == 0) { SC_EXIT(AiExit, "ANPCCharacter::UpdateNeeds", "dx_0_dz_0"); continue; }
                    if (Bad(P.X + dx * R, P.Y, P.Z + dz * R)) { bInDanger = true; Away.X -= dx; Away.Y -= dz; }
                }
            AvoidDir = FIntPoint(FMath::Sign(Away.X), FMath::Sign(Away.Y));
        }
}

// ── 擊退（2026-12-24；docs/設定-擊退.md）──────────────────────────────────
bool ANPCCharacter::IsSuperArmored() const { return SpecialStatusComp && SpecialStatusComp->bHasSuperArmor; }

void ANPCCharacter::ApplyKnockbackMotion(FVector2D Dir, float DistanceTiles, float DurationSec, float UpTiles)
{
    if (!IsAlive() || !CachedVoxelWorld) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::ApplyKnockbackMotion", false, "IsAlive_CachedVoxelWorld", TEXT("")); return; }
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::ApplyKnockbackMotion", false, "TW", TEXT("")); return; }
    if (KnockbackMover.bActive && KnockbackMover.RemainingDistance() >= DistanceTiles) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::ApplyKnockbackMotion", false, "KnockbackMover_bActive_KnockbackMover_RemainingDistance_", TEXT("")); return; }
    KnockbackMover.Start(Dir, DistanceTiles, DurationSec);
    if (SpecialStatusComp)
        SpecialStatusComp->ApplyStatus(MakeUnique<FStaggerStatus>(DurationSec + 0.15f), this);
    for (int32 i = 0; i < FMath::RoundToInt(UpTiles); ++i)
    {
        const FGridPos Up(GridPosition.X, GridPosition.Y - 1, GridPosition.Z);
        if (!KnockbackTilePassable(*TW, Up)) { SC_EXIT(AiExit, "ANPCCharacter::ApplyKnockbackMotion", "KnockbackTilePassable_TW_Up"); break; }
        GridPosition = Up;
    }
    SetActorLocation(WorldScale::TileToWorld(GridPosition, TW->Height));
}

void ANPCCharacter::TickKnockback(float DeltaTime)
{
    if (!KnockbackMover.bActive || !IsAlive()) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TickKnockback", false, "KnockbackMover_bActive_IsAlive", TEXT("")); return; }
    FTileWorld3D* TW = CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld() : nullptr;
    if (!TW) { SC_EXIT(AiExit, "ANPCCharacter::TickKnockback", "TW"); KnockbackMover.bActive = false; return; }
    UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    ICombatant* HitOther = nullptr;
    const FGridKnockbackMover::FStepResult R = KnockbackMover.Step(DeltaTime, GridPosition,
        [&](const FGridPos& P)
        {
            if (!KnockbackTilePassable(*TW, P)) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TickKnockback", false, "KnockbackTilePassable_TW_P", TEXT("")); return false; }
            if (Reg)
                if (ICombatant* O = Reg->FindAnyAt(P, this)) { SC_EXIT(AiExit, "ANPCCharacter::TickKnockback", "ICombatant_O_Reg_FindAnyAt_P_this"); HitOther = O; return false; }
            return true;
        });
    if (R.bMoved || R.bBlocked)
    {
        KnockbackSettleDown(*TW, GridPosition);
        SetActorLocation(WorldScale::TileToWorld(GridPosition, TW->Height));
    }
    if (R.bBlocked)
    {
        if (HitOther) FCombatResolver::ResolveCollisionMomentum(*this, HitOther, R.ImpactSpeed, KnockbackMover.Dir);
        else          FCombatResolver::ResolveCollision(*this, nullptr, R.ImpactSpeed);
    }
}

void ANPCCharacter::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    TickKnockback(DeltaTime);
    ActivityHooks::TrackMovement(this, DeltaTime);   // 實體行為事件：開始移動／停下來

    // 材質接觸效果（2026-12-25：NPC 也吃；含臨時覆蓋）
    if (CachedVoxelWorld)
        if (FTileWorld3D* TWc = CachedVoxelWorld->GetTileWorld())
            ContactEffects::Apply(*this, TWc->GetEffectiveMaterialData(GridPosition.X, GridPosition.Y, GridPosition.Z),
                                  TWc->GetTile(GridPosition.X, GridPosition.Y, GridPosition.Z), DeltaTime);

    if (PerceptionComp) PerceptionComp->TickPerception(DeltaTime, GridPosition);

    if (InspectCooldown > 0.f) InspectCooldown -= DeltaTime;
    MarkerTimer -= DeltaTime;
    if (MarkerTimer <= 0.f) { MarkerTimer = 0.5f; UpdateQuestMarker(); }
    // 同行者：跟丟、好感掉到 0 以下、玩家死亡就解散
    if (bCompanion)
    {
        const ASkillCreatorCharacter* CP = CompanionOf.Get();
        if (!CP || !CP->IsAlive() || GetAffection() < 0.f
            || static_cast<float>(GridPosition.EuclideanDistance(CP->GetPosition())) > WorldScale::Units(Recruit::DisbandDistanceUnits))
            Disband();
    }
    // 切磋監看（2026-12-27）：HP 降到 20%＝NPC 認輸；玩家 HP 降到 20%＝NPC 收手；夥伴不見、太遠＝無輸贏結束
    if (bSparring)
    {
        ASkillCreatorCharacter* SP = SparPartner.Get();
        if (!SP || !SP->IsAlive() || static_cast<float>(GridPosition.EuclideanDistance(SP->GetPosition())) > WorldScale::Units(20.f))
            EndSpar(false, false);
        else if (Hp <= MaxHp * Spar::EndHpFraction + KINDA_SMALL_NUMBER)
            EndSpar(true, false);
        else if (SP->CurrentHp <= SP->GetMaxHp() * Spar::EndHpFraction + KINDA_SMALL_NUMBER)
            EndSpar(false, true);
    }
    if (Disposition == ENPCDisposition::Hostile && !bSparring)
    {
        HostileCooldownRemaining -= DeltaTime;
        if (HostileCooldownRemaining <= 0.f)
            Disposition = ENPCDisposition::Neutral;
    }
    if (LastAttackerRemaining > 0.f) LastAttackerRemaining -= DeltaTime;
    if (FleeRemaining > 0.f) FleeRemaining -= DeltaTime;
    if (SpellCooldown > 0.f) SpellCooldown -= DeltaTime;
    TickChainReaction(DeltaTime);
    if (Behavior.ManaPools.IsEmpty())
    {
        if (Mp < MaxMp) Mp = FMath::Min(MaxMp, Mp + Behavior.MpRegenPerSec * DeltaTime);
    }
    else
    {
        for (const FNPCManaPoolDef& P : Behavior.ManaPools)
        {
            float& Cur = ManaPoolCurrent.FindOrAdd(P.ManaKey);
            if (Cur < P.Max) Cur = FMath::Min(P.Max, Cur + P.RegenPerSec * DeltaTime);
        }
        RecomputeMpSummary();
    }

    // 生存系統（與玩家同一個 USurvivalComponent）＋需求判斷
    if (SurvivalComp) SurvivalComp->TickSurvival(DeltaTime, Disposition == ENPCDisposition::Hostile);
    NeedsTimer -= DeltaTime;
    if (NeedsTimer <= 0.f) { NeedsTimer = 0.5f; UpdateNeeds(); }

    // 對話中：玩家離開對話距離（或玩家不見了）就自動結束
    if (bTalking)
    {
        const ASkillCreatorCharacter* P = TalkPartner.Get();
        const float Dist = P ? static_cast<float>(GridPosition.EuclideanDistance(P->GetPosition())) : TNumericLimits<float>::Max();
        if (!P || Dist > WorldScale::Units(Behavior.TalkRangeUnits))
            EndTalk();
    }

    // 主動攻擊型（罪犯）：中立且玩家進入警戒範圍 → 轉敵對
    if (Behavior.bAggressive && Disposition == ENPCDisposition::Neutral && !bUnconscious && !bTalking)
    {
        for (TActorIterator<ASkillCreatorCharacter> It(GetWorld()); It; ++It)
        {
            const float StealthMult = (It->GetSpecialStatusComp() && It->GetSpecialStatusComp()->bStealthed) ? 0.25f : 1.f;   // 隱匿：偵測距離 1/4（2026-12-28）
            if (It->IsAlive() && static_cast<float>(GridPosition.EuclideanDistance(It->GetPosition())) <= WorldScale::Units(Behavior.AggroRangeUnits) * StealthMult)
            {
                Disposition = ENPCDisposition::Hostile;
                HostileCooldownRemaining = HostileCooldownDuration;
                SC_EXIT(AiExit, "ANPCCharacter::Tick", "It_IsAlive_static_cast_float_GridPosition_EuclideanDista");
                break;
            }
        }
    }
}

ENPCState ANPCCharacter::GetNPCState() const
{
    if (bUnconscious) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetNPCState", false, "bUnconscious", TEXT("")); return ENPCState::Unconscious; }
    if (bTalking) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetNPCState", false, "bTalking", TEXT("")); return ENPCState::Talking; }
    if (bInDanger) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetNPCState", false, "bInDanger", TEXT("")); return ENPCState::Avoid; }
    if (bFleeRequested || FleeRemaining > 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetNPCState", false, "bFleeRequested_FleeRemaining_0_f", TEXT("")); return ENPCState::Flee; }
    if (Disposition == ENPCDisposition::Hostile) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetNPCState", false, "Disposition_ENPCDisposition_Hostile", TEXT("")); return ENPCState::Combat; }
    if (bWantsEat) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetNPCState", false, "bWantsEat", TEXT("")); return ENPCState::Eat; }
    if (bWantsDrink) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetNPCState", false, "bWantsDrink", TEXT("")); return ENPCState::Drink; }
    if (FollowTarget) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GetNPCState", false, "FollowTarget", TEXT("")); return ENPCState::Follow; }
    return ENPCState::Wander;
}

// ── 互動／對話 ───────────────────────────────────────────────────────────────
FText ANPCCharacter::GetInteractPrompt_Implementation() const
{
    return Behavior.bInteractable && !Identity.Name.IsEmpty()
        ? FText::FromString(FString::Printf(TEXT("右鍵：與 %s 交談"), *Identity.Name))
        : FText::GetEmpty();
}

void ANPCCharacter::Interact_Implementation(ASkillCreatorCharacter* Player)
{
    if (!Player || !IsAlive() || !Behavior.bInteractable) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::Interact_Implementation", false, "Player_IsAlive_Behavior_bInteractable", TEXT("")); return; }
    if (GetNPCState() == ENPCState::Combat || GetNPCState() == ENPCState::Flee) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::Interact_Implementation", false, "GetNPCState_ENPCState_Combat_GetNPCState_ENPCState_Flee", TEXT("")); return; }
    BeginTalk(Player);
    UNPCMenuWidget::Open(Player, this);   // 2026-12-27：先開選項面板（對話、交易、探查…），「對話」才開對話框
}

// ── 社交動作（切磋、威脅、探查）──────────────────────────────────────────────
void ANPCCharacter::EnsureName()
{
    if (Identity.Name.IsEmpty())
        Identity.Name = NPCName::Compose(SubtypeId, Identity.RaceId, FCrc::StrCrc32(*Identity.NPCId.ToString()));
}

FString ANPCCharacter::GetDisplayLabel() const
{
    FString Name = Identity.Name;
    if (Name.IsEmpty()) Name = NPCName::Compose(SubtypeId, Identity.RaceId, FCrc::StrCrc32(*Identity.NPCId.ToString()));
    return NPCName::Label(NPCName::RoleTitle(SubtypeId, Identity.Role), Name);
}

int64 ANPCCharacter::GetGameClockTicks() const
{
    if (const UGameInstance* GI = GetGameInstance())
        if (const UGameClockSubsystem* Clock = GI->GetSubsystem<UGameClockSubsystem>())
            { SC_EXIT(AiExit, "ANPCCharacter::GetGameClockTicks", "const_UGameClockSubsystem_Clock_GI_GetSubsystem_UGameClo"); return Clock->TotalTicks; }
    return 0;
}

int64 ANPCCharacter::GetGameDay() const
{
    if (const UGameInstance* GI = GetGameInstance())
        if (const UGameClockSubsystem* Clock = GI->GetSubsystem<UGameClockSubsystem>())
            { SC_EXIT(AiExit, "ANPCCharacter::GetGameDay", "const_UGameClockSubsystem_Clock_GI_GetSubsystem_UGameClo"); return Clock->TotalTicks / UGameClockSubsystem::TicksPerDay; }
    return 0;
}

FString ANPCCharacter::TrySpar(ASkillCreatorCharacter* Player, bool& bOutStarted)
{
    bOutStarted = false;
    if (!Player) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TrySpar", false, "Player", TEXT("")); return FString(); }
    Spar::FContext Ctx;
    Ctx.bUnconscious = bUnconscious;
    Ctx.Affection    = GetAffection();
    Ctx.HpFraction   = MaxHp > 0.f ? Hp / MaxHp : 0.f;
    Ctx.bHungryOrThirsty = bWantsEat || bWantsDrink;
    Ctx.Willingness  = Behavior.SparWillingness;
    Ctx.Seed         = FCrc::StrCrc32(*Identity.NPCId.ToString()) + static_cast<uint32>(GetGameDay());
    const Spar::EReply R = Spar::Decide(Ctx);
    const FString Line = Spar::Line(R, Ctx.Seed);
    if (R != Spar::EReply::Accept) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::TrySpar", false, "R_Spar_EReply_Accept", TEXT("")); return Line; }

    bSparring = true;
    SparPartner = Player;
    SparDamageMult = Behavior.SparWillingness < 0.3f ? Spar::NonFighterDamageMult : 1.f;   // 不會戰鬥者徒手低傷害
    Disposition = ENPCDisposition::Hostile;
    HostileCooldownRemaining = 3600.f;   // 切磋期間不會因冷卻結束，由 EndSpar 收尾
    bOutStarted = true;
    return Line;
}

void ANPCCharacter::EndSpar(bool bNpcLost, bool bPlayerLost)
{
    if (!bSparring) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::EndSpar", false, "bSparring", TEXT("")); return; }
    bSparring = false;
    Disposition = ENPCDisposition::Neutral;
    HostileCooldownRemaining = 0.f;
    ASkillCreatorCharacter* P = SparPartner.Get();
    SparPartner.Reset();
    if (!P) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::EndSpar", false, "P", TEXT("")); return; }
    if (bNpcLost || bPlayerLost)
    {
        const int64 Day = GetGameDay();
        if (SparRewardDay != Day) { SparRewardDay = Day; SparRewardCount = 0; }
        if (SparRewardCount < Spar::AffectionRewardsPerDay)
        {
            ++SparRewardCount;
            AddAffection(bNpcLost ? Spar::WinAffection : Spar::LoseAffection);
        }
        if (bNpcLost) P->GainXp(Spar::XpPerNpcLevel * static_cast<float>(GetNpcLevel()));
    }
    BroadcastHooks::Send1(this, TEXT("spar_end"), TEXT("text"), FString(bNpcLost ? TEXT("切磋結束：我輸了，好身手！") : (bPlayerLost ? TEXT("切磋結束：承讓了。") : TEXT("切磋結束"))));   // 事件播報：附近發生的事
}

FString ANPCCharacter::DoThreaten(ASkillCreatorCharacter* Player)
{
    if (!Player) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoThreaten", false, "Player", TEXT("")); return FString(); }
    const int64 Day = GetGameDay();
    const uint32 Seed = FCrc::StrCrc32(*Identity.NPCId.ToString()) + static_cast<uint32>(Day);
    if (ThreatenedDay == Day) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoThreaten", false, "ThreatenedDay_Day", TEXT("")); return TEXT("你已經威脅過我了，別再來！"); }
    const bool bWeapon = Player->InventoryComp && FItemRegistry::Get(Player->InventoryComp->GetActiveItem().ItemId).bIsWeapon;
    const float Margin = Threaten::Margin(Player->Level, bWeapon, Player->GetStats().Temperament, GetNpcLevel());
    const Threaten::FResult R = Threaten::Evaluate(Margin, Behavior.Courage);
    ThreatenedDay = Day;
    AddAffection(static_cast<float>(R.AffectionDelta));
    FString Extra;
    switch (R.Outcome)
    {
    case Threaten::EOutcome::Yield:
    {
        const bool bMerchant = !Behavior.MerchantId.IsNone();
        if (bMerchant) { SC_EXIT(AiExit, "ANPCCharacter::DoThreaten", "bMerchant"); TradeDiscountDay = Day; Extra = TEXT("（本日商品打七折）"); break; }
        // 交出錢袋的 20%，錢袋沒錢才交一件背包物品
        UWalletComponent* PW = Player->WalletComp.Get();
        const int64 Cash = WalletComp ? WalletComp->TotalVP() : 0;
        const int64 Take = static_cast<int64>(static_cast<double>(Cash) * R.YieldCashFraction);
        if (PW && Take > 0 && WalletPay::Pay(WalletComp->Wallet, PW->Wallet, Take).bOk)
        { Extra = FString::Printf(TEXT("（交出 %s）"), *FCurrencyRegistry::Describe(Take)); break; }
        if (InventoryComp)
            for (int32 i = 0; i < InventoryComp->Slots.Num(); ++i)
                if (!InventoryComp->Slots[i].IsEmpty() && GiveGoodsTo(Player, InventoryComp->Slots[i].ItemId, 1) > 0)
                { Extra = TEXT("（交出一件物品）"); break; }
        break;
    }
    case Threaten::EOutcome::Retreat: FleeRemaining = R.FleeSeconds; EndTalk(); break;
    case Threaten::EOutcome::Enraged: Disposition = ENPCDisposition::Hostile; HostileCooldownRemaining = HostileCooldownDuration; EndTalk(); break;
    default: break;
    }
    return Threaten::Line(R.Outcome, Seed) + Extra;
}

FString ANPCCharacter::DoInspect(ASkillCreatorCharacter* Player, bool& bOutOk)
{
    bOutOk = false;
    if (!Player) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoInspect", false, "Player", TEXT("")); return FString(); }
    if (InspectCooldown > 0.f) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoInspect", false, "InspectCooldown_0_f", TEXT("")); return TEXT("（精神力還沒恢復，稍等一下）"); }
    if (Player->CurrentMp < Inspect::MpCost) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoInspect", false, "Player_CurrentMp_Inspect_MpCost", TEXT("")); return TEXT("（精神力不夠）"); }
    Player->CurrentMp -= Inspect::MpCost;
    InspectCooldown = Inspect::CooldownSec;
    bOutOk = true;

    const Inspect::FResult R = Inspect::Resolve(Player->GetStats().Insight, Behavior.Stealth);
    if (R.bNoticed) AddAffection(-5.f);
    FString Out;
    Out += FString::Printf(TEXT("【基本】%s　身份：%s　等級：%d\n態度：%s　好感：%d\n"),
        *Identity.Name, *Identity.Role, GetNpcLevel(),
        Disposition == ENPCDisposition::Hostile ? TEXT("敵對") : (GetAffection() >= 20.f ? TEXT("友善") : TEXT("中立")), FMath::RoundToInt(GetAffection()));
    if (R.bNoticed) { SC_EXIT(AiExit, "ANPCCharacter::DoInspect", "R_bNoticed"); Out += TEXT("（對方察覺了你的探查：「你在看什麼？」）\n"); return Out; }
    if (R.Layers >= 2)
    {
        const int64 Cash = WalletComp ? WalletComp->TotalVP() : 0;
        Out += FString::Printf(TEXT("【狀態】HP %d%%　MP %d%%　財富：%s\n"),
            MaxHp > 0.f ? FMath::RoundToInt(Hp / MaxHp * 100.f) : 0, MaxMp > 0.f ? FMath::RoundToInt(Mp / MaxMp * 100.f) : 0,
            Cash < 50 ? TEXT("很窮") : (Cash < 500 ? TEXT("普通") : TEXT("富裕")));
    }
    if (R.Layers >= 3)
    {
        Out += TEXT("【裝備與物品】");
        bool bAny = false;
        if (EquipmentComp) for (const TPair<FName, EItemId>& P : EquipmentComp->EquippedBySlot)
            if (P.Value != EItemId::None) { Out += FItemRegistry::Get(P.Value).DisplayName.ToString() + TEXT("、"); bAny = true; }
        if (InventoryComp) for (const FItemStack& S : InventoryComp->Slots)
            if (!S.IsEmpty()) { Out += FString::Printf(TEXT("%s×%d、"), *FItemRegistry::Get(S.ItemId).DisplayName.ToString(), S.Count); bAny = true; }
        Out += bAny ? TEXT("\n") : TEXT("（空）\n");
    }
    if (R.Layers >= 4) Out += TEXT("【技能構成】") + (Spells.IsEmpty() ? FString(TEXT("沒有技能")) : DescribeSpells()) + TEXT("\n");
    else if (R.Layers >= 2) Out += TEXT("（還看不透更深的資訊）\n");
    return Out;
}

// ── 送禮、偷竊、同行、打聽消息、死亡掉落、補貨、任務標記（2026-12-27）──────────────
FString ANPCCharacter::DoGift(ASkillCreatorCharacter* Player, bool& bOk)
{
    bOk = false;
    if (!Player || !Player->InventoryComp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoGift", false, "Player_Player_InventoryComp", TEXT("")); return FString(); }
    const int32 Idx = Player->InventoryComp->ActiveHotbarIndex;
    if (!Player->InventoryComp->Slots.IsValidIndex(Idx) || Player->InventoryComp->Slots[Idx].IsEmpty())
        { SC_EXIT(AiExit, "ANPCCharacter::DoGift", "Player_InventoryComp_Slots_IsValidIndex_Idx_Player_Inven"); return TEXT("（先把要送的東西拿在手上）"); }
    const EItemId Item = Player->InventoryComp->Slots[Idx].ItemId;
    if (FCurrencyRegistry::IsCoin(Item)) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoGift", false, "FCurrencyRegistry_IsCoin_Item", TEXT("")); return TEXT("（錢不能當禮物送）"); }
    const int64 Day = GetGameDay();
    if (GiftDay != Day) { GiftDay = Day; GiftCount = 0; }
    const Gift::FResult R = Gift::Evaluate(ItemPrice::BaseVP(Item), GiftCount, FCrc::StrCrc32(*Identity.NPCId.ToString()) + static_cast<uint32>(Day) + GiftCount);
    Player->InventoryComp->Consume(Idx, 1);
    if (!InventoryComp || InventoryComp->TryAdd(Item, 1) < 1)
        if (UDroppedItemManager* Mgr = GetWorld()->GetSubsystem<UDroppedItemManager>()) Mgr->SpawnDrop(Item, 1, GridPosition);
    ++GiftCount;
    AddAffection(static_cast<float>(R.AffectionDelta));
    if (R.AffectionDelta > 0) EmotionHooks::Send(this, TEXT("gift_received"));   // 情緒：NPC 收到喜歡的禮物
    bOk = true;
    return R.Line + (R.AffectionDelta > 0 ? FString::Printf(TEXT("（好感 +%d）"), R.AffectionDelta) : FString());
}

FString ANPCCharacter::DoSteal(ASkillCreatorCharacter* Player)
{
    if (!Player || !Player->InventoryComp || !Player->WalletComp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoSteal", false, "Player_Player_InventoryComp_Player_WalletComp", TEXT("")); return FString(); }
    const int64 Day = GetGameDay();
    if (StealDay == Day && !bUnconscious) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoSteal", false, "StealDay_Day_bUnconscious", TEXT("")); return TEXT("（對方已經有所防備，今天不能再偷了）"); }
    const bool bHasCash = WalletComp && WalletComp->TotalVP() > 0;
    bool bHasItem = false;
    if (InventoryComp) for (const FItemStack& S : InventoryComp->Slots) if (!S.IsEmpty()) { bHasItem = true; break; }
    if (!bHasCash && !bHasItem) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoSteal", false, "bHasCash_bHasItem", TEXT("")); return TEXT("（對方身上沒什麼可偷的）"); }
    StealDay = Day;
    const uint32 Seed = FCrc::StrCrc32(*Identity.NPCId.ToString()) + static_cast<uint32>(Day) * 7919u;
    const bool bOk = bUnconscious || Steal::Succeeds(Player->GetStats().Stealth, Behavior.Alertness, Seed);
    if (!bOk)
    {
        AddAffection(static_cast<float>(Steal::CaughtAffection));
        EmotionHooks::Send(this, TEXT("robbed"));   // 情緒：被抓到偷東西，NPC 又氣又不信任
        Disposition = ENPCDisposition::Hostile; HostileCooldownRemaining = HostileCooldownDuration;
        EndTalk();
        SC_EXIT(AiExit, "ANPCCharacter::DoSteal", "bOk");
        return Steal::Line(false, Seed);
    }
    FString Got;
    if (bHasCash && (!bHasItem || (Seed % 2 == 0)))
    {
        const int64 Want = FMath::Min<int64>(Steal::WalletCapVP, FMath::Max<int64>(1, static_cast<int64>(WalletComp->TotalVP() * Steal::YieldWalletFraction)));
        int64 Taken = 0;
        for (const FDenomination& D : FCurrencyRegistry::All())   // 由小到大拿，湊到不少於 Want
            while (Taken < Want && WalletComp->Wallet.CountOf(D.Item) > 0 && Player->WalletComp->Wallet.Add(D.Item, 1))
            { WalletComp->Wallet.Remove(D.Item, 1); Taken += D.VP; }
        Got = FString::Printf(TEXT("（偷到 %s）"), *FCurrencyRegistry::Describe(Taken));
    }
    else if (InventoryComp)
    {
        TArray<int32> Idxs;
        for (int32 i = 0; i < InventoryComp->Slots.Num(); ++i) if (!InventoryComp->Slots[i].IsEmpty()) Idxs.Add(i);
        const int32 I = Idxs[Seed % static_cast<uint32>(Idxs.Num())];
        const EItemId Item = InventoryComp->Slots[I].ItemId;
        if (Player->InventoryComp->TryAdd(Item, 1) > 0) { InventoryComp->Consume(I, 1); Got = FString::Printf(TEXT("（偷到 %s）"), *FItemRegistry::Get(Item).DisplayName.ToString()); }
        else Got = TEXT("（你的背包滿了）");
    }
    return Steal::Line(true, Seed) + Got;
}

void ANPCCharacter::Disband()
{
    if (!bCompanion) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::Disband", false, "bCompanion", TEXT("")); return; }
    bCompanion = false;
    if (FollowTarget == CompanionOf.Get()) FollowTarget = nullptr;
    CompanionOf.Reset();
}

FString ANPCCharacter::DoRecruit(ASkillCreatorCharacter* Player)
{
    if (!Player) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoRecruit", false, "Player", TEXT("")); return FString(); }
    if (IsCompanionOf(Player)) { SC_EXIT(AiExit, "ANPCCharacter::DoRecruit", "IsCompanionOf_Player"); Disband(); return TEXT("好，我自己走了，保重。"); }
    int32 Companions = 0;
    for (TActorIterator<ANPCCharacter> It(GetWorld()); It; ++It) if (It->IsCompanionOf(Player)) ++Companions;
    const uint32 Seed = FCrc::StrCrc32(*Identity.NPCId.ToString()) + static_cast<uint32>(GetGameDay());
    const Recruit::EReply R = Recruit::Check(GetAffection(), !Behavior.MerchantId.IsNone(), MaxHp > 0.f ? Hp / MaxHp : 0.f, Companions, bUnconscious);
    if (R != Recruit::EReply::Accept) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoRecruit", false, "R_Recruit_EReply_Accept", TEXT("")); return Recruit::Line(R, Seed); }
    const int64 Fee = Recruit::FeeVP(GetNpcLevel());
    if (!Player->WalletComp || !WalletComp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoRecruit", false, "Player_WalletComp_WalletComp", TEXT("")); return TEXT("（沒有錢袋）"); }
    const WalletPay::FResult Pay = WalletPay::Pay(Player->WalletComp->Wallet, WalletComp->Wallet, Fee);
    if (!Pay.bOk) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoRecruit", false, "Pay_bOk", TEXT("")); return FString::Printf(TEXT("邀請費要 %s，%s。"), *FCurrencyRegistry::Describe(Fee), *Pay.Reason.ToString()); }
    bCompanion = true; CompanionOf = Player; FollowTarget = Player;
    return Recruit::Line(R, Seed) + FString::Printf(TEXT("（付了邀請費 %s）"), *FCurrencyRegistry::Describe(Fee));
}

FString ANPCCharacter::DoInfo(ASkillCreatorCharacter* Player)
{
    if (!Player) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoInfo", false, "Player", TEXT("")); return FString(); }
    const int64 Day = GetGameDay();
    if (InfoDay == Day) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DoInfo", false, "InfoDay_Day", TEXT("")); return TEXT("我知道的都跟你說了，明天再來吧。"); }
    InfoDay = Day;
    const uint32 Seed = FCrc::StrCrc32(*Identity.NPCId.ToString()) + static_cast<uint32>(Day) * 31u;
    FString Out;
    if (const Info::FRumor* R = Info::Pick(GetAffection(), Seed)) Out = R->Text;
    if (GetAffection() >= Info::NearbyInfoMinAffection)
    {
        const ANPCCharacter* Best = nullptr; float BestD = TNumericLimits<float>::Max();
        for (TActorIterator<ANPCCharacter> It(GetWorld()); It; ++It)
        {
            if (*It == this || !It->IsAlive() || It->Behavior.MerchantId.IsNone()) { SC_EXIT(AiExit, "ANPCCharacter::DoInfo", "It_this_It_IsAlive_It_Behavior_MerchantId_IsNone"); continue; }
            const float D = static_cast<float>(GridPosition.EuclideanDistance(It->GridPosition));
            if (D < BestD) { BestD = D; Best = *It; }
        }
        if (Best)
        {
            const float PerUnit = WorldScale::Units(1.f);
            Out += FString::Printf(TEXT("\n對了，往%s大約 %d 格外有個商人（%s）。"),
                *Info::DirectionName(static_cast<float>(Best->GridPosition.X - GridPosition.X), static_cast<float>(Best->GridPosition.Z - GridPosition.Z)),
                FMath::RoundToInt(BestD / FMath::Max(1.f, PerUnit)), *Best->Identity.Name);
        }
        else Out += TEXT("\n附近我沒看到什麼商人。");
    }
    return Out;
}

void ANPCCharacter::DropAllLoot()
{
    if (bLootDropped) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DropAllLoot", false, "bLootDropped", TEXT("")); return; }
    bLootDropped = true;
    UDroppedItemManager* Mgr = GetWorld() ? GetWorld()->GetSubsystem<UDroppedItemManager>() : nullptr;
    if (!Mgr) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::DropAllLoot", false, "Mgr", TEXT("")); return; }
    if (InventoryComp)
        for (FItemStack& S : InventoryComp->Slots) if (!S.IsEmpty()) { Mgr->SpawnDrop(S.ItemId, S.Count, GridPosition); S = FItemStack(); }
    if (EquipmentComp)
        for (TPair<FName, EItemId>& P : EquipmentComp->EquippedBySlot) if (P.Value != EItemId::None) { Mgr->SpawnDrop(P.Value, 1, GridPosition); P.Value = EItemId::None; }
    if (WalletComp)
    {
        for (const TPair<EItemId, int32>& P : WalletComp->Wallet.Counts) Mgr->SpawnDrop(P.Key, P.Value, GridPosition);
        WalletComp->Wallet.Counts.Reset();
    }
}

void ANPCCharacter::RefreshTradeStateDay()
{
    const int64 D = GetGameDay();
    if (D == TradeStateDay) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::RefreshTradeStateDay", false, "D_TradeStateDay", TEXT("")); return; }
    const bool bFirst = TradeStateDay < 0;
    TradeStateDay = D; HaggleAttempts.Reset(); HaggleLocked.Reset(); SoldToNpc.Reset();
    if (!bFirst) RestockMerchant();   // 第一次沿用出生時的貨，之後每個新遊戲日補貨
}

void ANPCCharacter::RestockMerchant()
{
    if (Behavior.MerchantId.IsNone() || !InventoryComp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::RestockMerchant", false, "Behavior_MerchantId_IsNone_InventoryComp", TEXT("")); return; }
    const FMerchantDef* MD = FMerchantRegistry::Find(Behavior.MerchantId);
    if (!MD) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::RestockMerchant", false, "MD", TEXT("")); return; }
    FRandomStream Rng(static_cast<int32>(FCrc::StrCrc32(*Identity.NPCId.ToString()) + static_cast<uint32>(GetGameDay()) * 7919u));
    for (FItemStack& S : InventoryComp->Slots) S = FItemStack();
    for (const FNPCLoadoutPick& Pk : Behavior.ItemPicks)
    {
        TArray<FNPCItemPoolEntry> Cand = FNPCItemPoolRegistry::Get(Pk.PoolId);
        for (int32 n = 0; n < Pk.Count && Cand.Num() > 0; ++n)
        {
            const int32 I = Rng.RandRange(0, Cand.Num() - 1);
            InventoryComp->TryAdd(Cand[I].Item, Cand[I].Count);
            Cand.RemoveAt(I);
        }
    }
    if (Rng.FRand() < MD->SpecialSlotChance)   // 特殊槽：15% 有一件，賣完不補
    {
        const TArray<FNPCItemPoolEntry>& Sp = FNPCItemPoolRegistry::Get(TEXT("merchant_special"));
        if (!Sp.IsEmpty()) { const FNPCItemPoolEntry& E = Sp[Rng.RandRange(0, Sp.Num() - 1)]; InventoryComp->TryAdd(E.Item, E.Count); }
    }
    if (WalletComp)
    {
        int64 Stock = 0;
        for (const FItemStack& S : InventoryComp->Slots) if (!S.IsEmpty()) Stock += ItemPrice::BaseVP(S.ItemId) * S.Count;
        WalletComp->Wallet.Counts.Reset();
        WalletComp->Wallet.AddVP(TradePrice::InitialCash(Stock, MD->CashFactor));
    }
}

void ANPCCharacter::UpdateQuestMarker()
{
    if (!MarkerComp) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::UpdateQuestMarker", false, "MarkerComp", TEXT("")); return; }
    static TObjectPtr<UTexture2D> TexAvail, TexProg, TexReady;
    static bool bLoaded = false;
    if (!bLoaded)
    {
        bLoaded = true;
        // 圖示：asset/icons/ICO_UI_Quest*.png（generate_ui_icons.py 產生，import_icons.py 匯入到 /Game/Icons/）；
        // 素材登記表目前沒有 UI 圖示類，先走與物品圖示相同的慣例路徑（待併入 docs/plan-asset-registry.md 的登記表）
        TexAvail = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Icons/ICO_UI_QuestAvailable.ICO_UI_QuestAvailable"));
        TexProg  = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Icons/ICO_UI_QuestProgress.ICO_UI_QuestProgress"));
        TexReady = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Icons/ICO_UI_QuestReady.ICO_UI_QuestReady"));
    }
    UTexture2D* Tex = nullptr;
    if (Behavior.bGivesQuests && IsAlive() && !bUnconscious)
    {
        UQuestSubsystem* QS = UQuestSubsystem::Get(this);
        APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
        const ASkillCreatorCharacter* P = PC ? Cast<ASkillCreatorCharacter>(PC->GetPawn()) : nullptr;
        if (QS && P && static_cast<float>(GridPosition.EuclideanDistance(P->GetPosition())) <= WorldScale::Units(10.f))   // 10 格內才顯示
        {
            if (const FQuestInstance* Active = QS->FindActiveFrom(Identity.NPCId))
                Tex = QS->CanComplete(Active->Id, P) ? TexReady.Get() : TexProg.Get();
            else
            {
                const FName TodayId(*FString::Printf(TEXT("q_%s_%lld"), *Identity.NPCId.ToString(), GetGameDay()));
                const FQuestInstance* Old = QS->Find(TodayId);
                if (!Old || Old->State == EQuestState::Abandoned) Tex = TexAvail.Get();
            }
        }
    }
    if (Tex)
    {
        MarkerComp->SetSprite(Tex);
        const float Px = FMath::Max(1, Tex->GetSizeX());
        MarkerComp->SetRelativeScale3D(FVector(WorldScale::GeCm(0.8f) / Px));
        MarkerComp->SetRelativeLocation(FVector(0.f, 0.f, WorldScale::GeCm(2.8f)));
        MarkerComp->SetHiddenInGame(false);
    }
    else MarkerComp->SetHiddenInGame(true);
}

void ANPCCharacter::BeginTalk(ASkillCreatorCharacter* Player)
{
    StutterNote::Event(TEXT("開始對話"));
    bTalking    = true;
    TalkPartner = Player;
    if (MemoryComp) MemoryComp->AddMemoryEvent(ENPCMemoryCategory::Observe, TEXT("玩家走過來交談"), /*bPermanent=*/false);
}

void ANPCCharacter::EndTalk()
{
    if (!bTalking) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::EndTalk", false, "bTalking", TEXT("")); return; }
    SC_DIAG(NPCUiDiag, Warn, TEXT("結束對話：NPC=%s 玩家距離=%.1f 格 對話距離上限=%.1f 格 傷害後=%d"),
        *GetName(), TalkPartner.IsValid() ? static_cast<float>(GridPosition.EuclideanDistance(TalkPartner->GetPosition())) / WorldScale::GrainCurrent : -1.f,
        Behavior.TalkRangeUnits, 0);
    FDebug::DumpStackTraceToLog(TEXT("[NPCUiDiag] EndTalk 呼叫堆疊"), ELogVerbosity::Warning);
    bTalking = false;
    TalkPartner.Reset();
    OnTalkEnded.Broadcast();
}

int32 ANPCCharacter::GiveGoodsTo(ASkillCreatorCharacter* Player, EItemId Item, int32 Count)
{
    if (!Player || !Player->InventoryComp || !InventoryComp || Item == EItemId::None || Count <= 0) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::GiveGoodsTo", false, "Player_Player_InventoryComp_InventoryComp_Item_EItemId_N", TEXT("")); return 0; }
    int32 Given = 0;
    for (int32 i = 0; i < InventoryComp->Slots.Num() && Given < Count; ++i)
    {
        const FItemStack& S = InventoryComp->Slots[i];
        if (S.ItemId != Item || S.Count <= 0) { SC_EXIT(AiExit, "ANPCCharacter::GiveGoodsTo", "S_ItemId_Item_S_Count_0"); continue; }
        const int32 Want = FMath::Min(S.Count, Count - Given);
        const int32 Placed = Player->InventoryComp->TryAdd(Item, Want);   // 回傳實際放進去的數量
        if (Placed > 0) InventoryComp->Consume(i, Placed);
        Given += Placed;
        if (Placed < Want) { SC_EXIT(AiExit, "ANPCCharacter::GiveGoodsTo", "Placed_Want"); break; }
    }
    return Given;
}

FEntitySnapshot ANPCCharacter::TakeSnapshot() const
{
    FEntitySnapshot Snap;
    Snap.EntityId       = UniqueId;
    Snap.Position       = GridPosition;
    Snap.Hp             = Hp;
    Snap.Mp             = 0.f;
    Snap.bWasAlive      = IsAlive();
    Snap.bHasDisposition = true;
    Snap.DispositionByte = static_cast<uint8>(Disposition);
    return Snap;
}

bool ANPCCharacter::TriggerDialogue(const FString& PlayerInput)
{
    UNPCBrainSubsystem* Brain = UNPCBrainSubsystem::Get(this);
    if (!Brain || !Brain->IsReady())
    {
        SC_DIAG(NPCCharacter, Warn, TEXT("ANPCCharacter '%s': TriggerDialogue — Brain not ready"), *Identity.Name);
        return false;
    }

    FNPCWorldSnapshot Snapshot;
    if (PerceptionComp)
        Snapshot = PerceptionComp->GetLastSnapshot();

    const TArray<FNPCMessage> Messages = FPromptBuilder::Build(Identity, MemoryComp, Snapshot, PlayerInput);

    TWeakObjectPtr<ANPCCharacter> WeakSelf(this);

    FOnInferenceComplete OnDone;
    OnDone.BindLambda([WeakSelf](const FString& Raw)
    {
        if (ANPCCharacter* Self = WeakSelf.Get())
            Self->HandleBrainResponse(FNPCResponseParser::Parse(Raw));
    });

    FOnInferenceError OnErr;
    OnErr.BindLambda([WeakSelf](int32 Code, const FString& Msg)
    {
        if (const ANPCCharacter* Self = WeakSelf.Get())
            SC_DIAG(NPCCharacter, Warn, TEXT("ANPCCharacter '%s': inference error %d: %s"), *Self->Identity.Name, Code, *Msg);
    });

    Brain->SendMessages(Messages, OnDone, OnErr);
    return true;
}

void ANPCCharacter::HandleBrainResponse(const FNPCBrainResponse& Response)
{
    if (!Response.bValid) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::HandleBrainResponse", false, "Response_bValid", TEXT("")); return; }

    LastDialogue = Response.Dialogue;
    LastEmotion  = Response.Emotion;
    ActivityHooks::Emit(this, TEXT("speak"));   // 實體行為事件：說話（NPC 回應到達、開口的那一刻）

    if (!Response.MemoryNote.IsEmpty() && MemoryComp)
        MemoryComp->AddMemoryEvent(ENPCMemoryCategory::Observe, Response.MemoryNote);

    OnReply.Broadcast(LastDialogue, LastEmotion);
    DispatchBrainAction(Response.Action);
}

void ANPCCharacter::DispatchBrainAction(ENPCAction Action)
{
    switch (Action)
    {
    case ENPCAction::Idle:
        break;

    case ENPCAction::Attack:
        Disposition              = ENPCDisposition::Hostile;
        HostileCooldownRemaining = HostileCooldownDuration;
        break;

    case ENPCAction::Flee:
        bFleeRequested = true;
        FollowTarget   = nullptr;
        break;

    case ENPCAction::Follow:
        bFleeRequested = false;
        FollowTarget   = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
        break;

    case ENPCAction::Trade:
        SC_DIAG(NPCCharacter, Info, TEXT("ANPCCharacter '%s': Trade — stub (no trade system yet)"), *Identity.Name);
        break;

    case ENPCAction::CastSpell:
        SC_DIAG(NPCCharacter, Info, TEXT("ANPCCharacter '%s': CastSpell — stub (no NPC spell slots yet)"), *Identity.Name);
        break;

    case ENPCAction::PlaceTile:
        SC_DIAG(NPCCharacter, Info, TEXT("ANPCCharacter '%s': PlaceTile — stub (needs target tile)"), *Identity.Name);
        break;

    case ENPCAction::BreakTile:
        SC_DIAG(NPCCharacter, Info, TEXT("ANPCCharacter '%s': BreakTile — stub (needs target tile)"), *Identity.Name);
        break;

    case ENPCAction::GiveItem:
    {
        // 把持有物品的第一格交給對話中（或最近）的玩家；ENPCAction 目前不帶「哪個物品」，之後 Parser 要加欄位
        ASkillCreatorCharacter* P = TalkPartner.Get();
        if (!P) P = Cast<ASkillCreatorCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
        if (InventoryComp)
            for (const FItemStack& S : InventoryComp->Slots)
                if (!S.IsEmpty()) { SC_EXIT(AiExit, "ANPCCharacter::DispatchBrainAction", "S_IsEmpty"); GiveGoodsTo(P, S.ItemId, 1); break; }
        break;
    }
    }
}

void ANPCCharacter::RestoreFromSnapshot(const FEntitySnapshot& Snap)
{
    GridPosition = Snap.Position;
    Hp           = Snap.Hp;
    if (Snap.bHasDisposition)
        Disposition = static_cast<ENPCDisposition>(Snap.DispositionByte);
    SetActorLocation(WorldScale::TileToWorld(GridPosition,
        CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld()->Height : WorldScale::DefaultWorldHeight));
}

bool ANPCCharacter::IsMovementBlocked() const
{
    if (IsCaptureBound()) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::IsMovementBlocked", false, "IsCaptureBound", TEXT("")); return true; }
    return SpecialStatusComp && SpecialStatusComp->bIsImmobilized;
}

bool ANPCCharacter::IsNearDeathProtectionDisabled() const { return SpecialStatusComp && SpecialStatusComp->bNoNearDeathProtection; }
float ANPCCharacter::GetStatusHitRatePenalty() const { return SpecialStatusComp ? SpecialStatusComp->TotalHitRatePenalty : 0.f; }

FBodyBoxTile ANPCCharacter::GetBodyBoxTile() const
{
    FBodyBoxTile B;
    B.bValid = true;
    const FGridPos P = GetPosition();
    const FBodyPartTable& Tab = GetBodyPartTable();
    B.FeetTile    = FVector(static_cast<float>(P.X), static_cast<float>(P.Y) + WorldScale::PlayerH * 0.5f, static_cast<float>(P.Z));
    B.WidthTiles  = Tab.WidthUnits  * static_cast<float>(WorldScale::GrainCurrent);
    B.HeightTiles = Tab.HeightUnits * static_cast<float>(WorldScale::GrainCurrent);
    const FVector F = GetActorForwardVector();
    B.FacingXZ = FVector2D(F.X, F.Y);
    return B;
}

bool ANPCCharacter::OccupiesTile(FGridPos Pos) const
{
    return InBodyBox(GetPosition(), Pos, WorldScale::PlayerW / 2, WorldScale::PlayerH / 2, WorldScale::PlayerH / 2);
}

void ANPCCharacter::NoteAttacker(AActor* Attacker)
{
    if (!Attacker || Attacker == this) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::NoteAttacker", false, "Attacker_Attacker_this", TEXT("")); return; }
    LastAttacker = Attacker;
    LastAttackerRemaining = HostileCooldownDuration;
}

bool ANPCCharacter::IsHostileTo(const ICombatant& Other) const
{
    // 個體暫時敵對：最近攻擊過我的實體，在 HostileCooldownDuration 內視為敵對（現有 Disposition 的延伸）
    if (LastAttackerRemaining > 0.f && LastAttacker.IsValid())
        if (const_cast<ICombatant&>(Other).AsActor() == LastAttacker.Get()) { SC_DECISION_CHANGE(AiExit, "ANPCCharacter::IsHostileTo", false, "const_cast_ICombatant_Other_AsActor_LastAttacker_Get", TEXT("")); return true; }
    return ICombatant::IsHostileTo(Other);
}

void ANPCCharacter::ForceMoveToTile(FGridPos NewPos)
{
    GridPosition = NewPos;
    SetActorLocation(WorldScale::TileToWorld(GridPosition,
        CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld()->Height : WorldScale::DefaultWorldHeight));
}
