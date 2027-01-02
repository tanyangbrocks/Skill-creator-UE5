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
#include "CharacterStats.h"
#include "ActionBus.h"
#include "ISpellCasterHost.h"
#include "NPCIdentity.h"
#include "ICapturable.h"
#include "NPCActionTypes.h"
#include "CreatureTypes.h"
#include "ElementType.h"
#include "GridKnockbackMover.h"
#include "NPCBehavior.h"
#include "ItemStack.h"
#include "SpellArray.h"
#include "IInteractable.h"
#include "ANPCCharacter.generated.h"

class UAbilitySystemComponent;
class USpellCaster;
class USkillCreatorAttributeSet;
class USkeletalMeshComponent;
class UNPCMemoryComponent;
class UNPCPerceptionComponent;
class UElementalAuraComponent;
class USpecialStatusComponent;
class UCharacterStateComponent;
class USurvivalComponent;
class UInventoryComponent;
class UEquipmentComponent;
class AVoxelWorldActor;
class AEnemyManager;
class FWorldInterfaceAdapter;
class ASkillCreatorCharacter;

// NPC 回話／結束對話的通知（對話介面訂閱；非動態委派，純 C++）
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnNPCReply, const FString& /*Dialogue*/, const FString& /*Emotion*/);
DECLARE_MULTICAST_DELEGATE(FOnNPCTalkEnded);

// NPC 的「身體」（docs/plan-base-npc-system.md §四）。參考 AEnemy 的既有模式但不繼承它——
// 語義上 NPC 不是敵人，獨立類別比較不會把「永遠敵對」的假設帶進來（沿用本專案「三行重複
// 好過早抽象」的慣例，跟 ASkillCreatorCharacter/AEnemy 各自獨立實作 TakePhysicalDamage 同一個道理）。
UENUM(BlueprintType)
enum class ENPCDisposition : uint8
{
    Neutral,   // 預設：不主動攻擊玩家
    Hostile,   // 被玩家攻擊後轉換；持續到 HostileCooldown 計時結束或死亡
};

// NPC 通用狀態機（2026-12-26；docs/plan-npc-framework.md §四）。由旗標與 Disposition 算出，AI 依它切換行為。
// 優先序（高→低）：Unconscious > Talking > Avoid > Flee > Combat > Eat > Drink > Follow > Wander
UENUM(BlueprintType)
enum class ENPCState : uint8
{
    // 新值只能加在尾端（存檔／資料用到）
    Wander, Talking, Flee, Follow, Combat, Unconscious,
    Avoid,   // 迴避危險（腳下或身邊有火、岩漿、有害液體等）
    Eat,     // 站著吃（物品欄有食物且飽足／口渴低於門檻）
    Drink    // 走到水邊喝水
};

UCLASS()
class SKILLCREATORRUNTIME_API ANPCCharacter
    : public APawn
    , public ICreature
    , public ICombatant
    , public IElementalTarget
    , public ISnapshottable
    , public IAbilitySystemInterface
    , public IInteractable
    , public ISpellCasterHost
    , public ICapturable
{
    GENERATED_BODY()
public:
    ANPCCharacter();

    // ── GAS ───────────────────────────────────────────────────────
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
    TObjectPtr<UAbilitySystemComponent> AbilitySystemComp;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="GAS")
    TObjectPtr<USkillCreatorAttributeSet> Attrs;

    virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC")
    FNPCIdentity Identity;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC")
    FCharacterStats Stats;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC")
    ENPCDisposition Disposition = ENPCDisposition::Neutral;

    // 暫定 15 秒，純占位數值待平衡（docs/plan-base-npc-system.md §九 開放問題 Q2）
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC")
    float HostileCooldownDuration = 15.f;
    float HostileCooldownRemaining = 0.f;
    TWeakObjectPtr<AActor> LastAttacker;       // 最近攻擊過我的實體（個體暫時敵對用）
    float LastAttackerRemaining = 0.f;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC")
    FGridPos GridPosition;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC")
    FGridPos SpawnGridPos;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC")
    float Hp = 50.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC")
    float MaxHp = 50.f;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<USkeletalMeshComponent> MeshComp;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UNPCMemoryComponent> MemoryComp;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UNPCPerceptionComponent> PerceptionComp;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UElementalAuraComponent> AuraComp;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<USpecialStatusComponent> SpecialStatusComp;
    // 與玩家共用的系統（2026-12-26）：同一組生存規則、物品欄、裝備欄
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UCharacterStateComponent> StateComp;

    // 情緒（2026-12-31；與玩家共用同一個元件）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<class UEmotionComponent> EmotionComp;

    // 手持物品（2026-12-31；與玩家共用）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<class UHeldItemComponent> HeldItemComp;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<USurvivalComponent> SurvivalComp;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UInventoryComponent> InventoryComp;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<UEquipmentComponent> EquipmentComp;
    // 錢袋（NPC 的現金；個人交易與商人現金；2026-12-27）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
    TObjectPtr<class UWalletComponent> WalletComp;

    UPROPERTY() TObjectPtr<AVoxelWorldActor> CachedVoxelWorld;
    UPROPERTY() TObjectPtr<AEnemyManager>    CachedEnemyMgr;

    // 隨機遊蕩狀態（docs/plan-base-npc-system.md §五，UBTTask_WanderRandomly 讀寫）。
    // 放在 Pawn 本身而不是 BT NodeMemory，跟 AEnemy::PatrolDir 同一個慣例。
    UPROPERTY() FGridPos WanderTarget;
    UPROPERTY() bool     bHasWanderTarget = false;

    // NAV-2: 路徑快取（UBTTask_WanderRandomly / NPCFollow / NPCFlee 讀寫）
    TArray<FGridPos> CachedPath;
    int32            PathStep    = 0;
    float            MoveAccum   = 0.f;   // 移動時間累積（GridMove::ConsumeSteps；遊戲單位/秒計速）
    FGridPos         CachedGoal;
    bool             bPathDirty  = true;
    UPROPERTY() float    WanderRetryTimer = 0.f;

    // M-NPC-4: last LLM inference result (M-NPC-5 dialogue UI reads these).
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC|Brain")
    FString LastDialogue;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC|Brain")
    FString LastEmotion;

    // M-NPC-6: action flags read by BT Tasks (UBTTask_NPCFlee / UBTTask_NPCFollow).
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC|Brain")
    bool bFleeRequested = false;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC|Brain")
    TObjectPtr<AActor> FollowTarget = nullptr;

    // M-NPC-4: trigger a full LLM round-trip. PlayerInput may be empty (proximity / observation).
    // Result is delivered asynchronously; HandleBrainResponse fires on game thread.
    // 回傳 false＝大腦沒準備好（沒有送出）
    bool TriggerDialogue(const FString& PlayerInput = TEXT(""));

    // ── 通用架構（2026-12-26）──────────────────────────────────
    // 子類 Id 與行為資料（InitializeIdentity 時由 FNPCBehaviorRegistry 查表套用）
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC")
    FName SubtypeId;
    FNPCBehaviorDef Behavior;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC|State")
    bool bTalking = false;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="NPC|State")
    bool bUnconscious = false;
    // 逃跑剩餘秒數（>0＝逃跑中）；被打且 Behavior.OnHurt==Flee 時設定。LLM 的 Flee 行動則用 bFleeRequested（持續到被取消）
    float FleeRemaining = 0.f;
    TWeakObjectPtr<ASkillCreatorCharacter> TalkPartner;

    ENPCState GetNPCState() const;

    // 物品欄（InventoryComp，與玩家同一個組件）；GiveItem 行動從這裡扣。把一部分交給玩家，回傳實際給出的數量
    int32 GiveGoodsTo(ASkillCreatorCharacter* Player, EItemId Item, int32 Count);

    // ── 生存需求（每 0.5 秒由 UpdateNeeds 重算；AI 讀這些旗標切換狀態）──
    bool    bWantsEat   = false;   // 飽足／口渴低於門檻、且物品欄有對應食物
    int32   EatPickSlot = -1;      // 要吃的槽位
    bool    bWantsDrink = false;   // 口渴低於門檻、沒有可喝的物品 → 要去水邊（滿 95 才停，避免在門檻附近來回）
    bool    bInDanger   = false;   // 身邊有危險
    FIntPoint AvoidDir  = FIntPoint(0, 0);   // 迴避方向（tile 步，已朝遠離危險）
    float   NeedsTimer  = 0.f;
    bool    bWantsDrinkLatch = false;
    void    UpdateNeeds();
    // 命中攻擊力：Stats.Power > 0 以它為準，否則用行為資料
    float   GetAttackPower() const;

    // ── 固有身份帶的東西（武器、裝備、物品、技能組合；一定程度隨機，2026-12-26）──
    // 以 NPC Id 為種子抽取，同一個 NPC 每次出現抽到同一組。InitializeIdentity 完成後呼叫
    void ApplyLoadout(FName NPCId);
    // 目前持有的技能組合（範本 Id 與完整技能整構）；之後玩家的探查類技能讀這個
    TArray<FName>      SpellTemplateIds;
    TArray<FSpellArray> Spells;
    FString DescribeSpells() const;   // 技能構成的文字描述（探查用）

    // ── 法力與施法 ──
    float Mp = 40.f;
    float MaxMp = 40.f;
    // 分池法力（行為資料的 ManaPools 非空時才用）：各 MP 類型目前值；Mp／MaxMp 維持為各池加總
    TMap<FName, float> ManaPoolCurrent;
    TMap<FName, float> LastManaPaid;          // 最近一次扣的各池金額（取消技能退還時按此比例退）
    bool  HasMana(const TMap<FName, float>& CostByType, float TotalIfUnbound) const;
    void  RecomputeMpSummary();
    float SpellCooldown = 0.f;        // 距離下次能施放的秒數
    // 施法器：直接重用 USpellCaster（施法器解耦 步驟 4；SetHost(this)），所有容器與積木都能放。
    // 與交接文件的差異：沒有另外拆 FSpellCastCore，見 docs/給電腦端-施法解耦驗證清單.md 步驟 4 結果。
    UPROPERTY() TObjectPtr<USpellCaster> SpellCasterComp;
    // 身份優先的施法等級：先查「身份→等級」資料表（Identity.Role，現在是空表），查不到用行為資料的 FallbackSpellLevel
    int32 GetSpellLevel() const;
    // 這次施法瞄準的格座標（TryCastSpell 設定；HostAimDir 朝向它）
    FGridPos SpellAimTile; bool bHasSpellAim = false;

    // ── ISpellCasterHost（施法器解耦 步驟 4；NPC 單池法力、朝 AI 目標瞄準）──
    virtual AActor*      HostActor() override { return this; }
    virtual ICombatant&  HostCombatant() override { return *this; }
    virtual FVector      HostForward() const override { return GetActorForwardVector(); }
    virtual FVector      HostAimDir() const override;
    virtual float        HostAimPitchRad() const override { return 0.f; }
    virtual FRotator     HostRotation() const override { return GetActorRotation(); }
    virtual int32        HostLevel() const override { return GetSpellLevel(); }
    virtual bool         HostCannotUseMana() const override;
    virtual bool         HostTryConsumeMana(const TMap<FName, float>& CostByType, float TotalIfUnbound) override;
    virtual void         HostRefundMana(float Amount) override;
    virtual float        HostGetHp() const override { return Hp; }
    virtual float        HostGetMp() const override { return Mp; }
    virtual float        HostGetMaxMp() const override { return MaxMp; }
    virtual float        HostGetMaxHpBase() const override { return MaxHp; }
    virtual void         HostTakeSelfDamage(float Amount) override { TakeDamageAmount(Amount, /*bReact=*/false); }
    virtual void         HostTeleportTo(const FVector& WorldLoc, const FRotator& Rot) override;
    virtual void         HostSetLocation(const FVector& WorldLoc) override;
    virtual FActionBus&  HostActionBus() override { return ActionBus; }
    virtual ESkillElementType HostWeaponElement() const override { return GetWeaponElement(); }
    virtual const UInventoryComponent* HostInventory() const override { return InventoryComp.Get(); }
    virtual UAbilitySystemComponent* HostAbilitySystem() const override { return AbilitySystemComp.Get(); }
    // 對目標施放第 Index 個技能（投射物／接觸）。條件不符（法力、冷卻、距離、容器不支援）回傳 false，不扣法力
    bool  TryCastSpell(int32 Index, ASkillCreatorCharacter* Target);
    // 敵對時自動挑一個此刻可施放的技能施放；施放了回傳 true
    bool  TryAutoCast(ASkillCreatorCharacter* Target);
    // 連鎖反制 AI（2026-12-28）：敵對狀態下，看到玩家宣告了宣告型技能（連鎖堆疊開著、頂層是玩家的），
    // 反應一小段時間後依機率用自己的技能連鎖——優先帶〔無效化〕的，其次是宣告型技能。數值在 Behavior.ChainReactionSec／ChainChance
    void  TickChainReaction(float DeltaTime);
    bool  TryChainReaction(ASkillCreatorCharacter* Opponent);
    int32 ChainSeenLayerId = 0;       // 上次看到的堆疊頂層編號（換層就重新計反應時間）
    float ChainReactTimer  = 0.f;
    bool  bChainRolled     = false;   // 這一層已經擲過骰子
    // 手持武器的攻擊倍率與元素（熱鍵欄目前選中的物品；不是武器＝1.0、無元素）
    float GetWeaponAtkMult() const;
    ESkillElementType GetWeaponElement() const;

    // 生存傷害（飢餓、口渴、窒息等持續傷害）：只扣血，不觸發「被攻擊」的反應
    void    ApplySurvivalDamage(float Amount);

    // ── 互動選單的社交動作（2026-12-27；docs/設定-貨幣與交易.md §十二）──────────────────
    // 好感度：用 Stats.Affection 當「這個 NPC 對玩家的好感」（每個 NPC 一個值）
    float GetAffection() const { return Stats.Affection; }
    void  AddAffection(float Delta);   // 增加的好感受星恩「魅惑之夜」與詛咒「背叛之夜」影響（定義在 .cpp）
    int32 GetNpcLevel() const { return GetSpellLevel(); }   // NPC 等級：身份優先，查不到用行為資料
    int64 GetGameDay() const;
    // 顯示名字：【身份】名字（身份＝子類名稱；任何情況下都有名字，沒有 LLM 身份時用隨機組合）
    FString GetDisplayLabel() const;
    void    EnsureName();                                    // 名字空的就用資料池隨機組合（以 NPC Id 為種子）
    int64 GetGameClockTicks() const;                         // 世界累積 tick（算幾點用）                                // 目前遊戲日（1 遊戲日＝24 現實分鐘）

    // 切磋：回傳 NPC 的回應話；同意時開始（HP 降到 20% 就結束，不會死、不記恨）
    FString TrySpar(ASkillCreatorCharacter* Player, bool& bOutStarted);
    void    EndSpar(bool bNpcLost, bool bPlayerLost);
    bool    bSparring = false;
    float   SparDamageMult = 1.f;          // 不會戰鬥者（商人、兒童）同意時 ×0.3
    TWeakObjectPtr<ASkillCreatorCharacter> SparPartner;
    int64   SparRewardDay = -1; int32 SparRewardCount = 0;   // 每遊戲日前 3 次給好感

    // 威脅：回傳 NPC 的話與結果說明
    FString DoThreaten(ASkillCreatorCharacter* Player);
    int64   ThreatenedDay = -1;            // 本日已被威脅過
    int64   TradeDiscountDay = -1;         // 商人屈服＝本日商品 −30%（等於今天就套用）

    // 探查：回傳資訊卡文字（含被察覺時的提示）；消耗玩家 MP，NPC 冷卻
    FString DoInspect(ASkillCreatorCharacter* Player, bool& bOutOk);
    float   InspectCooldown = 0.f;

    // 送禮、偷竊、同行、打聽消息（2026-12-27；docs/設定-貨幣與交易.md §十二）
    FString DoGift(ASkillCreatorCharacter* Player, bool& bOk);
    FString DoSteal(ASkillCreatorCharacter* Player);
    FString DoRecruit(ASkillCreatorCharacter* Player);     // 已同行就解散
    FString DoInfo(ASkillCreatorCharacter* Player);
    void    Disband();
    bool    IsCompanionOf(const ASkillCreatorCharacter* P) const { return bCompanion && CompanionOf.Get() == P; }
    bool    bCompanion = false;
    TWeakObjectPtr<ASkillCreatorCharacter> CompanionOf;
    int64   GiftDay = -1; int32 GiftCount = 0;
    int64   StealDay = -1;
    int64   InfoDay = -1;
    // 死亡：掉落身上所有物品（背包、裝備、錢）。之後會有通緝與聲望／道德機制平衡（代辦）
    bool    bLootDropped = false;
    void    DropAllLoot();
    // 商人補貨（每遊戲日一次；用商人 Id＋日數當種子）
    void    RestockMerchant();
    // 頭上的任務標記（！＝可接、灰？＝進行中、金？＝可交付）；圖示走 /Game/Icons/ICO_UI_Quest*
    UPROPERTY() TObjectPtr<class UBillboardComponent> MarkerComp;
    float   MarkerTimer = 0.f;
    void    UpdateQuestMarker();

    // 交易的每日狀態（2026-12-27）：砍價次數、被鎖定的商品、今天向這個 NPC 賣過幾件（飽和度）
    int64   TradeStateDay = -1;
    TMap<int32, int32> HaggleAttempts;   // key＝ItemId×2＋方向（0 買、1 賣）
    TSet<int32>        HaggleLocked;
    TMap<EItemId, int32> SoldToNpc;
    void    RefreshTradeStateDay();

    void BeginTalk(ASkillCreatorCharacter* Player);
    void EndTalk();

    FOnNPCReply     OnReply;
    FOnNPCTalkEnded OnTalkEnded;

    // ── IInteractable ─────────────────────────────────────────
    virtual void  Interact_Implementation(ASkillCreatorCharacter* Player);
    virtual FText GetInteractPrompt_Implementation() const;

    // SubtypeId 由 ANPCSpawnController 在 Spawn 後立刻呼叫；觸發 LoadOrGenerate（已有存檔
    // 直接讀回，沒有則生成）+ 依 Identity.RaceId 查 UMobMeshRegistry 套用模型
    void InitializeIdentity(FName InNPCId, FName SubtypeId);

    // 傷害攔截管線（與 AEnemy::ActionBus 同一套，讓傷害護盾類效果也能保護 NPC）
    FActionBus ActionBus;

    // ── ICombatant ────────────────────────────────────────────────
    virtual FCharacterStats&       GetStats()       override { return Stats; }
    virtual const FCharacterStats& GetStats() const override { return Stats; }
    virtual ECreatureKind          GetCreatureKind() const override { return ECreatureKind::NPC; }
    virtual bool                   OccupiesTile(FGridPos Pos) const override;   // 身體方盒（與玩家同尺寸）
    virtual FBodyBoxTile           GetBodyBoxTile() const override;             // 身體部位用（與玩家同尺寸，中心＝GetPosition）
    virtual bool                   IsHostile()       const override { return Disposition == ENPCDisposition::Hostile; }
    // 勢力與敵對關係（施法器解耦 步驟 3）：勢力 Id 取自身份的 Faction（自由文字，空字串＝無勢力）；
    // 個體暫時敵對＝最近攻擊過我的實體（HostileCooldownDuration 內）；其餘走 ICombatant::IsHostileTo 的預設規則。

    // ── 捕捉（2027-01-02；docs/plan-生物捕捉系統.md）：ICapturable ──
    virtual Capture::Target GetCaptureTarget() const override { return Capture::Target::Npc; }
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
    virtual FName                  GetFactionId()    const override { return Identity.Faction.IsEmpty() ? NAME_None : FName(*Identity.Faction); }
    virtual bool                   IsHostileTo(const ICombatant& Other) const override;
    virtual float                  GetEntityMp()     const override { return Mp; }
    virtual float                  GetEntityMaxMp()  const override { return MaxMp; }
    virtual void                   ForceMoveToTile(FGridPos NewPos) override;
    // 記下攻擊過我的實體（只認得到的攻擊者；目前只有物理傷害路徑帶有攻擊者 Actor）
    void NoteAttacker(AActor* Attacker);
    virtual UElementalAuraComponent* GetAuraComp()   const override;
    virtual AActor*                AsActor()                override { return this; }
    virtual IElementalTarget*      AsElementalTarget()      override { return this; }
    virtual void                   ApplyFinalDamage(float FinalDmg) override { TakeDamageAmount(FinalDmg, /*bReact=*/true); }   // 戰鬥管線命中 → 有「被打」反應
    virtual void                   RestoreHp(float Amount) override { if (Hp > 0.f) Hp = FMath::Min(MaxHp, Hp + FMath::Max(0.f, Amount)); }
    virtual USpecialStatusComponent* GetSpecialStatusComp() const override { return SpecialStatusComp; }
    virtual bool IsNearDeathProtectionDisabled() const override;
    virtual float GetEquipmentPhysicalDefense() const override;
    virtual float GetEquipmentPhysicalDefenseForPart(FName PartId, float YFracInPart) const override;
    virtual float GetStatusHitRatePenalty() const override;
    virtual float GetStatusDefensePenalty()   const override;
    virtual float GetStatusEnergyDefensePenalty() const override;
    virtual float GetStatusDamageTakenBonus() const override;
    virtual bool  IsInvincible()              const override;
    virtual float GetStatusAttackPenalty()    const override;
    virtual bool  HasBasicElemResistance()    const override;

    // B-3 管線（ICombatant override，FCombatResolver 統一公式）；命中敵人 → Disposition=Hostile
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
    // bReact＝true：被攻擊反應（反擊／逃跑／結束對話）。環境、狀態持續傷害（TakeDirectDamage）不反應
    void TakeDamageAmount(float Amount, bool bReact = false);

    bool IsEnemy() const { return Disposition == ENPCDisposition::Hostile; }

    virtual void Tick(float DeltaTime) override;

    // ── ICreature + ICombatant（同名 override 同時滿足兩介面）───────
    virtual int32    GetCreatureId() const override { return UniqueId; }
    virtual FGridPos GetPosition()   const override { return GridPosition; }
    virtual float    GetHp()         const override { return Hp; }
    virtual float    GetMaxHp()      const override { return MaxHp; }
    virtual bool     IsAlive()       const override { return Hp > 0.f; }

    // ── IElementalTarget ──────────────────────────────────────────
    virtual int32 GetEntityId()            const override { return UniqueId; }
    virtual FCharacterStats* GetStatsMutable() override { return &Stats; }   // 臨時強化用
    virtual void  TakeDirectDamage(float Amount) override { TakeDamageAmount(Amount, /*bReact=*/false); }

    // ── ISnapshottable ────────────────────────────────────────────
    virtual FEntitySnapshot TakeSnapshot()                              const override;
    virtual void            RestoreFromSnapshot(const FEntitySnapshot&)       override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
    int32        UniqueId = 0;
    static int32 NextId;

    // FWorldInterfaceAdapter 是純 C++ class（非 UObject），ANPCCharacter 持有它的生命週期。
    // 故意用裸 pointer 不用 TUniquePtr：UHT 幫 UCLASS 產生的 FVTableHelper 建構子
    // （ANPCCharacter.gen.cpp 的 DEFINE_VTABLE_PTR_HELPER_CTOR_NS）在不包含
    // FWorldInterfaceAdapter.h 的那個 TU 裡也會嘗試實體化 TUniquePtr 的解構子，
    // 對不完整型別失敗——裸 pointer 的隱式解構子是 trivial 的，不需要完整型別，
    // 在 BeginPlay/EndPlay 手動 new/delete 即可避開這個問題。
    FWorldInterfaceAdapter* WorldAdapter = nullptr;

    void ApplyMeshFromRegistry();

    // M-NPC-4: called on game thread after inference; writes memory note + dispatches action.
    void HandleBrainResponse(const FNPCBrainResponse& Response);
    // M-NPC-6: maps ENPCAction to concrete game behavior.
    void DispatchBrainAction(ENPCAction Action);
};
