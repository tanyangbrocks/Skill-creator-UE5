#pragma once
#include "CoreMinimal.h"
#include "ChainStack.h"
#include "WorldScale.h"
#include "Components/ActorComponent.h"
#include "SpellArray.h"
#include "TotemLibrary.h"
#include "SpellGroup.h"
#include "SkillChant.h"
#include "InputCoreTypes.h"
#include "Instruction.h"
#include "ElementType.h"
#include "GridPos.h"
#include "SpellRunner.h"
#include "ISpellCasterHost.h"
#include "ICombatant.h"
#include "USpellCaster.generated.h"

class ASkillCreatorCharacter;
class AEnemyManager;
class AVoxelWorldActor;
struct FSpellHostEnv;

// UActorComponent 擁有 FSpellRunner，注入所有世界層 delegate，處理施法輸入。
// 掛載於 ASkillCreatorCharacter。
// M-5：接通 SpellRunner ↔ TileWorld3D + EnemyManager；Projectile 類型啟動 ASpellProjectile。
UCLASS(ClassGroup=SkillCreator, meta=(BlueprintSpawnableComponent))
class SKILLCREATORRUNTIME_API USpellCaster : public UActorComponent
{
    GENERATED_BODY()
public:
    USpellCaster();

    // 全部技能共享的全域狀態（拆分前是 FExecutionContext 的 static；現由遊戲端持有，行程內共用一份）。
    // ASkillCreatorCharacter 在 BeginPlay 重置、F3 切換 TraceMode。
    static TSharedRef<FSpellGlobalState> GetSharedGlobalState();

    // 嘗試施放技能。Spell = 技能整構 metadata，Code = SpellCompiler 輸出。
    // 回傳 false 表示 MP 不足或仍在冷卻中。
    bool TryCast(const FSpellArray& Spell, const TArray<FInstruction>& Code);
    // 把技能整構的積木樹編成指令（沒有積木＝空陣列）；玩家 TryCastSlot 與 NPC 共用（2026-12-27 施法器解耦 步驟 4）
    static TArray<FInstruction> CompileSpell(const FSpellArray& Spell);

    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

    UPROPERTY(EditAnywhere, Category="SpellCaster")
    float GlobalCooldown = 0.3f;

    // ── 技能組（5 組 × 10 欄，V 鍵切組）────────────────────────────────
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="SpellCaster|Groups")
    FSpellGroup SpellGroups;

    // 切換目前配置中的主動欄位（clamped to 0~MaxSlots-1）
    UFUNCTION(BlueprintCallable, Category="SpellCaster|Groups")
    void SwitchSlot(int32 Idx);

    // 循環移動欄位選擇（wraps around MaxSlots）
    UFUNCTION(BlueprintCallable, Category="SpellCaster|Groups")
    void CycleSlot(int32 Delta);

    // 選中 SlotIndex 並嘗試施放（M-9 接 SpellCompiler；M-5 空 Code）
    void TryCastSlot(int32 SlotIndex);
    // 這個技能帶不帶〔無效化〕（連鎖）；NPC 的連鎖反制 AI 用它挑「能反制的」技能
    static bool CanNegateChain(const FSpellArray& Spell);

    // 取消所有執行中的技能整構（對應 plan-player-actions.md H 鍵）
    void CancelAll() { Runner.PruneAll(); }

    // ── 「改造」圖騰：每個技能自己的狀態（docs/plan-modify-totem.md，2026-12-27）──
    // 技能以「名稱＋圖文件內容雜湊」辨認；狀態包含次數儲存器、多段按鍵進度、各自的冷卻（次數回復）計時。
    struct FSkillRuntimeState
    {
        FSkillModifyConfig Cfg;
        FSkillChargeTracker Charges;
        FSkillStageTracker  Stage;
        float RegainSeconds = 0.f;   // 次數回復所需的冷卻秒數（冷卻限制刻印；0＝沒有冷卻）
        float RegainTimer   = 0.f;   // 倒數中的回復計時；0＝沒在算
        FName Tag;                   // 這個技能的執行標記（FExecutionContext::OwnerTag）
        float GatherPct = -1.f;      // 集氣進度 0～1（要集齊能量才能發動的技能由外部系統更新）；< 0＝這個技能沒有集氣
        bool  bInit = false;
        bool  bToggledOn = false;            // 開關切換：目前是開著的（只是記號，真正有沒有在跑看 Runner）
        TArray<FName> Keys;                  // 這個技能的元素／法則 Id（取消「某屬性持續能力」用）
        bool  bSustained = false;            // 被動、開關或持續生效型：算「正在持續的能力」
        bool  bToggleDefaultApplied = false; // 開關切換：「預設開啟」已經處理過（只在裝備後第一次自動開，之後交給玩家）
        // 次數儲存器是否生效：可儲存、或有冷卻（有冷卻的普通技能＝最多存 1 次）
        bool UsesCharges() const { return Cfg.MaxCharges > 1 || RegainSeconds > 0.f; }
    };
    static FString SkillKeyOf(const FSpellArray& Spell);
    // 取得（必要時建立）這個技能的狀態；CdSeconds＝冷卻限制刻印帶來的冷卻秒數
    FSkillRuntimeState& GetSkillState(const FSpellArray& Spell, float CdSeconds);
    // 外部系統給某個技能「多一次可用機會」（例如集齊能量）：次數＋1，最多到上限。程式不管次數是怎麼來的
    bool GrantSkillCharge(const FSpellArray& Spell);
    // 集氣：外部系統更新這個技能的集氣進度（0～1）；未集滿不能發動，發動後歸零。傳負值＝取消集氣
    void SetSkillGatherProgress(const FSpellArray& Spell, float Pct);
    // 右下角技能 HUD 用：這個技能現在的顯示狀態（能不能用、冷卻、集氣、次數、分段光環）
    struct FSkillTileState
    {
        bool  bUsable = true;
        float CooldownRemaining = 0.f;
        float GatherPct = -1.f;
        int32 Charges = 1, MaxCharges = 1;
        bool  bStageRing = false;
        bool  bToggle = false;     // 開關切換技能
        bool  bToggleOn = false;   // 目前是開著的（被動正在跑）
    };
    void GetSkillTileState(const FSpellArray& Spell, FSkillTileState& Out) const;
    // 查詢（HUD 用）：這個技能目前可用次數與上限；沒有狀態回傳 false
    bool GetSkillChargeInfo(const FSpellArray& Spell, int32& OutCurrent, int32& OutMax, int32& OutStage, int32& OutStages) const;
    // 被打斷（擊退、硬直）：取消執行中的技能，不退 MP；有「不可打斷」的技能施放中則完全不受影響
    // bFromDamage＝這次打斷是「受傷造成的」（蓄力攻擊的擊退）：身上有〔專注〕就不理會；控制類狀態與〔打斷〕刻印傳 false
    void NotifyInterrupted(bool bFromDamage = false);
    bool IsCastingNoInterrupt() const;

    // ── 詠唱（黃色刻印；docs/plan-chant-engraving.md 階段 A：輸入詠唱）──
    // 技能的詠唱內容：每個詠唱刻印一筆（模式＋咒語）
    struct FChantReq { SkillChant::EMode Mode = SkillChant::EMode::Type; FString Text; };
    static void CollectChants(const FSpellArray& Spell, TArray<FChantReq>& Out);
    // 技能欄位 → 施放用的按鍵組合（U、I、O、P 的組合；對應 ASkillCreatorCharacter 的施放判斷）
    static void SkillKeysForSlot(int32 SlotIndex, TArray<FKey>& Out);
    bool IsChanting() const { return ChantWidget.IsValid(); }
    bool IsDrawingPath() const { return PathWidget.IsValid(); }
    // 取消詠唱（長按取消、被打斷）：技能直接取消，不退 MP
    void CancelChant(const FString& Why);

private:
    // 詠唱（2026-12-27）：執行到詠唱刻印才問。VM 遇到 ChantWait 就停在 WaitingChant，每幀在 Tick 輪詢、彈出視窗；
    // 通過 → ResolveChant(true) 繼續；取消 → ResolveChant(false) 移除該執行（不退 MP）。
    TWeakObjectPtr<class UChantInputWidget> ChantWidget;
    double LastChantEndTime = -1000.0;   // 詠唱視窗上次結束的時間（切換輸入模式會讓還按著的鍵再觸發一次，結束後短時間內忽略）
    TWeakObjectPtr<class UPathDrawWidget> PathWidget;   // 自訂路徑（臨時設置）的繪板；開著時不再開第二個
    int32 LastCastSlotIndex = -1;
    void PollChant();
    // 真正施放技能效果：後段、投射物、接觸、直接施放
    // 宣告型技能的宣告窗口（2026-12-28）：施放（已扣 MP）後先等宣告窗口（改造設定 DeclareWindowSec，預設 0.5 秒）才放出效果；窗口內不降移速，
    // 被擊退或被〔打斷〕打斷就取消（不退 MP），進入 DeclareInterruptCooldown 秒短冷卻。窗口長度由改造刻印〔宣告窗口〕決定（預設 0.5 秒），窗口期間不降移速（你 2026-12-28 決定）。只有發動類型明確是「宣告型」的技能有窗口；
    // 即時型、持續型、沒標發動類型的（例如 NPC 範本）沒有。連鎖反制（對手在窗口內加入連鎖堆疊）是另一個大系統，還沒做。
    static constexpr float DeclareInterruptCooldown  = 1.0f;   // 【我補的】設計稿只寫「短暫冷卻」
    float DeclareRemaining = 0.f;
    bool  bChainLayerCancelled = false;   // 被打斷時自己在連鎖堆疊裡的層被取消了（下一個 Tick 補上短冷卻）
    float ToggleDefaultTimer = 0.f;
    // 附加標記：命中時在目標身上跑一個定義圖騰的執行（跟著目標移動、可疊加；沒做重複就只跑一次）
    struct FMarkRun { FName Tag; TWeakObjectPtr<AActor> Target; FName Define; float TimeLeft = -1.f; };   // TimeLeft<0＝不限時
    TArray<FMarkRun> MarkRuns;
    // 投射物的定義圖騰（2026-12-31）：發射當下開始跑（跟著投射物），〔等待命中〕〔投射物分裂〕在裡面用；
    // 投射物命中／落地時（OnProjectileEnded）讓正在〔等待命中〕的定義圖騰繼續；投射物沒了、定義圖騰沒在等就清掉
    struct FProjRun { FName Tag; TWeakObjectPtr<class ASpellProjectile> Proj; FName Define; TSharedPtr<const FSpellArray> Spell; bool bEnded = false; };
    TArray<FProjRun> ProjRuns;
    int32 ProjSerial = 0;
    void StartProjectileDefine(class ASpellProjectile* Proj, FName Define, TSharedPtr<const FSpellArray> Spell);
    void OnProjectileEnded(FName Tag, ICombatant* Hit, FGridPos Pos);
    bool HandleProjectileOp(FName Name, FExecutionContext& Caller);   // "__proj_wait_hit"、"__proj_split:N"（由 InvokeTotem 帶進來）
    void TickProjectileRuns();
    int32 MarkSerial = 0;
    static constexpr int32 MaxMarkStacksPerTarget = 10;   // 【我補的】同一目標、同一個定義圖騰最多疊幾個
    TSharedPtr<FSpellArray> CurrentCastSpell;             // 最近一次施放的技能（附加標記找定義圖騰用）
public:
    // 技能符文用（2027-01-01）：這個施法者放在 Target 身上的標記（DefineName＝定義圖騰名，None＝任何標記）；OutStacks 回傳層數
    bool HasMarkOn(const AActor* Target, FName DefineName, int32* OutStacks = nullptr) const;
    // 最近一次施放的技能是否用到這個能量類別（MP 類型 Id；None＝只要有用任何類別）
    bool CurrentSpellUsesMana(FName Key) const;
private:
    void StartMark(ICombatant& Target, FName DefineName, const FSpellArray& Spell, float Duration = 0.f, int32 MaxStacks = MaxMarkStacksPerTarget);
    void TickMarks();
    // 窗口過後（或沒有窗口時直接）進入詠唱把關與效果
    bool FinishCast(const FSpellArray& Spell, const TArray<FInstruction>& Code, int32 StageNo, float TotalMpCost, const TArray<FChantReq>& GateChants,
                    class FChainStack* ChainStack = nullptr, int32 ChainIndex = -1);
    // 技能優先級（連鎖：法則等級 > 屬性複合 > 單一屬性 > 無）；見 ChainPriority
    static int32 ChainPriorityOf(const FSpellArray& Spell);
    bool ExecuteCastEffects(const FSpellArray& Spell, const TArray<FInstruction>& Code, int32 StageNo, float TotalMpCost);
    APlayerController* GetOwnerPlayerController() const;

    // 定義圖騰編譯結果（由節點圖文件降階再編譯；以文件內容雜湊快取）：定義名稱 → 指令；段 → 定義名稱
    struct FCompiledDefines
    {
        TMap<FName, TArray<FInstruction>> Code;
        TMap<int32, FName> StageToDefine;
        // 入口能量圖騰的〔使用條件〕：施放前（扣 MP 之前）先評估；不符就放不出來。沒有門檻＝bHasGuard 為 false
        bool bHasGuard = false;
        TArray<FInstruction> GuardCode;
    };
    TSharedPtr<const FCompiledDefines> GetDefines(const FSpellArray& Spell);
    // 另開一個執行跑定義圖騰（呼叫定義、後段）。回傳是否成功開始
    bool RunDefine(const FSpellArray& Spell, FName DefineName, int32 ParentDepth, float MpCost);
    // InvokeTotem 找不到圖騰插槽時，試著當成定義圖騰呼叫
    bool HandleDefineCall(const FSpellArray& Spell, FName DefineName, FExecutionContext& Caller);
    void OnSkillSessionEnded(FSkillRuntimeState& S);
    TMap<FString, FSkillRuntimeState> SkillStates;
    TMap<uint32, TSharedPtr<FCompiledDefines>> DefineCache;
    bool bInterruptPending = false;

    FSpellRunner Runner;
    float        CooldownRemaining = 0.f;
    // 目前這次施放的主元素與 MP 類型：VM 回報實體傷害時走傷害管線用（2026-12-24）
    ESkillElementType CurrentCastElement = ESkillElementType::None;
    FName             CurrentCastMana;

    UPROPERTY() TObjectPtr<AEnemyManager>    CachedEnemyMgr;
    UPROPERTY() TObjectPtr<AVoxelWorldActor> CachedVoxelWorld;

    ASkillCreatorCharacter* GetOwnerCharacter() const;
public:
    // 施法者介面（施法器解耦 步驟 2）：玩家身上預設取 owner（ASkillCreatorCharacter 實作 ISpellCasterHost）；
    // NPC 等其他施法者用 SetHost() 指定（步驟 4）。技能施放層一律透過它存取施法者，不再直接認玩家類別。
    ISpellCasterHost* GetHost() const;
    void SetHost(ISpellCasterHost* InHost) { HostPtr = InHost; }
    bool IsPlayerCaster() const { const ICombatant* C = GetHostCombatant(); return C && C->GetCreatureKind() == ECreatureKind::Player; }   // 戰鬥統計只算玩家的施法
    ICombatant* GetHostCombatant() const { ISpellCasterHost* H = GetHost(); return H ? &H->HostCombatant() : nullptr; }

    // 容器事件（領域 P2，docs/plan-zone-container.md）：對事件對象執行一次定義圖騰——原點＝事件對象的位置，
    // 「目前對象」＝事件對象（ForEach 目前實體的同一欄），所以定義裡的〔附加狀態〕等動作會作用在它身上。
    // 回傳是否開始執行。對象身上的實體查詢（EntityByIdFn）目前只找得到對施法者敵對的實體。
    bool RunDefineForEvent(const FSpellArray& Spell, FName DefineName, ICombatant& EventEntity);
    // 領域的 MP 維持費：成功扣到回傳 true；不夠（或被封印能量）回傳 false，領域會消失
    bool PayZoneUpkeep(float Mp);
private:
    ISpellCasterHost* HostPtr = nullptr;
    // 動作需要的武器類別有沒有持有（沒要求的動作一律 true）；沒持有時該步驟不執行
    bool HoldsRequiredWeapon(const FString& ActionId) const;

    // 近戰接觸範圍（格數，對應 Godot SpellCaster.cs MeleeRange 常數）
    static constexpr int32 MeleeRange = 3 * WorldScale::GrainCurrent;   // 3 遊戲單位（原本寫 3 tile＝19 cm，Godot 還沒有 Grain 時的數字）

    // Contact 類型：前方 MeleeRange 格 3D 掃描，命中後施加元素 Aura + 傷害 + SpawnEffect
    // B-4：加 Code 參數以在命中點提交 VM 執行（對應 Godot SpellCaster.cs:134-136 runner.Submit）
    void ExecuteContactHit(const FSpellArray& Spell, const TArray<FInstruction>& Code);

    virtual void BeginPlay() override;

    // ── 技能施放核心（技能因子派發，對應 Godot SpellCaster.cs）────────
    struct FSpellMods
    {
        float DmgBonus  = 0.f;
        bool  bFire = false, bWater = false, bIce = false, bThunder = false;
        // 2026-12-24 補：風、光、暗、毒的圖騰修飾旗標（元素附著、傷害元素與克制已接；各元素的命中效果另做）
        bool  bWind = false, bLight = false, bDark = false, bPoison = false;
        bool  bMetal = false, bWood = false, bEarth = false;   // 2026-12-27：金、木、土也接上（附加元素選單的其餘 3 項）
        // 附加狀態選單（2026-12-27）：命中時對目標呼叫該異常狀態；狀態本身有沒有實作是另一回事。Id＝舊刻印編號，Value＝刻印效果值
        TArray<TPair<FName, float>> Statuses;
        // 附加狀態持續時間（2026-12-28）：狀態選單值（Stun、Burn…Slow）→ 秒數；有設就用，沒設用各狀態自己的預設
        TMap<FName, float> StatusTime;
        // 附加標記（2026-12-28）：定義圖騰名稱；命中時在目標身上開始執行該定義圖騰。OwnerSpell＝所屬技能（ReadModsAll 才填，其餘用最近一次施放的技能）
        TArray<FName> Marks;
        // 容器的定義圖騰（領域 P4）：投射物／範圍衝擊動作上選的定義；每個被命中的對象各執行一次（目前對象＝它）。空＝沒選
        FName HitDefine;
        // 抵擋領域（綠）：持續秒數（0＝沒有）；結算時給施法者自己，MP 類型優先級取技能所有因子的最高者
        float ZoneResistSec = 0.f;
        // 戰技與投射物新修飾（2026-12-31）
        FName ProjForm; int32 BurstCount = 1; int32 MultiShot = 1; float ScatterDeg = 0.f; FName ProjPath; FName ProjFormation; FName HomingLevel;
        FName TechForm; int32 QuickChain = 1; /* -1＝窮盡 */ int32 MultiBody = 1; /* -1＝窮盡 */ bool bWave = false, bGiantShadow = false, bWeakPoint = false; FName CustomPathMode; TArray<FVector2D> CustomPathPts; /* 預設畫好的路徑（PathStroke，前 0～1／側 −1～1） */
        // 地形與爆炸（2026-12-31 docs/plan-臨時-技能爆炸與地形開關.md）：〔附加爆炸〕選的類型 0＝無／1 小／2 大／3 超大；〔可破壞地形〕
        int32 ExplosionTier = 0;
        bool  bDestroyTerrain = false;
        // 臨時強化（綠）：(屬性鍵, 增加比例 0～1, 持續秒數)；結算時給施法者自己
        struct FTempBoost { FName Attr; float Pct = 0.f; float Sec = 0.f; };
        TArray<FTempBoost> TempBoosts;
        // 增益（偏折護盾、隱匿、加速時流、飛翔）：(狀態 Id, 持續秒數)；結算時給施法者自己
        // 目標（Target）：0 自己、1 周圍非敵對實體（不含自己）、2 自己與周圍非敵對；RadiusUnits＝周圍的範圍（格）
        struct FBuffReq { FName Status; float Sec = 0.f; uint8 Target = 0; float RadiusUnits = 8.f; };
        TArray<FBuffReq> SelfBuffs;
        // 吸收（模式 0 護盾／1 生命／2 MP, 比例, 秒數）、反傷與吸血（比例, 秒數）：結算時給施法者自己
        struct FRatioBuff { uint8 Mode = 0; float Ratio = 0.f; float Sec = 0.f; };
        TArray<FRatioBuff> Absorbs, ThornsBuffs, LifestealBuffs;
        TArray<FRatioBuff> Reflects;   // 反射攻擊：Mode＝位元（1 投射物、2 戰技）
        // 無效化堆疊外的範圍（2026-12-28）：next 對方的下一次攻擊／held 對方正在持續的所有能力／held_elem 某屬性的（HeldKey）；None＝沒有
        FName OutOfStackScope; FName HeldKey;
        // 標記修飾：存續秒數（0＝到目標死亡）與疊層上限
        float MarkDuration = 0.f; int32 MarkStacks = 10;
        TSharedPtr<const FSpellArray> OwnerSpell;
        TArray<FName> Laws;                // 附加法則：命中時呼叫法則效果（法則本身尚未實作，目前只記 log）
        float ChainPower = FTotemLibrary::DefaultChainPower;   // 連續傷害強度：每秒傷害佔本次傷害的比例
        float RedDotTick = 0.f;            // 紅色持續傷害：每跳固定傷害（每秒一跳）
        float RedDotDuration = 0.f;        // 紅色持續傷害：持續秒數
        // 黃色限制型（2026-12-27）
        float CdLimit   = 0.f;             // 冷卻限制：多出的冷卻秒數（每點 5 秒）
        float MpLimit   = 0.f;             // MP 消耗限制：多耗的 MP 比例（每點 10%）
        float RangeLimit = 0.f;            // 射程限制：縮短投射物射程的比例（每點 5%，最多 80%）【我補的】
        TArray<TPair<FName, float>> SelfStatuses;   // 負面代價：施放時給自己附加的異常狀態（Id、持續秒數＝點數）
        // 紅色持續傷害的觸發間隔（秒；〔持續傷害頻率〕選單，沒放＝1 秒）
        float RedDotInterval = 1.f;
        // 技能（奪取／複製）：每個刻印一筆（bSteal＝奪取，Chance＝成功機率 0～1，點數每點 1%）
        struct FSkillTransfer { bool bSteal = true; float Chance = 0.f; };
        TArray<FSkillTransfer> SkillTransfers;
        float PushDist  = 0.f, PullDist  = 0.f;
        float FreezeDur = 0.f, StunDur = 0.f;   // 減速刻印已改成異常狀態〔減速〕（Statuses 的 red_slow）
        float HpCost    = 0.f;
        // 2026-12-27 白色傷害刻印（docs/設定-傷害刻印.md）
        float CritBonus       = 0.f;       // 暴擊機率（加在暴擊率上）
        float IgnorePhysDef   = 0.f;       // 無視防禦：物理（比例 0～1）
        float IgnoreEnergyDef = 0.f;       // 無視防禦：能量
        TMap<FName, float> IgnoreRes;      // 無視抗性：元素／法則 Id → 比例
        float FixedDmg  = 0.f;             // 固定傷害（吃抗性）
        float TrueDmg   = 0.f;             // 真實傷害（全不吃）
        int32 Pierce    = 0;               // 穿透：投射物可穿過的敵人數
        int32 Segments  = 1;               // 多段攻擊：段數
        float DotDuration = 0.f;           // 持續傷害：持續秒數（0＝沒有）
        float DotInterval = 1.f;           // 持續傷害：觸發間隔（秒）
        // 2026-12-28 綠色與紅色
        bool  bInterrupt = false;          // 打斷（原斷招）：這個技能的攻擊命中時打斷對方的技能；會被對方的「不可打斷」擋住
        int32 Bounces    = 0;              // 反彈（投射物修飾）：可反彈次數
        float Homing     = 0.f;            // 追蹤（投射物修飾）：追蹤強度（點數）
        struct FHeal { FName Kind; float Amount = 0.f; };   // Kind＝max_hp…fixed_sp（FTotemLibrary::HealKinds）；Amount＝玩家填的數字
        TArray<FHeal> Heals;               // 單次回復
        TArray<FHeal> Hots;                // 持續回復
        float HotDuration = 0.f;           // 持續回復：持續秒數（0＝沒填，用預設 5 秒）【我補的】
        float HotInterval = 1.f;
        // 節拍加成（2027-01-01）：傷害 ×(1＋每個連續準拍加成%×min(連續準拍數, 上限))；連續準拍數在「造成傷害那一刻」讀施法者自己的連擊追蹤器
        float BeatBonusPct = 0.f; float BeatBpm = 120.f; float BeatTol = 15.f; int32 BeatCap = 5;
        float MpRefundPct = 0.f;                        // 返還MP（2027-01-01）：結算時把這次施放花費的 MP 還給施法者的百分比（多個相加，上限 100）
        int32 ExplosionGuard = 0;                       // 爆炸保護（2026-12-31）：1 小、2 中、3 大；施放這個動作的當下，免疫等級以下的爆炸
        TArray<TPair<FName, float>> DmgImmunities;      // 免疫傷害（2026-12-31）：(傷害類型 Id, 持續秒數)；結算時給施法者自己
        TArray<TPair<uint8, float>> Immunities;   // 免疫異常狀態：(類別位元 1 控制／2 減益／3 全部, 持續秒數)；結算時給施法者自己
        FChainStack::ENegateScope NegateScope = FChainStack::ENegateScope::None;   // 無效化（連鎖）：結算時把別人的層無效化           // 持續回復：每幾秒一次（沒選預設 1 秒）
        FSpellDamageMods ToDamageMods() const
        {
            FSpellDamageMods D;
            D.CritRateBonus = CritBonus; D.IgnorePhysDef = IgnorePhysDef; D.IgnoreEnergyDef = IgnoreEnergyDef; D.IgnoreRes = IgnoreRes;
            return D;
        }
    };

    static FSpellMods ReadMods(const FSpellSlot& Slot);
    // 整個技能的修飾（所有插槽的局部刻印＋全域刻印合併後讀取）：容器投射物與接觸命中沒有「圖騰插槽」時用
    static FSpellMods ReadModsAll(const FSpellArray& Spell);
    // 技能傷害統一入口（2026-12-27）：依修飾做多段攻擊（段數均分傷害、每段 0.1 秒）、固定傷害、真實傷害、持續傷害，
    // 並把暴擊／無視防禦／無視抗性交給傷害管線。沒有任何相關刻印時等同直接呼叫 DealSpellDamage。
    void DealModdedDamage(ICombatant& Target, float Dmg, ESkillElementType Elem, FName ManaKey,
                          const FDamageHitLocation& Hit, const FSpellMods& M);
    // 範圍衝擊與武技的基礎傷害：沿用投射物與接觸命中現有的基礎傷害，不另外設計（使用者 2026-12-27）
    static constexpr float SpellBaseDamage = 10.f;
    // 異常狀態 Id → 狀態實例（持續秒數＝Duration；沒有持續秒數的狀態忽略它）；不認得的 Id 回傳空
    static TUniquePtr<class FAbnormalStatusEffect> MakeStatusById(FName StatusId, float Duration);
    // 回復：Kind＝<max|lost|fixed>_<hp|mp|sp>。max／lost 的 Amount 是百分比（0～100），fixed 是數字；回復對象是施法者自己
    void ApplyHeal(FName Kind, float Amount);
    // 持續回復：每 Interval 秒回復一次，共 floor(Duration/Interval) 次；施法者沒了就停
    void ScheduleHot(const FSpellMods::FHeal& H, float Duration, float Interval);
    // 技能奪取／複製：對 NPC 目標，依機率從它的技能裡隨機取一個放進施法者（玩家）的第一個空欄位
    void TrySkillTransfer(ICombatant& Target, bool bSteal, float Chance);
    // 命中時的附加效果：異常狀態、法則、暈眩／結凍（2026-12-27；原本只讀出持續時間沒套用）
    void ApplyOnHitEffects(ICombatant& Target, const FSpellMods& M);
    // 修飾裡的主傷害元素（第一個有的）
    static ESkillElementType PrimaryElementOf(const FSpellMods& M);
    static void       SpawnEffectTiles(AVoxelWorldActor* VW, FName EffectType,
                                       FGridPos Pos, int32 Radius);

    struct FTechHitShape;   // 前置宣告（定義在下方；ApplyModsToNearbyEnemies 的指標參數要先認得這個型別）
    void ApplyGlobalEngravings(const FSpellArray& Spell);
    // bDealDamage＝true（範圍衝擊與武技）：範圍內每個敵對目標走技能傷害管線（DealModdedDamage），並套用命中效果；
    // 基礎傷害 10 ×(1＋傷害增幅)、不分距離衰減【我補的】。投射物命中的 AoE 已經在命中時打過傷害，傳 false。
    void ApplyModsToNearbyEnemies(const FSpellMods& Mods, FGridPos Origin,
                                   AVoxelWorldActor* VW, bool bDealDamage = false, FName ManaKey = NAME_None,
                                   const FTechHitShape* Shape = nullptr);
    void ResolveTotem(FName TotemName, const FSpellSlot& Slot,
                      FExecutionContext& Ctx, bool bAtHitPoint, AVoxelWorldActor* VW);
    void DispatchAction(const FString& ActionId, const FSpellSlot& Slot,
                        FGridPos Origin, bool bAtHitPoint, AVoxelWorldActor* VW);
    void ExecuteArea(const FString& Shape, const FSpellSlot& Slot,
                     FGridPos Origin, bool bFromHitPoint, AVoxelWorldActor* VW);
    void ExecuteTechnique(const FSpellSlot& Slot, FGridPos Origin,
                          bool bAtHitPoint, AVoxelWorldActor* VW);
    // 戰技（2026-12-31，docs/設定-戰技與投射物修飾.md）：形狀判定、單次施放、手持武器類型
    struct FTechHitShape
    {
        bool  bActive = false;
        float DirX = 1.f, DirZ = 0.f;        // 前進方向（tile 水平）
        float CenterX = 0.f, CenterZ = 0.f;  // 圓形判定的圓心（tile）
        float LengthTiles = 0.f;             // 方向性形狀的長度；圓形＝半徑
        float WidthTiles = 0.f;              // >0＝矩形（長×寬）；0 且 ArcDeg<360＝扇形；其餘＝圓
        float ArcDeg = 360.f;
        float DamageMul = 1.f;
        bool  bWeakPoint = false;            // 弱點打擊：傷害落在目標倍率最高的身體部位
        bool  bNoSelfCost = false;           // 同一次施放的第 2 次以後不重複扣施放者的 HP 代價
        bool  bCircle = true;
        TArray<FVector2D> PathTiles; float PathRadius = 0.f;   // 自訂路徑：折線（tile 的 X、Z）與命中半徑；有值時以「到折線的距離」判定
    };
    struct FTechRun { float RangeMul = 1.f; float DamageMul = 1.f; int32 LateralTiles = 0; bool bFollow = false; /* 迴旋旋風：每一段都以施放者「現在」的位置為中心 */ FTechHitShape Shape; };
    void ExecuteTechniqueWith(const FSpellSlot& Slot, const FSpellMods& M, FGridPos Origin, bool bAtHitPoint, AVoxelWorldActor* VW);   // 路徑決定好之後的戰技本體
    void ExecuteTechniqueOnce(const FSpellSlot& Slot, const FSpellMods& M, FGridPos Origin, bool bAtHitPoint, AVoxelWorldActor* VW, const FTechRun& Run);
    FName HeldWeaponClass() const;   // EWeaponCategory → CombatForms 用的 FName（沒拿或查不到＝none）
    // 投射物（2026-12-31）：一輪射擊的單發，以及準星目標
    class ASpellProjectile* FireOneProjectile(const FSpellSlot& Slot, const FSpellMods& M, FName ProjDefine, FGridPos Origin, const FVector& Fwd, AVoxelWorldActor* VW);
    AActor* PickAimTarget(FGridPos Origin, const FVector& Fwd, float RangeUnits);
    void ExecuteProjectileTotem(const FSpellSlot& Slot, FGridPos Origin,
                                AVoxelWorldActor* VW);
    void ExecuteMorph(const FSpellSlot& Slot, FGridPos Origin, AVoxelWorldActor* VW);
    void ExecuteDisplacement(const FString& ActionId, const FSpellSlot& Slot,
                              AVoxelWorldActor* VW);
    void ExecuteSummon(const FSpellSlot& Slot, FGridPos Origin, AVoxelWorldActor* VW);
    void ExecuteDomain(const FSpellSlot& Slot, FGridPos Origin, AVoxelWorldActor* VW);
    void ExecuteZone(const FSpellSlot& Slot, FGridPos Origin);
    // 無效化堆疊外的範圍
    // 戰技的衝擊波：有〔反射攻擊（戰技）〕的敵對目標不吃擊退，改把擊退反彈給施放者（推離那個目標）
    void TechniqueBlast(const FSpellMods& M, FGridPos Center, int32 Radius, float P, float Upward, float KR = 0.f);
    // 技能動作的爆炸／地形破壞（預設都不爆炸、不破壞地形）：有〔附加爆炸〕→現象爆炸（傷害、擊退、掉落物摧毀、地形）；只有〔可破壞地形〕→只動地形；都沒有→什麼都不做
    // Form／DirTile／Force：只動地形時給地形破裂用（NAME_None＝爆炸；DirTile＝tile 座標的力方向；Force<0＝依半徑換算）
    void GatedBlast(const FSpellMods& M, FGridPos Center, int32 Radius, FName Form = NAME_None, FVector DirTile = FVector::ZeroVector, float Force = -1.f);
    bool  bInTechnique = false, bReflectingTechnique = false;   // 反射攻擊（戰技）：戰技執行中、正在反彈中（避免無限反彈）
    float NextAttackNegateLeft = 0.f;          // >0：下一次會造成傷害的技能直接失敗
    static constexpr float NextAttackNegateSec = 10.f;   // 【我補的】旗標沒用到就消失的秒數
    static bool SpellDealsDamage(const FSpellArray& Spell);
    void CancelSustained(FName KeyFilter);     // 取消正在持續的能力（開關、被動、持續生效型）；KeyFilter 非空＝只取消帶該元素／法則的
    void ApplyOutOfStackNegate(const FSpellMods& Fx, class FChainStack& Stk, int32 Idx, const FSpellArray& Spell);
    static int32 SpellManaPrio(const FSpellArray& Spell);   // 技能所有因子的 MP 類型優先級，取最高層
    void ExecuteZoneDispel(const FSpellSlot& Slot);   // 解除領域：破除所在的領域（MP 類型優先級要至少等於對方）
    bool IsBlockedByZone(const FSpellArray& Spell, FString& OutWhy) const;   // 持續封鎖：人在別人的封鎖領域裡放不出這個技能   // 領域容器（act_zone）：讀領域修飾，交給 UZoneSubsystem
    int32 ZoneEventSerial = 0;

    // 轉接層（Private/SpellHost/）需要的世界物件
    FSpellHostEnv MakeHostEnv() const;

    // 從 Spell + 已編譯 Code 建立完整 FExecutionContext（注入所有世界層 delegate）
    // TryCast 和 OnBuildComboContext 共用
    TUniquePtr<FExecutionContext> BuildContext(const FSpellArray& Spell,
                                               const TArray<FInstruction>& Code);
};
