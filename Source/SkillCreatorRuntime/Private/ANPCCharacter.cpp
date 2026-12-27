#include "ANPCCharacter.h"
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
#include "UGameClockSubsystem.h"
#include "Currency.h"
#include "SpellDescriptionGenerator.h"
#include "AbilityPointCalculator.h"
#include "ASpellProjectile.h"
#include "USpellCaster.h"
#include "FCombatResolver.h"
#include "AttackerInfo.h"
#include "ElementType.h"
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
    SurvivalComp      = CreateDefaultSubobject<USurvivalComponent>(TEXT("SurvivalComp"));
    InventoryComp     = CreateDefaultSubobject<UInventoryComponent>(TEXT("InventoryComp"));
    WalletComp        = CreateDefaultSubobject<UWalletComponent>(TEXT("WalletComp"));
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
    if (!Gen) { ApplyLoadout(InNPCId); return; }

    FOnIdentityReady OnReady;
    OnReady.BindLambda([this](const FNPCIdentity& Loaded)
    {
        Identity = Loaded;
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
    if (!Resolved.IsValid() || !MeshComp) return;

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
    if (!IsAlive()) return;
    Amount = ActionBus.DispatchPlayerDamage(Amount);  // 傷害護盾/DeathGuard 攔截
    {
        // 切磋中不會死：HP 最低停在 20%（2026-12-27）
        const float SparFloor = bSparring ? MaxHp * Spar::EndHpFraction : 0.f;
        Hp = Hp > SparFloor ? FMath::Max(SparFloor, Hp - Amount) : Hp;
    }
    if (Amount <= 0.f) return;

    AFloatingDamageActor::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 50.f), Amount);

    if (!bReact) return;   // 環境、狀態持續傷害：只扣血，不觸發被攻擊反應

    // 被攻擊 → 依行為資料反應（Fight：轉敵對反擊；Flee：逃跑一段時間；None：不反應）。
    // docs/plan-base-npc-system.md §五「反擊後的恢復」
    EndTalk();   // 受傷即結束對話
    if (SurvivalComp && SurvivalComp->bEating) SurvivalComp->CancelEat(nullptr);   // 吃到一半被打斷
    if (bSparring) return;   // 切磋中被打不算「被攻擊」，不轉敵對也不逃跑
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
        if (Total <= 0.f) return INDEX_NONE;
        float R = Rng.FRand() * Total;
        for (int32 i = 0; i < Weights.Num(); ++i)
        {
            R -= FMath::Max(0.f, Weights[i]);
            if (R <= 0.f) return i;
        }
        return Weights.Num() - 1;
    };

    if (InventoryComp)
    {
        for (const TPair<EItemId, int32>& It : Behavior.StartItems) InventoryComp->TryAdd(It.Key, It.Value);
        for (const FNPCLoadoutPick& Pk : Behavior.ItemPicks)
        {
            if (Rng.FRand() > Pk.Chance) continue;
            TArray<FNPCItemPoolEntry> Cand = FNPCItemPoolRegistry::Get(Pk.PoolId);
            for (int32 n = 0; n < Pk.Count && Cand.Num() > 0; ++n)
            {
                TArray<float> W; for (const FNPCItemPoolEntry& E : Cand) W.Add(E.Weight);
                const int32 Idx = PickWeighted(W);
                if (Idx == INDEX_NONE) break;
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
        if (Rng.FRand() > Pk.Chance) continue;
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
    if (!InventoryComp) return 1.f;
    const FItemStack Held = InventoryComp->GetActiveItem();
    if (Held.IsEmpty()) return 1.f;
    const FItemData& D = FItemRegistry::Get(Held.ItemId);
    return D.bIsWeapon ? D.AtkMult : 1.f;
}

ESkillElementType ANPCCharacter::GetWeaponElement() const
{
    if (!InventoryComp) return ESkillElementType::None;
    const FItemStack Held = InventoryComp->GetActiveItem();
    if (Held.IsEmpty()) return ESkillElementType::None;
    const FItemData& D = FItemRegistry::Get(Held.ItemId);
    return D.bIsWeapon ? D.Element : ESkillElementType::None;
}

// 施放技能（2026-12-27 施法器解耦 步驟 4 起改走 USpellCaster）：容器與積木與玩家完全相同（投射物、接觸、區域、召喚、含積木的直接施放…）。
// 這裡只保留 NPC 自己的 AI 條件：法力、冷卻、距離、狀態；扣法力與實際施放都在 USpellCaster::TryCast（透過 ISpellCasterHost 介面）。
bool ANPCCharacter::TryCastSpell(int32 Index, ASkillCreatorCharacter* Target)
{
    if (!Spells.IsValidIndex(Index) || !Target || !Target->IsAlive() || !IsAlive() || SpellCooldown > 0.f || !CachedVoxelWorld || !SpellCasterComp) return false;
    if (SpecialStatusComp && (SpecialStatusComp->bCannotUseMP || SpecialStatusComp->bIsImmobilized)) return false;
    const FSpellArray& S = Spells[Index];
    if (!FNPCSpellTemplates::IsExecutableByNPC(S)) return false;
    if (!HasMana(FAbilityPointCalculator::CalculateSlotCostByType(S), FAbilityPointCalculator::CalculateMpCost(S))) return false;

    const FGridPos Tp = Target->GetPosition();
    const float Dist = static_cast<float>(GridPosition.EuclideanDistance(Tp));
    // 接觸＝近戰範圍 3 格（同玩家 USpellCaster::MeleeRange）；其餘容器用行為資料的施法距離
    const float MaxDist = (S.Container == EContainerType::Contact) ? static_cast<float>(WorldScale::UnitsI(3.f)) : WorldScale::Units(Behavior.SpellRangeUnits);
    if (Dist > MaxDist) return false;

    SpellAimTile = Tp; bHasSpellAim = true;
    if (!SpellCasterComp->TryCast(S, USpellCaster::CompileSpell(S))) return false;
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
        if (!Dir.IsNearlyZero()) return Dir.GetSafeNormal();
    }
    return GetActorForwardVector();
}

void ANPCCharacter::RecomputeMpSummary()
{
    if (Behavior.ManaPools.IsEmpty()) return;   // 單池：Mp／MaxMp 就是本體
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
        return Mp >= Total;
    }
    if (CostByType.IsEmpty())
        return ManaPoolCurrent.FindRef(Behavior.ManaPools[0].ManaKey) >= TotalIfUnbound;
    for (const auto& Pair : CostByType)
    {
        const float* Cur = ManaPoolCurrent.Find(Pair.Key);
        if (!Cur || *Cur < Pair.Value) return false;
    }
    return true;
}

bool ANPCCharacter::HostTryConsumeMana(const TMap<FName, float>& CostByType, float TotalIfUnbound)
{
    if (!HasMana(CostByType, TotalIfUnbound)) return false;   // 先全部驗證，失敗完全不扣（原子）
    LastManaPaid.Reset();
    if (Behavior.ManaPools.IsEmpty())
    {
        float Total = 0.f;
        for (const auto& Pair : CostByType) Total += Pair.Value;
        if (CostByType.IsEmpty()) Total = TotalIfUnbound;
        Mp -= Total;
        LastManaPaid.Add(NAME_None, Total);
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
    if (Behavior.ManaPools.IsEmpty()) { Mp = FMath::Min(MaxMp, Mp + Amount); return; }
    // 分池：按最近一次各池實際扣的比例退回，每池不超過自己的上限
    float PaidTotal = 0.f;
    for (const auto& Pair : LastManaPaid) PaidTotal += Pair.Value;
    if (PaidTotal <= 0.f) return;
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
    if (Spells.IsEmpty() || SpellCooldown > 0.f) return false;
    // 從隨機起點輪流試，第一個條件都符合的就放
    const int32 Start = FMath::RandRange(0, Spells.Num() - 1);
    for (int32 i = 0; i < Spells.Num(); ++i)
        if (TryCastSpell((Start + i) % Spells.Num(), Target)) return true;
    return false;
}

void ANPCCharacter::ApplySurvivalDamage(float Amount)
{
    if (!IsAlive() || Amount <= 0.f) return;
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
    if (!IsAlive() || !SurvivalComp || !StateComp) return;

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
                if (M == EMaterialType::Fire || M == EMaterialType::Lava) return true;
                return FMaterialRegistry::Get(TW->GetTile(X, Y + 1, Z)).DangerFlags != 0;
            };
            const int32 R = FMath::Max(2, WorldScale::UnitsI(0.25f));   // 0.25 格（只防「快踩到了」，不是遠距雷達）
            FIntPoint Away(0, 0);
            const FGridPos P = GridPosition;
            if (Bad(P.X, P.Y, P.Z)) bInDanger = true;
            for (int32 dx = -1; dx <= 1; ++dx)
                for (int32 dz = -1; dz <= 1; ++dz)
                {
                    if (dx == 0 && dz == 0) continue;
                    if (Bad(P.X + dx * R, P.Y, P.Z + dz * R)) { bInDanger = true; Away.X -= dx; Away.Y -= dz; }
                }
            AvoidDir = FIntPoint(FMath::Sign(Away.X), FMath::Sign(Away.Y));
        }
}

// ── 擊退（2026-12-24；docs/設定-擊退.md）──────────────────────────────────
bool ANPCCharacter::IsSuperArmored() const { return SpecialStatusComp && SpecialStatusComp->bHasSuperArmor; }

void ANPCCharacter::ApplyKnockbackMotion(FVector2D Dir, float DistanceTiles, float DurationSec, float UpTiles)
{
    if (!IsAlive() || !CachedVoxelWorld) return;
    FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld();
    if (!TW) return;
    if (KnockbackMover.bActive && KnockbackMover.RemainingDistance() >= DistanceTiles) return;
    KnockbackMover.Start(Dir, DistanceTiles, DurationSec);
    if (SpecialStatusComp)
        SpecialStatusComp->ApplyStatus(MakeUnique<FStaggerStatus>(DurationSec + 0.15f), this);
    for (int32 i = 0; i < FMath::RoundToInt(UpTiles); ++i)
    {
        const FGridPos Up(GridPosition.X, GridPosition.Y - 1, GridPosition.Z);
        if (!KnockbackTilePassable(*TW, Up)) break;
        GridPosition = Up;
    }
    SetActorLocation(WorldScale::TileToWorld(GridPosition, TW->Height));
}

void ANPCCharacter::TickKnockback(float DeltaTime)
{
    if (!KnockbackMover.bActive || !IsAlive()) return;
    FTileWorld3D* TW = CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld() : nullptr;
    if (!TW) { KnockbackMover.bActive = false; return; }
    UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    ICombatant* HitOther = nullptr;
    const FGridKnockbackMover::FStepResult R = KnockbackMover.Step(DeltaTime, GridPosition,
        [&](const FGridPos& P)
        {
            if (!KnockbackTilePassable(*TW, P)) return false;
            if (Reg)
                if (ICombatant* O = Reg->FindAnyAt(P, this)) { HitOther = O; return false; }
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

    // 材質接觸效果（2026-12-25：NPC 也吃；含臨時覆蓋）
    if (CachedVoxelWorld)
        if (FTileWorld3D* TWc = CachedVoxelWorld->GetTileWorld())
            ContactEffects::Apply(*this, TWc->GetEffectiveMaterialData(GridPosition.X, GridPosition.Y, GridPosition.Z),
                                  TWc->GetTile(GridPosition.X, GridPosition.Y, GridPosition.Z), DeltaTime);

    if (PerceptionComp) PerceptionComp->TickPerception(DeltaTime, GridPosition);

    if (InspectCooldown > 0.f) InspectCooldown -= DeltaTime;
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
            if (It->IsAlive() && static_cast<float>(GridPosition.EuclideanDistance(It->GetPosition())) <= WorldScale::Units(Behavior.AggroRangeUnits))
            {
                Disposition = ENPCDisposition::Hostile;
                HostileCooldownRemaining = HostileCooldownDuration;
                break;
            }
        }
    }
}

ENPCState ANPCCharacter::GetNPCState() const
{
    if (bUnconscious)                         return ENPCState::Unconscious;
    if (bTalking)                             return ENPCState::Talking;
    if (bInDanger)                            return ENPCState::Avoid;
    if (bFleeRequested || FleeRemaining > 0.f) return ENPCState::Flee;
    if (Disposition == ENPCDisposition::Hostile) return ENPCState::Combat;
    if (bWantsEat)                            return ENPCState::Eat;
    if (bWantsDrink)                          return ENPCState::Drink;
    if (FollowTarget)                         return ENPCState::Follow;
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
    if (!Player || !IsAlive() || !Behavior.bInteractable) return;
    if (GetNPCState() == ENPCState::Combat || GetNPCState() == ENPCState::Flee) return;   // 敵對或逃跑中不接受對話
    BeginTalk(Player);
    UNPCMenuWidget::Open(Player, this);   // 2026-12-27：先開選項面板（對話、交易、探查…），「對話」才開對話框
}

// ── 社交動作（切磋、威脅、探查）──────────────────────────────────────────────
int64 ANPCCharacter::GetGameDay() const
{
    if (const UGameInstance* GI = GetGameInstance())
        if (const UGameClockSubsystem* Clock = GI->GetSubsystem<UGameClockSubsystem>())
            return Clock->TotalTicks / UGameClockSubsystem::TicksPerDay;
    return 0;
}

FString ANPCCharacter::TrySpar(ASkillCreatorCharacter* Player, bool& bOutStarted)
{
    bOutStarted = false;
    if (!Player) return FString();
    Spar::FContext Ctx;
    Ctx.bUnconscious = bUnconscious;
    Ctx.Affection    = GetAffection();
    Ctx.HpFraction   = MaxHp > 0.f ? Hp / MaxHp : 0.f;
    Ctx.bHungryOrThirsty = bWantsEat || bWantsDrink;
    Ctx.Willingness  = Behavior.SparWillingness;
    Ctx.Seed         = FCrc::StrCrc32(*Identity.NPCId.ToString()) + static_cast<uint32>(GetGameDay());
    const Spar::EReply R = Spar::Decide(Ctx);
    const FString Line = Spar::Line(R, Ctx.Seed);
    if (R != Spar::EReply::Accept) return Line;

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
    if (!bSparring) return;
    bSparring = false;
    Disposition = ENPCDisposition::Neutral;
    HostileCooldownRemaining = 0.f;
    ASkillCreatorCharacter* P = SparPartner.Get();
    SparPartner.Reset();
    if (!P) return;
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
    if (GEngine)
        GEngine->AddOnScreenDebugMessage(9910, 3.f, FColor::Cyan,
            bNpcLost ? TEXT("切磋結束：我輸了，好身手！") : (bPlayerLost ? TEXT("切磋結束：承讓了。") : TEXT("切磋結束")));
}

FString ANPCCharacter::DoThreaten(ASkillCreatorCharacter* Player)
{
    if (!Player) return FString();
    const int64 Day = GetGameDay();
    const uint32 Seed = FCrc::StrCrc32(*Identity.NPCId.ToString()) + static_cast<uint32>(Day);
    if (ThreatenedDay == Day) return TEXT("你已經威脅過我了，別再來！");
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
        if (bMerchant) { TradeDiscountDay = Day; Extra = TEXT("（本日商品打七折）"); break; }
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
    if (!Player) return FString();
    if (InspectCooldown > 0.f) return TEXT("（精神力還沒恢復，稍等一下）");
    if (Player->CurrentMp < Inspect::MpCost) return TEXT("（精神力不夠）");
    Player->CurrentMp -= Inspect::MpCost;
    InspectCooldown = Inspect::CooldownSec;
    bOutOk = true;

    const Inspect::FResult R = Inspect::Resolve(Player->GetStats().Insight, Behavior.Stealth);
    if (R.bNoticed) AddAffection(-5.f);
    FString Out;
    Out += FString::Printf(TEXT("【基本】%s　身份：%s　等級：%d\n態度：%s　好感：%d\n"),
        *Identity.Name, *Identity.Role, GetNpcLevel(),
        Disposition == ENPCDisposition::Hostile ? TEXT("敵對") : (GetAffection() >= 20.f ? TEXT("友善") : TEXT("中立")), FMath::RoundToInt(GetAffection()));
    if (R.bNoticed) { Out += TEXT("（對方察覺了你的探查：「你在看什麼？」）\n"); return Out; }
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

void ANPCCharacter::BeginTalk(ASkillCreatorCharacter* Player)
{
    bTalking    = true;
    TalkPartner = Player;
    if (MemoryComp) MemoryComp->AddMemoryEvent(ENPCMemoryCategory::Observe, TEXT("玩家走過來交談"), /*bPermanent=*/false);
}

void ANPCCharacter::EndTalk()
{
    if (!bTalking) return;
    bTalking = false;
    TalkPartner.Reset();
    OnTalkEnded.Broadcast();
}

int32 ANPCCharacter::GiveGoodsTo(ASkillCreatorCharacter* Player, EItemId Item, int32 Count)
{
    if (!Player || !Player->InventoryComp || !InventoryComp || Item == EItemId::None || Count <= 0) return 0;
    int32 Given = 0;
    for (int32 i = 0; i < InventoryComp->Slots.Num() && Given < Count; ++i)
    {
        const FItemStack& S = InventoryComp->Slots[i];
        if (S.ItemId != Item || S.Count <= 0) continue;
        const int32 Want = FMath::Min(S.Count, Count - Given);
        const int32 Placed = Player->InventoryComp->TryAdd(Item, Want);   // 回傳實際放進去的數量
        if (Placed > 0) InventoryComp->Consume(i, Placed);
        Given += Placed;
        if (Placed < Want) break;   // 玩家背包滿了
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
        UE_LOG(LogTemp, Warning, TEXT("ANPCCharacter '%s': TriggerDialogue — Brain not ready"), *Identity.Name);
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
            UE_LOG(LogTemp, Warning,
                TEXT("ANPCCharacter '%s': inference error %d: %s"), *Self->Identity.Name, Code, *Msg);
    });

    Brain->SendMessages(Messages, OnDone, OnErr);
    return true;
}

void ANPCCharacter::HandleBrainResponse(const FNPCBrainResponse& Response)
{
    if (!Response.bValid) return;

    LastDialogue = Response.Dialogue;
    LastEmotion  = Response.Emotion;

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
        UE_LOG(LogTemp, Log,
            TEXT("ANPCCharacter '%s': Trade — stub (no trade system yet)"), *Identity.Name);
        break;

    case ENPCAction::CastSpell:
        UE_LOG(LogTemp, Log,
            TEXT("ANPCCharacter '%s': CastSpell — stub (no NPC spell slots yet)"), *Identity.Name);
        break;

    case ENPCAction::PlaceTile:
        UE_LOG(LogTemp, Log,
            TEXT("ANPCCharacter '%s': PlaceTile — stub (needs target tile)"), *Identity.Name);
        break;

    case ENPCAction::BreakTile:
        UE_LOG(LogTemp, Log,
            TEXT("ANPCCharacter '%s': BreakTile — stub (needs target tile)"), *Identity.Name);
        break;

    case ENPCAction::GiveItem:
    {
        // 把持有物品的第一格交給對話中（或最近）的玩家；ENPCAction 目前不帶「哪個物品」，之後 Parser 要加欄位
        ASkillCreatorCharacter* P = TalkPartner.Get();
        if (!P) P = Cast<ASkillCreatorCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
        if (InventoryComp)
            for (const FItemStack& S : InventoryComp->Slots)
                if (!S.IsEmpty()) { GiveGoodsTo(P, S.ItemId, 1); break; }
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
    if (!Attacker || Attacker == this) return;
    LastAttacker = Attacker;
    LastAttackerRemaining = HostileCooldownDuration;
}

bool ANPCCharacter::IsHostileTo(const ICombatant& Other) const
{
    // 個體暫時敵對：最近攻擊過我的實體，在 HostileCooldownDuration 內視為敵對（現有 Disposition 的延伸）
    if (LastAttackerRemaining > 0.f && LastAttacker.IsValid())
        if (const_cast<ICombatant&>(Other).AsActor() == LastAttacker.Get()) return true;
    return ICombatant::IsHostileTo(Other);
}

void ANPCCharacter::ForceMoveToTile(FGridPos NewPos)
{
    GridPosition = NewPos;
    SetActorLocation(WorldScale::TileToWorld(GridPosition,
        CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld()->Height : WorldScale::DefaultWorldHeight));
}
