#include "USpellCaster.h"
#include "SpellActionRoute.h"
#include "StutterNote.h"
#include "TerrainFracture.h"
#include "FCombatResolver.h"
#include "UCombatantRegistrySubsystem.h"
#include "UChainSubsystem.h"
#include "UZoneSubsystem.h"
#include "BuffFactory.h"
#include "ZoneRules.h"
#include "ManaPriority.h"
#include "UPhenomenonSubsystem.h"
#include "Knockback.h"
#include "ICombatant.h"
#include "ASkillCreatorCharacter.h"
#include "AbilitySystemComponent.h"
#include "UGasEffectRegistry.h"
#include "AEnemy.h"
#include "UCombatantRegistrySubsystem.h"
#include "UEquipmentComponent.h"
#include "UInventoryComponent.h"
#include "ItemRegistry.h"
#include "ItemData.h"
#include "AEnemyManager.h"
#include "ASpellProjectile.h"
#include "ProjectileSplit.h"
#include "ProjectilePatterns.h"
#include "CombatForms.h"
#include "PathStroke.h"
#include "GripData.h"
#include "UPathDrawWidget.h"
#include "UEmotionComponent.h"
#include "EmotionHooks.h"
#include "ActivityHooks.h"
#include "AVoxelWorldActor.h"
#include "UCombatStateSubsystem.h"
#include "UWeatherSubsystem.h"
#include "UElementalAuraComponent.h"
#include "USpecialStatusComponent.h"
#include "AbnormalStatusEffects.h"
#include "ANPCCharacter.h"
#include "ExecutionContext.h"
#include "MaterialType.h"
#include "WorldScale.h"
#include "UEffectPlayer.h"
#include "EffectIds.h"
#include "EngineUtils.h"
#include "AbilityPointCalculator.h"
#include "TotemLibrary.h"
#include "SpellCompiler.h"
#include "ExecutionLoop.h"
#include "SpellSaveSystem.h"
#include "UChantInputWidget.h"
#include "USpeechSubsystem.h"
#include "NodeContent.h"
#include "ContentSaveData.h"
#include "SafetyGuard.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

// 轉接層（技能核心 ↔ 本遊戲世界）已拆到 Private/SpellHost/，見 docs/spell-host-interface.md
#include "SpellHost/SpellHost.h"
#include "CelestialFx.h"
#include "DiagLog.h"
using SpellHost::GridToVec;
using SpellHost::VecToGrid;

USpellCaster::USpellCaster()
{
    PrimaryComponentTick.bCanEverTick = true;
}

void USpellCaster::BeginPlay()
{
    Super::BeginPlay();

    for (TActorIterator<AEnemyManager> It(GetWorld()); It; ++It) { CachedEnemyMgr = *It; break; }
    CachedVoxelWorld = AVoxelWorldActor::FindInWorld(GetWorld());

    // ── SpellRunner 回報回調（設定一次，所有施放共用）────────────────
    Runner.OnEntityDamage = [this](int32 EntityId, float Damage)
    {
        // 2026-12-24：VM 的實體傷害也走傷害管線；元素與 MP 類型取自目前這次施放的技能
        SpellHost::DamageEntity(MakeHostEnv(), EntityId, Damage, CurrentCastElement, CurrentCastMana);
    };

    Runner.OnEntityMove = [this](int32 EntityId, FVector NewPosVec)
    {
        SpellHost::MoveEntity(MakeHostEnv(), EntityId, NewPosVec);
    };

    // C-5 修正：PruneAfter 清除時退還已扣除 MP（實作在 SpellHostStats.cpp）
    Runner.OnMpRefund = [this](float MpAmount)
    {
        SpellHost::RefundMp(MakeHostEnv(), MpAmount);
    };

    Runner.OnInvokeTotem = [](FExecutionContext&, FName) {};  // fallback; InvokeTotemFn on Ctx takes priority
    // InvokeSpell 連段：從玩家 SpellGroup 查找對應 Spell 並編譯新 Context
    Runner.OnBuildComboContext = [this](FName SpellName) -> TUniquePtr<FExecutionContext>
    {
        FSpellLoadout& L = SpellGroups.GetActiveLoadout();
        for (const FSpellArray& Spell : L.Slots)
        {
            if (FName(*Spell.Name) != SpellName) { SC_EXIT(SpellExit, "USpellCaster::BeginPlay", "FName_Spell_Name_SpellName"); continue; }
            if (!Spell.Blocks.IsValid() || Spell.Blocks->IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::BeginPlay", false, "Spell_Blocks_IsValid_Spell_Blocks_IsEmpty", TEXT("")); return nullptr; }

            TMap<FName, FName> TotemSlotMap;
            for (int32 i = 0; i < Spell.Slots.Num(); ++i)
            {
                const FSpellSlot& S = Spell.Slots[i];
                if (S.IsEmpty()) { SC_EXIT(SpellExit, "USpellCaster::BeginPlay", "S_IsEmpty"); continue; }
                FName Key = S.Name.IsNone()
                    ? FName(*FString::Printf(TEXT("slot_%d"), i))
                    : S.Name;
                if (!S.TotemId.IsNone())
                    TotemSlotMap.Add(S.TotemId, Key);
            }
            TArray<FInstruction> Code = FSpellCompiler::Compile(*Spell.Blocks, TotemSlotMap);
            if (Code.IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::BeginPlay", false, "Code_IsEmpty", TEXT("")); return nullptr; }
            return BuildContext(Spell, Code);
        }
        return nullptr;
    };
}

void USpellCaster::GatedBlast(const FSpellMods& M, FGridPos Center, int32 Radius, FName Form, FVector DirTile, float Force)
{
    UWorld* W = GetWorld();
    UPhenomenonSubsystem* Ph = W ? UPhenomenonSubsystem::Get(W) : nullptr;
    // [TerrainDiag] 2027-01-02：使用者回報劍技與投射物掛〔可破壞地形〕打不到樹。這條路徑之前完全沒有 log，所以先把每次進來的參數記下來
    {
        const AVoxelWorldActor* DVW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
        FTileWorld3D* DTW = DVW ? const_cast<AVoxelWorldActor*>(DVW)->GetTileWorld() : nullptr;
        FString Around;
        if (DTW)
            for (const FIntVector& O : { FIntVector(0,0,0), FIntVector(1,0,0), FIntVector(-1,0,0), FIntVector(0,1,0), FIntVector(0,-1,0), FIntVector(0,0,1), FIntVector(0,0,-1) })
                Around += FString::Printf(TEXT("%s "), *UEnum::GetValueAsString(DTW->GetTile(Center.X + O.X, Center.Y + O.Y, Center.Z + O.Z)));
        SC_DIAG(TerrainDiag, Info, TEXT("GatedBlast 可破壞地形=%d 爆炸等級=%d 中心=(%d,%d,%d) 半徑=%d 形式=%s 力道=%.1f 有PhenomenonSubsystem=%d｜中心與六鄰材質=%s"),
            M.bDestroyTerrain ? 1 : 0, M.ExplosionTier, Center.X, Center.Y, Center.Z, Radius, *Form.ToString(), Force, Ph ? 1 : 0, *Around);
    }
    if (!Ph) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::GatedBlast", false, "Ph", TEXT("")); return; }
    if (M.ExplosionTier > 0)
    {
        using T = Phenomenon::EExplosionTier;
        Ph->Explode(Center, M.ExplosionTier == 1 ? T::Small : (M.ExplosionTier == 2 ? T::Large : T::Huge), TArray<ESkillElementType>(), nullptr, /*bDestroyTerrain=*/true);
    }
    else if (M.bDestroyTerrain)
        Ph->TerrainOnlyBlast(Center, Radius, Form, DirTile, Force);
}

ASkillCreatorCharacter* USpellCaster::GetOwnerCharacter() const
{
    return Cast<ASkillCreatorCharacter>(GetOwner());
}

ISpellCasterHost* USpellCaster::GetHost() const
{
    if (HostPtr) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::GetHost", false, "HostPtr", TEXT("")); return HostPtr; }
    return GetOwnerCharacter();   // 玩家：owner 本身實作 ISpellCasterHost
}

// 舊式投射物容器：容器是投射物、而且沒有編出任何指令（NPC 範本技能沒有積木）。有指令的技能一律走虛擬機。
static bool UsesLegacyProjectileContainer(const FSpellArray& Spell, const TArray<FInstruction>& Code)
{
    return Spell.Container == EContainerType::Projectile && Code.Num() == 0;
}

bool USpellCaster::TryCast(const FSpellArray& Spell, const TArray<FInstruction>& Code)
{
    if (CooldownRemaining > 0.f) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TryCast", false, "CooldownRemaining_0_f", TEXT("")); return false; }
    if (DeclareRemaining > 0.f) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TryCast", false, "DeclareRemaining_0_f", TEXT("")); return false; }

    ISpellCasterHost* Host = GetHost();
    if (!Host || !Host->HostCombatant().IsAlive())
    {
        SC_DIAG(CastDiag, Info, TEXT("沒有施放：沒有施法者或已死亡 host=%d"), Host ? 1 : 0);
        return false;
    }
    const bool bDiag = IsPlayerCaster();   // 只記玩家（NPC 不洗版）

    // ── 「改造」圖騰（2026-12-27）：每個技能自己的狀態 ──
    const FSpellMods YellowMods = ReadModsAll(Spell);
    FSkillRuntimeState& St = GetSkillState(Spell, YellowMods.CdLimit);
    {   // 取消「正在持續的能力」要用：這個技能算不算持續型、帶哪些元素／法則
        TArray<FName> Ids;
        for (const FSpellSlot& Sl : Spell.Slots) for (const FEngraveData& E : Sl.LocalEngravings) Ids.Add(E.EngraveId);
        for (const FEngraveData& E : Spell.GlobalEngravings) Ids.Add(E.EngraveId);
        St.Keys = FZoneRules::SkillKeysFromEngraveIds(Ids);
        St.bSustained = Spell.IsPassive() || St.Cfg.bToggle || Spell.ActivationType == EAbilityActivationType::Sustained;
    }
    // 快速取消：這個技能還在執行時再按一次，立刻取消後面的施放，不退 MP。分段技能只有最後一段進行中（整串已按完）才有作用，
    // 前面的段再按是「進下一段」
    if (St.Cfg.bQuickCancel && !St.Stage.IsActive() && Runner.CountByTag(St.Tag) > 0)
    {
        Runner.PruneByTag(St.Tag, /*bRefund=*/false);
        SC_EXIT(SpellExit, "USpellCaster::TryCast", "St_Cfg_bQuickCancel_St_Stage_IsActive_Runner_CountByTag_");
        return true;
    }
    // 開關切換（只有被動技能）：開著時再按一次就關閉（不退 MP）；關著時往下走＝開啟
    if (St.Cfg.bToggle && Runner.CountByTag(St.Tag) > 0)
    {
        Runner.PruneByTag(St.Tag, /*bRefund=*/false);
        St.bToggledOn = false;
        SC_EXIT(SpellExit, "USpellCaster::TryCast", "St_Cfg_bToggle_Runner_CountByTag_St_Tag_0");
        return true;
    }
    // 新的一串（不是接著上一段）：有次數儲存的技能要有次數才能開始；有集氣的要集滿
    const bool bNewSession = !St.Stage.IsActive();
    if (bNewSession && St.GatherPct >= 0.f && St.GatherPct < 1.f) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TryCast", false, "bNewSession_St_GatherPct_0_f_St_GatherPct_1_f", TEXT("")); return false; }
    if (bNewSession && St.UsesCharges() && !St.Charges.HasCharge()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TryCast", false, "bNewSession_St_UsesCharges_St_Charges_HasCharge", TEXT("")); return false; }

    // 詠唱進行中：不能同時放別的技能
    if (ChantWidget.IsValid()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TryCast", false, "ChantWidget_IsValid", TEXT("")); return false; }
    TArray<FChantReq> GateChants;
    // 發聲詠唱需要語音辨識引擎（階段 B 才接），沒有就不能放（還沒扣 MP）；輸入詠唱則是執行到刻印才問（VM 的 ChantWait）
    if (bNewSession && IsPlayerCaster())
    {
        CollectChants(Spell, GateChants);
        if (!GateChants.IsEmpty() && EmotionHooks::Mods(GetOwner()).bCannotChant)   // 暴怒時無法詠唱（情緒修飾）；還沒扣 MP
        {
            UChantInputWidget::ShowNotice(GetOwnerPlayerController(), TEXT("怒火攻心，沒辦法靜下心詠唱"));
            SC_EXIT(SpellExit, "USpellCaster::TryCast", "GateChants_IsEmpty_EmotionHooks_Mods_GetOwner_bCannotCha");
            return false;
        }
        for (const FChantReq& C : GateChants)
            if (C.Mode == SkillChant::EMode::Voice)
            {
                FString Why;
                USpeechSubsystem* Speech = USpeechSubsystem::Get(this);
                if (!Speech || !Speech->IsVoiceAvailable(Why))
                {
                    UChantInputWidget::ShowNotice(GetOwnerPlayerController(), Why.IsEmpty() ? FString(TEXT("這台電腦還不能發聲詠唱")) : Why);
                    SC_EXIT(SpellExit, "USpellCaster::TryCast", "Speech_Speech_IsVoiceAvailable_Why");
                    return false;   // 還沒扣 MP
                }
            }
    }

    // 2026-06-19 稽核發現：ExceedsLevelCap() 寫對了但從未在施法路徑被呼叫，玩家可無視
    // 能力點上限亂施法。對應 Godot SpellCaster.TryCast() 的等級上限拒放檢查。
    if (FAbilityPointCalculator::ExceedsLevelCap(Spell, Host->HostLevel()))
    {
        if (bDiag) SC_DIAG(CastDiag, Info, TEXT("沒有施放：技能「%s」超過等級上限（玩家等級 %d）"), *Spell.Name, Host->HostLevel());
        return false;
    }

    // Phase C-2：能量封印 → 無法消耗任何 MP（施法本身也取消）
    if (Host->HostCannotUseMana())
    {
        if (bDiag) SC_DIAG(CastDiag, Info, TEXT("沒有施放：能量封印，不能消耗法力"));
        return false;
    }

    // 〔使用條件〕（結構圖騰，入口能量圖騰的門檻）：扣 MP 之前先評估，不符就放不出來（和「如果」不同：「如果」在已扣 MP 後才判斷）
    if (bNewSession)
        if (const TSharedPtr<const FCompiledDefines> Gate = GetDefines(Spell))
            if (Gate->bHasGuard)
                if (TUniquePtr<FExecutionContext> GuardCtx = BuildContext(Spell, Gate->GuardCode))
                    if (!FExecutionLoop::EvaluateGuard(*GuardCtx))
                    {
                        SC_DIAG(Guard, Info, TEXT("%s 放不出「%s」：使用條件不符"), *GetNameSafe(Host->HostActor()), *Spell.Name);
                        if (IsPlayerCaster()) UChantInputWidget::ShowNotice(GetOwnerPlayerController(), TEXT("使用條件不符"));
                        SC_EXIT(SpellExit, "USpellCaster::TryCast", "FExecutionLoop_EvaluateGuard_GuardCtx");
                        return false;   // 還沒扣 MP
                    }
    // 被〔技能無效化：對方的下一次攻擊〕盯上：下一次會造成傷害的技能直接失敗（不扣 MP、短冷卻）
    if (bNewSession && NextAttackNegateLeft > 0.f && SpellDealsDamage(Spell))
    {
        NextAttackNegateLeft = 0.f;
        CooldownRemaining = FMath::Max(CooldownRemaining, DeclareInterruptCooldown);
        SC_DIAG(Chain, Info, TEXT("%s 的「%s」被無效化（下一次攻擊）"), *GetNameSafe(Host->HostActor()), *Spell.Name);
        if (IsPlayerCaster()) UChantInputWidget::ShowNotice(GetOwnerPlayerController(), TEXT("你的攻擊被無效化了"));
        SC_EXIT(SpellExit, "USpellCaster::TryCast", "bNewSession_NextAttackNegateLeft_0_f_SpellDealsDamage_Sp");
        return false;
    }
    // 持續封鎖（領域修飾，設計稿 §11.3）：人在別人的封鎖領域裡、技能的元素或法則被封鎖、技能優先級不高於領域，就放不出來（還沒扣 MP、不進連鎖）。只擋新的發動
    if (bNewSession)
    {
        FString BlockWhy;
        if (IsBlockedByZone(Spell, BlockWhy))
        {
            SC_DIAG(Zone, Info, TEXT("%s 放不出「%s」：%s"), *GetNameSafe(Host->HostActor()), *Spell.Name, *BlockWhy);
            if (IsPlayerCaster()) UChantInputWidget::ShowNotice(GetOwnerPlayerController(), BlockWhy);
            SC_EXIT(SpellExit, "USpellCaster::TryCast", "IsBlockedByZone_Spell_BlockWhy");
            return false;
        }
    }

    // 宣告型：連鎖堆疊結算中或已達深度上限就不能宣告（還沒扣 MP）；太遠就不加入連鎖，照一般宣告窗口蓄力
    UChainSubsystem::EJoin JoinState = UChainSubsystem::EJoin::Open;
    UChainSubsystem* Chain = (bNewSession && Spell.ActivationType == EAbilityActivationType::Declare) ? UChainSubsystem::Get(this) : nullptr;
    if (Chain)
    {
        JoinState = Chain->CanJoin(Host->HostActor());
        if (JoinState == UChainSubsystem::EJoin::Refuse)
        {
            SC_DIAG(Chain, Info, TEXT("%s 不能宣告「%s」：連鎖結算中或已達上限（%d 層）"), *GetNameSafe(Host->HostActor()), *Spell.Name, FChainStack::MaxDepth);
            return false;
        }
    }

    // B-2 修正：依 ManaTypeKey 按比例分配 MP，先全部驗證再原子扣除
    // 對應 Godot SpellCaster.cs:251-275 TryConsumeMp（bound.Count=0 回退 slot[0]，否則均分）
    // 黃色限制型（2026-12-27）：MP 消耗限制＝多耗 MP（每點 +10%）；冷卻限制＝多一段冷卻（每點 5 秒）；負面代價＝施放後承受虛弱
    const float MpMult = (1.f + YellowMods.MpLimit) * EmotionHooks::Mods(GetOwner()).MpCostMul;   // 情緒的 MP 消耗修飾（心流 −10%）
    const float TotalMpCost = FAbilityPointCalculator::CalculateMpCost(Spell) * MpMult;
    TMap<FName, float> CostByType = FAbilityPointCalculator::CalculateSlotCostByType(Spell);
    if (!FMath::IsNearlyEqual(MpMult, 1.f)) for (TPair<FName, float>& P : CostByType) P.Value *= MpMult;   // 黃色〔MP 限制〕與情緒修飾都在這裡乘進去

    // 扣法力整段（無綁定槽回退第 0 槽／依類型先全驗證再原子扣除／同步 CurrentMp）搬進 HostTryConsumeMana
    if (!Host->HostTryConsumeMana(CostByType, TotalMpCost))
    {
        if (bDiag) SC_DIAG(CastDiag, Info, TEXT("沒有施放：法力不足（需要 %.1f，技能「%s」，法力類型 %d 種）"), TotalMpCost, *Spell.Name, CostByType.Num());
        return false;
    }
    if (bDiag) SC_DIAG(CastDiag, Info, TEXT("扣法力成功：技能「%s」花費 %.1f｜容器=%d｜指令數=%d｜冷卻=%.2f 秒"), *Spell.Name, TotalMpCost, (int32)Spell.Container, Code.Num(), FMath::Max(GlobalCooldown, Spell.CastDelay));
    if (St.Cfg.bToggle) St.bToggledOn = true;
    CooldownRemaining = FMath::Max(GlobalCooldown, Spell.CastDelay) * EmotionHooks::Mods(GetOwner()).CooldownMul;   // 情緒的冷卻修飾（振奮、心流）   // 全域短冷卻；技能自己的冷卻（冷卻限制）改走每技能的次數回復計時
    // 按鍵進度與次數：這次要施放第幾段；新的一串用掉一次；冷卻「整串結束後才算」
    const int32 StageNo = St.Stage.Press();
    if (bNewSession && St.UsesCharges()) St.Charges.TryConsume();
    if (bNewSession && St.GatherPct >= 1.f) St.GatherPct = 0.f;   // 集氣用掉，重新累積
    if (St.Stage.ConsumeSessionEnded()) OnSkillSessionEnded(St);
    // 負面代價：施放時給自己附加選單選的異常狀態，持續秒數＝點數
    if (YellowMods.SelfStatuses.Num() > 0)
        if (USpecialStatusComponent* Own = Host->HostCombatant().GetSpecialStatusComp())
            for (const TPair<FName, float>& SelfSt : YellowMods.SelfStatuses)
                if (TUniquePtr<FAbnormalStatusEffect> Eff = MakeStatusById(SelfSt.Key, SelfSt.Value))
                    Own->ApplyStatus(MoveTemp(Eff), Host->HostCombatant().AsElementalTarget());
    bInterruptPending = false;   // 負面代價給自己的控制類狀態（暈眩、結凍…）不算被打斷，不然技能一施放就把自己取消了
    // 記下這次施放的主元素與 MP 類型，供 VM 回報實體傷害時走傷害管線用（連續施放時以最近一次為準）
    CurrentCastSpell   = MakeShared<FSpellArray>(Spell);
    CurrentCastElement = SkillElement::FromId(Spell.PrimaryElement());
    CurrentCastMana    = NAME_None;
    for (const FName& K : Spell.GetUsedManaTypes()) { CurrentCastMana = K; break; }

    if (IsPlayerCaster())
    if (auto* GI = GetWorld()->GetGameInstance())
    if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
        Sub->OnSpellCast();
    Host->HostOnSpellCast();   // 施法動作（玩家播 cast_release；沒有動作時什麼都不做）

    // 宣告型：進入連鎖堆疊（只有一串的第一下；分段技能後面的段直接放）。窗口內任何人都可以再宣告一層，窗口到期後由頂端往底部結算
    if (StageNo == 1 && Spell.ActivationType == EAbilityActivationType::Declare)
    {
        const float Window_Sec = FMath::Clamp(St.Cfg.DeclareWindowSec, 0.05f, 3.f);   // 玩家用〔宣告窗口〕改造刻印自訂；沒設＝0.5 秒
        TWeakObjectPtr<USpellCaster> WeakThis(this);
        const TSharedRef<FSpellArray> SpellCopy = MakeShared<FSpellArray>(Spell);
        const TSharedRef<TArray<FInstruction>> CodeCopy = MakeShared<TArray<FInstruction>>(Code);
        const TSharedRef<TArray<FChantReq>> ChantCopy = MakeShared<TArray<FChantReq>>(GateChants);
        if (Chain && JoinState != UChainSubsystem::EJoin::OutOfRange)
        {
            FChainLayer L;
            L.OwnerKey  = UChainSubsystem::KeyOf(Host->HostActor());
            L.Label     = SkillKeyOf(Spell);
            L.DisplayName = Spell.Name.IsEmpty() ? FString(TEXT("（未命名技能）")) : Spell.Name;
            L.bOwnerIsPlayer = IsPlayerCaster();
            L.OwnerName = L.bOwnerIsPlayer ? FString(TEXT("你")) : GetNameSafe(Host->HostActor());
            L.Priority  = ChainPriorityOf(Spell);
            L.WindowSec = Window_Sec;
            L.Resolve = [WeakThis, SpellCopy, CodeCopy, ChantCopy, StageNo, TotalMpCost](FChainStack& Stack, int32 Index)
            {
                if (USpellCaster* Self = WeakThis.Get()) Self->FinishCast(*SpellCopy, *CodeCopy, StageNo, TotalMpCost, *ChantCopy, &Stack, Index);
            };
            L.OnCancelled = [WeakThis, SpellCopy](bool bSuppressed)
            {
                if (USpellCaster* Self = WeakThis.Get())
                    if (!bSuppressed) Self->CooldownRemaining = FMath::Max(Self->CooldownRemaining, DeclareInterruptCooldown);   // 被技能無效化（或打斷）：發動失敗，短冷卻（2026-12-28）
                if (USpellCaster* Self = WeakThis.Get())
                    SC_DIAG(Chain, Info, TEXT("%s 的「%s」%s，沒有結算（MP 不退）"), *GetNameSafe(Self->GetOwner()), *SpellCopy->Name, bSuppressed ? TEXT("被更高優先級的能力壓制") : TEXT("被無效化或打斷"));
            };
            if (Chain->Declare(Host->HostActor(), MoveTemp(L)) != INDEX_NONE) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TryCast", false, "Chain_Declare_Host_HostActor_MoveTemp_L_INDEX_NONE", TEXT("")); return true; }
            SC_DIAG(Chain, Warn, TEXT("宣告被拒（已扣 MP）：%s"), *Spell.Name);
            return true;
        }
        // 超出連鎖範圍：沿用單獨的宣告窗口（等待後直接放出效果）
        TArray<TUniquePtr<FBlockNode>> WaitBlocks;
        FWaitArgs WA; WA.Duration = FNumRef::Lit(Window_Sec);
        TUniquePtr<FBlockNode> WB = MakeUnique<FBlockNode>();
        WB->Type = EBlockType::Wait;
        WB->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FWaitArgs>(WA));
        WaitBlocks.Add(MoveTemp(WB));
        const TArray<FInstruction> WaitCode = FSpellCompiler::Compile(WaitBlocks, TMap<FName, FName>());
        if (TUniquePtr<FExecutionContext> Window = BuildContext(Spell, WaitCode))
        {
            Window->OnFinished = [WeakThis, SpellCopy, CodeCopy, ChantCopy, StageNo, TotalMpCost]()
            {
                USpellCaster* Self = WeakThis.Get();
                if (!Self) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TryCast", false, "Self", TEXT("")); return; }
                Self->DeclareRemaining = 0.f;
                Self->FinishCast(*SpellCopy, *CodeCopy, StageNo, TotalMpCost, *ChantCopy);
            };
            DeclareRemaining = Window_Sec;
            Runner.Submit(MoveTemp(Window), 0.f);
            SC_EXIT(SpellExit, "USpellCaster::TryCast", "TUniquePtr_FExecutionContext_Window_BuildContext_Spell_W");
            return true;
        }
    }
    return FinishCast(Spell, Code, StageNo, TotalMpCost, GateChants);
}

bool USpellCaster::FinishCast(const FSpellArray& Spell, const TArray<FInstruction>& Code, int32 StageNo, float TotalMpCost, const TArray<FChantReq>& GateChants, FChainStack* ChainStack, int32 ChainIndex)
{
    // 結算時才生效的效果（宣告型技能被無效化或打斷就不會有）：回復、全域刻印、無效化
    const FSpellMods Fx = ReadModsAll(Spell);
    for (const FSpellMods::FHeal& H : Fx.Heals) ApplyHeal(H.Kind, H.Amount);
    for (const FSpellMods::FHeal& H : Fx.Hots)  ScheduleHot(H, Fx.HotDuration, Fx.HotInterval);
    ApplyGlobalEngravings(Spell);
    if (Fx.MpRefundPct > 0.f && TotalMpCost > 0.f)   // 返還MP：結算時還 X%（被無效化或打斷的技能走不到這裡，不會返還）
        if (ISpellCasterHost* RH = GetHost()) RH->HostRefundMana(TotalMpCost * Fx.MpRefundPct / 100.f);
    if (!Fx.Immunities.IsEmpty())   // 免疫異常狀態：結算時給施法者自己
        if (ISpellCasterHost* H = GetHost())
            if (USpecialStatusComponent* Own = H->HostCombatant().GetSpecialStatusComp())
                for (const TPair<uint8, float>& Im : Fx.Immunities)
                    Own->ApplyStatus(MakeUnique<FImmunityStatus>(Im.Key, Im.Value), H->HostCombatant().AsElementalTarget());
    if (!Fx.DmgImmunities.IsEmpty())   // 免疫傷害（2026-12-31）：結算時給施法者自己；爆炸＝免疫全部等級
        if (ISpellCasterHost* H = GetHost())
            if (USpecialStatusComponent* Own = H->HostCombatant().GetSpecialStatusComp())
                for (const TPair<FName, float>& Im : Fx.DmgImmunities)
                    Own->ApplyStatus(MakeUnique<FDamageImmunityStatus>(Im.Key, 3, Im.Value), H->HostCombatant().AsElementalTarget());
    // 增益、吸收、反傷、吸血：結算時給施法者自己（2026-12-28）
    if (ISpellCasterHost* BH = GetHost())
        if (USpecialStatusComponent* Own = BH->HostCombatant().GetSpecialStatusComp())
        {
            IElementalTarget* OwnT = BH->HostCombatant().AsElementalTarget();
            // 增益（可給自己與非敵對實體，統一走 BuffFactory）：周圍＝施放者水平距離 RadiusUnits 格內、對施放者不敵對的活著的實體
            UCombatantRegistrySubsystem* BReg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
            for (const FSpellMods::FBuffReq& B : Fx.SelfBuffs)
            {
                ICombatant& Me = BH->HostCombatant();
                if (B.Target == 0 || B.Target == 2) BuffFactory::ApplyTo(Me, &Me, B.Status, B.Sec);
                if ((B.Target == 1 || B.Target == 2) && BReg)
                {
                    const float RTiles = WorldScale::Units(B.RadiusUnits);
                    const FGridPos MyPos = Me.GetPosition();
                    for (ICombatant* C : BReg->GetAllAlive())
                    {
                        if (!C || C == &Me || Me.IsHostileTo(*C)) { SC_EXIT(SpellExit, "USpellCaster::FinishCast", "C_C_Me_Me_IsHostileTo_C"); continue; }
                        const float Dx = float(C->GetPosition().X - MyPos.X), Dz = float(C->GetPosition().Z - MyPos.Z);
                        if (Dx * Dx + Dz * Dz <= RTiles * RTiles) BuffFactory::ApplyTo(*C, &Me, B.Status, B.Sec);
                    }
                }
            }
            for (const FSpellMods::FRatioBuff& B : Fx.Reflects)       Own->ApplyStatus(MakeUnique<FReflectAttackStatus>(B.Mode, B.Sec), OwnT);
            for (const FSpellMods::FRatioBuff& B : Fx.Absorbs)        Own->ApplyStatus(MakeUnique<FAbsorbStatus>(B.Mode, B.Ratio, B.Sec), OwnT);
            for (const FSpellMods::FRatioBuff& B : Fx.ThornsBuffs)    Own->ApplyStatus(MakeUnique<FThornsStatus>(B.Ratio, B.Sec), OwnT);
            for (const FSpellMods::FRatioBuff& B : Fx.LifestealBuffs) Own->ApplyStatus(MakeUnique<FLifestealStatus>(B.Ratio, B.Sec), OwnT);
            // 隱匿：自己出手（會造成傷害的技能）就解除
            if (Own->bStealthed && SpellDealsDamage(Spell)) Own->RemoveStatus(AbnormalStatusId::Stealth, OwnT);
        }
    if (!Fx.TempBoosts.IsEmpty())   // 臨時強化：結算時給施法者自己
        if (ISpellCasterHost* H = GetHost())
            if (USpecialStatusComponent* Own = H->HostCombatant().GetSpecialStatusComp())
                for (const FSpellMods::FTempBoost& B : Fx.TempBoosts)
                    Own->ApplyStatus(MakeUnique<FTempBoostStatus>(B.Attr, B.Pct, B.Sec), H->HostCombatant().AsElementalTarget());
    if (Fx.ZoneResistSec > 0.f)   // 抵擋領域：結算時給自己；MP 類型優先級取技能所有因子裡最高的
        if (UZoneSubsystem* ZS = UZoneSubsystem::Get(this))
            if (ISpellCasterHost* H = GetHost())
            {
                ZS->GrantResist(H->HostActor(), Fx.ZoneResistSec, SpellManaPrio(Spell));
            }
    if (!Fx.OutOfStackScope.IsNone())
    {
        FChainStack* Stk = ChainStack;
        int32 Idx = ChainIndex;
        if (!Stk)
            if (UChainSubsystem* CS = UChainSubsystem::Get(this))
                if (CS->GetStack().IsOpen()) { Stk = &CS->GetStack(); Idx = Stk->Depth(); }
        if (Stk) ApplyOutOfStackNegate(Fx, *Stk, Idx, Spell);
        else SC_DIAG(Chain, Info, TEXT("「%s」的無效化沒有對象（現在沒有開著的連鎖）"), *Spell.Name);
    }
    if (Fx.NegateScope != FChainStack::ENegateScope::None)
    {
        // 無效化：宣告型從自己這一層往下找；即時型（沒有層）對現在開著的堆疊整個往下找（「即時型不可被連鎖，但可以連鎖別人」）
        FChainStack* Stk = ChainStack;
        int32 Idx = ChainIndex;
        if (!Stk)
            if (UChainSubsystem* CS = UChainSubsystem::Get(this))
                if (CS->GetStack().IsOpen()) { Stk = &CS->GetStack(); Idx = Stk->Depth(); }
        if (Stk)
        {
            const int32 N = Stk->NegateBelow(Idx, UChainSubsystem::KeyOf(GetOwner()), Fx.NegateScope);
            SC_DIAG(Chain, Info, TEXT("「%s」的無效化結算：無效了 %d 層"), *Spell.Name, N);
        }
    }
    // 投射物容器不經過虛擬機：有詠唱刻印時，先跑一個只含詠唱的小執行，問完才放出投射物（2026-12-27）。
    // 其他容器的詠唱刻印在虛擬機裡「執行到刻印的位置」才問。
    if (StageNo == 1 && UsesLegacyProjectileContainer(Spell, Code) && GateChants.Num() > 0)
    {
        TArray<TUniquePtr<FBlockNode>> GateBlocks;
        for (const FChantReq& C : GateChants)
        {
            FEngravingBlockArgs EA;
            EA.EngraveId = (C.Mode == SkillChant::EMode::Voice) ? FName(TEXT("yellow_chant_voice")) : FName(TEXT("yellow_chant_type"));
            EA.Text = C.Text;
            TUniquePtr<FBlockNode> B = MakeUnique<FBlockNode>();
            B->Type = EBlockType::Engraving;
            B->Params.Add(FName(TEXT("args")), FInstancedStruct::Make<FEngravingBlockArgs>(EA));
            GateBlocks.Add(MoveTemp(B));
        }
        const TArray<FInstruction> GateCode = FSpellCompiler::Compile(GateBlocks, TMap<FName, FName>());
        if (TUniquePtr<FExecutionContext> Gate = BuildContext(Spell, GateCode))
        {
            TWeakObjectPtr<USpellCaster> WeakThis(this);
            const TSharedRef<FSpellArray> SpellCopy = MakeShared<FSpellArray>(Spell);
            const TSharedRef<TArray<FInstruction>> CodeCopy = MakeShared<TArray<FInstruction>>(Code);
            Gate->OnFinished = [WeakThis, SpellCopy, CodeCopy, StageNo, TotalMpCost]()
            {
                if (USpellCaster* Self = WeakThis.Get()) Self->ExecuteCastEffects(*SpellCopy, *CodeCopy, StageNo, TotalMpCost);
            };
            Runner.Submit(MoveTemp(Gate), 0.f);
            SC_EXIT(SpellExit, "USpellCaster::FinishCast", "TUniquePtr_FExecutionContext_Gate_BuildContext_Spell_Gat");
            return true;
        }
    }
    return ExecuteCastEffects(Spell, Code, StageNo, TotalMpCost);
}

bool USpellCaster::ExecuteCastEffects(const FSpellArray& Spell, const TArray<FInstruction>& Code, int32 StageNo, float TotalMpCost)
{
    const bool bDiag = IsPlayerCaster();   // 只記玩家（NPC 不洗版）
    ISpellCasterHost* Host = GetHost();
    if (!Host) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteCastEffects", false, "Host", TEXT("")); return false; }
    if (StageNo < 2) ActivityHooks::Emit(GetOwner(), TEXT("cast_skill"), nullptr, FName(*Spell.Name));   // 實體行為事件：放技能（第一段才記）
    // ── 後段（第 2 段起）：另開執行，跑標了該段的定義圖騰 ──
    if (StageNo >= 2)
    {
        const TSharedPtr<const FCompiledDefines> Defs = GetDefines(Spell);
        const FName* DefName = Defs ? Defs->StageToDefine.Find(StageNo) : nullptr;
        if (!DefName || !RunDefine(Spell, *DefName, 0, TotalMpCost))
            SC_DIAG(SpellCaster, Warn, TEXT("技能「%s」第 %d 段沒有對應的定義圖騰，這一段沒有效果（已扣 MP）"), *Spell.Name, StageNo);
        return true;
    }

    // ── 投射物容器（舊路徑，只給沒有積木、沒編出指令的技能，例如 NPC 範本）：生成 ASpellProjectile ──
    // 有指令的技能（玩家節點圖）一律走虛擬機：投射物是其中一個動作（ExecuteProjectileTotem），其他圖騰照常執行（2027-01-02，docs/plan-技能施放系統性修復.md）
    if (UsesLegacyProjectileContainer(Spell, Code))
    {
        ASpellProjectile* Proj = GetWorld()->SpawnActor<ASpellProjectile>();
        if (Proj)
        {
            // B-3 修正：取攝影機前向作瞄準方向（對應 Godot SpellCaster.cs:56-70 滑鼠格位差正規化）
        // 並從身體邊緣起點發射（halfW+1 格偏移，對應 Godot startX=pos.X+sdx*(halfW+1)）
        FVector Fwd = Host->HostAimDir();
        const int32 HalfW = WorldScale::GrainCurrent / 2;  // = 8 tiles
        const int32 HalfH = WorldScale::GrainCurrent;       // = 16 tiles (PlayerH/2)
        const FGridPos CPos = Host->HostCombatant().GetPosition();
        const int32 SX = (Fwd.X > 0.01f) ? 1 : ((Fwd.X < -0.01f) ? -1 : 0);
        const int32 SZ = (Fwd.Z > 0.01f) ? 1 : ((Fwd.Z < -0.01f) ? -1 : 0);
        FGridPos ProjStart(CPos.X + SX * (HalfW + 1), CPos.Y + HalfH, CPos.Z + SZ * (HalfW + 1));
            Proj->CasterActor = Host->HostActor();
            Proj->Init(ProjStart, Fwd, CachedVoxelWorld);

            float Dmg = Proj->BaseDamage;
            const FSpellMods CMods = ReadModsAll(Spell);   // 白色傷害刻印（暴擊、無視防禦／抗性、多段、固定、真實、持續、穿透）
            Proj->PierceRemaining = CMods.Pierce;
            Proj->BouncesRemaining = CMods.Bounces;   // 反彈、追蹤：投射物修飾，只有投射物上的刻印有效果（2026-12-28）
            Proj->HomingStrength   = CMods.Homing;
            if (CMods.RangeLimit > 0.f) Proj->MaxRange = FMath::Max(1, (int32)(Proj->MaxRange * (1.f - CMods.RangeLimit)));   // 射程限制
            const ESkillElementType Elem = SkillElement::FromId(Spell.PrimaryElement());
            TWeakObjectPtr<USpellCaster> WeakThis(this);
            FName ManaKey = NAME_None;
            for (const FName& K : Spell.GetUsedManaTypes()) { ManaKey = K; break; }
            Proj->OnHitEnemy = [WeakThis, Dmg, Elem, ManaKey, CMods](ICombatant* Enemy, FGridPos HitPos)
            {
                if (!WeakThis.IsValid() || !Enemy || !Enemy->IsAlive()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteCastEffects", false, "WeakThis_IsValid_Enemy_Enemy_IsAlive", TEXT("")); return; }
                float HpBefore = Enemy->GetHp();
                // 走傷害管線（防禦、克制、抗性、命中閃避、暴擊、狀態修飾）；統計用實際扣掉的血量
                const FDamageHitLocation HL = FDamageHitLocation::AtPoint(FVector(HitPos.X, HitPos.Y, HitPos.Z));   // 身體部位（2026-12-26）
                WeakThis->DealModdedDamage(*Enemy, Dmg, Elem, ManaKey, HL, CMods);
                const float Dealt = FMath::Max(0.f, HpBefore - Enemy->GetHp());
                UWorld* W = WeakThis->GetWorld();
                if (W && WeakThis->IsPlayerCaster())
                if (auto* GI = W->GetGameInstance())
                if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
                {
                    Sub->OnPlayerDealtDamage(Dealt);
                    if (HpBefore > 0.f && Enemy->GetHp() <= 0.f)
                        Sub->OnEnemyKilled();
                    Sub->OnHit.Broadcast(HitPos, Dealt, false);
                }
                if (Elem != ESkillElementType::None)
                {
                    if (UElementalAuraComponent* AC = Enemy->GetAuraComp())
                        AC->ApplyImmediate(Elem, UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
                    if (AVoxelWorldActor* VW = WeakThis->CachedVoxelWorld.Get())
                    if (FTileWorld3D* TW = VW->GetTileWorld())
                        TW->ApplyElementalImpact(HitPos.X, HitPos.Y, HitPos.Z, Elem);
                }
                // 施法者接觸元素：NativeElement + 裝備武器 Element → 目標
                if (WeakThis.IsValid() && Enemy->GetAuraComp())
                {
                    if (ISpellCasterHost* Caster = WeakThis->GetHost())
                    {
                        UElementalAuraComponent* CasterAura = Caster->HostCombatant().GetAuraComp();
                        if (CasterAura && CasterAura->NativeElement != ESkillElementType::None)
                            Enemy->GetAuraComp()->ApplyImmediate(CasterAura->NativeElement,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
                        const ESkillElementType WepElem = Caster->HostWeaponElement();
                        if (WepElem != ESkillElementType::None)
                            Enemy->GetAuraComp()->ApplyImmediate(WepElem,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
                    }
                }
            };
        }
        SC_EXIT(SpellExit, "USpellCaster::ExecuteCastEffects", "Spell_Container_EContainerType_Projectile");
        return true;
    }

    // ── Contact 類型：前方掃描近戰命中 ───────────────────────────────
    if (Spell.Container == EContainerType::Contact)
    {
        ExecuteContactHit(Spell, Code);
        SC_EXIT(SpellExit, "USpellCaster::ExecuteCastEffects", "Spell_Container_EContainerType_Contact");
        return true;
    }

    // ── DirectCast / SummonMinion / SummonTurret / SummonGuardian：────
    // 提交 VM 執行 Context。召喚容器目前等同 DirectCast（對應 Godot SpellCaster.cs:86-112
    // ExecuteSummonContainer 已知 TODO-STUB：容器類型存在但行為等同直接施放，召喚物 AI
    // 本體延遲至 W-11；顯式列出三個 case 避免被誤判為遺漏，詳見 docs/audit-round3-2026-06-19.md B-5）
    auto Ctx = BuildContext(Spell, Code);
    if (!Ctx)
    {
        if (bDiag) SC_DIAG(CastDiag, Info, TEXT("沒有施放：建立執行情境失敗（法力已扣，技能「%s」指令數=%d）"), *Spell.Name, Code.Num());
        return false;
    }
    if (bDiag) SC_DIAG(CastDiag, Info, TEXT("已提交給虛擬機執行：技能「%s」指令數=%d（沒有指令＝不會有任何效果）"), *Spell.Name, Code.Num());
    Runner.Submit(MoveTemp(Ctx), TotalMpCost);  // C-5：記錄 MpCost 供 PruneAfter 退還
    return true;
}

void USpellCaster::CollectChants(const FSpellArray& Spell, TArray<FChantReq>& Out)
{
    auto Add = [&Out](const FEngraveData& E)
    {
        SkillChant::EMode Mode;
        if (SkillChant::ModeFromEngraveId(E.EngraveId, Mode) && !E.ChantText.IsEmpty())
        {
            FChantReq R; R.Mode = Mode; R.Text = E.ChantText; Out.Add(R);
        }
    };
    for (const FEngraveData& E : Spell.GlobalEngravings) Add(E);
    for (const FSpellSlot& S : Spell.Slots) for (const FEngraveData& E : S.LocalEngravings) Add(E);
}

void USpellCaster::SkillKeysForSlot(int32 Slot, TArray<FKey>& Out)
{
    // 對應 ASkillCreatorCharacter 的施放判斷：槽 0～3＝U、I、O、P；4～6＝UI、IO、OP；7～8＝UIO、IOP；9＝UIOP
    Out.Reset();
    switch (Slot)
    {
    case 0: Out = { EKeys::U }; break;
    case 1: Out = { EKeys::I }; break;
    case 2: Out = { EKeys::O }; break;
    case 3: Out = { EKeys::P }; break;
    case 4: Out = { EKeys::U, EKeys::I }; break;
    case 5: Out = { EKeys::I, EKeys::O }; break;
    case 6: Out = { EKeys::O, EKeys::P }; break;
    case 7: Out = { EKeys::U, EKeys::I, EKeys::O }; break;
    case 8: Out = { EKeys::I, EKeys::O, EKeys::P }; break;
    case 9: Out = { EKeys::U, EKeys::I, EKeys::O, EKeys::P }; break;
    default: break;
    }
}

APlayerController* USpellCaster::GetOwnerPlayerController() const
{
    if (const APawn* Pawn = Cast<APawn>(GetOwner())) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::GetOwnerPlayerController", false, "const_APawn_Pawn_Cast_APawn_GetOwner", TEXT("")); return Cast<APlayerController>(Pawn->GetController()); }
    return GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
}

void USpellCaster::PollChant()
{
    if (ChantWidget.IsValid()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::PollChant", false, "ChantWidget_IsValid", TEXT("")); return; }
    FSpellRunner::FChantRequest Req;
    if (!Runner.PopChantRequest(Req)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::PollChant", false, "Runner_PopChantRequest_Req", TEXT("")); return; }
    TArray<FKey> Keys;
    SkillKeysForSlot(LastCastSlotIndex, Keys);
    TWeakObjectPtr<USpellCaster> WeakThis(this);
    auto Done = [WeakThis](bool bSuccess)
    {
        USpellCaster* Self = WeakThis.Get();
        if (!Self) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::PollChant", false, "Self", TEXT("")); return; }
        Self->ChantWidget.Reset();
        if (ISpellCasterHost* CH = Self->GetHost()) CH->HostOnChant(false, bSuccess);
        if (const UWorld* W = Self->GetWorld()) Self->LastChantEndTime = W->GetTimeSeconds();
        Self->Runner.ResolveChant(bSuccess);   // 通過：繼續執行；取消：整個執行移除，不退 MP
    };
    UChantInputWidget* W = nullptr;
    if (Req.Mode == (uint8)SkillChant::EMode::Voice)
    {
        FString Why;
        USpeechSubsystem* Speech = USpeechSubsystem::Get(this);
        if (!Speech || !Speech->IsVoiceAvailable(Why))   // 施放前已擋；執行途中才不能用（例如麥克風被拔掉）：取消，不卡住
        {
            UChantInputWidget::ShowNotice(GetOwnerPlayerController(), Why.IsEmpty() ? FString(TEXT("語音不能用了，詠唱取消")) : Why);
            Runner.ResolveChant(false);
            SC_EXIT(SpellExit, "USpellCaster::PollChant", "Speech_Speech_IsVoiceAvailable_Why");
            return;
        }
        W = UChantInputWidget::OpenVoice(GetOwnerPlayerController(), TEXT("詠唱：請唸出咒語"), Req.Text, Keys, Done);
    }
    else
        W = UChantInputWidget::OpenTyped(GetOwnerPlayerController(), TEXT("詠唱：請輸入咒語"), Req.Text, Keys, Done);
    ChantWidget = W;
    if (!W) Runner.ResolveChant(false);   // 開不起視窗（沒有玩家控制器）：取消
    else if (ISpellCasterHost* CH = GetHost()) CH->HostOnChant(true, false);   // 詠唱開始：播 cast_start
}

void USpellCaster::CancelChant(const FString& Why)
{
    if (UChantInputWidget* W = ChantWidget.Get()) W->CancelBy(Why);   // 視窗的回呼會呼叫 ResolveChant(false)
    else if (Runner.IsChantPending()) Runner.ResolveChant(false);
}

void USpellCaster::SwitchSlot(int32 Idx)
{
    SpellGroups.GetActiveLoadout().ActiveIndex =
        FMath::Clamp(Idx, 0, FSpellLoadout::MaxSlots - 1);
}

void USpellCaster::CycleSlot(int32 Delta)
{
    FSpellLoadout& L = SpellGroups.GetActiveLoadout();
    const int32 N    = FSpellLoadout::MaxSlots;
    L.ActiveIndex    = ((L.ActiveIndex + Delta) % N + N) % N;
}

void USpellCaster::TryCastSlot(int32 SlotIndex)
{
    StutterNote::Event(TEXT("施法"));
    // 詠唱視窗剛結束（通過或取消）：切回遊戲輸入時還按著的鍵會被當成新的按下，不能因此又開一次詠唱
    if (ChantWidget.IsValid()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TryCastSlot", false, "ChantWidget_IsValid", TEXT("")); return; }
    if (const UWorld* W0 = GetWorld())
    {
        if (W0->GetTimeSeconds() - LastChantEndTime < 0.5)
        {
            SC_DIAG(ChantDiag, Info, TEXT("詠唱剛結束 %.2f 秒，忽略這次按鍵（避免重複彈出輸入框）"), W0->GetTimeSeconds() - LastChantEndTime);
            return;
        }
    }
    FSpellLoadout& L = SpellGroups.GetActiveLoadout();
    if (!L.Slots.IsValidIndex(SlotIndex)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TryCastSlot", false, "L_Slots_IsValidIndex_SlotIndex", TEXT("")); return; }
    SwitchSlot(SlotIndex);
    const FSpellArray& Spell = L.Slots[SlotIndex];

    LastCastSlotIndex = SlotIndex;
    // 按鍵每幀都會進來（長按期間冷卻中也會），所以只在「這個槽位有技能、且不是冷卻中」時才記，並節流 0.5 秒
    static double LastCastLog = 0.0;
    const double CNow = FPlatformTime::Seconds();
    const bool bHasSpell = !Spell.Name.IsEmpty() || Spell.Blocks.IsValid();
    if (IsPlayerCaster() && CooldownRemaining <= 0.f && CNow - LastCastLog > 0.5)
    {
        LastCastLog = CNow;
        SC_DIAG(CastDiag, Info, TEXT("按下施放鍵：槽位=%d 技能名稱=「%s」積木樹=%d 舊插槽數=%d 有節點圖=%d｜MP=%s"),
            SlotIndex, *Spell.Name, Spell.Blocks.IsValid() && !Spell.Blocks->IsEmpty() ? 1 : 0, Spell.Slots.Num(), Spell.HasGraphDoc() ? 1 : 0,
            bHasSpell ? TEXT("見下一行") : TEXT("此槽位沒有技能"));
    }

    TryCast(Spell, CompileSpell(Spell));
}

TArray<FInstruction> USpellCaster::CompileSpell(const FSpellArray& Spell)
{
    TArray<FInstruction> Code;
    if (Spell.Blocks.IsValid() && !Spell.Blocks->IsEmpty())
    {
        TMap<FName, FName> TotemSlotMap;
        for (int32 i = 0; i < Spell.Slots.Num(); ++i)
        {
            const FSpellSlot& S = Spell.Slots[i];
            if (S.IsEmpty()) { SC_EXIT(SpellExit, "USpellCaster::CompileSpell", "S_IsEmpty"); continue; }
            FName Key = S.Name.IsNone()
                ? FName(*FString::Printf(TEXT("slot_%d"), i))
                : S.Name;
            if (!S.TotemId.IsNone())
                TotemSlotMap.Add(S.TotemId, Key);
        }
        Code = FSpellCompiler::Compile(*Spell.Blocks, TotemSlotMap);
    }
    return Code;
}

void USpellCaster::ExecuteContactHit(const FSpellArray& Spell, const TArray<FInstruction>& Code)
{
    ISpellCasterHost* Host = GetHost();
    UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (!Host || !Reg) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteContactHit", false, "Host_Reg", TEXT("")); return; }
    ICombatant& Caster = Host->HostCombatant();

    const FVector  Fwd    = Host->HostForward();
    const FGridPos Origin = Caster.GetPosition();

    // 前方 MeleeRange 格 3D 掃描，找第一個存活敵人
    ICombatant* Target = nullptr;
    FGridPos  HitPos;
    const TArray<ICombatant*> Hostiles = Reg->GetAllHostileTo(Caster);   // 對施法者敵對、存活的實體（標籤查詢）
    for (int32 Step = 1; Step <= MeleeRange && !Target; ++Step)
    {
        FGridPos Check(
            Origin.X + FMath::RoundToInt(Fwd.X * (float)Step),
            Origin.Y + FMath::RoundToInt(Fwd.Y * (float)Step),
            Origin.Z + FMath::RoundToInt(Fwd.Z * (float)Step)
        );
        for (ICombatant* E : Hostiles)
        {
            if (!E || !E->IsAlive()) { SC_EXIT(SpellExit, "USpellCaster::ExecuteContactHit", "E_E_IsAlive"); continue; }
            const FGridPos EP = E->GetPosition();
            if (EP.X == Check.X && EP.Y == Check.Y && EP.Z == Check.Z)
            {
                Target = E;
                HitPos = EP;
                SC_EXIT(SpellExit, "USpellCaster::ExecuteContactHit", "EP_X_Check_X_EP_Y_Check_Y_EP_Z_Check_Z");
                break;
            }
        }
    }

    if (Target)
    {
        const ESkillElementType ContactElem = SkillElement::FromId(Spell.PrimaryElement());
        FName ManaKey = NAME_None;
        for (const FName& K : Spell.GetUsedManaTypes()) { ManaKey = K; break; }

        // 傷害（基礎值；M-9 接 SpellRunner 後改由 VM 計算）。2026-12-24 起走傷害管線；
        // 先打傷害再附著元素，克制用的是「被打前」的元素集合。
        constexpr float BaseDamage = SpellBaseDamage;   // 與範圍衝擊、武技共用同一個基礎傷害
        const float HpBefore = Target->GetHp();
        const FDamageHitLocation HL = FCombatResolver::MakeMeleeHit(Caster, *Target,
            Host->HostAimPitchRad());   // 近距離接觸：視角仰角決定打到頭或腿（2026-12-26）
        DealModdedDamage(*Target, BaseDamage, ContactElem, ManaKey, HL, ReadModsAll(Spell));
        const float Dealt = FMath::Max(0.f, HpBefore - Target->GetHp());

        // 元素 Aura 施加（無冷卻命中）
        if (ContactElem != ESkillElementType::None && Target->GetAuraComp())
            Target->GetAuraComp()->ApplyImmediate(ContactElem, UElementalAuraComponent::DefaultAuraDuration, Target->AsElementalTarget());

        if (IsPlayerCaster())
        if (auto* GI = GetWorld()->GetGameInstance())
        if (auto* Sub = GI->GetSubsystem<UCombatStateSubsystem>())
        {
            Sub->OnPlayerDealtDamage(Dealt);
            if (HpBefore > 0.f && Target->GetHp() <= 0.f)
                Sub->OnEnemyKilled();
        }

        // SpawnEffect：命中 tile 觸發元素 CA 反應
        if (ContactElem != ESkillElementType::None && CachedVoxelWorld)
        {
            if (FTileWorld3D* TW = CachedVoxelWorld->GetTileWorld())
                TW->ApplyElementalImpact(HitPos.X, HitPos.Y, HitPos.Z, ContactElem);
        }

        // 施法者接觸元素：NativeElement + 武器 Element → 目標（近戰雙向接觸）
        UElementalAuraComponent* CasterAura = Caster.GetAuraComp();
        if (Target->GetAuraComp())
        {
            if (CasterAura && CasterAura->NativeElement != ESkillElementType::None)
                Target->GetAuraComp()->ApplyImmediate(CasterAura->NativeElement,
                    UElementalAuraComponent::DefaultAuraDuration, Target->AsElementalTarget());
            const ESkillElementType WepElem = Host->HostWeaponElement();
            if (WepElem != ESkillElementType::None)
                Target->GetAuraComp()->ApplyImmediate(WepElem,
                    UElementalAuraComponent::DefaultAuraDuration, Target->AsElementalTarget());
        }
        // 目標 NativeElement → 施法者（近戰接觸是雙向的）
        if (CasterAura && Target->GetAuraComp() && Target->GetAuraComp()->NativeElement != ESkillElementType::None)
            CasterAura->Apply(Target->GetAuraComp()->NativeElement,
                UElementalAuraComponent::DefaultAuraDuration, Caster.AsElementalTarget());
    }
    else
    {
        // 未命中：在正前方 2 格執行 VM 效果（AoE 仍可擊中範圍內目標）
        // 對應 Godot SpellCaster.cs:150-154：meleePt = pos + fx*2，runner.Submit 仍會觸發
        HitPos = FGridPos(
            Origin.X + FMath::RoundToInt(Fwd.X * 2.f),
            Origin.Y + FMath::RoundToInt(Fwd.Y * 2.f),
            Origin.Z + FMath::RoundToInt(Fwd.Z * 2.f)
        );
    }

    // B-4 修正：提交 VM 在命中點執行（對應 Godot SpellCaster.cs:134-136 runner.Submit fixedOrigin）
    if (Code.Num() > 0)
    {
        if (auto Ctx = BuildContext(Spell, Code))
        {
            Ctx->FixedOrigin = GridToVec(HitPos);
            Runner.Submit(MoveTemp(Ctx));
        }
    }
}

// ─────────────────────────────────────────────────────────────────────
//  技能施放核心 — 對應 Godot SpellCaster.cs §ReadMods / DispatchAction 等
// ─────────────────────────────────────────────────────────────────────

// 衝刺 10 格、閃避 5 格、傳送 20 格（2026-12-25：原本寫成 tile 步數＝63／31 cm／1.25 m，是 Godot 沒有 Grain 時的數字）
static constexpr int32 DashSteps  = 10 * WorldScale::GrainCurrent;
static constexpr int32 DodgeSteps = 5 * WorldScale::GrainCurrent;

USpellCaster::FSpellMods USpellCaster::ReadMods(const FSpellSlot& Slot)
{
    FSpellMods M;
    for (const FEngraveData& E : Slot.LocalEngravings)
    {
        const FName& Id = E.EngraveId;
        if      (Id == "white_dmg")     M.DmgBonus  = E.CalculateEffect();
        else if (Id == "elem_fire")     M.bFire     = true;
        else if (Id == "elem_water")    M.bWater    = true;
        else if (Id == "elem_ice")      M.bIce      = true;
        else if (Id == "elem_thunder")  M.bThunder  = true;
        else if (Id == "elem_wind")     M.bWind     = true;
        else if (Id == "elem_light")    M.bLight    = true;
        else if (Id == "elem_dark")     M.bDark     = true;
        else if (Id == "elem_poison")   M.bPoison   = true;
        else if (Id == "orange_push")   M.PushDist  = E.CalculateEffect();
        else if (Id == "orange_pull")   M.PullDist  = E.CalculateEffect();
        else if (Id == "elem_metal")    M.bMetal    = true;
        else if (Id == "elem_wood")     M.bWood     = true;
        else if (Id == "elem_earth")    M.bEarth    = true;
        else if (Id == "orange_freeze") M.FreezeDur = E.CalculateEffect();
        else if (Id == "red_stun")      M.StunDur   = E.CalculateEffect();
        else if (Id == "yellow_hp_cost") M.HpCost   = E.CalculateEffect();
        else if (Id == "red_combo_break") M.bInterrupt = true;
        else if (Id == "mark_duration") { if (const FEngraveParamSet* PS = FEngraveParams::Find(Id)) M.MarkDuration = FEngraveParams::GetNumber(*PS, E.Params, TEXT("seconds")); }
        else if (Id == "mark_stacks")   { if (const FEngraveParamSet* PS = FEngraveParams::Find(Id)) M.MarkStacks = FMath::Clamp(FMath::RoundToInt(FEngraveParams::GetNumber(*PS, E.Params, TEXT("stacks"))), 1, MaxMarkStacksPerTarget); }
        else if (Id == "green_deflect" || Id == "green_stealth" || Id == "green_time_haste" || Id == "green_flight" || Id == "green_focus"
              || Id == "green_super_armor" || Id == "green_invincible")
        {
            // 〔附加增益〕選單的各項（2026-12-28）：持續秒數＝刻印的 duration 參數（0＝預設；霸體、無敵沿用原本的「效果值」至少 1 秒）；
            // 對象與範圍＝target、radius 參數（自己／周圍非敵對實體／兩者）
            FSpellMods::FBuffReq B;
            float D = 0.f;
            if (const FString* Dv = E.Params.Find(TEXT("duration"))) D = FMath::Clamp(FCString::Atof(**Dv), 0.f, 600.f);
            B.Status = (Id == "green_deflect") ? AbnormalStatusId::Deflect : (Id == "green_stealth") ? AbnormalStatusId::Stealth
                     : (Id == "green_time_haste") ? AbnormalStatusId::TimeHaste : (Id == "green_focus") ? AbnormalStatusId::Focus
                     : (Id == "green_flight") ? AbnormalStatusId::Flight : (Id == "green_super_armor") ? AbnormalStatusId::SuperArmor : AbnormalStatusId::Invincible;
            if (D <= 0.f && (Id == "green_super_armor" || Id == "green_invincible")) D = FMath::Max(1.f, E.CalculateEffect());
            B.Sec = D;   // 0＝各增益的預設（BuffFactory）
            if (const FString* Tv = E.Params.Find(TEXT("target"))) B.Target = (*Tv == TEXT("allies")) ? 1 : (*Tv == TEXT("self_allies")) ? 2 : 0;
            if (const FString* Rv = E.Params.Find(TEXT("radius"))) B.RadiusUnits = FMath::Clamp(FCString::Atof(**Rv), 1.f, 60.f);
            M.SelfBuffs.Add(B);
        }
        else if (Id == "green_reflect_atk")
        {
            if (const FEngraveParamSet* PS = FEngraveParams::Find(Id))
            {
                FSpellMods::FRatioBuff B;
                const FName Mode = FEngraveParams::GetMenu(*PS, E.Params, TEXT("mode"));
                B.Mode = Mode == TEXT("both") ? 3 : (Mode == TEXT("technique") ? 2 : 1);
                B.Sec = FEngraveParams::GetNumber(*PS, E.Params, TEXT("duration"));
                if (B.Sec > 0.f) M.Reflects.Add(B);
            }
        }
        else if (Id == "green_absorb" || Id == "green_thorns" || Id == "green_lifesteal")
        {
            if (const FEngraveParamSet* PS = FEngraveParams::Find(Id))
            {
                FSpellMods::FRatioBuff B;
                B.Ratio = FMath::Clamp(FEngraveParams::GetNumber(*PS, E.Params, TEXT("percent")), 0.f, 100.f) / 100.f;
                B.Sec   = FEngraveParams::GetNumber(*PS, E.Params, TEXT("duration"));
                if (B.Ratio > 0.f && B.Sec > 0.f)
                {
                    if (Id == "green_absorb")
                    {
                        const FName Mode = FEngraveParams::GetMenu(*PS, E.Params, TEXT("mode"));
                        B.Mode = Mode == TEXT("mp") ? 2 : (Mode == TEXT("hp") ? 1 : 0);
                        M.Absorbs.Add(B);
                    }
                    else if (Id == "green_thorns") M.ThornsBuffs.Add(B);
                    else                           M.LifestealBuffs.Add(B);
                }
            }
        }
        else if (Id == "green_temp_boost")
        {
            if (const FEngraveParamSet* PS = FEngraveParams::Find(Id))
            {
                FSpellMods::FTempBoost B;
                B.Attr = FEngraveParams::GetMenu(*PS, E.Params, TEXT("attr"));
                B.Pct  = FEngraveParams::GetNumber(*PS, E.Params, TEXT("percent")) / 100.f;
                B.Sec  = FEngraveParams::GetNumber(*PS, E.Params, TEXT("duration"));
                if (!B.Attr.IsNone() && B.Pct > 0.f && B.Sec > 0.f) M.TempBoosts.Add(B);
            }
        }
        else if (Id == "blast_small") M.ExplosionTier = FMath::Max(M.ExplosionTier, 1);   // 〔附加爆炸〕
        else if (Id == "blast_large") M.ExplosionTier = FMath::Max(M.ExplosionTier, 2);
        else if (Id == "blast_huge")  M.ExplosionTier = FMath::Max(M.ExplosionTier, 3);
        else if (Id == "green_destroy_terrain") M.bDestroyTerrain = true;               // 〔可破壞地形〕
        else if (Id == "green_zone_resist") M.ZoneResistSec = FMath::Max(M.ZoneResistSec, FMath::Max(1.f, E.CalculateEffect()));
        else if (Id == "white_beat_bonus")
        {
            if (const FEngraveParamSet* PS = FEngraveParams::Find(Id))
                if (E.CalculateEffect() > M.BeatBonusPct)   // 多個時取加成最高的那個
                {
                    M.BeatBonusPct = E.CalculateEffect();
                    M.BeatBpm = FEngraveParams::GetNumber(*PS, E.Params, TEXT("bpm"));
                    M.BeatTol = FEngraveParams::GetNumber(*PS, E.Params, TEXT("tolerance"));
                    M.BeatCap = FMath::Clamp(FMath::RoundToInt(FEngraveParams::GetNumber(*PS, E.Params, TEXT("cap"))), 1, 20);
                }
        }
        else if (Id == "green_mp_refund")
        {
            M.MpRefundPct = FMath::Min(100.f, M.MpRefundPct + FMath::Clamp(E.CalculateEffect(), 0.f, 100.f));   // 點數＝百分比，多個相加，上限 100
        }
        else if (Id == "green_explosion_guard")
        {
            if (const FEngraveParamSet* PS = FEngraveParams::Find(Id))
            {
                const FName Lv = FEngraveParams::GetMenu(*PS, E.Params, TEXT("level"));
                M.ExplosionGuard = FMath::Max(M.ExplosionGuard, Lv == TEXT("large") ? 3 : (Lv == TEXT("medium") ? 2 : 1));
            }
        }
        else if (Id == "green_damage_immunity")
        {
            if (const FEngraveParamSet* PS = FEngraveParams::Find(Id))
                M.DmgImmunities.Add(TPair<FName, float>(FEngraveParams::GetMenu(*PS, E.Params, TEXT("type")), FMath::Max(1.f, E.CalculateEffect())));
        }
        else if (Id == "green_immunity")
        {
            if (const FEngraveParamSet* PS = FEngraveParams::Find(Id))
            {
                const FName Sc = FEngraveParams::GetMenu(*PS, E.Params, TEXT("scope"));
                M.Immunities.Add(TPair<uint8, float>(Sc == TEXT("all") ? 3 : (Sc == TEXT("debuff") ? 2 : 1), FMath::Max(1.f, E.CalculateEffect())));
            }
        }
        else if (Id == "red_negate")
        {
            if (const FEngraveParamSet* PS = FEngraveParams::Find(Id))
            {
                const FChainStack::ENegateScope Sc = (FEngraveParams::GetMenu(*PS, E.Params, TEXT("scope")) == TEXT("all")) ? FChainStack::ENegateScope::AllOpponent : FChainStack::ENegateScope::Top;
                if (Sc == FChainStack::ENegateScope::AllOpponent || M.NegateScope == FChainStack::ENegateScope::None) M.NegateScope = Sc;
                const FName Raw = FEngraveParams::GetMenu(*PS, E.Params, TEXT("scope"));
                if (Raw == TEXT("next") || Raw == TEXT("held") || Raw == TEXT("held_elem"))
                {
                    M.OutOfStackScope = Raw;
                    M.HeldKey = Raw == TEXT("held_elem") ? FEngraveParams::GetMenu(*PS, E.Params, TEXT("element")) : NAME_None;
                    M.NegateScope = FChainStack::ENegateScope::None;   // 堆疊外的範圍不動堆疊裡的層
                }
            }
        }
        else if (Id == "green_heal")
        {
            // 回復（多參數刻印）：模式、種類、數量（＝點數）、持續秒數與頻率（只有持續模式）
            if (const FEngraveParamSet* PS = FEngraveParams::Find(Id))
            {
                FSpellMods::FHeal H; H.Kind = FEngraveParams::GetMenu(*PS, E.Params, TEXT("kind")); H.Amount = E.CalculateEffect();
                if (FEngraveParams::GetMenu(*PS, E.Params, TEXT("mode")) == TEXT("hot"))
                {
                    M.Hots.Add(H);
                    M.HotDuration = FMath::Max(M.HotDuration, FEngraveParams::GetNumber(*PS, E.Params, TEXT("duration")));
                    const FName Rate = FEngraveParams::GetMenu(*PS, E.Params, TEXT("rate"));
                    M.HotInterval = FMath::Max(0.05f, FTotemLibrary::OptionValueOf(FTotemLibrary::RedDotRates(), Rate, 1.f));
                }
                else M.Heals.Add(H);
            }
        }
        else if (E.Category == EEngraveCategory::Action && !E.ChantText.IsEmpty() && (Id.ToString().StartsWith(TEXT("act_projectile")) || Id.ToString().StartsWith(TEXT("act_area"))))
            M.HitDefine = FName(*E.ChantText);   // 容器動作選的定義圖騰（act_zone 另有自己的路徑，不在這裡）
        else if (Id == "green_mark")      { if (!E.ChantText.IsEmpty()) M.Marks.AddUnique(FName(*E.ChantText)); }
        else if (Id == "green_reflect")   M.Bounces   += FMath::Max(0, FMath::RoundToInt(E.CalculateEffect()));
        else if (Id == "green_tracking")
        {
            // 2026-12-31：追蹤改成選單（小追蹤／長期追蹤／絕對追蹤）；等級以最強的為準
            FName Lv = FName(TEXT("small"));
            if (const FEngraveParamSet* PS = FEngraveParams::Find(Id)) { const FName V = FEngraveParams::GetMenu(*PS, E.Params, TEXT("level")); if (!V.IsNone()) Lv = V; }
            auto Rank = [](FName L) { return L == FName(TEXT("absolute")) ? 3 : L == FName(TEXT("long")) ? 2 : L == FName(TEXT("small")) ? 1 : 0; };
            if (Rank(Lv) > Rank(M.HomingLevel)) M.HomingLevel = Lv;
            M.Homing = FMath::Max(M.Homing, 1.f);   // 舊欄位保留（有追蹤就非 0）
        }
        else if (Id == "proj_form" || Id == "proj_path" || Id == "proj_formation" || Id == "proj_scatter" || Id == "proj_burst" || Id == "proj_multishot"
              || Id == "tech_form" || Id == "tech_quick_chain" || Id == "tech_multi_body" || Id == "tech_custom_path")
        {
            const FEngraveParamSet* PS = FEngraveParams::Find(Id);
            if (PS)
            {
                auto Menu = [&](const TCHAR* K) { return FEngraveParams::GetMenu(*PS, E.Params, K); };
                auto Num  = [&](const TCHAR* K) { return FEngraveParams::GetNumber(*PS, E.Params, K); };
                if (Id == "proj_form") M.ProjForm = Menu(TEXT("form"));
                else if (Id == "proj_path") M.ProjPath = Menu(TEXT("path"));
                else if (Id == "proj_formation") M.ProjFormation = Menu(TEXT("formation"));
                else if (Id == "proj_scatter") M.ScatterDeg = FCString::Atof(*Menu(TEXT("angle")).ToString());
                else if (Id == "proj_burst") M.BurstCount = ProjectilePatterns::ClampCount(Num(TEXT("count")));
                else if (Id == "proj_multishot") M.MultiShot = ProjectilePatterns::ClampCount(Num(TEXT("count")));
                else if (Id == "tech_form") M.TechForm = Menu(TEXT("form"));
                else if (Id == "tech_quick_chain") { const FName V = Menu(TEXT("times")); M.QuickChain = V == FName(TEXT("exhaust")) ? -1 : FMath::Max(2, FCString::Atoi(*V.ToString())); }
                else if (Id == "tech_multi_body") { const FName V = Menu(TEXT("bodies")); M.MultiBody = V == FName(TEXT("exhaust")) ? -1 : FMath::Max(2, FCString::Atoi(*V.ToString())); }
                else if (Id == "tech_custom_path") { M.CustomPathMode = Menu(TEXT("mode")); M.CustomPathPts = PathStroke::Resample(PathStroke::Parse(E.ChantText)); }
            }
        }
        else if (Id == "tech_wave") M.bWave = true;
        else if (Id == "tech_giant_shadow") M.bGiantShadow = true;
        else if (Id == "tech_weak_point") M.bWeakPoint = true;
        else if (Id == "red_burn" || Id == "red_bleed" || Id == "red_petrify" || Id == "red_fear"
              || Id == "red_paralyze" || Id == "red_instakill" || Id == "red_slow")
            M.Statuses.Add(TPair<FName, float>(Id, E.CalculateEffect()));
        else if (Id.ToString().StartsWith(TEXT("law_")))
            M.Laws.AddUnique(Id);
        else if (Id == "yellow_cd")             M.CdLimit    += E.CalculateEffect() * 5.f;
        else if (Id == "yellow_mp")             M.MpLimit    += E.CalculateEffect() * 0.1f;
        else if (Id == "yellow_range")          M.RangeLimit  = FMath::Min(0.8f, M.RangeLimit + E.CalculateEffect() * 0.05f);
        // ── 白色傷害刻印（2026-12-27）──
        else if (Id == "white_crit")     M.CritBonus = FMath::Max(M.CritBonus, E.CalculateEffect());
        else if (Id == "white_fixed")    M.FixedDmg += E.CalculateEffect();
        else if (Id == "white_true")     M.TrueDmg  += E.CalculateEffect();
        else if (Id == "white_pen")      M.Pierce    = FMath::Max(M.Pierce, (int32)E.CalculateEffect());
        else if (Id == "white_segments") M.Segments  = FMath::Max(M.Segments, (int32)E.CalculateEffect());
        else
        {
            const FEngraveParamSet* PS = FEngraveParams::Find(Id);   // 多參數刻印（EngraveParams.cpp）
            if (Id == "white_ignore_def" && PS)
            {
                const FName T = FEngraveParams::GetMenu(*PS, E.Params, TEXT("target"));
                if (T == TEXT("physical")) M.IgnorePhysDef   = FMath::Max(M.IgnorePhysDef,   E.CalculateEffect());
                if (T == TEXT("energy"))   M.IgnoreEnergyDef = FMath::Max(M.IgnoreEnergyDef, E.CalculateEffect());
            }
            else if (Id == "white_ignore_res" && PS)
            {
                float& R = M.IgnoreRes.FindOrAdd(FEngraveParams::GetMenu(*PS, E.Params, TEXT("target")));
                R = FMath::Max(R, E.CalculateEffect());
            }
            else if (Id == "white_chain" && PS)
            {
                M.ChainPower  = FTotemLibrary::OptionValueOf(FTotemLibrary::ChainPowers(), FEngraveParams::GetMenu(*PS, E.Params, TEXT("power")), FTotemLibrary::DefaultChainPower);
                M.DotInterval = FTotemLibrary::DotIntervalSeconds(FEngraveParams::GetMenu(*PS, E.Params, TEXT("interval")));
                M.DotDuration = FMath::Max(M.DotDuration, E.CalculateEffect());
            }
            else if (Id == "yellow_negative_cost" && PS)
            {
                M.SelfStatuses.Add(TPair<FName, float>(FEngraveParams::GetMenu(*PS, E.Params, TEXT("status")), FMath::Max(1.f, E.CalculateEffect())));
            }
            else if (Id == "red_skill" && PS)
            {
                FSpellMods::FSkillTransfer T; T.bSteal = (FEngraveParams::GetMenu(*PS, E.Params, TEXT("mode")) == TEXT("steal")); T.Chance = FMath::Clamp(E.CalculateEffect(), 0.f, 1.f);
                M.SkillTransfers.Add(T);
            }
            else if (Id == "red_dot" && PS)
            {
                M.RedDotDuration = FMath::Max(M.RedDotDuration, FTotemLibrary::OptionValueOf(FTotemLibrary::RedDotDurations(), FEngraveParams::GetMenu(*PS, E.Params, TEXT("duration"))));
                M.RedDotInterval = FMath::Max(0.05f, FTotemLibrary::OptionValueOf(FTotemLibrary::RedDotRates(), FEngraveParams::GetMenu(*PS, E.Params, TEXT("rate")), 1.f));
                M.RedDotTick     = FMath::Max(M.RedDotTick, E.CalculateEffect());
            }
        }
        // 附加狀態的持續秒數（多參數：duration；0＝用各狀態的預設）：附加狀態降階後的舊編號刻印帶著 Params
        if (const FString* Dv = E.Params.Find(TEXT("duration")))
        {
            static const TMap<FName, FName> StatusOfLegacy = {
                { TEXT("red_stun"), TEXT("Stun") }, { TEXT("red_burn"), TEXT("Burn") }, { TEXT("red_bleed"), TEXT("Bleed") }, { TEXT("red_petrify"), TEXT("Petrify") },
                { TEXT("red_fear"), TEXT("Fear") }, { TEXT("red_paralyze"), TEXT("Paralysis") }, { TEXT("orange_freeze"), TEXT("Frozen") },
                { TEXT("green_super_armor"), TEXT("SuperArmor") }, { TEXT("green_invincible"), TEXT("Invincible") }, { TEXT("red_slow"), TEXT("Slow") } };
            const float D = FCString::Atof(**Dv);
            if (D > 0.f) if (const FName* Opt = StatusOfLegacy.Find(Id)) M.StatusTime.Add(*Opt, FMath::Min(D, 600.f));
        }
    }
    return M;
}

USpellCaster::FSpellMods USpellCaster::ReadModsAll(const FSpellArray& Spell)
{
    FSpellSlot All;
    for (const FSpellSlot& S : Spell.Slots) All.LocalEngravings.Append(S.LocalEngravings);
    All.LocalEngravings.Append(Spell.GlobalEngravings);
    FSpellMods M = ReadMods(All);
    if (M.Marks.Num() > 0 || !M.HitDefine.IsNone()) M.OwnerSpell = MakeShared<FSpellArray>(Spell);   // 只有有標記的才複製（HUD 每幀會讀）
    return M;
}

TUniquePtr<FAbnormalStatusEffect> USpellCaster::MakeStatusById(FName Id, float D)
{
    // 對照 AbnormalStatusEffects.h；沒有持續秒數的狀態（飢餓、即死、極度恐懼、窒息）用預設值
    if (Id == AbnormalStatusId::Burn) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Burn", TEXT("")); return MakeUnique<FBurnStatus>(D); }
    if (Id == AbnormalStatusId::Suffocation) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Suffocation", TEXT("")); return MakeUnique<FSuffocationStatus>(); }
    if (Id == AbnormalStatusId::Starvation) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Starvation", TEXT("")); return MakeUnique<FStarvationStatus>(); }
    if (Id == AbnormalStatusId::Wet) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Wet", TEXT("")); return MakeUnique<FWetStatus>(D); }
    if (Id == AbnormalStatusId::Frostbite) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Frostbite", TEXT("")); return MakeUnique<FFrostbiteStatus>(D); }
    if (Id == AbnormalStatusId::Frozen) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Frozen", TEXT("")); return MakeUnique<FFrozenStatus>(D); }
    if (Id == AbnormalStatusId::Poison) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Poison", TEXT("")); return MakeUnique<FPoisonStatus>(D); }
    if (Id == AbnormalStatusId::DarkErosion) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_DarkErosion", TEXT("")); return MakeUnique<FDarkErosionStatus>(D); }
    if (Id == AbnormalStatusId::InstantDeath) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_InstantDeath", TEXT("")); return MakeUnique<FInstantDeathStatus>(); }
    if (Id == AbnormalStatusId::Paralysis) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Paralysis", TEXT("")); return MakeUnique<FParalysisStatus>(D); }
    if (Id == AbnormalStatusId::EnergySeal) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_EnergySeal", TEXT("")); return MakeUnique<FEnergySealStatus>(D); }
    if (Id == AbnormalStatusId::SkillSeal) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_SkillSeal", TEXT("")); return MakeUnique<FSkillSealStatus>(D); }
    if (Id == AbnormalStatusId::Bleed) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Bleed", TEXT("")); return MakeUnique<FBleedStatus>(D); }
    if (Id == AbnormalStatusId::Petrification) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Petrification", TEXT("")); return MakeUnique<FPetrificationStatus>(D); }
    if (Id == AbnormalStatusId::Dizzy) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Dizzy", TEXT("")); return MakeUnique<FDizzyStatus>(D); }
    if (Id == AbnormalStatusId::Cripple) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Cripple", TEXT("")); return MakeUnique<FCrippleStatus>(D); }
    if (Id == AbnormalStatusId::Fear) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Fear", TEXT("")); return MakeUnique<FFearStatus>(D); }
    if (Id == AbnormalStatusId::ExtremeFear) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_ExtremeFear", TEXT("")); return MakeUnique<FExtremeFearStatus>(); }
    if (Id == AbnormalStatusId::BadLuck) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_BadLuck", TEXT("")); return MakeUnique<FBadLuckStatus>(D); }
    if (Id == AbnormalStatusId::MiningFatigue) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_MiningFatigue", TEXT("")); return MakeUnique<FMiningFatigueStatus>(D); }
    if (Id == AbnormalStatusId::Weakness) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Weakness", TEXT("")); return MakeUnique<FWeaknessStatus>(D); }
    if (Id == AbnormalStatusId::OnFire) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_OnFire", TEXT("")); return MakeUnique<FOnFireStatus>(D); }
    if (Id == AbnormalStatusId::VisionFog) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_VisionFog", TEXT("")); return MakeUnique<FVisionFogStatus>(D); }
    if (Id == AbnormalStatusId::VisionBlack) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_VisionBlack", TEXT("")); return MakeUnique<FVisionBlackStatus>(D); }
    if (Id == AbnormalStatusId::Blind) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Blind", TEXT("")); return MakeUnique<FBlindStatus>(D); }
    if (Id == AbnormalStatusId::Stagger) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Stagger", TEXT("")); return MakeUnique<FStaggerStatus>(D); }
    if (Id == AbnormalStatusId::Wither) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Wither", TEXT("")); return MakeUnique<FWitherStatus>(D); }
    if (Id == AbnormalStatusId::Dust) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Dust", TEXT("")); return MakeUnique<FDustStatus>(D); }
    if (Id == AbnormalStatusId::Rooted) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Rooted", TEXT("")); return MakeUnique<FRootedStatus>(D); }
    if (Id == AbnormalStatusId::Slow) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::MakeStatusById", false, "Id_AbnormalStatusId_Slow", TEXT("")); return MakeUnique<FSlowStatus>(D); }
    return nullptr;
}

void USpellCaster::TrySkillTransfer(ICombatant& Target, bool bSteal, float Chance)
{
    // 目前只有玩家能奪取／複製，對象是 NPC 的技能（技能＝面板組出來的 FSpellArray）
    if (!IsPlayerCaster()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TrySkillTransfer", false, "IsPlayerCaster", TEXT("")); return; }
    ANPCCharacter* Npc = Cast<ANPCCharacter>(Target.AsActor());
    if (!Npc || Npc->Spells.IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TrySkillTransfer", false, "Npc_Npc_Spells_IsEmpty", TEXT("")); return; }
    if (FMath::FRand() >= Chance)
    {
        SC_DIAG(SkillTransfer, Info, TEXT("%s %s 失敗（機率 %.0f%%）"), bSteal ? TEXT("奪取") : TEXT("複製"), *GetNameSafe(Npc), Chance * 100.f);
        return;
    }
    const int32 Pick = FMath::RandRange(0, Npc->Spells.Num() - 1);
    // 放進第一個空欄位（從目前使用中的組開始找）
    for (int32 Gi = 0; Gi < FSpellGroup::MaxGroups; ++Gi)
    {
        const int32 G = (SpellGroups.ActiveGroupIndex + Gi) % FSpellGroup::MaxGroups;
        FSpellLoadout& Loadout = SpellGroups.GetGroup(G);
        for (int32 Si = 0; Si < FSpellLoadout::MaxSlots; ++Si)
        {
            if (!Loadout.IsSlotEmpty(Si)) { SC_EXIT(SpellExit, "USpellCaster::TrySkillTransfer", "Loadout_IsSlotEmpty_Si"); continue; }
            Loadout.SetSlot(Si, Npc->Spells[Pick]);
            SC_DIAG(SkillTransfer, Info, TEXT("%s成功：%s 的技能「%s」放進第 %d 組第 %d 格"), bSteal ? TEXT("奪取") : TEXT("複製"),
                   *GetNameSafe(Npc), *Npc->Spells[Pick].Name, G + 1, Si + 1);
            if (bSteal)
            {
                Npc->Spells.RemoveAt(Pick);
                if (Npc->SpellTemplateIds.IsValidIndex(Pick)) Npc->SpellTemplateIds.RemoveAt(Pick);
            }
            return;
        }
    }
    SC_DIAG(SkillTransfer, Info, TEXT("技能欄位已滿，無法放入 %s 的技能"), *GetNameSafe(Npc));
}

ESkillElementType USpellCaster::PrimaryElementOf(const FSpellMods& M)
{
    return M.bFire ? ESkillElementType::Fire : M.bWater ? ESkillElementType::Water : M.bIce ? ESkillElementType::Ice
         : M.bThunder ? ESkillElementType::Thunder : M.bWind ? ESkillElementType::Wind : M.bLight ? ESkillElementType::Light
         : M.bDark ? ESkillElementType::Dark : M.bPoison ? ESkillElementType::Poison : M.bMetal ? ESkillElementType::Metal
         : M.bWood ? ESkillElementType::Wood : M.bEarth ? ESkillElementType::Earth : ESkillElementType::None;
}

void USpellCaster::StartMark(ICombatant& Target, FName DefineName, const FSpellArray& Spell, float Duration, int32 MaxStacks)
{
    AActor* TA = Target.AsActor();
    if (!TA || !Target.IsAlive()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::StartMark", false, "TA_Target_IsAlive", TEXT("")); return; }
    const TSharedPtr<const FCompiledDefines> Defs = GetDefines(Spell);
    const TArray<FInstruction>* Code = Defs ? Defs->Code.Find(DefineName) : nullptr;
    if (!Code || Code->IsEmpty())
    {
        SC_DIAG(Mark, Warn, TEXT("技能「%s」找不到定義圖騰「%s」（或內容是空的），標記沒有效果"), *Spell.Name, *DefineName.ToString());
        return;
    }
    int32 Same = 0;
    for (const FMarkRun& R : MarkRuns) if (R.Target.Get() == TA && R.Define == DefineName) ++Same;
    if (Same >= FMath::Clamp(MaxStacks, 1, MaxMarkStacksPerTarget)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::StartMark", false, "Same_FMath_Clamp_MaxStacks_1_MaxMarkStacksPerTarget", TEXT("")); return; }
    TUniquePtr<FExecutionContext> Ctx = BuildContext(Spell, *Code);
    if (!Ctx) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::StartMark", false, "Ctx", TEXT("")); return; }
    const FName Tag(*FString::Printf(TEXT("mark_%d"), ++MarkSerial));
    Ctx->OwnerTag = Tag;
    Ctx->DefineDepth = 1;
    Ctx->FixedOrigin = GridToVec(Target.GetPosition());   // 之後每幀跟著目標（TickMarks）
    Runner.Submit(MoveTemp(Ctx), 0.f);
    FMarkRun Run; Run.Tag = Tag; Run.Target = TA; Run.Define = DefineName; Run.TimeLeft = Duration > 0.f ? Duration : -1.f;
    MarkRuns.Add(Run);
    UEffectPlayer::PlayAttached(TA, FName(EffectId::Mark), TA->GetRootComponent());   // 特效：目標身上的標記符號（2027-01-02；標記壽命內不重播）
}

bool USpellCaster::RunDefineForEvent(const FSpellArray& Spell, FName DefineName, ICombatant& EventEntity)
{
    AActor* EA = EventEntity.AsActor();
    if (!EA || !EventEntity.IsAlive()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::RunDefineForEvent", false, "EA_EventEntity_IsAlive", TEXT("")); return false; }
    const TSharedPtr<const FCompiledDefines> Defs = GetDefines(Spell);
    const TArray<FInstruction>* Code = Defs ? Defs->Code.Find(DefineName) : nullptr;
    if (!Code || Code->IsEmpty())
    {
        SC_DIAG(Zone, Warn, TEXT("技能「%s」找不到定義圖騰「%s」（或內容是空的），領域事件沒有效果"), *Spell.Name, *DefineName.ToString());
        return false;
    }
    TUniquePtr<FExecutionContext> Ctx = BuildContext(Spell, *Code);
    if (!Ctx) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::RunDefineForEvent", false, "Ctx", TEXT("")); return false; }
    Ctx->OwnerTag = FName(*FString::Printf(TEXT("zone_ev_%d"), ++ZoneEventSerial));
    Ctx->DefineDepth = 1;
    const FVector Pos = GridToVec(EventEntity.GetPosition());
    Ctx->FixedOrigin = Pos;
    Ctx->CurrentIterEntity = FEntityInfo{ EventEntity.AsElementalTarget()->GetEntityId(), Pos, EventEntity.GetHp(), EventEntity.GetMaxHp(),
                                          EventEntity.GetEntityMp(), EventEntity.GetEntityMaxMp() };
    Runner.Submit(MoveTemp(Ctx), 0.f);
    return true;
}

bool USpellCaster::PayZoneUpkeep(float Mp)
{
    ISpellCasterHost* Host = GetHost();
    if (!Host || Host->HostCannotUseMana()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::PayZoneUpkeep", false, "Host_Host_HostCannotUseMana", TEXT("")); return false; }
    return Host->HostTryConsumeMana(TMap<FName, float>(), Mp);
}

void USpellCaster::ExecuteZone(const FSpellSlot& Slot, FGridPos Origin)
{
    // 領域是容器：設定來自領域修飾（沒放就用預設），效果是動作上選的定義圖騰（名稱存在 act_zone 刻印的 ChantText）。
    // 生效後是世界規則，不進連鎖；放領域這一步已經走過宣告窗口、連鎖與技能無效化。
    UZoneSubsystem* Zones = UZoneSubsystem::Get(this);
    ISpellCasterHost* Host = GetHost();
    if (!Zones || !Host || !CurrentCastSpell.IsValid()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteZone", false, "Zones_Host_CurrentCastSpell_IsValid", TEXT("")); return; }
    FName Define;
    for (const FEngraveData& E : Slot.LocalEngravings)
        if (E.EngraveId == FName(TEXT("act_zone")) && !E.ChantText.IsEmpty()) Define = FName(*E.ChantText);
    const FZoneConfig Cfg = FZoneConfig::FromEngravings(Slot.LocalEngravings);
    AActor* Anchor = nullptr;
    if (Cfg.Anchor == EZoneAnchor::Target)
    {
        UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
        if (ICombatant* T = Reg ? Reg->FindAnyAt(Origin, &Host->HostCombatant()) : nullptr) Anchor = T->AsActor();
    }
    FGridPos Center = Origin;
    if (Cfg.Anchor == EZoneAnchor::Caster) Center = Host->HostCombatant().GetPosition();
    Zones->SpawnOrToggle(this, CurrentCastSpell, Define, Cfg, Center, Anchor, ChainPriorityOf(*CurrentCastSpell), SpellManaPrio(*CurrentCastSpell));
}

void USpellCaster::ExecuteZoneDispel(const FSpellSlot& Slot)
{
    UZoneSubsystem* Zones = UZoneSubsystem::Get(this);
    ICombatant* Me = GetHostCombatant();
    if (!Zones || !Me) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteZoneDispel", false, "Zones_Me", TEXT("")); return; }
    // 多個 MP 類型混用的技能，判定時取最高層（2026-12-28 你定案）
    const int32 N = Zones->DispelAt(*Me, CurrentCastSpell.IsValid() ? SpellManaPrio(*CurrentCastSpell) : FManaPriority::Of(Slot.ManaTypeKey));
    SC_DIAG(Zone, Info, TEXT("解除領域：破除了 %d 個（MP 類型優先級不夠的不會破除）"), N);
}

void USpellCaster::StartProjectileDefine(ASpellProjectile* Proj, FName Define, TSharedPtr<const FSpellArray> Spell)
{
    if (!Proj || Define.IsNone() || !Spell.IsValid() || !ProjectileSplit::CanRunDefine(Proj->Generation)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::StartProjectileDefine", false, "Proj_Define_IsNone_Spell_IsValid_ProjectileSplit_CanRunD", TEXT("")); return; }
    const TSharedPtr<const FCompiledDefines> Defs = GetDefines(*Spell);
    const TArray<FInstruction>* Code = Defs ? Defs->Code.Find(Define) : nullptr;
    if (!Code || Code->IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::StartProjectileDefine", false, "Code_Code_IsEmpty", TEXT("")); return; }
    TUniquePtr<FExecutionContext> Ctx = BuildContext(*Spell, *Code);
    if (!Ctx) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::StartProjectileDefine", false, "Ctx", TEXT("")); return; }
    const FName Tag(*FString::Printf(TEXT("proj_%d"), ++ProjSerial));
    Ctx->OwnerTag = Tag;
    Ctx->DefineDepth = 1;
    Ctx->FixedOrigin = Proj->GetActorLocation();
    Ctx->InstanceVars.Add(FName(TEXT("__generation")), float(Proj->Generation));   // 運算刻印〔目前世代〕讀這個變數
    Runner.Submit(MoveTemp(Ctx), 0.f);
    FProjRun Run; Run.Tag = Tag; Run.Proj = Proj; Run.Define = Define; Run.Spell = Spell;
    ProjRuns.Add(Run);
    TWeakObjectPtr<USpellCaster> WeakSelf(this);
    Proj->OnEnded = [WeakSelf, Tag](ICombatant* Hit, FGridPos Pos) { if (USpellCaster* S = WeakSelf.Get()) S->OnProjectileEnded(Tag, Hit, Pos); };
}

void USpellCaster::OnProjectileEnded(FName Tag, ICombatant* Hit, FGridPos Pos)
{
    for (FProjRun& R : ProjRuns)
    {
        if (R.Tag != Tag) { SC_EXIT(SpellExit, "USpellCaster::OnProjectileEnded", "R_Tag_Tag"); continue; }
        R.bEnded = true;
        FExecutionContext* Ctx = Runner.FindByTag(Tag);
        if (!Ctx || Ctx->State != EExecutionState::Waiting) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::OnProjectileEnded", false, "Ctx_Ctx_State_EExecutionState_Waiting", TEXT("")); return; }
        Ctx->FixedOrigin = GridToVec(Pos);
        if (Hit && Hit->IsAlive() && Hit->AsElementalTarget())
        {
            const FVector P = GridToVec(Hit->GetPosition());
            Ctx->CurrentIterEntity = FEntityInfo{ Hit->AsElementalTarget()->GetEntityId(), P, Hit->GetHp(), Hit->GetMaxHp(), Hit->GetEntityMp(), Hit->GetEntityMaxMp() };
        }
        Ctx->WaitRemaining = 0.f;   // 〔等待命中〕結束，定義圖騰繼續往下做命中後的效果
        return;
    }
}

bool USpellCaster::HandleProjectileOp(FName Name, FExecutionContext& Caller)
{
    const FString S = Name.ToString();
    if (!S.StartsWith(TEXT("__proj_"))) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::HandleProjectileOp", false, "S_StartsWith_TEXT___proj", TEXT("")); return false; }
    if (S == TEXT("__proj_wait_hit"))
    {
        Caller.State = EExecutionState::Waiting;
        Caller.WaitRemaining = 1.0e9f;   // 命中／落地時由 OnProjectileEnded 歸零
        Caller.PC = FMath::Max(0, Caller.PC - 1);   // InvokeTotem 已經 ++PC；Waiting 醒來時引擎會再 ++PC，先退一格才不會跳過下一條指令
        SC_EXIT(SpellExit, "USpellCaster::HandleProjectileOp", "S_TEXT");
        return true;
    }
    if (S.StartsWith(TEXT("__proj_split:")))
    {
        const int32 N = FCString::Atoi(*S.Mid(13));
        for (const FProjRun& R : ProjRuns)
        {
            if (R.Tag != Caller.OwnerTag) { SC_EXIT(SpellExit, "USpellCaster::HandleProjectileOp", "R_Tag_Caller_OwnerTag"); continue; }
            ASpellProjectile* Parent = R.Proj.Get();
            if (!Parent) { SC_EXIT(SpellExit, "USpellCaster::HandleProjectileOp", "Parent"); break; }
            const FName Define = R.Define; const TSharedPtr<const FSpellArray> Spell = R.Spell;
            const TArray<ASpellProjectile*> Kids = Parent->SplitInto(N);   // 原投射物消失
            for (ASpellProjectile* K : Kids) StartProjectileDefine(K, Define, Spell);   // 產物重新執行同一個定義圖騰，世代＋1（到上限不再執行）
            break;
        }
        Caller.State = EExecutionState::Completed;   // 原投射物沒了，它的這串結束
        SC_EXIT(SpellExit, "USpellCaster::HandleProjectileOp", "S_StartsWith_TEXT");
        return true;
    }
    // 路徑變換／相位躍遷／加速：作用在這串定義圖騰所屬的投射物
    ASpellProjectile* Mine = nullptr;
    for (const FProjRun& R : ProjRuns) if (R.Tag == Caller.OwnerTag) { Mine = R.Proj.Get(); break; }
    if (!Mine) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::HandleProjectileOp", false, "Mine", TEXT("")); return true; }
    if (S.StartsWith(TEXT("__proj_rotate:")))
    {
        TArray<FString> P; S.Mid(14).ParseIntoArray(P, TEXT(":"));
        if (P.Num() >= 2 && P[0].Len() > 0) Mine->RotateDir(P[0][0], FCString::Atof(*P[1]));
    }
    else if (S.StartsWith(TEXT("__proj_phase:"))) Mine->PhaseJump(FCString::Atof(*S.Mid(13)));
    else if (S.StartsWith(TEXT("__proj_accel:"))) Mine->ApplySpeedPercent(FCString::Atof(*S.Mid(13)));
    return true;
}

void USpellCaster::TickProjectileRuns()
{
    for (int32 i = ProjRuns.Num() - 1; i >= 0; --i)
    {
        FExecutionContext* Ctx = Runner.FindByTag(ProjRuns[i].Tag);
        if (!Ctx) { SC_EXIT(SpellExit, "USpellCaster::TickProjectileRuns", "Ctx"); ProjRuns.RemoveAt(i); continue; }
        if (ASpellProjectile* P = ProjRuns[i].Proj.Get())
        {
            Ctx->FixedOrigin = P->GetActorLocation();   // 跟著投射物
            SC_EXIT(SpellExit, "USpellCaster::TickProjectileRuns", "ASpellProjectile_P_ProjRuns_i_Proj_Get");
            continue;
        }
        // 投射物沒了（飛到射程盡頭、被偏折消除…）：還在等命中的、或已沒有投射物可以操作的定義圖騰直接結束
        if (!ProjRuns[i].bEnded || Ctx->State != EExecutionState::Waiting)
        {
            if (!ProjRuns[i].bEnded) { Runner.PruneByTag(ProjRuns[i].Tag, false); ProjRuns.RemoveAt(i); }
        }
    }
}

bool USpellCaster::HasMarkOn(const AActor* Target, FName DefineName, int32* OutStacks) const
{
    int32 N = 0;
    for (const FMarkRun& R : MarkRuns)
        if (R.Target.Get() == Target && (DefineName.IsNone() || R.Define == DefineName)) ++N;
    if (OutStacks) *OutStacks = N;
    return N > 0;
}

bool USpellCaster::CurrentSpellUsesMana(FName Key) const
{
    if (!CurrentCastSpell.IsValid()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::CurrentSpellUsesMana", false, "CurrentCastSpell_IsValid", TEXT("")); return false; }
    const TSet<FName> Used = CurrentCastSpell->GetUsedManaTypes();
    return Key.IsNone() ? Used.Num() > 0 : Used.Contains(Key);
}

void USpellCaster::TickMarks()
{
    if (MarkRuns.IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::TickMarks", false, "MarkRuns_IsEmpty", TEXT("")); return; }
    UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    for (int32 i = MarkRuns.Num() - 1; i >= 0; --i)
    {
        FExecutionContext* Ctx = Runner.FindByTag(MarkRuns[i].Tag);
        if (!Ctx) { SC_EXIT(SpellExit, "USpellCaster::TickMarks", "Ctx"); MarkRuns.RemoveAt(i); continue; }
        AActor* A = MarkRuns[i].Target.Get();
        ICombatant* T = (Reg && A) ? Reg->FindByActor(A) : nullptr;
        if (!T || !T->IsAlive()) { SC_EXIT(SpellExit, "USpellCaster::TickMarks", "T_T_IsAlive"); Runner.PruneByTag(MarkRuns[i].Tag, false); MarkRuns.RemoveAt(i); continue; }
        if (MarkRuns[i].TimeLeft >= 0.f)
        {
            MarkRuns[i].TimeLeft -= GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
            if (MarkRuns[i].TimeLeft <= 0.f) { SC_EXIT(SpellExit, "USpellCaster::TickMarks", "MarkRuns_i_TimeLeft_0_f"); Runner.PruneByTag(MarkRuns[i].Tag, false); MarkRuns.RemoveAt(i); continue; }
        }
        Ctx->FixedOrigin = GridToVec(T->GetPosition());   // 跟著目標移動
    }
}

void USpellCaster::ApplyHeal(FName Kind, float Amount)
{
    ISpellCasterHost* Host = GetHost();
    if (!Host) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ApplyHeal", false, "Host", TEXT("")); return; }
    FString Mode, Res;
    if (!Kind.ToString().Split(TEXT("_"), &Mode, &Res)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ApplyHeal", false, "Kind_ToString_Split_TEXT___Mode_Res", TEXT("")); return; }
    float Cur = 0.f, Max = 0.f;
    if      (Res == TEXT("hp")) { Cur = Host->HostCombatant().GetHp(); Max = Host->HostCombatant().GetMaxHp(); }
    else if (Res == TEXT("mp")) { Cur = Host->HostGetMp();             Max = Host->HostGetMaxMp(); }
    else if (Res == TEXT("sp")) { Cur = Host->HostGetStamina();        Max = Host->HostGetMaxStamina(); }
    else return;
    float Heal = 0.f;
    if      (Mode == TEXT("max"))   Heal = Max * FMath::Clamp(Amount, 0.f, 100.f) / 100.f;
    else if (Mode == TEXT("lost"))  Heal = FMath::Max(0.f, Max - Cur) * FMath::Clamp(Amount, 0.f, 100.f) / 100.f;
    else if (Mode == TEXT("fixed")) Heal = FMath::Max(0.f, Amount);
    else return;
    if (Heal <= 0.f) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ApplyHeal", false, "Heal_0_f", TEXT("")); return; }
    if      (Res == TEXT("hp")) Host->HostCombatant().RestoreHp(Heal);   // 內傷、飢餓的回血懲罰由 RestoreHp 自己處理
    else if (Res == TEXT("mp")) Host->HostRefundMana(Heal);
    else                        Host->HostRestoreStamina(Heal);
}

void USpellCaster::ScheduleHot(const FSpellMods::FHeal& H, float Duration, float Interval)
{
    UPhenomenonSubsystem* Ph = UPhenomenonSubsystem::Get(this);
    if (!Ph || Interval <= 0.f) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ScheduleHot", false, "Ph_Interval_0_f", TEXT("")); return; }
    if (Duration <= 0.f) Duration = 5.f;   // 沒填持續時間：預設 5 秒【我補的】
    const int32 Ticks = FMath::Max(1, FMath::FloorToInt(Duration / Interval));
    TWeakObjectPtr<USpellCaster> WeakSelf(this);
    for (int32 i = 1; i <= Ticks; ++i)
        Ph->ScheduleAfter(Interval * i, [WeakSelf, H]() { if (USpellCaster* S = WeakSelf.Get()) S->ApplyHeal(H.Kind, H.Amount); });
}

void USpellCaster::ApplyOnHitEffects(ICombatant& Target, const FSpellMods& M)
{
    // 附加狀態選單：這裡只負責「命中時呼叫該異常狀態」，狀態本身的效果由 USpecialStatusComponent／各 FAbnormalStatusEffect 實作。
    // 持續時間／機率／強度都取自刻印效果值（設定集：暈眩、結凍＝持續時間；燒傷、流血＝強度；石化、恐懼、麻痺、即死＝機率）。
    if (!Target.IsAlive()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ApplyOnHitEffects", false, "Target_IsAlive", TEXT("")); return; }
    // 附加標記：命中的當下開始執行選定的定義圖騰，附在目標身上
    for (const FName& Def : M.Marks)
    {
        const TSharedPtr<const FSpellArray> Owner = M.OwnerSpell.IsValid() ? M.OwnerSpell : TSharedPtr<const FSpellArray>(CurrentCastSpell);
        if (Owner.IsValid()) StartMark(Target, Def, *Owner, M.MarkDuration, M.MarkStacks);
    }
    // 容器事件（投射物命中、範圍衝擊爆發）：對被命中的對象執行動作上選的定義圖騰
    if (!M.HitDefine.IsNone())
    {
        const TSharedPtr<const FSpellArray> Owner = M.OwnerSpell.IsValid() ? M.OwnerSpell : TSharedPtr<const FSpellArray>(CurrentCastSpell);
        if (Owner.IsValid()) RunDefineForEvent(*Owner, M.HitDefine, Target);
    }
    // 打斷：對方正在放的技能（含宣告型的宣告、詠唱）被打斷；「不可打斷」的施放中技能擋得住（NotifyInterrupted 在對方下一次 Tick 才判斷）
    if (M.bInterrupt && Target.AsActor())
        if (USpellCaster* TargetCaster = Target.AsActor()->FindComponentByClass<USpellCaster>())
            TargetCaster->NotifyInterrupted();
    if (USpecialStatusComponent* SS = Target.GetSpecialStatusComp())
    {
        IElementalTarget* ET = Target.AsElementalTarget();
        // 持續秒數：附加時有設〔附加狀態持續時間〕就用，沒設用各狀態自己的預設（暈眩、結凍沿用刻印效果值當秒數）
        auto Dur = [&M](const TCHAR* Opt, float Fallback) { const float* T = M.StatusTime.Find(FName(Opt)); return T ? *T : Fallback; };
        auto Has = [&M](const TCHAR* Opt) { return M.StatusTime.Contains(FName(Opt)); };
        if (M.StunDur   > 0.f) SS->ApplyStatus(MakeUnique<FDizzyStatus>(Dur(TEXT("Stun"), M.StunDur)), ET);
        if (M.FreezeDur > 0.f) SS->ApplyStatus(MakeUnique<FFrozenStatus>(Dur(TEXT("Frozen"), M.FreezeDur)), ET);
        for (const TPair<FName, float>& St : M.Statuses)
        {
            const FName Id = St.Key;
            const float V  = St.Value;
            const bool bRoll = FMath::FRand() < FMath::Clamp(V, 0.f, 1.f);
            // 燒傷、流血、減速：層數＝刻印效果值（1～10），持續時間用狀態預設或〔附加狀態持續時間〕
            const int32 Layers = FMath::Clamp(FMath::RoundToInt(V), 1, 10);
            if      (Id == "red_burn")       { for (int32 L = 0; L < Layers; ++L) SS->ApplyStatus(Has(TEXT("Burn"))  ? MakeUnique<FBurnStatus>(Dur(TEXT("Burn"), 3.f))   : MakeUnique<FBurnStatus>(), ET); }
            else if (Id == "red_bleed")      { for (int32 L = 0; L < Layers; ++L) SS->ApplyStatus(Has(TEXT("Bleed")) ? MakeUnique<FBleedStatus>(Dur(TEXT("Bleed"), 3.f)) : MakeUnique<FBleedStatus>(), ET); }
            else if (Id == "red_slow")       { for (int32 L = 0; L < Layers; ++L) SS->ApplyStatus(MakeUnique<FSlowStatus>(Dur(TEXT("Slow"), 5.f)), ET); }
            else if (Id == "red_petrify" && bRoll)   SS->ApplyStatus(Has(TEXT("Petrify"))   ? MakeUnique<FPetrificationStatus>(Dur(TEXT("Petrify"), 3.f)) : MakeUnique<FPetrificationStatus>(), ET);
            else if (Id == "red_fear" && bRoll)      SS->ApplyStatus(Has(TEXT("Fear"))      ? MakeUnique<FFearStatus>(Dur(TEXT("Fear"), 3.f))           : MakeUnique<FFearStatus>(), ET);
            else if (Id == "red_paralyze" && bRoll)  SS->ApplyStatus(Has(TEXT("Paralysis")) ? MakeUnique<FParalysisStatus>(Dur(TEXT("Paralysis"), 3.f))   : MakeUnique<FParalysisStatus>(), ET);
            else if (Id == "red_instakill" && bRoll) SS->ApplyStatus(MakeUnique<FInstantDeathStatus>(), ET);
        }
    }
    // 霸體、無敵：施法者自己得到（持續時間＝〔附加狀態持續時間〕，沒設用刻印效果值，至少 1 秒）
    for (const TPair<FName, float>& St : M.Statuses)
        if (St.Key == "green_super_armor" || St.Key == "green_invincible")
            if (ISpellCasterHost* Host = GetHost())
                if (USpecialStatusComponent* Own = Host->HostCombatant().GetSpecialStatusComp())
                {
                    const bool bArmor = (St.Key == "green_super_armor");
                    const float* T = M.StatusTime.Find(FName(bArmor ? TEXT("SuperArmor") : TEXT("Invincible")));
                    const float D = T ? *T : FMath::Max(1.f, St.Value);
                    if (bArmor) Own->ApplyStatus(MakeUnique<FSuperarmorStatus>(D), Host->HostCombatant().AsElementalTarget());
                    else        Own->ApplyStatus(MakeUnique<FInvincibleStatus>(D), Host->HostCombatant().AsElementalTarget());
                }
    // 技能奪取／複製
    for (const FSpellMods::FSkillTransfer& T : M.SkillTransfers)
        TrySkillTransfer(Target, T.bSteal, T.Chance);
    // 法則：命中時呼叫法則效果。法則本身還沒實作，先留呼叫點與記錄（世界觀相關・之後會調整）
    for (const FName& Law : M.Laws)
        SC_DIAG(SpellCaster, Detail, TEXT("附加法則 %s 命中 %s：法則效果尚未實作"), *Law.ToString(), *GetNameSafe(Target.AsActor()));
}

void USpellCaster::DealModdedDamage(ICombatant& Target, float Dmg, ESkillElementType Elem, FName ManaKey,
                                    const FDamageHitLocation& Hit, const FSpellMods& M)
{
    // 星恩／魔神夜（2027-01-01）：只給玩家自己施放的技能——戰意高昂 +攻擊；背叛之夜 +毒系傷害
    if (CelestialFx::IsLocalPlayer(GetOwner()))
    {
        Dmg *= CelestialFx::Mul(this, TEXT("attack"));
        if (Elem == ESkillElementType::Poison) Dmg *= CelestialFx::Mul(this, TEXT("poison_dmg"));
    }
    // 節拍加成（2027-01-01）：依施法者目前的連續準拍數加成（沒有這個刻印＝不動）
    if (M.BeatBonusPct > 0.f)
        if (ISpellCasterHost* BHost = GetHost())
            if (UWorld* BW = GetWorld()) if (UGameInstance* BGI = BW->GetGameInstance()) if (const UCombatStateSubsystem* Cs = BGI->GetSubsystem<UCombatStateSubsystem>())
                if (const IElementalTarget* BT = BHost->HostCombatant().AsElementalTarget())
                    if (const Combo::FComboTracker* Trk = Cs->FindCombo(BT->GetEntityId()))
                        Dmg *= 1.f + M.BeatBonusPct / 100.f * float(FMath::Min(Trk->BeatStreakAt(Cs->ComboNow(), M.BeatBpm, M.BeatTol), M.BeatCap));
    // 情緒的被動修飾（2026-12-31）：施法者目前情緒對技能傷害的倍率（憤怒 +10%、畏縮 −10%…）；第一批只接攻擊倍率，其餘修飾（防禦、移速、命中等）待接
    if (AActor* Own = GetOwner())
        if (const UEmotionComponent* Em = Own->FindComponentByClass<UEmotionComponent>())
            Dmg *= Em->GetModifiers().AttackMul;
    // 反射攻擊（戰技）：打到有這個增益的目標，傷害與效果直接改打攻擊者（自己）；不會連環反彈
    if (bInTechnique && !bReflectingTechnique)
        if (USpecialStatusComponent* TS = Target.GetSpecialStatusComp())
            if (TS->bReflectsTechniques)
                if (ICombatant* Me = GetHostCombatant())
                    if (Me != &Target)
                    {
                        bReflectingTechnique = true;
                        DealModdedDamage(*Me, Dmg, Elem, ManaKey, Hit, M);
                        bReflectingTechnique = false;
                        SC_EXIT(SpellExit, "USpellCaster::DealModdedDamage", "Me_Target");
                        return;
                    }
    FSpellDamageMods DM = M.ToDamageMods();
    if (AActor* EO = GetOwner()) DM.CritRateBonus += EmotionHooks::Mods(EO).CritAdd;   // 情緒的暴擊修飾（狂喜、淡定自信）
    const int32 Segs = FMath::Max(1, M.Segments);
    const float SegDmg = Dmg / (float)Segs;    // 多段攻擊：攻擊力均分；每段各自走完整傷害管線（命中、暴擊分開判定）
    TWeakObjectPtr<USpellCaster> WeakSelf(this);
    TWeakObjectPtr<AActor> WeakTarget(Target.AsActor());

    // 之後才發生的傷害（後面幾段、持續傷害的每一跳）：用弱引用重新找目標，目標沒了或死了就停
    auto DealLater = [WeakSelf, WeakTarget, Elem, ManaKey, Hit, DM](float D)
    {
        USpellCaster* Self = WeakSelf.Get();
        AActor* A = WeakTarget.Get();
        UWorld* W = Self ? Self->GetWorld() : nullptr;
        UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
        ICombatant* T = (Reg && A) ? Reg->FindByActor(A) : nullptr;
        if (!T || !T->IsAlive()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::DealModdedDamage", false, "T_T_IsAlive", TEXT("")); return; }
        FCombatResolver::DealSpellDamage(*T, D, Elem, ManaKey, Self->GetHostCombatant(), &Hit, &DM);
    };

    // 第一段立刻打（沿用呼叫端手上的目標），固定傷害與真實傷害只算一次、跟第一段一起
    FCombatResolver::DealSpellDamage(Target, SegDmg, Elem, ManaKey, GetHostCombatant(), &Hit, &DM);
    if (M.FixedDmg > 0.f) FCombatResolver::DealFixedDamage(Target, M.FixedDmg, Elem, GetHostCombatant(), &DM);
    if (M.TrueDmg  > 0.f) FCombatResolver::DealTrueDamage(Target, M.TrueDmg);
    ApplyOnHitEffects(Target, M);

    UPhenomenonSubsystem* Ph = UPhenomenonSubsystem::Get(this);
    if (!Ph) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::DealModdedDamage", false, "Ph", TEXT("")); return; }
    constexpr float SegmentGapSec = 0.1f;   // 【我補的】格鬥遊戲的連打節奏，待確認
    for (int32 i = 1; i < Segs; ++i)
        Ph->ScheduleAfter(SegmentGapSec * i, [DealLater, SegDmg]() { DealLater(SegDmg); });

    // 連續傷害（白）：每跳傷害＝本次傷害 × 強度（每秒比例，預設 20%）× 間隔秒數；每跳走傷害管線（吃防禦與抗性）。
    // 間隔、強度、持續秒數都由玩家調（間隔與強度是選單，持續秒數是點數）
    if (M.DotDuration > 0.f && M.DotInterval > 0.f)
    {
        const int32 Ticks = FMath::Max(1, FMath::FloorToInt(M.DotDuration / M.DotInterval));
        const float TickDmg = Dmg * M.ChainPower * M.DotInterval;
        for (int32 i = 1; i <= Ticks; ++i)
            Ph->ScheduleAfter(M.DotInterval * i, [DealLater, TickDmg]() { DealLater(TickDmg); });
    }
    // 持續傷害（紅）：每隔 RedDotInterval 秒一跳固定傷害（不吃防禦減傷、吃抗性），持續 RedDotDuration 秒；每跳數字由點數決定
    if (M.RedDotDuration > 0.f && M.RedDotTick > 0.f)
    {
        const int32 Ticks = FMath::Max(1, FMath::FloorToInt(M.RedDotDuration / M.RedDotInterval));
        const float Tick = M.RedDotTick;
        for (int32 i = 1; i <= Ticks; ++i)
            Ph->ScheduleAfter(M.RedDotInterval * i, [WeakSelf, WeakTarget, Elem, DM, Tick]()
            {
                USpellCaster* Self = WeakSelf.Get();
                AActor* A = WeakTarget.Get();
                UWorld* W = Self ? Self->GetWorld() : nullptr;
                UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
                ICombatant* T = (Reg && A) ? Reg->FindByActor(A) : nullptr;
                if (!T || !T->IsAlive()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::DealModdedDamage", false, "T_T_IsAlive", TEXT("")); return; }
                FCombatResolver::DealFixedDamage(*T, Tick, Elem, Self->GetHostCombatant(), &DM);
            });
    }
}

void USpellCaster::SpawnEffectTiles(AVoxelWorldActor* VW, FName EffectType,
                                     FGridPos Pos, int32 Radius)
{
    if (!VW) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::SpawnEffectTiles", false, "VW", TEXT("")); return; }
    FTileWorld3D* TW = VW->GetTileWorld();
    if (!TW) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::SpawnEffectTiles", false, "TW", TEXT("")); return; }
    const bool bFire = (EffectType == "fire");
    for (int32 dx = -Radius; dx <= Radius; ++dx)
    for (int32 dy = -Radius; dy <= Radius; ++dy)
    for (int32 dz = -Radius; dz <= Radius; ++dz)
    {
        if (dx*dx + dy*dy + dz*dz > Radius*Radius) { SC_EXIT(SpellExit, "USpellCaster::SpawnEffectTiles", "dx_dx_dy_dy_dz_dz_Radius_Radius"); continue; }
        int32 tx = Pos.X+dx, ty = Pos.Y+dy, tz = Pos.Z+dz;
        if (!TW->InBounds(tx, ty, tz)) { SC_EXIT(SpellExit, "USpellCaster::SpawnEffectTiles", "TW_InBounds_tx_ty_tz"); continue; }
        if (TW->GetTile(tx, ty, tz) != EMaterialType::Air) { SC_EXIT(SpellExit, "USpellCaster::SpawnEffectTiles", "TW_GetTile_tx_ty_tz_EMaterialType_Air"); continue; }
        if (bFire) TW->SetFire(tx, ty, tz);
        else       TW->SetTile(tx, ty, tz, EMaterialType::Water);
    }
}

void USpellCaster::ApplyGlobalEngravings(const FSpellArray& Spell)
{
    ISpellCasterHost* Host = GetHost();
    if (!Host) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ApplyGlobalEngravings", false, "Host", TEXT("")); return; }
    for (const FEngraveData& E : Spell.GlobalEngravings)
    {
        if (E.EngraveId == "green_death_replace")
            Host->HostActionBus().RegisterFilter("DeathGuard", "Once", true, 0.f, 0.f);
        else if (E.EngraveId == "green_invincible")
            Host->HostActionBus().RegisterFilter("DamageShield", "Cancel", false,
                                            FMath::Max(0.f, E.CalculateEffect()), 0.f);
    }
}

void USpellCaster::ApplyModsToNearbyEnemies(const FSpellMods& Mods, FGridPos Origin,
                                              AVoxelWorldActor* VW, bool bDealDamage, FName ManaKey, const FTechHitShape* Shape)
{
    // HP 代價是施法者自損換效果（對應 Godot SpellCaster.cs:445 player.TakeDamage(m.HpCost)，
    // "yellow_hp_cost" 刻印的 DisplayName 即「HP代價」），不是對敵人造成傷害。
    // 2026-06-19 稽核發現先前語意寫反：對敵人造成免費額外傷害，現修正套用對象為施法者。
    if (Mods.HpCost > 0.f && !(Shape && Shape->bNoSelfCost))
        if (ISpellCasterHost* Host = GetHost())
            Host->HostTakeSelfDamage(Mods.HpCost);

    // S-7: 半徑依 DmgBonus 刻印動態計算（對應 Godot SpellCaster.cs:684 4+dmgBonus*3）
    const float NearbyR = WorldScale::Units(4.f + Mods.DmgBonus * 3.f);   // 格（原本當 tile）

    ISpellCasterHost* NearbyHost = GetHost();
    UCombatantRegistrySubsystem* NearbyReg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    if (IsPlayerCaster())
    {
        int32 Hostile = 0, InRange = 0; float Nearest = -1.f;
        if (NearbyHost && NearbyReg)
            for (ICombatant* E : NearbyReg->GetAllHostileTo(NearbyHost->HostCombatant()))
            {
                if (!E || !E->IsAlive()) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "E_E_IsAlive"); continue; }
                ++Hostile;
                const FGridPos P = E->GetPosition();
                const float D = FMath::Sqrt((float)((P.X-Origin.X)*(P.X-Origin.X)+(P.Z-Origin.Z)*(P.Z-Origin.Z)));
                if (Nearest < 0.f || D < Nearest) Nearest = D;
                if (D <= NearbyR) ++InRange;
            }
        SC_DIAG(CastDiag, Info, TEXT("技能傷害判定：中心 tile=(%d,%d,%d) 半徑=%.0f tile（%.1f 格）｜活著的敵對=%d 在半徑內=%d 最近距離=%.1f 格｜host=%d registry=%d"),
               Origin.X, Origin.Y, Origin.Z, NearbyR, NearbyR / (float)FMath::Max(1, WorldScale::GrainCurrent),
               Hostile, InRange, Nearest < 0.f ? -1.f : Nearest / (float)FMath::Max(1, WorldScale::GrainCurrent), NearbyHost ? 1 : 0, NearbyReg ? 1 : 0);
    }
    if (!NearbyHost || !NearbyReg) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", false, "NearbyHost_NearbyReg", TEXT("")); return; }
    for (ICombatant* Enemy : NearbyReg->GetAllHostileTo(NearbyHost->HostCombatant()))
    {
        if (!Enemy || !Enemy->IsAlive()) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "Enemy_Enemy_IsAlive"); continue; }
        FGridPos EP = Enemy->GetPosition();
        float Dist = FMath::Sqrt((float)((EP.X-Origin.X)*(EP.X-Origin.X)
                                        +(EP.Z-Origin.Z)*(EP.Z-Origin.Z)));
        if (Shape && Shape->bActive)
        {
            // 戰技施放形式的形狀判定（圓／扇形／矩形），取代預設的固定半徑
            const float Rx = float(EP.X) - Shape->CenterX, Rz = float(EP.Z) - Shape->CenterZ;
            if (Shape->PathTiles.Num() >= 2) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "Shape_PathTiles_Num_2"); if (PathStroke::DistanceToPolyline(Shape->PathTiles, FVector2D(float(EP.X), float(EP.Z))) > Shape->PathRadius) continue; }
            else if (Shape->bCircle) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "Shape_bCircle"); if (FMath::Sqrt(Rx * Rx + Rz * Rz) > Shape->LengthTiles) continue; }
            else
            {
                const float Along = Rx * Shape->DirX + Rz * Shape->DirZ;
                const float Side  = FMath::Abs(-Rx * Shape->DirZ + Rz * Shape->DirX);
                if (Shape->WidthTiles > 0.f) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "Shape_WidthTiles_0_f"); if (Along < 0.f || Along > Shape->LengthTiles || Side > Shape->WidthTiles * 0.5f) continue; }
                else
                {
                    const float D = FMath::Sqrt(Rx * Rx + Rz * Rz);
                    if (D > Shape->LengthTiles) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "D_Shape_LengthTiles"); continue; }
                    if (D > 1.f && FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Along / D, -1.f, 1.f))) > Shape->ArcDeg * 0.5f) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "D_1_f_FMath_RadiansToDegrees_FMath_Acos_FMath_Clamp_Alon"); continue; }
                }
            }
        }
        else if (Dist > NearbyR) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "Dist_NearbyR"); continue; }

        // B-17 修正：逐格碰撞檢測（對應 Godot SpellCaster.cs:695-715）
        // 原版整體 SetActorLocation 無視牆壁，現改為每格確認為空氣才移動
        FTileWorld3D* TW_Mods = VW ? VW->GetTileWorld() : nullptr;
        if (Mods.PushDist > 0.f)
        {
            int32 DX = (EP.X > Origin.X) ? 1 : ((EP.X < Origin.X) ? -1 : 0);
            int32 DZ = (EP.Z > Origin.Z) ? 1 : ((EP.Z < Origin.Z) ? -1 : 0);
            if (DX == 0 && DZ == 0) DX = 1;  // 對應 Godot：if (dx == 0 && dz == 0) dx = 1
            FGridPos EPos = EP;
            for (int32 S = 0; S < WorldScale::UnitsI(Mods.PushDist); ++S)
            {
                FGridPos Nxt(EPos.X + DX, EPos.Y, EPos.Z + DZ);
                if (TW_Mods && TW_Mods->GetTile(Nxt.X, Nxt.Y, Nxt.Z) != EMaterialType::Air) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "TW_Mods_TW_Mods_GetTile_Nxt_X_Nxt_Y_Nxt_Z_EMaterialType_"); break; }
                EPos = Nxt;
            }
            if (EPos.X != EP.X || EPos.Z != EP.Z)
                Enemy->AsActor()->SetActorLocation(WorldScale::TileToWorld(EPos, TW_Mods ? TW_Mods->Height : WorldScale::DefaultWorldHeight),
                                        false, nullptr, ETeleportType::TeleportPhysics);   // tile 座標要換成世界座標（原本直接當公分用）
        }
        if (Mods.PullDist > 0.f)
        {
            const int32 DX = (Origin.X > EP.X) ? 1 : ((Origin.X < EP.X) ? -1 : 0);
            const int32 DZ = (Origin.Z > EP.Z) ? 1 : ((Origin.Z < EP.Z) ? -1 : 0);
            FGridPos EPos = EP;
            for (int32 S = 0; S < WorldScale::UnitsI(Mods.PullDist); ++S)
            {
                FGridPos Nxt(EPos.X + DX, EPos.Y, EPos.Z + DZ);
                if (TW_Mods && TW_Mods->GetTile(Nxt.X, Nxt.Y, Nxt.Z) != EMaterialType::Air) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "TW_Mods_TW_Mods_GetTile_Nxt_X_Nxt_Y_Nxt_Z_EMaterialType_"); break; }
                EPos = Nxt;
            }
            if (EPos.X != EP.X || EPos.Z != EP.Z)
                Enemy->AsActor()->SetActorLocation(WorldScale::TileToWorld(EPos, TW_Mods ? TW_Mods->Height : WorldScale::DefaultWorldHeight),
                                        false, nullptr, ETeleportType::TeleportPhysics);   // tile 座標要換成世界座標（原本直接當公分用）
        }

        if (bDealDamage)
        {
            FDamageHitLocation HL = FDamageHitLocation::InArea(FVector(Origin.X, Origin.Y, Origin.Z), NearbyR);
            if (Shape && Shape->bWeakPoint)
            {
                // 弱點打擊：找目標身體部位表裡倍率最高的部位，把命中點放在該部位中心（不寫死人形；部位表由生物提供）
                const FBodyPartDef* Best = nullptr;
                for (const FBodyPartDef& P : Enemy->GetBodyPartTable().Parts) if (!Best || P.DamageMult > Best->DamageMult) Best = &P;
                if (Best) HL = FDamageHitLocation::AtPoint(FVector(float(EP.X), float(EP.Y) - 0.5f * (Best->Y0 + Best->Y1) * float(WorldScale::GrainCurrent), float(EP.Z)));   // 假設 EP 為腳底、tile Y 向下【待電腦端實測】
            }
            DealModdedDamage(*Enemy, SpellBaseDamage * (1.f + Mods.DmgBonus) * (Shape ? Shape->DamageMul : 1.f), PrimaryElementOf(Mods), ManaKey, HL, Mods);
            if (!Enemy->IsAlive()) { SC_EXIT(SpellExit, "USpellCaster::ApplyModsToNearbyEnemies", "Enemy_IsAlive"); continue; }
        }

        auto ApplyElem = [Enemy, EP, VW](ESkillElementType Elem)
        {
            if (Enemy->GetAuraComp())
                Enemy->GetAuraComp()->ApplyImmediate(Elem,
                    UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (VW) if (FTileWorld3D* TW = VW->GetTileWorld())
                TW->ApplyElementalImpact(EP.X, EP.Y, EP.Z, Elem);
        };

        if (Mods.bFire)    ApplyElem(ESkillElementType::Fire);
        if (Mods.bWater)   ApplyElem(ESkillElementType::Water);
        if (Mods.bIce)     ApplyElem(ESkillElementType::Ice);
        if (Mods.bThunder) ApplyElem(ESkillElementType::Thunder);
        if (Mods.bWind)    ApplyElem(ESkillElementType::Wind);
        if (Mods.bLight)   ApplyElem(ESkillElementType::Light);
        if (Mods.bDark)    ApplyElem(ESkillElementType::Dark);
        if (Mods.bPoison)  ApplyElem(ESkillElementType::Poison);
        if (Mods.bMetal)   ApplyElem(ESkillElementType::Metal);
        if (Mods.bWood)    ApplyElem(ESkillElementType::Wood);
        if (Mods.bEarth)   ApplyElem(ESkillElementType::Earth);
        // HpCost 已在函式開頭套用在施法者身上（自損機制），不對敵人重複套用
        // Slow/Freeze/Stun → W-5 status effects
    }
}

void USpellCaster::ResolveTotem(FName TotemName, const FSpellSlot& Slot,
                                  FExecutionContext& Ctx, bool bAtHitPoint,
                                  AVoxelWorldActor* VW)
{
    if (Ctx.DoneTotems.Contains(TotemName)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ResolveTotem", false, "Ctx_DoneTotems_Contains_TotemName", TEXT("")); return; }

    FGridPos Origin;
    if (Ctx.CurrentIterEntity.IsSet())
        Origin = VecToGrid(Ctx.CurrentIterEntity.GetValue().Position);
    else if (Ctx.FixedOrigin.IsSet())
        Origin = VecToGrid(Ctx.FixedOrigin.GetValue());
    else if (ISpellCasterHost* Host = GetHost())
        Origin = Host->HostCombatant().GetPosition();

    for (const FEngraveData& E : Slot.LocalEngravings)
    {
        if (E.Category == EEngraveCategory::Action &&
            E.Trigger  == EEngraveTrigger::OnCast)
        {
            DispatchAction(E.EngraveId.ToString(), Slot, Origin, bAtHitPoint, VW);
            break;
        }
    }

    Ctx.HitTotems.Add(TotemName);
    Ctx.DoneTotems.Add(TotemName);
}

// 戰技發動需要持有對應武器（docs/設定-武器類別.md）：沒有就這一步沒效果。
// 目前只有劍技要求持劍；打擊（原拳擊）空手可用、不限制；盾技要不要求持盾尚未決定。
// ⚠ 熱鍵欄選中的物品才算「持有」。提示玩家「你身上沒有XX」的 UI 還沒做，現在只寫 log。
bool USpellCaster::HoldsRequiredWeapon(const FString& ActionId) const
{
    EWeaponCategory Need = EWeaponCategory::None;
    if (ActionId == "act_technique_sword") Need = EWeaponCategory::Sword;
    if (Need == EWeaponCategory::None) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::HoldsRequiredWeapon", false, "Need_EWeaponCategory_None", TEXT("")); return true; }

    const ISpellCasterHost* Host = GetHost();
    const UInventoryComponent* Inv = Host ? Host->HostInventory() : nullptr;
    if (Inv)
    {
        const FItemStack Held = Inv->GetActiveItem();
        if (!Held.IsEmpty() && FItemRegistry::Get(Held.ItemId).HasWeaponCategory(Need)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::HoldsRequiredWeapon", false, "Held_IsEmpty_FItemRegistry_Get_Held_ItemId_HasWeaponCate", TEXT("")); return true; }
    }
    SC_DIAG(SpellCaster, Info, TEXT("你身上沒有%s，%s 這一步沒有效果"),
           *WeaponCategoryDisplayName(Need).ToString(), *ActionId);
    return false;
}

void USpellCaster::DispatchAction(const FString& ActionId, const FSpellSlot& Slot,
                                   FGridPos Origin, bool bAtHitPoint, AVoxelWorldActor* VW)
{
    if (!HoldsRequiredWeapon(ActionId)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::DispatchAction", false, "HoldsRequiredWeapon_ActionId", TEXT("")); return; }
    {   // 爆炸保護：施放這個動作的當下（不一定是這個動作本身的爆炸）免疫等級以下的爆炸；時間窗 1.5 秒，涵蓋迴旋旋風等多段【我補的】
        const FSpellMods GM = ReadMods(Slot);
        if (GM.ExplosionGuard > 0)
            if (ISpellCasterHost* GH = GetHost())
                if (USpecialStatusComponent* Own = GH->HostCombatant().GetSpecialStatusComp())
                    Own->ApplyStatus(MakeUnique<FDamageImmunityStatus>(FName(TEXT("explosion")), GM.ExplosionGuard, 1.5f), GH->HostCombatant().AsElementalTarget());
    }
    struct FTechniqueScope { bool& F; bool Old; FTechniqueScope(bool& InF, bool On) : F(InF), Old(InF) { F = On || Old; } ~FTechniqueScope() { F = Old; } }
        TechScope(bInTechnique, ActionId.StartsWith(TEXT("act_technique")));   // 戰技執行期間，反射攻擊（戰技）才會生效
    using R = SpellActionRoute::ERoute;
    switch (SpellActionRoute::Of(ActionId))
    {
    case R::Area:         ExecuteArea(ActionId, Slot, Origin, bAtHitPoint, VW); break;
    case R::Technique:    ExecuteTechnique(Slot, Origin, bAtHitPoint, VW);      break;
    case R::Projectile:   ExecuteProjectileTotem(Slot, Origin, VW);             break;
    case R::Morph:        ExecuteMorph(Slot, Origin, VW);                       break;
    case R::Displacement: ExecuteDisplacement(ActionId, Slot, VW);              break;
    case R::Summon:       ExecuteSummon(Slot, Origin, VW);                      break;
    case R::Zone:         ExecuteZone(Slot, Origin);                            break;
    case R::ZoneDispel:   ExecuteZoneDispel(Slot);                              break;
    case R::Domain:       ExecuteDomain(Slot, Origin, VW);                      break;
    case R::Passive:      break;
    default:
        SC_DIAG(SpellExit, Warn, TEXT("DispatchAction：動作「%s」沒有對應的執行器，這一步沒有效果（圖騰=%s）"), *ActionId, *Slot.TotemId.ToString());
        break;
    }
    // act_passive_tick → no-op on OnCast
}

void USpellCaster::ExecuteArea(const FString& Shape, const FSpellSlot& Slot,
                                FGridPos Origin, bool bFromHitPoint, AVoxelWorldActor* VW)
{
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    const FSpellMods M = ReadMods(Slot);

    ISpellCasterHost* Host = GetHost();
    if (!bFromHitPoint && Host)
        Origin.Y += WorldScale::PlayerH / 2;

    const int32 Grain = WorldScale::GrainCurrent;
    const int32 BaseR = (2 + (int32)(M.DmgBonus * 3.f)) * Grain;

    FVector Fwd(1.f, 0.f, 0.f);
    if (Host) Fwd = Host->HostForward();
    const int32 FX = FMath::Abs(Fwd.X) >= FMath::Abs(Fwd.Z) ? (Fwd.X > 0 ? 1 : -1) : 0;
    const int32 FZ = FMath::Abs(Fwd.Z) >  FMath::Abs(Fwd.X) ? (Fwd.Z > 0 ? 1 : -1) : 0;
    const int32 PX = -FZ, PZ = FX;

    if (TW)
    {
        if (Shape == "act_area_around")
        {
            GatedBlast(M, Origin, BaseR + 1);   // 預設不爆炸（2026-12-31）：要爆炸裝〔附加爆炸〕、要破壞地形裝〔可破壞地形〕
        }
        else if (Shape == "act_area_fan")
        {
            // 對應 Godot SpellCaster.cs:557-577：fanRange=8+baseR，spread=(d+1)/2 緩慢展開，
            // 僅 Stone 擋格，整排（-spread..spread）都被 Stone 擋住才中斷整個 fan。
            // （PX/PZ 取代 Godot 因 2D→3D 遷移未更新而退化為 0 的 Facing.Y 分量，
            // 以維持「水平扇形」設計意圖，細節見 docs/audit-round3-2026-06-19.md B-7）
            // 8 遊戲單位＋BaseR（BaseR 已含 Grain；原本寫 8 tile，單位混用＝寫錯）。扇形每格各做一次小爆炸，
            // 格數約與射程平方成正比，所以射程設上限 12 單位（Grain 16 約 1.3 萬格），效能由電腦端實測再調
            const int32 FanRangeTiles = FMath::Min(8 * Grain + BaseR, 12 * Grain);
            for (int32 d = 1; d <= FanRangeTiles; ++d)
            {
                const int32 Spread = (d + 1) / 2;
                bool bRowBlocked = true;
                for (int32 s = -Spread; s <= Spread; ++s)
                {
                    int32 tx = Origin.X + FX*d + PX*s;
                    int32 tz = Origin.Z + FZ*d + PZ*s;
                    if (!TW->InBounds(tx, Origin.Y, tz)) { SC_EXIT(SpellExit, "USpellCaster::ExecuteArea", "TW_InBounds_tx_Origin_Y_tz"); continue; }
                    if (TW->GetTile(tx, Origin.Y, tz) == EMaterialType::Stone_Cobble) { SC_EXIT(SpellExit, "USpellCaster::ExecuteArea", "TW_GetTile_tx_Origin_Y_tz_EMaterialType_Stone_Cobble"); continue; }
                    bRowBlocked = false;
                    if (M.bDestroyTerrain && M.ExplosionTier == 0)   // 扇形每格一次：只有〔可破壞地形〕才逐格動地形；〔附加爆炸〕在迴圈後只爆一次，不逐格爆
                        GatedBlast(M, FGridPos(tx, Origin.Y, tz), 1);
                    if (M.bFire)  SpawnEffectTiles(VW, "fire",  FGridPos(tx, Origin.Y, tz), 1);
                    if (M.bWater) SpawnEffectTiles(VW, "water", FGridPos(tx, Origin.Y, tz), 1);
                }
                if (bRowBlocked) { SC_EXIT(SpellExit, "USpellCaster::ExecuteArea", "bRowBlocked"); break; }
            }
            if (M.ExplosionTier > 0)   // 〔附加爆炸〕：扇形中段爆一次
                GatedBlast(M, FGridPos(Origin.X + FX * (FanRangeTiles / 2), Origin.Y, Origin.Z + FZ * (FanRangeTiles / 2)), 1);
        }
        else if (Shape == "act_area_distant")
        {
            // B-8 修正：Godot SpellCaster.cs:581-583 distRange=16+baseR*2，爆炸半徑 baseR+2
            // 原版 (6+BaseR)*Grain 因 BaseR 已含 Grain 而產生二次縮放，現改為直接對齊 Godot
            // 2026-12-31 你決定：「遠處」＝以準心指到的真實 3D 點為圓心的一塊圓。
            // 玩家：從攝影機沿視線射線（和採掘同一套 WorldToTileF／DirToVoxel）；NPC：從身體沿瞄準方向。打到實心格就取它前面的那個空格，打不到就取最遠點。
            const float MaxDist = float(16 * Grain + BaseR * 2);
            FVector CamLoc = FVector::ZeroVector, AimDir = FVector::ForwardVector;
            bool bHaveRay = false;
            if (APlayerController* PC = IsPlayerCaster() ? GetOwnerPlayerController() : nullptr)
            {
                FRotator CamRot; PC->GetPlayerViewPoint(CamLoc, CamRot); AimDir = CamRot.Vector(); bHaveRay = true;
            }
            else if (Host && Host->HostActor())
            {
                CamLoc = Host->HostActor()->GetActorLocation(); AimDir = Host->HostAimDir(); bHaveRay = true;
            }
            if (bHaveRay)
            {
                const FVector Start = WorldScale::WorldToTileF(CamLoc, TW->Height);
                const FVector VDir  = WorldScale::DirToVoxel(AimDir);
                const FRaycastResult3D Hit = TW->Raycast(Start, VDir, MaxDist);
                FVector C;
                if (Hit.bHit) C = FVector(float(Hit.HitCell.X + Hit.FaceNormal.X), float(Hit.HitCell.Y + Hit.FaceNormal.Y), float(Hit.HitCell.Z + Hit.FaceNormal.Z));
                else          C = Start + VDir.GetSafeNormal() * MaxDist;
                Origin = FGridPos(FMath::RoundToInt(C.X), FMath::RoundToInt(C.Y), FMath::RoundToInt(C.Z));   // 圓心換成準心點：後面的敵人判定也以這裡為準（敵人判定目前只看水平距離）
            }
            GatedBlast(M, Origin, BaseR + 2);
        }
        else if (Shape == "act_area_beam")
        {
            // 對應 Godot SpellCaster.cs:588-608：beamLen=18+baseR，三格寬截面（s=-1..1），
            // 僅中心格是 Stone 才中斷整個光束，寬度格各自獨立判斷是否設置。
            const int32 BeamLen = 18 * Grain + BaseR;   // 18 遊戲單位（原本 18 tile＝1.1 m；審查文件 B-9 也指出應為 18×Grain）
            for (int32 d = 1; d <= BeamLen; ++d)
            {
                int32 tx = Origin.X + FX*d, tz = Origin.Z + FZ*d;
                if (!TW->InBounds(tx, Origin.Y, tz)) { SC_EXIT(SpellExit, "USpellCaster::ExecuteArea", "TW_InBounds_tx_Origin_Y_tz"); break; }
                for (int32 s = -1; s <= 1; ++s)
                {
                    int32 bx = tx + PX*s, bz = tz + PZ*s;
                    if (TW->GetTile(bx, Origin.Y, bz) != EMaterialType::Stone_Cobble)
                        TW->SetTile(bx, Origin.Y, bz, (M.bWater || M.bIce) ? EMaterialType::Water : EMaterialType::Fire);
                }
                if (TW->GetTile(tx, Origin.Y, tz) == EMaterialType::Stone_Cobble) { SC_EXIT(SpellExit, "USpellCaster::ExecuteArea", "TW_GetTile_tx_Origin_Y_tz_EMaterialType_Stone_Cobble"); break; }
            }
        }
    }

    ApplyModsToNearbyEnemies(M, Origin, VW, /*bDealDamage=*/true, Slot.ManaTypeKey);   // 範圍衝擊／武技也走技能傷害管線（2026-12-27）
}

void USpellCaster::TechniqueBlast(const FSpellMods& M, FGridPos Center, int32 Radius, float P, float Upward, float KR)
{
    // 戰技預設不爆炸（2026-12-31）：沒有〔附加爆炸〕就沒有爆炸帶來的擊退；只有〔可破壞地形〕時只動地形；傷害走 ApplyModsToNearbyEnemies，不受影響
    SC_DIAG(TerrainDiag, Info, TEXT("TechniqueBlast 可破壞地形=%d 爆炸等級=%d 中心=(%d,%d,%d) 半徑=%d 擊退力P=%.1f"), M.bDestroyTerrain ? 1 : 0, M.ExplosionTier, Center.X, Center.Y, Center.Z, Radius, P);
    if (M.ExplosionTier == 0)
    {
        if (M.bDestroyTerrain)
        {
            // 劍技等戰技：形式＝斬擊，方向＝施放者面向（水平，tile 座標 X／Z；與命中點偏移用同一組軸），力道＝戰技擊退力 P
            FVector Fwd(1.f, 0.f, 0.f);
            if (ISpellCasterHost* Host = GetHost()) Fwd = Host->HostForward();
            const int32 FX = FMath::Abs(Fwd.X) >= FMath::Abs(Fwd.Z) ? (Fwd.X > 0 ? 1 : -1) : 0;
            const int32 FZ = FMath::Abs(Fwd.Z) >  FMath::Abs(Fwd.X) ? (Fwd.Z > 0 ? 1 : -1) : 0;
            GatedBlast(M, Center, Radius, TerrainFracture::FFormRegistry::Slash(), FVector(float(FX), 0.f, float(FZ)), P);
        }
        SC_EXIT(SpellExit, "USpellCaster::TechniqueBlast", "M_ExplosionTier_0");
        return;
    }
    UWorld* W = GetWorld();
    ICombatant* Me = GetHostCombatant();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    TArray<ICombatant*> Reflectors;
    const float KRTiles = KR > 0.f ? KR : static_cast<float>(Radius);
    if (Me && Reg)
        for (ICombatant* C : Reg->GetAllHostile())
        {
            USpecialStatusComponent* SS = C ? C->GetSpecialStatusComp() : nullptr;
            if (!SS || !SS->bReflectsTechniques || !C->IsAlive()) { SC_EXIT(SpellExit, "USpellCaster::TechniqueBlast", "SS_SS_bReflectsTechniques_C_IsAlive"); continue; }
            const FGridPos Q = C->GetPosition();
            const float Dx = float(Q.X - Center.X), Dy = float(Q.Y - Center.Y), Dz = float(Q.Z - Center.Z);
            if (FMath::Sqrt(Dx * Dx + Dy * Dy + Dz * Dz) <= KRTiles) Reflectors.Add(C);
        }
    GatedBlast(M, Center, Radius);   // 已知限制：現象爆炸的群體擊退不排除「反射戰技」的目標，反射者會同時被推開並反彈（之後再收斂）
    // 反射攻擊（戰技）：這些目標沒被推開，改把同樣的擊退反彈給施放者（以那個目標為中心，把施放者推離）
    if (P > 0.f)
        for (ICombatant* C : Reflectors)
        {
            FKnockbackSpec Spec; Spec.ForceLevel = P; Spec.UpwardCoef = Upward;
            const FGridPos Q = C->GetPosition(), MePos = Me->GetPosition();
            const float Dx = float(MePos.X - Q.X), Dy = float(MePos.Y - Q.Y), Dz = float(MePos.Z - Q.Z);
            const float Dist = FMath::Sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
            FCombatResolver::ApplyGroupKnockback(TArray<ICombatant*>{ Me }, Q, FMath::Max(KRTiles, Dist + 1.f), Spec);
        }
}

FName USpellCaster::HeldWeaponClass() const
{
    const ISpellCasterHost* Host = GetHost();
    const UInventoryComponent* Inv = Host ? Host->HostInventory() : nullptr;
    if (!Inv) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::HeldWeaponClass", false, "Inv", TEXT("")); return FName(TEXT("none")); }
    const FItemStack Held = Inv->GetActiveItem();
    if (Held.IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::HeldWeaponClass", false, "Held_IsEmpty", TEXT("")); return FName(TEXT("none")); }
    const TArray<EWeaponCategory>& Cats = FItemRegistry::Get(Held.ItemId).WeaponCategories;
    if (Cats.Num() == 0) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::HeldWeaponClass", false, "Cats_Num_0", TEXT("")); return FName(TEXT("none")); }
    return Grip::ClassIdOf(Cats[0]);   // 武器類別 → Id 的對照放在握法資料表（與握法共用同一套 Id）
}

// 戰技入口：施放形式檢查、快速連擊／多重身（含「窮盡」）、多段、衝擊波、巨影、弱點，再逐次呼叫 ExecuteTechniqueOnce
void USpellCaster::ExecuteTechnique(const FSpellSlot& Slot, FGridPos Origin, bool bAtHitPoint, AVoxelWorldActor* VW)
{
    FSpellMods M = ReadMods(Slot);
    // 自訂路徑「臨時設置」（你 2026-12-31 定案，做法同詠唱框）：動作掛了就先彈出繪板，畫好才發動；右鍵取消、被打斷就取消（MP 不退還）
    if (M.CustomPathMode == FName(TEXT("temp")) && IsPlayerCaster())
    {
        if (PathWidget.IsValid()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteTechnique", false, "PathWidget_IsValid", TEXT("")); return; }
        TWeakObjectPtr<USpellCaster> WeakSelf(this);
        TWeakObjectPtr<AVoxelWorldActor> WeakVW(VW);
        UPathDrawWidget* W = UPathDrawWidget::Open(GetOwnerPlayerController(), [WeakSelf, WeakVW, Slot, M, Origin, bAtHitPoint](const TArray<FVector2D>& Path) mutable
        {
            USpellCaster* Self = WeakSelf.Get();
            if (!Self) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteTechnique", false, "Self", TEXT("")); return; }
            Self->PathWidget.Reset();
            if (Path.Num() < 2) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteTechnique", false, "Path_Num_2", TEXT("")); return; }
            M.CustomPathPts = Path;
            Self->ExecuteTechniqueWith(Slot, M, Origin, bAtHitPoint, WeakVW.Get());
        });
        PathWidget = W;
        if (!W) ExecuteTechniqueWith(Slot, M, Origin, bAtHitPoint, VW);   // 開不起繪板（沒有玩家控制器）：照預設路徑發動
        SC_EXIT(SpellExit, "USpellCaster::ExecuteTechnique", "M_CustomPathMode_FName_TEXT_IsPlayerCaster");
        return;
    }
    ExecuteTechniqueWith(Slot, M, Origin, bAtHitPoint, VW);
}

void USpellCaster::ExecuteTechniqueWith(const FSpellSlot& Slot, const FSpellMods& M, FGridPos Origin, bool bAtHitPoint, AVoxelWorldActor* VW)
{
    ISpellCasterHost* Host = GetHost();
    // 特效：戰技形式（strike／slash／pierce／smash／chop／fan_blast／multi_hit／whirlwind；能量衝擊波＝form_wave）。2027-01-02；沒素材靜默略過
    if (Host && Host->HostActor())
    {
        const FString FxId = M.bWave ? FString(EffectId::FormWave) : (M.TechForm.IsNone() ? FString() : FString(TEXT("form_")) + M.TechForm.ToString());
        if (!FxId.IsEmpty())
        {
            AActor* FxA = Host->HostActor();
            UEffectPlayer::PlayAt(FxA, FName(*FxId), FxA->GetActorLocation() + Host->HostForward() * 100.f, 1.f, Host->HostForward().Rotation());
        }
    }
    const bool bWhirl = M.TechForm == FName(TEXT("whirlwind"));   // 迴旋旋風是施放形式（你 2026-12-31 更正）：任何武器都能迴旋
    const bool bAny = !M.TechForm.IsNone() || M.CustomPathPts.Num() >= 2 || M.QuickChain != 1 || M.MultiBody != 1 || M.bWave || M.bGiantShadow || M.bWeakPoint;
    if (!bAny || !Host) { SC_EXIT(SpellExit, "USpellCaster::ExecuteTechniqueWith", "bAny_Host"); FTechRun R; ExecuteTechniqueOnce(Slot, M, Origin, bAtHitPoint, VW, R); return; }

    FVector Fwd = Host->HostForward();
    const float FX = FMath::Abs(Fwd.X) >= FMath::Abs(Fwd.Z) ? (Fwd.X > 0 ? 1.f : -1.f) : 0.f;
    const float FZ = FMath::Abs(Fwd.Z) >  FMath::Abs(Fwd.X) ? (Fwd.Z > 0 ? 1.f : -1.f) : 0.f;
    const int32 G = WorldScale::GrainCurrent;

    // 1) 施放形式：目前手持的武器不能用就不能發動（玩家隨時可能換武器）
    CombatForms::FFormStats St; bool bHasForm = false;
    if (!M.TechForm.IsNone())
    {
        const FName Weapon = HeldWeaponClass();
        if (!CombatForms::IsFormAllowed(M.TechForm, Weapon))
        {
            SC_DIAG(SpellCaster, Info, TEXT("手上的武器（%s）不能用「%s」這個施放形式，戰技沒有發動"), *Weapon.ToString(), *M.TechForm.ToString());
            return;   // 已知限制：MP 在進入 DispatchAction 前已扣，這裡先不退還（待決定是否改成施放前檢查）
        }
        St = CombatForms::StatsOf(M.TechForm); bHasForm = true;
    }

    const float ShadowRange = M.bGiantShadow ? 2.f : 1.f, ShadowDmg = M.bGiantShadow ? 1.5f : 1.f;   // 巨大能量虛影：範圍×2、傷害×1.5

    // 2) 次數：快速連擊、多重身（-1＝窮盡，在這一刻用剩餘 MP 算，並一次扣完）
    const float CostPerCast = CurrentCastSpell.IsValid() ? FAbilityPointCalculator::CalculateMpCost(*CurrentCastSpell) : 0.f;
    int32 Bodies = FMath::Max(1, M.MultiBody), Repeats = FMath::Max(1, M.QuickChain);
    if (CostPerCast > 0.f)
    {
        if (M.MultiBody == -1) Bodies = CombatForms::ExhaustBodies(Host->HostGetMp() + CostPerCast, CostPerCast * (M.QuickChain > 1 ? float(M.QuickChain) : 1.f));
        if (M.QuickChain == -1) Repeats = CombatForms::ExhaustRepeats(Host->HostGetMp() + CostPerCast - (Bodies > 1 ? CombatForms::BodiesMpCost(Bodies, CostPerCast) - CostPerCast : 0.f), CostPerCast * (1.f + CombatForms::BodyCostPerExtra * float(Bodies - 1)));
        const float Extra = CombatForms::BodiesMpCost(Bodies, CombatForms::RepeatsMpCost(Repeats, CostPerCast)) - CostPerCast;
        if (Extra > 0.f && !Host->HostTryConsumeMana(TMap<FName, float>(), Extra))
        {
            SC_DIAG(SpellCaster, Info, TEXT("戰技的額外次數／分身 MP 不足（需要額外 %.1f），改成只施放一次"), Extra);
            Bodies = 1; Repeats = 1;
        }
    }
    else { if (M.MultiBody == -1) Bodies = 1; if (M.QuickChain == -1) Repeats = 1; }
    const bool bCustomPath = M.CustomPathPts.Num() >= 2;   // 自訂路徑：預先設置（節點上畫好）或臨時設置（發動前彈出繪板畫好）；沒有路徑就照預設

    // 3) 把整串排進時間：每次重複間隔 0.25 秒【我補的】；每次裡的多段攻擊用形式自己的間隔
    const int32 HitsPerRepeat = bHasForm ? St.Hits : 1;
    const float HitGap = bHasForm && St.HitInterval > 0.f ? St.HitInterval : 0.1f;
    constexpr float RepeatGap = 0.25f;
    UPhenomenonSubsystem* Ph = UPhenomenonSubsystem::Get(GetWorld());
    TWeakObjectPtr<USpellCaster> WeakSelf(this);
    TWeakObjectPtr<AVoxelWorldActor> WeakVW(VW);
    bool bFirst = true;
    for (int32 r = 0; r < Repeats; ++r)
        for (int32 h = 0; h < HitsPerRepeat; ++h)
        {
            const float Delay = RepeatGap * float(r) + HitGap * float(h);
            for (int32 b = 0; b < Bodies; ++b)
            {
                FTechRun Run;
                const int32 Side = (b == 0) ? 0 : ((b % 2) ? 1 : -1) * ((b + 1) / 2);
                Run.LateralTiles = Side * 2 * G;   // 分身站在本體左右各隔 2 格（含自己共 Bodies 個）【我補的】
                Run.bFollow = bWhirl;
                Run.RangeMul = (bHasForm ? St.RangeUnits / 2.f : 1.f) * ShadowRange;
                Run.DamageMul = (bHasForm ? St.DamageMul : 1.f) * ShadowDmg;
                FTechHitShape& S = Run.Shape;
                S.bActive = bHasForm || bCustomPath; S.DirX = FX; S.DirZ = FZ; S.DamageMul = Run.DamageMul; S.bWeakPoint = M.bWeakPoint;
                S.bNoSelfCost = !(bFirst && b == 0);
                if (bCustomPath)
                {
                    // 自訂路徑：折線＝預設畫好的點，前＝面向×(0～4 格)、側＝±2 格；命中半徑 0.75 格【我補的】；和斬擊隨機路徑互斥（有自訂就不隨機）
                    const float PLen = 4.f * ShadowRange * float(G), PX = -FZ, PZ = FX;
                    S.bCircle = false; S.PathRadius = 0.75f * float(G) * ShadowRange;
                    for (const FVector2D& Pt : M.CustomPathPts)
                        S.PathTiles.Add(FVector2D(float(Origin.X) + FX * Pt.X * PLen + PX * (Pt.Y * 0.5f * PLen + float(Run.LateralTiles)),
                                                  float(Origin.Z) + FZ * Pt.X * PLen + PZ * (Pt.Y * 0.5f * PLen + float(Run.LateralTiles))));
                }
                else if (bHasForm)
                {
                    const float Len = St.RangeUnits * ShadowRange * float(G);
                    const float PX = -FZ, PZ = FX;
                    S.CenterX = float(Origin.X) + PX * float(Run.LateralTiles); S.CenterZ = float(Origin.Z) + PZ * float(Run.LateralTiles);
                    S.LengthTiles = Len;
                    if (St.ArcDegrees < 360.f) { S.bCircle = false; S.ArcDeg = St.ArcDegrees; S.WidthTiles = 0.f; }
                    else if (!bWhirl && St.WidthUnits < St.RangeUnits - 0.01f && M.TechForm != FName(TEXT("smash"))) { S.bCircle = false; S.WidthTiles = St.WidthUnits * ShadowRange * float(G); }   // 刺擊：長×窄
                    else { S.bCircle = true; S.LengthTiles = St.RangeUnits * ShadowRange * float(G); }
                    if (!S.bCircle && S.WidthTiles <= 0.f && S.ArcDeg >= 360.f) S.bCircle = true;
                    if (!bWhirl && (M.TechForm == FName(TEXT("pierce")) || M.TechForm == FName(TEXT("slash"))))
                    {
                        // 刺擊：位置在身前 ±0.5 格內隨機；斬擊：在 90° 內隨機一條路徑（自訂路徑時改用自己的路徑，二選一）
                        const float Rnd = FMath::FRandRange(-1.f, 1.f);
                        if (M.TechForm == FName(TEXT("pierce"))) { S.CenterX += PX * Rnd * St.RandomOffsetUnits * float(G); S.CenterZ += PZ * Rnd * St.RandomOffsetUnits * float(G); }
                        else { const float A = FMath::DegreesToRadians(Rnd * 45.f); const float Cx = FX * FMath::Cos(A) - FZ * FMath::Sin(A), Cz = FX * FMath::Sin(A) + FZ * FMath::Cos(A); S.DirX = Cx; S.DirZ = Cz; }
                    }
                }
                const FSpellMods MCopy = M;
                auto Fire = [WeakSelf, WeakVW, Slot, MCopy, Origin, bAtHitPoint, Run]()
                {
                    USpellCaster* Self = WeakSelf.Get();
                    if (!Self) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteTechniqueWith", false, "Self", TEXT("")); return; }
                    FGridPos O2 = Origin; FTechRun R2 = Run;
                    if (R2.bFollow)
                        if (ICombatant* Me = Self->GetHostCombatant())
                        {
                            const FGridPos P = Me->GetPosition();   // 迴旋旋風：施放中可以移動，每一段以現在的位置為中心
                            R2.Shape.CenterX += float(P.X - Origin.X); R2.Shape.CenterZ += float(P.Z - Origin.Z);
                            for (FVector2D& T : R2.Shape.PathTiles) { T.X += float(P.X - Origin.X); T.Y += float(P.Z - Origin.Z); }
                            O2 = P;
                        }
                    Self->ExecuteTechniqueOnce(Slot, MCopy, O2, bAtHitPoint, WeakVW.Get(), R2);
                };
                if (Delay <= 0.f || !Ph) Fire(); else Ph->ScheduleAfter(Delay, Fire);
            }
            bFirst = false;
        }

    // 4) 能量衝擊波：不是投射物，對前方 8 格 × 寬 1 格的直線一次打完，傷害 ×0.6、穿過所有目標【我補的】
    if (M.bWave)
    {
        FTechHitShape W; W.bActive = true; W.bCircle = false; W.DirX = FX; W.DirZ = FZ; W.CenterX = float(Origin.X); W.CenterZ = float(Origin.Z);
        W.LengthTiles = 8.f * ShadowRange * float(G); W.WidthTiles = 1.f * ShadowRange * float(G); W.DamageMul = 0.6f * ShadowDmg; W.bNoSelfCost = true; W.bWeakPoint = M.bWeakPoint;
        ApplyModsToNearbyEnemies(M, Origin, VW, true, Slot.ManaTypeKey, &W);
    }
}

void USpellCaster::ExecuteTechniqueOnce(const FSpellSlot& Slot, const FSpellMods& M, FGridPos Origin, bool bAtHitPoint, AVoxelWorldActor* VW, const FTechRun& Run)
{
    FDamageSourceScope DamageScope(FName(TEXT("technique")));   // 戰技造成的傷害（含延遲的多段）：供〔免疫傷害：戰技〕判斷
    // 對應 Godot SpellCaster.cs:723-809。Godot 的 fx/fy 在 2D→3D 遷移後 fy 恆為 0
    // （PlayerController.Facing 只設 X/Z，見 docs/audit-round3-2026-06-19.md B-10），
    // 故此處以 FX/FZ（水平面）+ PX/PZ（水平垂直分量）取代，維持武技攻擊的水平設計意圖；
    // 2026-12-25：先前「刻意不乘 Grain、逐行對齊 Godot」，結果半徑／距離是 tile 數（R＝2 tile＝12 cm）；
    // 使用者定案距離一律以格為準，現在全部乘 Grain（R、偏移、射程都是格×Grain tile）。
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!TW) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteTechniqueOnce", false, "TW", TEXT("")); return; }

    FVector Fwd(1.f, 0.f, 0.f);
    if (ISpellCasterHost* Host = GetHost()) Fwd = Host->HostForward();
    const int32 FX = FMath::Abs(Fwd.X) >= FMath::Abs(Fwd.Z) ? (Fwd.X > 0 ? 1 : -1) : 0;
    const int32 FZ = FMath::Abs(Fwd.Z) >  FMath::Abs(Fwd.X) ? (Fwd.Z > 0 ? 1 : -1) : 0;
    const int32 PX = -FZ, PZ = FX;
    Origin.X += PX * Run.LateralTiles; Origin.Z += PZ * Run.LateralTiles;   // 多重身：分身站在本體左右

    const int32 G        = WorldScale::GrainCurrent;
    const int32 R        = FMath::Max(1, FMath::RoundToInt(float((2 + (int32)(M.DmgBonus * 3.f)) * G) * Run.RangeMul));   // Godot: r = 2 + (int)(DmgBonus*3)（格）
    const int32 SlashOfs = (bAtHitPoint ? 0 : 4) * G;              // Godot: slashOfs（格）
    const FName TotemId  = Slot.TotemId;

    {
        constexpr int32 Rep = 0;   // 多段發動已移到「改造」圖騰（docs/plan-modify-totem.md），舊的「整個技能重複施放」移除（2026-12-27）
        // ── 新武技技能因子（Design B）────────────────────────────
        if (Run.bFollow)
        {
            // 迴旋旋風（施放形式）：不管哪種戰技，都以自身為中心的圓；每一段各自對地形做一次受閘門控制的衝擊（掛了〔附加爆炸〕每段都爆）
            TechniqueBlast(M, Origin, R, Knockback::TechniqueP, 0.f, FMath::Max(R, 4 * G));
            if (M.bFire)  SpawnEffectTiles(VW, "fire",  Origin, R);
            if (M.bWater) SpawnEffectTiles(VW, "water", Origin, R);
        }
        else if (TotemId == "technique_sword")
        {
            const int32 Ofs = SlashOfs + Rep * 3 * G;
            FGridPos Hit(Origin.X + FX*Ofs, Origin.Y, Origin.Z + FZ*Ofs);
            TechniqueBlast(M, Hit, R, Knockback::TechniqueP, 0.f, FMath::Max(R, 4 * G));
            if (M.bFire)  SpawnEffectTiles(VW, "fire",  Hit, R);
            if (M.bWater) SpawnEffectTiles(VW, "water", Hit, R);
        }
        else if (TotemId == "technique_punch")
        {
            const int32 PunchR = FMath::Max(1, R - G);
            const int32 Ofs    = ((bAtHitPoint ? 0 : 2) + Rep * 2) * G;
            FGridPos Hit(Origin.X + FX*Ofs, Origin.Y, Origin.Z + FZ*Ofs);
            TechniqueBlast(M, Hit, PunchR, Knockback::TechniqueP, 0.f, FMath::Max(PunchR, 4 * G));
            if (M.bFire)  SpawnEffectTiles(VW, "fire",  Hit, PunchR);
            if (M.bWater) SpawnEffectTiles(VW, "water", Hit, PunchR);
        }
        else if (TotemId == "technique_shield")
        {
            // TODO-STUB：防禦/反擊，暫以前方衝擊波佔位（對應 Godot SpellCaster.cs:755-759 同註解）
            const int32 Ofs = SlashOfs + Rep * 2 * G;
            FGridPos Hit(Origin.X + FX*Ofs, Origin.Y, Origin.Z + FZ*Ofs);
            TechniqueBlast(M, Hit, R + G, Knockback::TechniqueShieldP, 0.f, FMath::Max(R + G, 4 * G));
        }
        // ── 舊武技技能因子（向後相容）────────────────────────────
        else if (TotemId == "technique_slash")
        {
            const int32 Ofs = SlashOfs + Rep * 3 * G;
            FGridPos Hit(Origin.X + FX*Ofs, Origin.Y, Origin.Z + FZ*Ofs);
            TechniqueBlast(M, Hit, R, Knockback::TechniqueP, 0.f, FMath::Max(R, 4 * G));
            if (M.bFire)  SpawnEffectTiles(VW, "fire",  Hit, R);
            if (M.bWater) SpawnEffectTiles(VW, "water", Hit, R);
        }
        else if (TotemId == "technique_projectile")
        {
            const int32 Range = (15 + Rep * 5) * G;
            for (int32 i = 1; i <= Range; ++i)
            {
                int32 tx = Origin.X + FX*i, tz = Origin.Z + FZ*i;
                EMaterialType Mat = TW->GetTile(tx, Origin.Y, tz);
                if (Mat == EMaterialType::Stone_Cobble) { SC_EXIT(SpellExit, "USpellCaster::ExecuteTechniqueOnce", "Mat_EMaterialType_Stone_Cobble"); break; }
                TW->SetTile(tx, Origin.Y, tz, (M.bWater || M.bIce) ? EMaterialType::Water : EMaterialType::Fire);
                if (Mat != EMaterialType::Air) { SC_EXIT(SpellExit, "USpellCaster::ExecuteTechniqueOnce", "Mat_EMaterialType_Air"); break; }
            }
        }
        else if (TotemId == "technique_area")
        {
            const int32 Ar = R + (2 + Rep) * G;
            FGridPos Center(Origin.X + FX*Rep*2*G, Origin.Y, Origin.Z + FZ*Rep*2*G);
            TechniqueBlast(M, Center, Ar, Knockback::TechniqueP, 0.f, FMath::Max(Ar, 4 * G));
            if (M.bFire)  SpawnEffectTiles(VW, "fire",  Center, Ar);
            if (M.bWater) SpawnEffectTiles(VW, "water", Center, Ar);
            if (!M.bWater && !M.bIce)
                SpawnEffectTiles(VW, "fire", Origin, R);
        }
        else if (TotemId == "technique_beam")
        {
            const int32 Len = (25 + Rep * 8) * G;
            for (int32 i = 1; i <= Len; ++i)
            {
                int32 tx = Origin.X + FX*i, tz = Origin.Z + FZ*i;
                if (!TW->InBounds(tx, Origin.Y, tz)) { SC_EXIT(SpellExit, "USpellCaster::ExecuteTechniqueOnce", "TW_InBounds_tx_Origin_Y_tz"); break; }
                for (int32 s = -1; s <= 1; ++s)
                {
                    int32 bx = tx + PX*s, bz = tz + PZ*s;
                    if (TW->GetTile(bx, Origin.Y, bz) != EMaterialType::Stone_Cobble)
                        TW->SetTile(bx, Origin.Y, bz, M.bWater ? EMaterialType::Water : EMaterialType::Fire);
                }
            }
        }
        else if (TotemId == "technique_chain")
        {
            for (int32 c = 0; c < 3 + Rep; ++c)
            {
                const int32 Ofs = (3 + c * 3) * G;
                FGridPos Cp(Origin.X + FX*Ofs, Origin.Y, Origin.Z + FZ*Ofs);
                TechniqueBlast(M, Cp, FMath::Max(1, R - c * G), Knockback::TechniqueP, 0.f, FMath::Max(R - c * G, 4 * G));
            }
        }
    }

    ApplyModsToNearbyEnemies(M, Origin, VW, /*bDealDamage=*/true, Slot.ManaTypeKey, Run.Shape.bActive ? &Run.Shape : nullptr);   // 範圍衝擊／武技也走技能傷害管線（2026-12-27）
}

ASpellProjectile* USpellCaster::FireOneProjectile(const FSpellSlot& Slot, const FSpellMods& MIn, FName ProjDefine, FGridPos Origin, const FVector& Fwd, AVoxelWorldActor* VW)
{
    ASpellProjectile* Proj = GetWorld()->SpawnActor<ASpellProjectile>();
    if (!Proj) { SC_DECISION(ProjectileDiag, "FireOneProjectile", false, "SpawnFailed", TEXT("")); return nullptr; }
    Proj->Init(Origin, Fwd, VW ? VW : CachedVoxelWorld.Get());
    SC_DIAG(ProjectileDiag, Info, TEXT("生成投射物 起點=(%d,%d,%d) 方向=(%.2f,%.2f,%.2f) 可破壞地形=%d 爆炸等級=%d 形式=%s 路徑=%s 穿透=%d 反彈=%d 追蹤=%s"),
        Origin.X, Origin.Y, Origin.Z, Fwd.X, Fwd.Y, Fwd.Z, MIn.bDestroyTerrain ? 1 : 0, MIn.ExplosionTier, *MIn.ProjForm.ToString(), *MIn.ProjPath.ToString(), MIn.Pierce, MIn.Bounces, *MIn.HomingLevel.ToString());
    FSpellMods M = MIn;   // HitDefine 已在呼叫端清掉（定義圖騰改成發射當下就跑）
    float Dmg = Proj->BaseDamage * (1.f + M.DmgBonus);
    Proj->PierceRemaining = M.Pierce;   // 穿透：只有投射物上的刻印有效果
    Proj->BouncesRemaining = M.Bounces; // 反彈、追蹤同為投射物修飾（2026-12-28）
    Proj->HomingStrength   = M.Homing;
    Proj->HomingLevel      = M.HomingLevel;   // 追蹤三級（2026-12-31）
    Proj->PathName         = M.ProjPath;      // 路徑改變
    Proj->PathSeed         = uint32(++ProjSerial) * 2654435761u;
    if (M.ProjForm == FName(TEXT("arrow")))   // 能量箭矢：速度 ×1.5、傷害 ×1.2、外觀細長（判定寬度 ×0.5 之後再接）
    {
        Proj->ApplySpeedPercent(50.f);
        Proj->BaseDamage *= 1.2f;
        UEffectPlayer::PlayAttached(Proj, FName(EffectId::ProjArrow), Proj->GetRootComponent());   // 特效：能量箭矢（2027-01-02）
    }
    if (!M.HomingLevel.IsNone() && ProjectilePatterns::HomingOf(M.HomingLevel).bLockAtCast)
    {
        Proj->LockedTarget = PickAimTarget(Origin, Fwd, ProjectilePatterns::HomingOf(M.HomingLevel).DetectUnits);   // 鎖定準星指的目標
        if (ProjectilePatterns::HomingOf(M.HomingLevel).bIgnoreEverything) Proj->MaxRange = 1 << 28;   // 絕對追蹤沒有最大飛行距離
    }
    if (M.RangeLimit > 0.f) Proj->MaxRange = FMath::Max(1, (int32)(Proj->MaxRange * (1.f - M.RangeLimit)));   // 射程限制
    TWeakObjectPtr<AVoxelWorldActor> WeakVW2(VW);
    TWeakObjectPtr<USpellCaster>     WeakSelf(this);
    // 傷害元素：取修飾裡第一個有的元素（火、水、冰、雷）；都沒有就走能量傷害（以該插槽的 MP 類型）
    const ESkillElementType HitElem = PrimaryElementOf(M);
    const FName HitMana = Slot.ManaTypeKey;
    // 命中處理做成工廠：分裂產物依自己的傷害倍率重新做一份
    auto MakeHit = [Dmg0 = Dmg, M, WeakVW2, WeakSelf, HitElem, HitMana](float Scale)
    {
    return TFunction<void(ICombatant*, FGridPos)>([Dmg = Dmg0 * Scale, M, WeakVW2, WeakSelf, HitElem, HitMana](ICombatant* Enemy, FGridPos HitPos)
    {
        if (!Enemy || !Enemy->IsAlive()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::FireOneProjectile", false, "Enemy_Enemy_IsAlive", TEXT("")); return; }
        // 走傷害管線（2026-12-24）
        const FDamageHitLocation HL = FDamageHitLocation::AtPoint(FVector(HitPos.X, HitPos.Y, HitPos.Z));   // 身體部位（2026-12-26）
        if (WeakSelf.IsValid())
            WeakSelf->DealModdedDamage(*Enemy, Dmg, HitElem, HitMana, HL, M);
        else
            FCombatResolver::DealSpellDamage(*Enemy, Dmg, HitElem, HitMana, nullptr, &HL);
        AVoxelWorldActor* VW2 = WeakVW2.Get();
        if (M.bFire)    USpellCaster::SpawnEffectTiles(VW2, "fire",  HitPos, 1);
        if (M.bWater)   USpellCaster::SpawnEffectTiles(VW2, "water", HitPos, 1);
        if (UElementalAuraComponent* AC = Enemy->GetAuraComp())
        {
            if (M.bFire)    AC->ApplyImmediate(ESkillElementType::Fire,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (M.bWater)   AC->ApplyImmediate(ESkillElementType::Water,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (M.bIce)     AC->ApplyImmediate(ESkillElementType::Ice,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (M.bThunder) AC->ApplyImmediate(ESkillElementType::Thunder,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (M.bWind)    AC->ApplyImmediate(ESkillElementType::Wind,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (M.bLight)   AC->ApplyImmediate(ESkillElementType::Light,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (M.bDark)    AC->ApplyImmediate(ESkillElementType::Dark,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (M.bPoison)  AC->ApplyImmediate(ESkillElementType::Poison,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (M.bMetal)   AC->ApplyImmediate(ESkillElementType::Metal,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (M.bWood)    AC->ApplyImmediate(ESkillElementType::Wood,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
            if (M.bEarth)   AC->ApplyImmediate(ESkillElementType::Earth,
                                UElementalAuraComponent::DefaultAuraDuration, Enemy->AsElementalTarget());
        }
        // B-11 修正：命中時觸發 AoE 爆炸 + 刻印位移效果
        // 對應 Godot SpellProjectile.cs:114-116（runner.Submit 在命中點執行整個 spell）
        if (VW2 && HitElem != ESkillElementType::None)   // 元素交給世界（CA 決定燃燒、蔓延）；投射物不自己處理
            if (FTileWorld3D* HitTW = VW2->GetTileWorld()) HitTW->ApplyElementalImpact(HitPos.X, HitPos.Y, HitPos.Z, HitElem);
        if (VW2 && WeakSelf.IsValid())   // 預設不爆炸、不破壞地形；有〔附加爆炸〕或〔可破壞地形〕才動（GatedBlast 是成員函式，要經 WeakSelf 呼叫）
            WeakSelf->GatedBlast(M, FGridPos(HitPos.X, HitPos.Y, HitPos.Z), 1 + FMath::Max(0, (int32)(M.DmgBonus * 2.f)), TerrainFracture::FFormRegistry::Impact());
        if (WeakSelf.IsValid())
            WeakSelf->ApplyModsToNearbyEnemies(M, HitPos, VW2);
    });
    };
    Proj->HitFactory = MakeHit;
    Proj->OnHitEnemy = MakeHit(1.f);
    // 命中地形（2027-01-02）：和命中敵人走同一組交接——元素交給世界、爆破請求交給地形破壞系統（GatedBlast 只在有〔附加爆炸〕或〔可破壞地形〕時才動）
    Proj->OnHitTerrain = [M, WeakVW2, WeakSelf, HitElem](FGridPos TilePos)
    {
        AVoxelWorldActor* VW2 = WeakVW2.Get();
        SC_DIAG(TerrainDiag, Info, TEXT("投射物撞地形 格=(%d,%d,%d) 元素=%d 可破壞地形=%d 爆炸等級=%d"), TilePos.X, TilePos.Y, TilePos.Z, (int32)HitElem, (int32)M.bDestroyTerrain, (int32)M.ExplosionTier);
        if (!VW2 || !WeakSelf.IsValid()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::FireOneProjectile.OnHitTerrain", false, "VW2_WeakSelf", TEXT("")); return; }
        if (HitElem != ESkillElementType::None)
            if (FTileWorld3D* HitTW = VW2->GetTileWorld()) HitTW->ApplyElementalImpact(TilePos.X, TilePos.Y, TilePos.Z, HitElem);
        WeakSelf->GatedBlast(M, TilePos, 1 + FMath::Max(0, (int32)(M.DmgBonus * 2.f)), TerrainFracture::FFormRegistry::Impact());
    };
    if (!ProjDefine.IsNone() && CurrentCastSpell.IsValid())
        StartProjectileDefine(Proj, ProjDefine, CurrentCastSpell);
    return Proj;
}

// 準星目標：前方 20 格內、與前進方向夾角最小（且 < 20°）的敵方單位
AActor* USpellCaster::PickAimTarget(FGridPos Origin, const FVector& Fwd, float RangeUnits)
{
    UWorld* W = GetWorld();
    UCombatantRegistrySubsystem* Reg = W ? W->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    ISpellCasterHost* Host = GetHost();
    if (!Reg || !Host) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::PickAimTarget", false, "Reg_Host", TEXT("")); return nullptr; }
    ICombatant& Me = Host->HostCombatant();
    const FVector O((float)Origin.X, (float)Origin.Y, (float)Origin.Z);
    const float R = WorldScale::Units(FMath::Max(RangeUnits, 20.f));
    float BestDot = FMath::Cos(FMath::DegreesToRadians(20.f));
    AActor* Best = nullptr;
    for (ICombatant* C : Reg->GetAllAlive())
    {
        if (!C || C == &Me || !C->AsActor() || !Me.IsHostileTo(*C)) { SC_EXIT(SpellExit, "USpellCaster::PickAimTarget", "C_C_Me_C_AsActor_Me_IsHostileTo_C"); continue; }
        const FGridPos P = C->GetPosition();
        const FVector To = FVector((float)P.X, (float)P.Y, (float)P.Z) - O;
        if (To.Size() > R || To.Size() < 1.f) { SC_EXIT(SpellExit, "USpellCaster::PickAimTarget", "To_Size_R_To_Size_1_f"); continue; }
        const float D = FVector::DotProduct(To.GetSafeNormal(), Fwd.GetSafeNormal());
        if (D > BestDot) { BestDot = D; Best = C->AsActor(); }
    }
    return Best;
}

void USpellCaster::ExecuteProjectileTotem(const FSpellSlot& Slot, FGridPos Origin, AVoxelWorldActor* VW)
{
    ISpellCasterHost* Host = GetHost();
    if (!Host) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteProjectileTotem", false, "Host", TEXT("")); return; }
    FSpellMods M = ReadMods(Slot);
    // 2026-12-31：容器動作的定義圖騰改成「發射當下就開始跑」（命中後的效果寫在〔等待命中〕之後），不再命中時才跑
    const FName ProjDefine = M.HitDefine;
    M.HitDefine = NAME_None;
    const FVector Fwd = Host->HostForward();
    const ProjectilePatterns::FBasis B = ProjectilePatterns::TileBasisOf(Fwd);

    // 一輪（volley）：多重射擊的發數 × 陣型的位置偏移 × 散射的方向；每一發都套用所有效果
    const int32 Shots = FMath::Max(1, M.MultiShot);
    const TArray<FVector> Dirs = ProjectilePatterns::ScatterDirections(B, Shots, Shots > 1 ? M.ScatterDeg : 0.f);
    TArray<FVector> Offs = M.ProjFormation.IsNone() ? TArray<FVector>() : ProjectilePatterns::FormationOffsets(M.ProjFormation, B, Shots);
    const int32 Burst = FMath::Max(1, M.BurstCount);
    const bool bOrbit = M.ProjFormation == FName(TEXT("orbit"));
    TWeakObjectPtr<USpellCaster> WeakSelf(this);
    TWeakObjectPtr<AVoxelWorldActor> WeakVW(VW);
    auto Volley = [WeakSelf, WeakVW, Slot, M, ProjDefine, Origin, Dirs, Offs, Shots]()
    {
        USpellCaster* Self = WeakSelf.Get();
        if (!Self) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteProjectileTotem", false, "Self", TEXT("")); return; }
        for (int32 i = 0; i < Shots; ++i)
        {
            FGridPos At = Origin;
            if (Offs.IsValidIndex(i))
            {
                const FVector O = Offs[i] * float(WorldScale::GrainCurrent);
                At.X += FMath::RoundToInt(O.X); At.Y += FMath::RoundToInt(O.Y); At.Z += FMath::RoundToInt(O.Z);
            }
            Self->FireOneProjectile(Slot, M, ProjDefine, At, Dirs[i], WeakVW.Get());
        }
    };
    UPhenomenonSubsystem* Ph = UPhenomenonSubsystem::Get(GetWorld());
    const float OrbitDelay = bOrbit ? ProjectilePatterns::OrbitSeconds : 0.f;   // 蓄勢環繞：先等 1 秒再一起射出
    for (int32 v = 0; v < Burst; ++v)
    {
        const float Delay = OrbitDelay + ProjectilePatterns::BurstInterval * float(v);   // 連射：每 0.1 秒一輪，MP 一次扣
        if (Delay <= 0.f || !Ph) Volley();
        else Ph->ScheduleAfter(Delay, Volley);
    }
}

void USpellCaster::ExecuteMorph(const FSpellSlot& Slot, FGridPos Origin, AVoxelWorldActor* VW)
{
    // 對應 Godot SpellCaster.cs:819-836：依 Totem.Id 分四支，各自完全不同的視覺效果
    // （2026-06-20 Round3 B-12 修正：原本不分支，統一塞 Stone 球體，跟變幻 buff 語意無關）
    const FName TotemId = Slot.TotemId;
    if (TotemId == "morph_speed" || TotemId == "morph_strengthen")
    {
        SpawnEffectTiles(VW, "water", Origin, 1);
    }
    else if (TotemId == "morph_flight")
    {
        if (FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr)
            GatedBlast(ReadMods(Slot), FGridPos(Origin.X, Origin.Y + 3, Origin.Z), 2);
    }
    else if (TotemId == "morph_invisible")
    {
        SpawnEffectTiles(VW, "water", Origin, 2);
    }
}

void USpellCaster::ExecuteDisplacement(const FString& ActionId, const FSpellSlot& Slot,
                                        AVoxelWorldActor* VW)
{
    ISpellCasterHost* Host = GetHost();
    if (!Host) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteDisplacement", false, "Host", TEXT("")); return; }
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;

    FVector Fwd = Host->HostForward();
    const int32 FX = FMath::Abs(Fwd.X) >= FMath::Abs(Fwd.Z) ? (Fwd.X > 0 ? 1 : -1) : 0;
    const int32 FZ = FMath::Abs(Fwd.Z) >  FMath::Abs(Fwd.X) ? (Fwd.Z > 0 ? 1 : -1) : 0;
    FGridPos Pos = Host->HostCombatant().GetPosition();

    if (ActionId == "act_dash" || ActionId == "act_dodge")
    {
        const int32 MaxSteps = (ActionId == "act_dodge") ? DodgeSteps : DashSteps;
        const int32 DX = (ActionId == "act_dodge") ? -FX : FX;
        const int32 DZ = (ActionId == "act_dodge") ? -FZ : FZ;
        FGridPos Final = Pos;
        for (int32 i = 1; i <= MaxSteps; ++i)
        {
            FGridPos Next(Pos.X + DX*i, Pos.Y, Pos.Z + DZ*i);
            if (TW && TW->GetTile(Next.X, Next.Y, Next.Z) != EMaterialType::Air) { SC_EXIT(SpellExit, "USpellCaster::ExecuteDisplacement", "TW_TW_GetTile_Next_X_Next_Y_Next_Z_EMaterialType_Air"); break; }
            Final = Next;
        }
        if (Final.X != Pos.X || Final.Z != Pos.Z)
            Host->HostSetLocation(
                WorldScale::TileToWorld(Final, TW ? TW->Height : WorldScale::DefaultWorldHeight));   // tile 座標換成世界座標（原本直接當公分用）；傳送式設位置（TeleportPhysics）
    }
    else // act_teleport / act_portal（對應 Godot SpellCaster.cs:853-857）
    {
        // B-13 修正：Godot 從最遠（20步）倒數找第一個空氣格，傳送到最遠可達空格
        // 原版向前掃描取最後空氣格，邏輯相近但步數錯誤（=240）且方向語意不同
        constexpr int32 MaxSteps = 20 * WorldScale::GrainCurrent;   // 20 格
        for (int32 i = MaxSteps; i >= 1; --i)
        {
            FGridPos Next(Pos.X + FX*i, Pos.Y, Pos.Z + FZ*i);
            if (!TW || TW->GetTile(Next.X, Next.Y, Next.Z) == EMaterialType::Air)
            {
                Host->HostTeleportTo(
                    WorldScale::TileToWorld(Next, TW ? TW->Height : WorldScale::DefaultWorldHeight),
                    Host->HostRotation());
                SC_EXIT(SpellExit, "USpellCaster::ExecuteDisplacement", "TW_TW_GetTile_Next_X_Next_Y_Next_Z_EMaterialType_Air");
                break;
            }
        }
    }
}

void USpellCaster::ExecuteSummon(const FSpellSlot& Slot, FGridPos Origin, AVoxelWorldActor* VW)
{
    // 召喚物 AI 本體延遲至 W-11，但補回 Godot SpellCaster.cs:873-892 的視覺占位效果，
    // 避免施放完全無聲無息（2026-06-20 Round3 B-5/B-14 修正：原為純空函式）。
    // Godot 的 fy 因 2D→3D 遷移後恆為 0（同 B-10 註解），故以 FZ 取代 fy 維持水平位移意圖。
    FVector Fwd(1.f, 0.f, 0.f);
    if (ISpellCasterHost* Host = GetHost()) Fwd = Host->HostForward();
    const int32 FX = FMath::Abs(Fwd.X) >= FMath::Abs(Fwd.Z) ? (Fwd.X > 0 ? 1 : -1) : 0;
    const int32 FZ = FMath::Abs(Fwd.Z) >  FMath::Abs(Fwd.X) ? (Fwd.Z > 0 ? 1 : -1) : 0;
    FGridPos Sp(Origin.X + FX*4, Origin.Y, Origin.Z + FZ*4);

    const FName TotemId = Slot.TotemId;
    if (FTileWorld3D* FxTW = VW ? VW->GetTileWorld() : nullptr)   // 特效：召喚（2027-01-02，EffectId::Summon）；位置＝召喚點 Sp 轉世界座標（公分），三種召喚共用
        UEffectPlayer::PlayAt(this, FName(EffectId::Summon), WorldScale::TileToWorld(Sp.X, Sp.Y, Sp.Z, FxTW->Height));
    if (TotemId == "summon_minion")
    {
        SpawnEffectTiles(VW, "fire", Sp, 1);
    }
    else if (TotemId == "summon_turret")
    {
        if (FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr)
            for (int32 dy = -1; dy <= 1; ++dy)
                TW->SetTile(Sp.X, Sp.Y + dy, Sp.Z, EMaterialType::Stone_Cobble);
    }
    else if (TotemId == "summon_guardian")
    {
        SpawnEffectTiles(VW, "water", Sp, 2);
    }
    SC_DIAG(SpellCaster, Detail, TEXT("ExecuteSummon AI deferred (W-11): %s"), *Slot.TotemId.ToString());
}

void USpellCaster::ExecuteDomain(const FSpellSlot& Slot, FGridPos Origin, AVoxelWorldActor* VW)
{
    // 對應 Godot SpellCaster.cs:896-918：依 Totem.Id 分三支，三種完全不同效果
    // （2026-06-20 Round3 B-15 修正：原本不分支，統一塞單次大爆炸）。
    // Godot 三個半徑/位移數值均為常數，未乘 Grain/DmgBonus（逐行對齊原始碼）。
    FTileWorld3D* TW = VW ? VW->GetTileWorld() : nullptr;
    if (!TW) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::ExecuteDomain", false, "TW", TEXT("")); return; }
    const FSpellMods M = ReadMods(Slot);
    const FName TotemId = Slot.TotemId;
    // 特效：圖騰領域啟動（2027-01-02，EffectId::Domain，三種圖騰共用；位置＝Origin 轉世界座標，縮放 1）
    UEffectPlayer::PlayAt(this, FName(EffectId::Domain), WorldScale::TileToWorld(Origin.X, Origin.Y, Origin.Z, TW->Height));

    if (TotemId == "domain_barrier")
    {
        // 環狀護欄：360 度繞圈，每 10 度在水平半徑 8 處設置 Stone（Y 與 Origin 同高）
        for (int32 Angle = 0; Angle < 360; Angle += 10)
        {
            const float Rad = (float)Angle * PI / 180.f;
            const int32 tx = Origin.X + (int32)(FMath::Cos(Rad) * 8.f);
            const int32 tz = Origin.Z + (int32)(FMath::Sin(Rad) * 8.f);
            if (TW->InBounds(tx, Origin.Y, tz))
                TW->SetTile(tx, Origin.Y, tz, EMaterialType::Stone_Cobble);
        }
    }
    else if (TotemId == "domain_terrain")
    {
        GatedBlast(ReadMods(Slot), Origin, 12);
    }
    else if (TotemId == "domain_weather")
    {
        // 天候操控（2027-01-01，docs/plan-天氣系統.md）：不再鋪一條水線，改成在半徑 16 格內臨時把當地天氣覆寫成小雨 60 秒
        // （覆寫只疊在排程之上，不動天氣排程；之後可改成由領域修飾選擇天氣種類）。半徑、時間、天氣種類是我補的
        if (UWeatherSubsystem* WS = GetWorld() ? GetWorld()->GetSubsystem<UWeatherSubsystem>() : nullptr)
            WS->AddOverride(FVector2D(Origin.X, Origin.Z), WorldScale::Units(16.f), FName(TEXT("light_rain")), 60.f, 1.f);
    }

    ApplyModsToNearbyEnemies(M, Origin, VW);
}

// ─────────────────────────────────────────────────────────────────────

void USpellCaster::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (CooldownRemaining > 0.f)
        {
            // 加速時流：自己的冷卻倒數流速 ×(1＋加成)
            float Flow = 1.f;
            if (ICombatant* Me = GetHostCombatant()) if (USpecialStatusComponent* SS = Me->GetSpecialStatusComp()) Flow += SS->TimeFlowBonus;
            CooldownRemaining = FMath::Max(0.f, CooldownRemaining - DeltaTime * Flow);
        }
    if (DeclareRemaining > 0.f)
        DeclareRemaining = FMath::Max(0.f, DeclareRemaining - DeltaTime);

    // 被打斷：在 Runner 推進之前處理，避免在執行迴圈中途清掉執行中的技能
    if (bInterruptPending)
    {
        bInterruptPending = false;
        if (!IsCastingNoInterrupt())
        {
            if (ChantWidget.IsValid() || Runner.IsChantPending() || DeclareRemaining > 0.f) EmotionHooks::Send(GetOwner(), TEXT("cast_interrupted"));   // 情緒：施法被打斷
            if (ChantWidget.IsValid() || Runner.IsChantPending()) CancelChant(TEXT("詠唱被打斷了"));
            if (UPathDrawWidget* PW = PathWidget.Get()) PW->CancelBy(TEXT("自訂路徑被打斷了，技能沒有發動（MP 不退還）"));
            const bool bDeclareCancelled = bChainLayerCancelled;   // 連鎖堆疊裡自己的層在 NotifyInterrupted 當下已取消（不退 MP）
            bChainLayerCancelled = false;
            if (DeclareRemaining > 0.f || bDeclareCancelled)   // 宣告窗口被打斷：不退 MP，進入短冷卻
            {
                DeclareRemaining = 0.f;
                CooldownRemaining = FMath::Max(CooldownRemaining, DeclareInterruptCooldown);
            }
            TSet<FName> KeepToggled;   // 開著的開關切換被動技能不會被擊退關掉
            for (const TPair<FString, FSkillRuntimeState>& KV : SkillStates)
                if (KV.Value.Cfg.bToggle && Runner.CountByTag(KV.Value.Tag) > 0) KeepToggled.Add(KV.Value.Tag);
            for (const FMarkRun& R : MarkRuns) KeepToggled.Add(R.Tag);   // 附在別人身上的標記不因為自己被擊退而消失
            Runner.PruneExceptTags(KeepToggled);   // 不退 MP
            for (TPair<FString, FSkillRuntimeState>& KV : SkillStates)
                if (KV.Value.Stage.IsActive()) { KV.Value.Stage.Current = 0; OnSkillSessionEnded(KV.Value); }
        }
    }
    TickMarks();
    TickProjectileRuns();
    if (NextAttackNegateLeft > 0.f) NextAttackNegateLeft = FMath::Max(0.f, NextAttackNegateLeft - DeltaTime);
    // 開關切換的「預設開啟」：裝備中的被動技能在載入或換組後自動開始一次（每 0.5 秒檢查；MP 不夠就下次再試）
    ToggleDefaultTimer -= DeltaTime;
    if (ToggleDefaultTimer <= 0.f)
    {
        ToggleDefaultTimer = 0.5f;
        if (ISpellCasterHost* H = GetHost())
        if (H->HostCombatant().IsAlive())
        {
            FSpellLoadout& Lo = SpellGroups.GetActiveLoadout();
            for (const FSpellArray& Sp : Lo.Slots)
            {
                if (!Sp.IsValid() || !Sp.ModifyConfig.bToggle || !Sp.ModifyConfig.bToggleDefaultOn) { SC_EXIT(SpellExit, "USpellCaster::TickComponent", "Sp_IsValid_Sp_ModifyConfig_bToggle_Sp_ModifyConfig_bTogg"); continue; }
                FSkillRuntimeState& Ts = GetSkillState(Sp, ReadModsAll(Sp).CdLimit);
                if (Ts.bToggleDefaultApplied) { SC_EXIT(SpellExit, "USpellCaster::TickComponent", "Ts_bToggleDefaultApplied"); continue; }
                if (Runner.CountByTag(Ts.Tag) > 0 || TryCast(Sp, CompileSpell(Sp))) Ts.bToggleDefaultApplied = true;
            }
        }
    }
    // 每個技能的按鍵進度逾時與次數回復
    for (TPair<FString, FSkillRuntimeState>& KV : SkillStates)
    {
        FSkillRuntimeState& S = KV.Value;
        S.Stage.Tick(DeltaTime);
        if (S.Stage.ConsumeSessionEnded()) OnSkillSessionEnded(S);
        if (S.RegainTimer > 0.f)
        {
            S.RegainTimer -= DeltaTime;
            if (S.RegainTimer <= 0.f)
            {
                S.Charges.GainOne();   // 冷卻跑完：多一次可用機會
                S.RegainTimer = (!S.Charges.IsFull() && S.RegainSeconds > 0.f) ? S.RegainSeconds : 0.f;   // 還沒存滿就接著算下一次
            }
        }
    }

    SpellHost::ClearSignalsForNewFrame();
    Runner.Tick(DeltaTime);
    PollChant();   // 有執行停在詠唱刻印：彈出詠唱視窗（2026-12-27）
}

// ─────────────────────────────────────────────────────────────────────
//  BuildContext — 從 Spell + 已編譯 Code 建立 FExecutionContext
//  TryCast 和 OnBuildComboContext 共用，避免 delegate 設定重複
// ─────────────────────────────────────────────────────────────────────
FString USpellCaster::SkillKeyOf(const FSpellArray& Spell)
{
    return FString::Printf(TEXT("%s#%08x"), *Spell.Name, GetTypeHash(Spell.GraphDocJson));
}

USpellCaster::FSkillRuntimeState& USpellCaster::GetSkillState(const FSpellArray& Spell, float CdSeconds)
{
    const FString Key = SkillKeyOf(Spell);
    FSkillRuntimeState& S = SkillStates.FindOrAdd(Key);
    S.Cfg = Spell.ModifyConfig;
    S.RegainSeconds = FMath::Max(0.f, CdSeconds);
    S.Stage.Configure(S.Cfg.Stages, S.Cfg.StageWindowSec);
    if (!S.bInit)
    {
        S.bInit = true;
        S.Tag = FName(*Key);
        S.Charges.Max = FMath::Max(1, S.Cfg.MaxCharges);
        S.Charges.Current = S.Charges.Max;   // 新技能一開始是滿的
    }
    else S.Charges.Configure(S.Cfg.MaxCharges);
    return S;
}

void USpellCaster::OnSkillSessionEnded(FSkillRuntimeState& S)
{
    // 整串結束：開始算冷卻（次數回復）；已經在算就讓它繼續
    if (S.UsesCharges() && S.RegainSeconds > 0.f && S.RegainTimer <= 0.f && !S.Charges.IsFull())
        S.RegainTimer = S.RegainSeconds;
}

void USpellCaster::SetSkillGatherProgress(const FSpellArray& Spell, float Pct)
{
    FSkillRuntimeState& S = GetSkillState(Spell, ReadModsAll(Spell).CdLimit);
    S.GatherPct = Pct < 0.f ? -1.f : FMath::Clamp(Pct, 0.f, 1.f);
}

void USpellCaster::GetSkillTileState(const FSpellArray& Spell, FSkillTileState& Out) const
{
    const FSkillRuntimeState* S = SkillStates.Find(SkillKeyOf(Spell));
    const FSkillModifyConfig& Cfg = Spell.ModifyConfig;
    Out.MaxCharges = FMath::Max(1, Cfg.MaxCharges);
    Out.Charges    = S ? S->Charges.Current : Out.MaxCharges;
    Out.bStageRing = S && Cfg.Stages > 1 && S->Stage.IsActive();   // 還在進行中＝不是最後一段
    Out.GatherPct  = S ? S->GatherPct : -1.f;
    Out.CooldownRemaining = (S && S->RegainTimer > 0.f && S->Charges.Current <= 0) ? S->RegainTimer : 0.f;
    const bool bUsesCharges = Out.MaxCharges > 1 || (S && S->RegainSeconds > 0.f);

    bool bUsable = true;
    if (bUsesCharges && Out.Charges <= 0 && !Out.bStageRing) bUsable = false;   // 沒次數（分段進行中接著按不需要次數）
    if (Out.GatherPct >= 0.f && Out.GatherPct < 1.f) bUsable = false;           // 還沒集滿
    if (const ISpellCasterHost* Host = GetHost())
    {
        if (Host->HostCannotUseMana()) bUsable = false;
        else
        {
            const FSpellMods M = ReadModsAll(Spell);
            const float Need = FAbilityPointCalculator::CalculateMpCost(Spell) * (1.f + M.MpLimit);
            if (Need > Host->HostGetMp() + KINDA_SMALL_NUMBER) bUsable = false;   // MP 不夠
        }
        if (FAbilityPointCalculator::ExceedsLevelCap(Spell, Host->HostLevel())) bUsable = false;
    }
    // 開關切換：開著＝照常（而且隨時能關，不看 MP）；關著＝HUD 稍微變暗
    Out.bToggle   = Cfg.bToggle;
    Out.bToggleOn = Cfg.bToggle && S && Runner.CountByTag(S->Tag) > 0;
    if (Out.bToggleOn) bUsable = true;
    Out.bUsable = bUsable;
}

bool USpellCaster::GrantSkillCharge(const FSpellArray& Spell)
{
    FSkillRuntimeState* S = SkillStates.Find(SkillKeyOf(Spell));
    return S ? S->Charges.GainOne() : false;
}

bool USpellCaster::GetSkillChargeInfo(const FSpellArray& Spell, int32& OutCurrent, int32& OutMax, int32& OutStage, int32& OutStages) const
{
    // 還沒施放過的技能沒有狀態：用技能設定推出初始值（次數是滿的、段 0）
    const FSkillRuntimeState* S = SkillStates.Find(SkillKeyOf(Spell));
    OutMax    = FMath::Max(1, Spell.ModifyConfig.MaxCharges);
    OutCurrent = S ? S->Charges.Current : OutMax;
    OutStages = FMath::Max(1, Spell.ModifyConfig.Stages);
    OutStage  = S ? S->Stage.Current : 0;
    return true;
}

void USpellCaster::NotifyInterrupted(bool bFromDamage)
{
    if (bFromDamage)
        if (ICombatant* Me = GetHostCombatant())
            if (USpecialStatusComponent* SS = Me->GetSpecialStatusComp())
                if (SS->bProtectsCasting) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::NotifyInterrupted", false, "SS_bProtectsCasting", TEXT("")); return; }
    bInterruptPending = true;   // 下一次 Tick 處理（現在可能正在 Runner 迴圈裡）
    // 連鎖堆疊裡自己的層要「立刻」取消：對方的層可能正在結算中（同一個結算迴圈裡，晚一點取消就已經結算完了）。不可打斷擋得住
    if (!IsCastingNoInterrupt())
        if (UChainSubsystem* CS = UChainSubsystem::Get(this))
            if (CS->GetStack().CancelOwner(UChainSubsystem::KeyOf(GetOwner())) > 0) bChainLayerCancelled = true;
}

bool USpellCaster::IsCastingNoInterrupt() const
{
    const UChainSubsystem* CS = UChainSubsystem::Get(this);
    const uint64 Me = UChainSubsystem::KeyOf(GetOwner());
    for (const TPair<FString, FSkillRuntimeState>& KV : SkillStates)
    {
        if (!KV.Value.Cfg.bNoInterrupt) { SC_EXIT(SpellExit, "USpellCaster::IsCastingNoInterrupt", "KV_Value_Cfg_bNoInterrupt"); continue; }
        if (KV.Value.Stage.IsActive() || Runner.CountByTag(KV.Value.Tag) > 0) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::IsCastingNoInterrupt", false, "KV_Value_Stage_IsActive_Runner_CountByTag_KV_Value_Tag_0", TEXT("")); return true; }
        if (CS && const_cast<UChainSubsystem*>(CS)->GetStack().HasPendingLabel(Me, KV.Key)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::IsCastingNoInterrupt", false, "CS_const_cast_UChainSubsystem_CS_GetStack_HasPendingLabe", TEXT("")); return true; }
    }
    return false;
}

bool USpellCaster::CanNegateChain(const FSpellArray& Spell)
{
    return ReadModsAll(Spell).NegateScope != FChainStack::ENegateScope::None;
}

bool USpellCaster::SpellDealsDamage(const FSpellArray& Spell)
{
    // 會造成傷害：投射物容器，或有投射物／範圍衝擊／戰技動作
    if (Spell.Container == EContainerType::Projectile) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::SpellDealsDamage", false, "Spell_Container_EContainerType_Projectile", TEXT("")); return true; }
    for (const FSpellSlot& S : Spell.Slots)
        for (const FEngraveData& E : S.LocalEngravings)
        {
            if (E.Category != EEngraveCategory::Action) { SC_EXIT(SpellExit, "USpellCaster::SpellDealsDamage", "E_Category_EEngraveCategory_Action"); continue; }
            const FString Id = E.EngraveId.ToString();
            if (Id.StartsWith(TEXT("act_projectile")) || Id.StartsWith(TEXT("act_area")) || Id.StartsWith(TEXT("act_technique"))) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::SpellDealsDamage", false, "Id_StartsWith_TEXT_act_projectile_Id_StartsWith_TEXT_act", TEXT("")); return true; }
        }
    return false;
}

void USpellCaster::CancelSustained(FName KeyFilter)
{
    for (TPair<FString, FSkillRuntimeState>& KV : SkillStates)
    {
        FSkillRuntimeState& S = KV.Value;
        if (!S.bSustained || Runner.CountByTag(S.Tag) == 0) { SC_EXIT(SpellExit, "USpellCaster::CancelSustained", "S_bSustained_Runner_CountByTag_S_Tag_0"); continue; }
        if (!KeyFilter.IsNone() && !S.Keys.Contains(KeyFilter)) { SC_EXIT(SpellExit, "USpellCaster::CancelSustained", "KeyFilter_IsNone_S_Keys_Contains_KeyFilter"); continue; }
        Runner.PruneByTag(S.Tag, /*bRefund=*/false);   // 不退 MP
        S.bToggledOn = false;
    }
}

void USpellCaster::ApplyOutOfStackNegate(const FSpellMods& Fx, FChainStack& Stk, int32 Idx, const FSpellArray& Spell)
{
    // 對象：堆疊裡自己這一層下面、最靠近的「別人的、還沒被無效」的那一層的擁有者
    const uint64 MyKey = UChainSubsystem::KeyOf(GetOwner());
    uint64 OppKey = 0;
    const TArray<FChainLayer>& Layers = Stk.GetLayers();
    for (int32 i = FMath::Min(Idx, Layers.Num()) - 1; i >= 0; --i)
        if (Layers[i].OwnerKey != MyKey && !Layers[i].bNegated) { SC_EXIT(SpellExit, "USpellCaster::ApplyOutOfStackNegate", "Layers_i_OwnerKey_MyKey_Layers_i_bNegated"); OppKey = Layers[i].OwnerKey; break; }
    UCombatantRegistrySubsystem* Reg = GetWorld() ? GetWorld()->GetSubsystem<UCombatantRegistrySubsystem>() : nullptr;
    ICombatant* Opp = nullptr;
    if (OppKey != 0 && Reg)
        for (ICombatant* C : Reg->GetAllAlive()) if (C && C->AsActor() && UChainSubsystem::KeyOf(C->AsActor()) == OppKey) { Opp = C; break; }
    if (!Opp) { SC_DIAG(Chain, Info, TEXT("「%s」的無效化找不到對方"), *Spell.Name); return; }
    USpellCaster* OppCaster = Opp->AsActor()->FindComponentByClass<USpellCaster>();
    if (Fx.OutOfStackScope == TEXT("next"))
    {
        if (OppCaster) OppCaster->NextAttackNegateLeft = NextAttackNegateSec;
        SC_DIAG(Chain, Info, TEXT("「%s」：對方的下一次攻擊會被無效化（%.0f 秒內）"), *Spell.Name, NextAttackNegateSec);
        return;
    }
    // held／held_elem：取消對方正在持續的能力（開關、被動、持續生效型）與持續中的領域（領域要我方 MP 類型優先級至少等於它）
    if (OppCaster) OppCaster->CancelSustained(Fx.HeldKey);
    if (UZoneSubsystem* ZS = UZoneSubsystem::Get(this))
        ZS->RemoveOwnedBy(Opp->AsActor(), Fx.HeldKey, SpellManaPrio(Spell));
    SC_DIAG(Chain, Info, TEXT("「%s」：取消對方正在持續的%s能力"), *Spell.Name, Fx.HeldKey.IsNone() ? TEXT("所有") : *Fx.HeldKey.ToString());
}

int32 USpellCaster::SpellManaPrio(const FSpellArray& Spell)
{
    TArray<FName> Keys;
    for (const FSpellSlot& S : Spell.Slots) if (!S.ManaTypeKey.IsNone()) Keys.Add(S.ManaTypeKey);
    return FManaPriority::MaxOf(Keys);
}

bool USpellCaster::IsBlockedByZone(const FSpellArray& Spell, FString& OutWhy) const
{
    UZoneSubsystem* Zones = UZoneSubsystem::Get(this);
    ICombatant* Me = GetHostCombatant();
    if (!Zones || !Me) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::IsBlockedByZone", false, "Zones_Me", TEXT("")); return false; }
    TArray<FName> Ids;
    for (const FSpellSlot& S : Spell.Slots) for (const FEngraveData& E : S.LocalEngravings) Ids.Add(E.EngraveId);
    for (const FEngraveData& E : Spell.GlobalEngravings) Ids.Add(E.EngraveId);
    TArray<FName> Keys = FZoneRules::SkillKeysFromEngraveIds(Ids);
    Keys.Append(FZoneRules::MpKeysFromSpell(Spell));
    return Zones->IsCastBlocked(*Me, Keys, ChainPriority::Compose(ChainPriority::LawTierOf(Ids), SpellManaPrio(Spell), ChainPriority::ElementTierOf(Ids)), SpellManaPrio(Spell), OutWhy);
}

int32 USpellCaster::ChainPriorityOf(const FSpellArray& Spell)
{
    TArray<FName> Ids;
    for (const FSpellSlot& S : Spell.Slots) for (const FEngraveData& E : S.LocalEngravings) Ids.Add(E.EngraveId);
    for (const FEngraveData& E : Spell.GlobalEngravings) Ids.Add(E.EngraveId);
    // 合併優先級：法則 > MP 層次 > 屬性（2026-12-28 你定案）
    return ChainPriority::Compose(ChainPriority::LawTierOf(Ids), SpellManaPrio(Spell), ChainPriority::ElementTierOf(Ids));
}

TSharedPtr<const USpellCaster::FCompiledDefines> USpellCaster::GetDefines(const FSpellArray& Spell)
{
    if (!Spell.HasGraphDoc()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::GetDefines", false, "Spell_HasGraphDoc", TEXT("")); return nullptr; }
    const uint32 Key = GetTypeHash(Spell.GraphDocJson);
    if (const TSharedPtr<FCompiledDefines>* Found = DefineCache.Find(Key)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::GetDefines", false, "const_TSharedPtr_FCompiledDefines_Found_DefineCache_Find", TEXT("")); return *Found; }

    TSharedPtr<FCompiledDefines> Out = MakeShared<FCompiledDefines>();
    FSpellGraphDocSaveData Doc; FSpellGraph G; FSpellGraphContents C; FString Err;
    if (FSpellSaveSystem::LoadGraphDocFromString(Spell.GraphDocJson, Doc) && FSpellGraphDocSaveData::ToParts(Doc, G, C, &Err))
    {
        FCondExpr GuardExpr;
        if (FNodeContentLowering::LowerEntryGuard(G, C, GuardExpr))
        {
            Out->GuardCode = FSpellCompiler::CompileGuard(GuardExpr);
            Out->bHasGuard = !Out->GuardCode.IsEmpty();
        }
        for (const FGraphNode& N : G.Nodes)
        {
            if (N.Kind != EGraphNodeKind::Define || N.Name.IsNone()) { SC_EXIT(SpellExit, "USpellCaster::GetDefines", "N_Kind_EGraphNodeKind_Define_N_Name_IsNone"); continue; }
            FLowerResult Low = FNodeContentLowering::LowerDefine(G, C, N.Id);
            if (!Low.Ok()) { SC_DIAG(SpellCaster, Warn, TEXT("定義圖騰「%s」降階有問題，略過"), *N.Name.ToString()); continue; }
            Out->Code.Add(N.Name, FSpellCompiler::Compile(Low.Blocks, TMap<FName, FName>()));
            if (N.Stage >= 2) Out->StageToDefine.Add(N.Stage, N.Name);
        }
    }
    else SC_DIAG(SpellCaster, Warn, TEXT("技能「%s」的節點圖文件讀不出來：%s"), *Spell.Name, *Err);
    DefineCache.Add(Key, Out);
    return Out;
}

bool USpellCaster::RunDefine(const FSpellArray& Spell, FName DefineName, int32 ParentDepth, float MpCost)
{
    if (ParentDepth >= FSafetyGuard::MaxComboDepth) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::RunDefine", false, "ParentDepth_FSafetyGuard_MaxComboDepth", TEXT("")); return false; }
    const TSharedPtr<const FCompiledDefines> Defs = GetDefines(Spell);
    const TArray<FInstruction>* Code = Defs ? Defs->Code.Find(DefineName) : nullptr;
    if (!Code || Code->IsEmpty()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::RunDefine", false, "Code_Code_IsEmpty", TEXT("")); return false; }
    TUniquePtr<FExecutionContext> Ctx = BuildContext(Spell, *Code);
    if (!Ctx) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::RunDefine", false, "Ctx", TEXT("")); return false; }
    Ctx->DefineDepth = ParentDepth + 1;
    Runner.Submit(MoveTemp(Ctx), MpCost);
    return true;
}

bool USpellCaster::HandleDefineCall(const FSpellArray& Spell, FName DefineName, FExecutionContext& Caller)
{
    if (HandleProjectileOp(DefineName, Caller)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::HandleDefineCall", false, "HandleProjectileOp_DefineName_Caller", TEXT("")); return true; }
    const TSharedPtr<const FCompiledDefines> Defs = GetDefines(Spell);
    if (!Defs || !Defs->Code.Contains(DefineName)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::HandleDefineCall", false, "Defs_Defs_Code_Contains_DefineName", TEXT("")); return false; }
    RunDefine(Spell, DefineName, Caller.DefineDepth, 0.f);
    // 呼叫的是某一「段」：跳到那一段執行，目前這串就結束了（目前段不改變）
    for (const TPair<int32, FName>& P : Defs->StageToDefine)
        if (P.Value == DefineName) { SC_EXIT(SpellExit, "USpellCaster::HandleDefineCall", "P_Value_DefineName"); Caller.State = EExecutionState::Completed; break; }
    return true;
}

TSharedRef<FSpellGlobalState> USpellCaster::GetSharedGlobalState()
{
    static TSharedRef<FSpellGlobalState> Shared = MakeShared<FSpellGlobalState>();
    return Shared;
}

FSpellHostEnv USpellCaster::MakeHostEnv() const
{
    FSpellHostEnv Env;
    Env.Host        = GetHost();
    Env.Actor       = Env.Host ? Env.Host->HostActor() : nullptr;
    Env.World       = GetWorld();
    Env.TileWorld   = CachedVoxelWorld ? CachedVoxelWorld->GetTileWorld() : nullptr;
    TWeakObjectPtr<const USpellCaster> WeakThis(this);
    Env.GetEnemyMgr = [WeakThis]() -> AEnemyManager*
    {
        const USpellCaster* C = WeakThis.Get();
        return C ? C->CachedEnemyMgr.Get() : nullptr;
    };
    return Env;
}

TUniquePtr<FExecutionContext> USpellCaster::BuildContext(const FSpellArray& Spell,
                                                         const TArray<FInstruction>& Code)
{
    if (!GetHost()) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::BuildContext", false, "GetHost", TEXT("")); return nullptr; }

    auto Ctx     = MakeUnique<FExecutionContext>(Code);
    Ctx->Globals = GetSharedGlobalState();
    Ctx->OwnerTag = FName(*SkillKeyOf(Spell));   // 這個執行屬於哪個技能（快速取消、不可打斷用）
    if (IsPlayerCaster()) Ctx->RequestChantFn = []() {};   // 玩家的執行遇到詠唱刻印要停下來問（Tick 輪詢）；NPC 沒設＝直接放行

    // 通用分組（實作在 Private/SpellHost/，換遊戲時逐組重寫）
    const FSpellHostEnv Env = MakeHostEnv();
    SpellHost::BindEntityQueries(*Ctx, Env);
    SpellHost::BindRunes(*Ctx, Env);
    SpellHost::BindSpatial(*Ctx, Env);
    SpellHost::BindStats(*Ctx, Env);
    SpellHost::BindSignals(*Ctx);
    SpellHost::BindStatus(*Ctx, Env, this);

    // 技能呼叫：依賴本遊戲的圖騰執行器（ResolveTotem），留在這裡
    {
        auto SlotLookup = MakeShared<TMap<FName, FSpellSlot>>();
        for (int32 i = 0; i < Spell.Slots.Num(); ++i)
        {
            const FSpellSlot& S = Spell.Slots[i];
            if (S.IsEmpty()) { SC_EXIT(SpellExit, "USpellCaster::BuildContext", "S_IsEmpty"); continue; }
            FName Key = S.Name.IsNone()
                ? FName(*FString::Printf(TEXT("slot_%d"), i))
                : S.Name;
            FSpellSlot WithGlobals = S;   // 全域刻印也算進每個插槽（面板存的技能，能量圖騰上的修飾是全域刻印）
            WithGlobals.LocalEngravings.Append(Spell.GlobalEngravings);
            SlotLookup->Add(Key, WithGlobals);
        }
        TWeakObjectPtr<USpellCaster>     WeakThis(this);
        TWeakObjectPtr<AVoxelWorldActor> WeakVW(CachedVoxelWorld.Get());
        const TSharedRef<FSpellArray> SpellCopy = MakeShared<FSpellArray>(Spell);   // 呼叫定義圖騰時要用（執行可能比這次施放的參考活得久）
        Ctx->InvokeTotemFn = [WeakThis, SlotLookup, WeakVW, SpellCopy](FExecutionContext& C, FName TotemName)
        {
            USpellCaster* Caster = WeakThis.Get();
            if (!Caster) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::BuildContext", false, "Caster", TEXT("")); return; }
            const FSpellSlot* Slot = SlotLookup->Find(TotemName);
            if (!Slot)
            {
                // 不是圖騰插槽：試著當成節點圖的定義圖騰（呼叫定義、段）
                if (Caster->HandleDefineCall(*SpellCopy, TotemName, C)) { SC_DECISION_CHANGE(SpellExit, "USpellCaster::BuildContext", false, "Caster_HandleDefineCall_SpellCopy_TotemName_C", TEXT("")); return; }
                C.DoneTotems.Add(TotemName);
                SC_EXIT(SpellExit, "USpellCaster::BuildContext", "Slot");
                return;
            }
            bool bAtHit = C.FixedOrigin.IsSet();
            Caster->ResolveTotem(TotemName, *Slot, C, bAtHit, WeakVW.Get());
        };
    }

    return Ctx;
}
