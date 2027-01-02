#include "ASkillCreatorPlayerController.h"
#include "UEffectPlayer.h"
#include "EffectIds.h"
#include "EmotionHooks.h"
#include "SpellSlotSync.h"
#include "ASkillCreatorCharacter.h"
#include "Engine/GameViewportClient.h"
#include "IPhysicalPickable.h"
#include "APhysicalItemActor.h"
#include "ADebrisActor.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "Misc/ConfigCacheIni.h"
#include "UPotionBagComponent.h"
#include "UMapComponent.h"
#include "UAfterimageFXComponent.h"
#include "ASkillCreatorHUD.h"
#include "UPlayerPanelWidget.h"
#include "USpellCaster.h"
#include "UInventoryComponent.h"
#include "UEquipmentComponent.h"
#include "UDroppedItemManager.h"
#include "WorldScale.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UBlockEditorWidget.h"
#include "USpellListWidget.h"
#include "UStyleASkillTransitionWidget.h"
#include "UStyleAGrandTransitionSubsystem.h"
#include "SpellGroup.h"
#include "SkEdPanelWidget.h"
#include "SkEdHostApi.h"
#include "SpellSaveSystem.h"
#include "SpellMigrator.h"
#include "NodeContent.h"
#include "SpellSlotSync.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleManager.h"
#include "Containers/Ticker.h"
#include "UMusicDirectorSubsystem.h"
#include "UActivityFeedWidget.h"
#include "UWorldBannerWidget.h"
#include "ActivityHooks.h"
#include "Blueprint/UserWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "DiagLog.h"

// 新版技能面板（SkillEditorUI）開關：1＝用新面板（預設），0＝退回舊版積木編輯器
static TAutoConsoleVariable<int32> CVarUseNewSkillPanel(
    TEXT("skill.UseNewPanel"), 1, TEXT("1=點技能槽位開新版節點面板（SkillEditorUI），0=舊版積木編輯器"), ECVF_Default);

void ASkillCreatorPlayerController::BeginPlay()
{
    Super::BeginPlay();
    // 截圖／測試用：-OpenPanel=t|r|n|m|v|crafting|y，進世界後等 20 秒（地形載入）再自動開該面板
    FString PanelKey;
    if (FParse::Value(FCommandLine::Get(), TEXT("-OpenPanel="), PanelKey))
    {
        FTimerHandle H;
        GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, PanelKey]()
        {
            if (PanelKey == TEXT("t")) OnOpenPlayerPanel();
            else if (PanelKey == TEXT("r")) OnOpenInventoryAndEquipment();
            else if (PanelKey == TEXT("n")) OnOpenShapeMenu();
            else if (PanelKey == TEXT("m")) OnOpenMap();
            else if (PanelKey == TEXT("v")) OnOpenSpellGroupPanel();
            else if (PanelKey == TEXT("crafting")) ToggleCraftingPanel();
            else if (PanelKey == TEXT("y")) OnOpenPotionPanel();
        }), 20.f, false);
    }
    if (IsLocalController())
    {
        // 活動紀錄／聊天室（2027-01-01：放在畫面最頂端中央，展開時向下長；活動紀錄關閉時整塊不顯示）
        ActivityFeed = CreateWidget<UActivityFeedWidget>(this, UActivityFeedWidget::StaticClass());
        if (ActivityFeed)
        {
            ActivityFeed->OnToggleRequested.BindUObject(this, &ASkillCreatorPlayerController::OnToggleActivityFeed);
            ActivityFeed->AddToViewport(45);
            ActivityFeed->OnChatSend.BindUObject(this, &ASkillCreatorPlayerController::OnChatSend);
            ActivityFeed->OnChatFocus.BindUObject(this, &ASkillCreatorPlayerController::OnChatFocusChanged);
            ActivityFeed->SetAnchorsInViewport(FAnchors(0.5f, 0.f, 0.5f, 0.f));
            ActivityFeed->SetAlignmentInViewport(FVector2D(0.5f, 0.f));
            ActivityFeed->SetPositionInViewport(FVector2D(0.f, 40.f), false);   // 頂端中央；y＝40 是為了讓出最上面那排異常狀態圖示（高 25、距頂 10）
            ActivityFeed->SetDesiredSizeInViewport(FVector2D(UActivityFeedWidget::PanelWidth, UActivityFeedWidget::CompactHeight));
        }
        // 世界重大事件橫幅（2027-01-02）：畫面上方中央，聊天室下方一些
        WorldBanner = CreateWidget<UWorldBannerWidget>(this, UWorldBannerWidget::StaticClass());
        if (WorldBanner)
        {
            WorldBanner->AddToViewport(46);
            WorldBanner->SetAnchorsInViewport(FAnchors(0.5f, 0.f, 0.5f, 0.f));
            WorldBanner->SetAlignmentInViewport(FVector2D(0.5f, 0.f));
            WorldBanner->SetPositionInViewport(FVector2D(0.f, 200.f), false);
            WorldBanner->SetDesiredSizeInViewport(FVector2D(WorldBannerConst::BannerWidth, WorldBannerConst::BannerHeight));
        }
    }
}

// Enter：開聊天室輸入（活動紀錄沒開就自動打開，因為聊天室要靠它保存歷史；沒展開就先展開，再把焦點放進輸入框）
void ASkillCreatorPlayerController::OnOpenChat()
{
    if (!ActivityFeed) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnOpenChat", false, "ActivityFeed", TEXT("")); return; }
    if (!ActivityHooks::IsHistoryEnabled()) ActivityHooks::SetHistoryEnabled(true);
    if (!bActivityExpanded) OnToggleActivityFeed();
    ActivityFeed->FocusInput();
}

// 玩家按 Enter 送出訊息：記成 chat 事件（顯示為「你：…」，附近的實體行為符文也看得到 chat／speak 類事件）
void ASkillCreatorPlayerController::OnChatSend(const FString& Text)
{
    ActivityHooks::EmitChat(GetPawn(), Text);
}

// 輸入框取得焦點＝打字中：改成只吃 UI 輸入（擋掉遊戲快捷鍵，不然打 Q、E、G 會觸發技能）；失去焦點＝還原成展開時的 GameAndUI 並把焦點還給遊戲畫面
void ASkillCreatorPlayerController::OnChatFocusChanged(bool bFocused)
{
    if (bFocused)
    {
        bChatTyping = true;
        FInputModeUIOnly Mode;
        if (ActivityFeed) Mode.SetWidgetToFocus(ActivityFeed->GetInputSlateWidget());
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        SetInputMode(Mode);
        SetShowMouseCursor(true);
    }
    else if (bChatTyping)
    {
        bChatTyping = false;
        FInputModeGameAndUI Mode;
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        Mode.SetHideCursorDuringCapture(false);
        SetInputMode(Mode);
        SetShowMouseCursor(true);   // 聊天室還是展開的：保留游標，可以滾輪捲動、拖曳伸縮
        FSlateApplication::Get().SetAllUserFocusToGameViewport();
    }
}

void ASkillCreatorPlayerController::OnToggleActivityFeed()
{
    if (!ActivityFeed) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnToggleActivityFeed", false, "ActivityFeed", TEXT("")); return; }
    const bool bWant = !bActivityExpanded && ActivityHooks::IsHistoryEnabled();   // 活動紀錄沒開就不能展開
    if (bWant == bActivityExpanded) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnToggleActivityFeed", false, "bWant_bActivityExpanded", TEXT("")); return; }
    bActivityExpanded = bWant;
    if (!bWant && bChatTyping) OnChatFocusChanged(false);   // 打字到一半收起：先把輸入模式還原
    ActivityFeed->SetExpanded(bWant);
    if (bWant && !bShowMouseCursor)
    {
        bActivityChangedInput = true;
        FInputModeGameAndUI Mode;
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        Mode.SetHideCursorDuringCapture(false);
        SetInputMode(Mode);
        SetShowMouseCursor(true);
    }
    else if (!bWant && bActivityChangedInput)
    {
        bActivityChangedInput = false;
        SetShowMouseCursor(false);
        SetInputMode(FInputModeGameOnly());
    }
}

void ASkillCreatorPlayerController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);

    // K-23：套用存檔的自訂鍵位（對應 Godot InputBindings.cs，開機時從 input_bindings.json 讀入）
    // UInputSettingsWidget::SaveBindings() 寫入，這裡在玩家 possess pawn 後立刻讀回並套用，
    // 確保不需要打開設定面板就能生效（不同於 widget 的 LoadAndApplyBindings 只在開啟 UI 時跑）
    ASkillCreatorCharacter* Char = Cast<ASkillCreatorCharacter>(InPawn);
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnPossess", false, "Char", TEXT("")); return; }

    UInputMappingContext* IMC = Char->GetDefaultMappingContext();
    if (!IMC) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnPossess", false, "IMC", TEXT("")); return; }

    const FString CfgPath = FPaths::ProjectSavedDir() / TEXT("Config") / TEXT("PlayerInputBindings.ini");
    if (!FPaths::FileExists(CfgPath)) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnPossess", false, "FPaths_FileExists_CfgPath", TEXT("")); return; }

    static const TCHAR* Section = TEXT("PlayerInputBindings");
    // 快照避免邊迭代邊修改 IMC
    const TArray<FEnhancedActionKeyMapping> Snapshot = IMC->GetMappings();

    bool bChanged = false;
    for (const FEnhancedActionKeyMapping& M : Snapshot)
    {
        if (!M.Action) { SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnPossess", "M_Action"); continue; }

        // Widget 寫入格式："ActionName|CurrentKey" → "NewKey1,NewKey2,..."
        // 同時相容舊格式（只存 ActionName → SingleKey）
        FString ComboStr;
        const FString RebindId = M.Action->GetName() + TEXT("|") + M.Key.ToString();
        if (!GConfig->GetString(Section, *RebindId, ComboStr, CfgPath))
            GConfig->GetString(Section, *M.Action->GetName(), ComboStr, CfgPath);
        if (ComboStr.IsEmpty()) { SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnPossess", "ComboStr_IsEmpty"); continue; }

        // 取第一個 key（主鍵）
        TArray<FString> Parts;
        ComboStr.ParseIntoArray(Parts, TEXT(","), true);
        if (Parts.IsEmpty()) { SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnPossess", "Parts_IsEmpty"); continue; }
        FKey LoadedKey(FName(*Parts[0].TrimStartAndEnd()));
        if (!LoadedKey.IsValid() || LoadedKey == M.Key) { SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnPossess", "LoadedKey_IsValid_LoadedKey_M_Key"); continue; }

        UInputAction* Action = const_cast<UInputAction*>(M.Action.Get());
        IMC->UnmapKey(Action, M.Key);
        IMC->MapKey(Action, LoadedKey);
        bChanged = true;
    }

    if (bChanged)
        if (ULocalPlayer* LP = GetLocalPlayer())
            if (UEnhancedInputLocalPlayerSubsystem* Sub = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
            {
                Sub->RemoveMappingContext(IMC);
                Sub->AddMappingContext(IMC, 0);
            }
}

void ASkillCreatorPlayerController::SpawnDefaultHUD()
{
    // 不呼叫 Super::SpawnDefaultHUD()——它會用 GetWorld()->GetAuthGameMode()->HUDClass，
    // 而那個值可能來自 BP_SkillCreatorGameMode_C（World Settings 覆寫）的 CDO，
    // 進而連到舊版 WBP_PlayerHUD_C，導致準心/物品熱鍵欄消失（見標頭檔註解）。
    // 這裡複製引擎原始邏輯（NetMode 檢查 + 已有 HUD 則跳過），但 HUD 類別永遠強制
    // 用純 C++ ASkillCreatorHUD，不管 GameMode CDO 設了什麼。
    // 2026-06-23 診斷：確認這個覆寫真的有跑到，而不是被別的路徑搶先設了 MyHUD
    SC_DIAG(SkillCreatorPlayerController, Warn, TEXT("ASkillCreatorPlayerController::SpawnDefaultHUD called, MyHUD already=%s"),
        MyHUD ? *MyHUD->GetClass()->GetName() : TEXT("nullptr"));
    if (MyHUD != nullptr || GetNetMode() == NM_DedicatedServer)
        { SC_EXIT(UiExit, "ASkillCreatorPlayerController::SpawnDefaultHUD", "MyHUD_nullptr_GetNetMode_NM_DedicatedServer"); return; }

    FActorSpawnParameters SpawnInfo;
    SpawnInfo.Owner            = this;
    SpawnInfo.Instigator       = GetInstigator();
    SpawnInfo.ObjectFlags     |= RF_Transient;
    SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    MyHUD = GetWorld()->SpawnActor<AHUD>(ASkillCreatorHUD::StaticClass(), SpawnInfo);
    SC_DIAG(SkillCreatorPlayerController, Warn, TEXT("ASkillCreatorPlayerController::SpawnDefaultHUD spawned class=%s"),
        MyHUD ? *MyHUD->GetClass()->GetName() : TEXT("FAILED"));
}

void ASkillCreatorPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();

    auto Bind = [&](FKey Key, auto Fn)
    {
        InputComponent->BindKey(Key, IE_Pressed, this, Fn);
    };

    // 滾輪：Ctrl+滾 = 縮放；否則切換熱鍵欄（對應 Godot Main.cs scroll logic）
    Bind(EKeys::MouseScrollUp,   &ASkillCreatorPlayerController::OnScrollUp);
    Bind(EKeys::MouseScrollDown, &ASkillCreatorPlayerController::OnScrollDown);

    // 數字鍵 → 熱鍵欄（對應 Godot Key1~Key9/Key0 → Inventory.ActiveHotbarIndex）
    Bind(EKeys::One,   &ASkillCreatorPlayerController::OnHotbar1);
    Bind(EKeys::Two,   &ASkillCreatorPlayerController::OnHotbar2);
    Bind(EKeys::Three, &ASkillCreatorPlayerController::OnHotbar3);
    Bind(EKeys::Four,  &ASkillCreatorPlayerController::OnHotbar4);
    Bind(EKeys::Five,  &ASkillCreatorPlayerController::OnHotbar5);
    Bind(EKeys::Six,   &ASkillCreatorPlayerController::OnHotbar6);
    Bind(EKeys::Seven, &ASkillCreatorPlayerController::OnHotbar7);
    Bind(EKeys::Eight, &ASkillCreatorPlayerController::OnHotbar8);
    Bind(EKeys::Nine,  &ASkillCreatorPlayerController::OnHotbar9);
    Bind(EKeys::Zero,  &ASkillCreatorPlayerController::OnHotbar0);

    // 面板開關（2026-06-25 玩家面板整合；2026-06-26 G→T 見 plan-physical-item.md G-0）
    // T → 玩家個人面板（含 Stats / 職業能力 / 技能創建空間 / 內部空間 四 Tab）
    Bind(EKeys::T, &ASkillCreatorPlayerController::OnOpenPlayerPanel);
    // G → 撿取實體物品 / 攜帶中存入物品欄 / 無物時退回開玩家面板（plan-physical-item.md G-5 填實作）
    Bind(EKeys::G, &ASkillCreatorPlayerController::OnPickupOrPanel);
    // R → 物品欄 + 裝備欄同時開關
    Bind(EKeys::R, &ASkillCreatorPlayerController::OnOpenInventoryAndEquipment);
    // N → 形狀選單
    Bind(EKeys::N, &ASkillCreatorPlayerController::OnOpenShapeMenu);
    // V / B 已無預設鍵位（移除綁定）；G = OnPickupOrPanel；T = OnOpenPlayerPanel
    // ` → 副手欄啟用切換（OffhandSlot，位於熱鍵欄左側）
    Bind(EKeys::Tilde, &ASkillCreatorPlayerController::OnToggleOffhand);

    // 動作快捷鍵
    Bind(EKeys::Q,   &ASkillCreatorPlayerController::OnUsePotion);        // S-6 服用藥水袋
    Bind(EKeys::E,   &ASkillCreatorPlayerController::OnToggleLockTarget);  // S-3 自動鎖定模式開關
    Bind(EKeys::Tab, &ASkillCreatorPlayerController::OnSwitchLockTarget);  // S-3 循環切換目標
    Bind(EKeys::Semicolon, &ASkillCreatorPlayerController::OnToggleActivityFeed);   // ;：活動紀錄展開／收起
    Bind(EKeys::Enter, &ASkillCreatorPlayerController::OnOpenChat);   // Enter：聊天室輸入（2027-01-01）
    // F 鍵改為 Pressed+Released 雙軸（短按=丟掉落物，長按=投擲；G-8）
    InputComponent->BindKey(EKeys::F, IE_Pressed,  this, &ASkillCreatorPlayerController::OnDropPressed);
    InputComponent->BindKey(EKeys::F, IE_Released, this, &ASkillCreatorPlayerController::OnDropReleased);
    Bind(EKeys::H,   &ASkillCreatorPlayerController::OnCancelAction);
    // Z：toggle 疾跑/超速（再按一次取消），計時 1s 升超速（無須一直按住）
    Bind(EKeys::Z, &ASkillCreatorPlayerController::OnSprintPressed);
    // K：空中=飛行；地面對防禦目標=破防 stub；K+L=前衝 stub
    Bind(EKeys::K,   &ASkillCreatorPlayerController::OnGuardBreakOrFly);
    // X：按下=飛行/空中/蹲/翻滾/滑鏟 情境分流；放開=解除防禦/滑鏟
    Bind(EKeys::X, &ASkillCreatorPlayerController::OnXPressed);
    InputComponent->BindKey(EKeys::X, IE_Released, this, &ASkillCreatorPlayerController::OnXReleased);
    // J：按下=蓄力開始（X 同時按住=彈反）；放開=輕攻 or 蓄力攻
    Bind(EKeys::J, &ASkillCreatorPlayerController::OnAttackPressed);
    InputComponent->BindKey(EKeys::J, IE_Released, this, &ASkillCreatorPlayerController::OnAttackReleased);
    Bind(EKeys::L,   &ASkillCreatorPlayerController::OnBackDash);          // S-8 後撤衝量（4×走速向後衝量+殘影 FX stub）
    Bind(EKeys::Y,   &ASkillCreatorPlayerController::OnOpenPotionPanel);   // S-6 藥水袋面板 stub
    Bind(EKeys::M,   &ASkillCreatorPlayerController::OnOpenMap);           // S-7 地圖 stub

    // Shift：展開/收起加工選單面板
    Bind(EKeys::LeftShift, &ASkillCreatorPlayerController::ToggleCraftingPanel);
    // V：展開/收起技能組切換面板（對應 Godot InputBindings.cs:76 spell_group_switch = Key.V）
    Bind(EKeys::V,         &ASkillCreatorPlayerController::OnOpenSpellGroupPanel);

    // Ctrl / U / I / O / P：由 ASkillCreatorCharacter Enhanced Input 負責，不重複綁定
    // Ctrl（短按 Tap ≤0.2s）→ CycleCameraMode（長按不觸發，解決 Ctrl+滾輪縮放衝突）
}

// ── 物品熱鍵欄 ───────────────────────────────────────────────────────────

void ASkillCreatorPlayerController::SetActiveHotbarIndex(int32 Idx)
{
    // 2026-06-23 診斷：使用者回報數字鍵切不了熱鍵欄，確認 BindKey 事件到底有沒有觸發到這裡，
    // 還是觸發了但 Char/InventoryComp 是 null。
    ASkillCreatorCharacter* Char =
        GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    SC_DIAG(SkillCreatorPlayerController, Warn, TEXT("ASkillCreatorPlayerController::SetActiveHotbarIndex(%d) Char=%s InventoryComp=%s"),
        Idx, Char ? TEXT("valid") : TEXT("NULL"),
        (Char && Char->InventoryComp) ? TEXT("valid") : TEXT("NULL"));
    if (Char && Char->InventoryComp)
        Char->InventoryComp->SetActiveHotbarIndex(Idx);
}

void ASkillCreatorPlayerController::OnScrollUp()
{
    ASkillCreatorCharacter* Char =
        GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnScrollUp", false, "Char", TEXT("")); return; }

    if (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl))
    {
        // Ctrl + 滾上 = 鏡頭拉近（縮短彈簧臂）
        if (Char->SpringArm)
            Char->SpringArm->TargetArmLength =
                FMath::Max(50.f, Char->SpringArm->TargetArmLength - 100.f);
        SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnScrollUp", "IsInputKeyDown_EKeys_LeftControl_IsInputKeyDown_EKeys_Ri");
        return;
    }
    // 切換熱鍵欄：往前一格（wraps around）
    if (Char->InventoryComp)
    {
        int32 Next = (Char->InventoryComp->ActiveHotbarIndex - 1 + UInventoryComponent::HotbarSize)
                     % UInventoryComponent::HotbarSize;
        Char->InventoryComp->SetActiveHotbarIndex(Next);
    }
}

void ASkillCreatorPlayerController::OnScrollDown()
{
    ASkillCreatorCharacter* Char =
        GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnScrollDown", false, "Char", TEXT("")); return; }

    if (IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl))
    {
        // Ctrl + 滾下 = 鏡頭拉遠（延長彈簧臂）
        if (Char->SpringArm)
            Char->SpringArm->TargetArmLength =
                FMath::Min(2000.f, Char->SpringArm->TargetArmLength + 100.f);
        SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnScrollDown", "IsInputKeyDown_EKeys_LeftControl_IsInputKeyDown_EKeys_Ri");
        return;
    }
    // 切換熱鍵欄：往後一格（wraps around）
    if (Char->InventoryComp)
    {
        int32 Next = (Char->InventoryComp->ActiveHotbarIndex + 1)
                     % UInventoryComponent::HotbarSize;
        Char->InventoryComp->SetActiveHotbarIndex(Next);
    }
}

void ASkillCreatorPlayerController::OnToggleOffhand()
{
    ASkillCreatorCharacter* Char =
        GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (Char && Char->InventoryComp)
        Char->InventoryComp->ToggleOffhand();
}

void ASkillCreatorPlayerController::OnHotbar1() { SetActiveHotbarIndex(0); }
void ASkillCreatorPlayerController::OnHotbar2() { SetActiveHotbarIndex(1); }
void ASkillCreatorPlayerController::OnHotbar3() { SetActiveHotbarIndex(2); }
void ASkillCreatorPlayerController::OnHotbar4() { SetActiveHotbarIndex(3); }
void ASkillCreatorPlayerController::OnHotbar5() { SetActiveHotbarIndex(4); }
void ASkillCreatorPlayerController::OnHotbar6() { SetActiveHotbarIndex(5); }
void ASkillCreatorPlayerController::OnHotbar7() { SetActiveHotbarIndex(6); }
void ASkillCreatorPlayerController::OnHotbar8() { SetActiveHotbarIndex(7); }
void ASkillCreatorPlayerController::OnHotbar9() { SetActiveHotbarIndex(8); }
void ASkillCreatorPlayerController::OnHotbar0() { SetActiveHotbarIndex(9); }

// ── 技能編輯器 overlay ────────────────────────────────────────────────────

void ASkillCreatorPlayerController::OnOpenEditor()
{
    // E 鍵已改綁 OnToggleLockTarget（S-3 鎖敵）；此函式為死碼保留，不再呼叫。
    // SpellList 現在是 PlayerPanel（G 鍵）的 SpellEditor Tab，
    // 由 OnOpenPlayerPanel() 的 OnSlotClicked delegate 處理開啟積木編輯器。
    if (bBlockEditorOpen && BlockEditorWidget)
        BlockEditorWidget->RequestClose();
}

// 對應 Godot Main.cs:1794-1799 OnListActiveSpellClicked：圓球列表裡點擊主動技能槽位
// → 隱藏 PlayerPanel、開啟積木編輯器編輯該槽位。
void ASkillCreatorPlayerController::OnSpellListSlotClicked(int32 SlotIndex)
{
    // 標準版大轉場，遮滿後才收起玩家面板並開技能面板（2027-01-01 使用者要求）；轉場進行中忽略重複點擊
    TWeakObjectPtr<ASkillCreatorPlayerController> WeakThis(this);
    auto Open = [WeakThis, SlotIndex]()
    {
        ASkillCreatorPlayerController* PC = WeakThis.Get();
        if (!PC) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnSpellListSlotClicked", false, "PC", TEXT("")); return; }
        if (ASkillCreatorHUD* HUD = PC->GetHUD<ASkillCreatorHUD>())
        {
            PC->bPlayerPanelWasOpenBefore =
                HUD->PlayerPanel && HUD->PlayerPanel->GetVisibility() == ESlateVisibility::Visible;
            if (HUD->PlayerPanel) HUD->PlayerPanel->SetVisibility(ESlateVisibility::Collapsed);
        }
        PC->OpenBlockEditorForSlot(SlotIndex);
    };
    UStyleAGrandTransitionSubsystem* Tr = UStyleAGrandTransitionSubsystem::Get(this);
    if (Tr && Tr->IsActive()) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnSpellListSlotClicked", false, "Tr_Tr_IsActive", TEXT("")); return; }
    if (!Tr || !Tr->Play(EGrandVariant::Creator, Open)) Open();
}

void ASkillCreatorPlayerController::OpenBlockEditorForSlot(int32 SlotIndex)
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char || !Char->SpellCasterComp) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OpenBlockEditorForSlot", false, "Char_Char_SpellCasterComp", TEXT("")); return; }

    // ── 新版技能面板（SkillEditorUI）──────────────────────────────
    if (CVarUseNewSkillPanel.GetValueOnGameThread() != 0)
    {
        FSpellGroup& NGroups = Char->SpellCasterComp->SpellGroups;
        FSpellLoadout& NLoadout = NGroups.GetActiveLoadout();
        const int32 NSlot = FMath::Clamp(SlotIndex, 0, FSpellLoadout::MaxSlots - 1);
        NLoadout.ActiveIndex = NSlot;
        TWeakObjectPtr<ASkillCreatorPlayerController> WeakThis(this);
        TWeakObjectPtr<ASkillCreatorCharacter> WeakChar(Char);

        SC_DIAG(SkEdHost, Info, TEXT("開面板請求：槽位=%d 模組已載入=%d 玩家等級=%d 目前槽位 名稱=「%s」插槽數=%d 有節點圖=%d 有積木樹=%d(根節點數=%d) 版面檔長=%d MP上限=%d"),
            NSlot + 1, FModuleManager::Get().IsModuleLoaded("SkillEditorUI") ? 1 : 0, Char->Level, *NLoadout.Slots[NSlot].Name, NLoadout.Slots[NSlot].Slots.Num(),
            NLoadout.Slots[NSlot].HasGraphDoc() ? 1 : 0, NLoadout.Slots[NSlot].Blocks.IsValid() ? 1 : 0,
            NLoadout.Slots[NSlot].Blocks.IsValid() ? NLoadout.Slots[NSlot].Blocks->Num() : 0, NLoadout.Slots[NSlot].GraphLayoutJson.Len(), FSpellArray::MaxManaTypes);
        FSkEdHost::Options().PlayerLevel = Char->Level;
        FSkEdHost::Options().ManaTypeLimit = FSpellArray::MaxManaTypes;

        // 儲存：圖＋內容存進 GraphDocJson、版面存 GraphLayoutJson；再降階成積木樹寫進 Blocks 讓技能照舊能施放
        FSkEdHost::OnSave().BindLambda([WeakThis, WeakChar, NSlot](const FSpellGraph& G, const FSpellGraphContents& C, const FString& Name, const FString& Layout) -> bool
        {
            ASkillCreatorCharacter* Ch = WeakChar.Get();
            if (!Ch || !Ch->SpellCasterComp) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OpenBlockEditorForSlot", false, "Ch_Ch_SpellCasterComp", TEXT("")); return false; }
            FSpellLoadout& L = Ch->SpellCasterComp->SpellGroups.GetActiveLoadout();
            if (!L.Slots.IsValidIndex(NSlot)) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OpenBlockEditorForSlot", false, "L_Slots_IsValidIndex_NSlot", TEXT("")); return false; }
            FSpellArray& Spell = L.Slots[NSlot];

            const int32 OldBlocks = Spell.Blocks.IsValid() ? Spell.Blocks->Num() : 0;
            SC_DIAG(SkEdHost, Info, TEXT("儲存回呼：槽位=%d 名稱=「%s」圖節點=%d 內容筆數=%d 版面檔長=%d 舊積木根節點=%d 插槽數=%d"),
                NSlot + 1, *Name, G.Nodes.Num(), C.Num(), Layout.Len(), OldBlocks, Spell.Slots.Num());
            Spell.Name = Name;
            Spell.GraphDocJson = FSpellSaveSystem::SaveGraphDocToString(FSpellGraphDocSaveData::FromParts(G, C));
            Spell.GraphLayoutJson = Layout;
            Spell.ModifyConfig = FNodeContentLowering::ReadModifyConfig(G, C);   // 「改造」圖騰：多段、次數上限、不可打斷、快速取消

            FLowerResult Low = FNodeContentLowering::LowerEntry(G, C);
            if (Low.Ok() && Low.Blocks.Num() > 0)
            {
                Spell.SetBlocks(MoveTemp(Low.Blocks));
                FSpellSlotSync::SyncSlotsFromBlocksDeep(Spell);   // 重建插槽與刻印（含結構圖騰裡的動作與緊接動作後的修飾刻印）
                SC_DIAG(SkEdHost, Info, TEXT("槽位 %d「%s」已存：圖已存，積木樹已降階（根節點 %d→%d；可施放）；Spell.IsValid()=%d 插槽數=%d 圖JSON長=%d"),
                    NSlot + 1, *Name, OldBlocks, Spell.Blocks.IsValid() ? Spell.Blocks->Num() : 0, Spell.IsValid() ? 1 : 0, Spell.Slots.Num(), Spell.GraphDocJson.Len());
            }
            else
            {
                int32 Errs = 0; for (const FGraphIssue& I : Low.Issues) if (I.Severity == EGraphIssueSeverity::Error) { ++Errs; SC_DIAG(SkEdHost, Warn, TEXT("  降階問題 節點%d：%s"), I.NodeId, *I.Message); }
                SC_DIAG(SkEdHost, Warn, TEXT("槽位 %d「%s」已存圖，但降階%s（問題 %d 項）：此技能暫不能施放，舊積木樹保留不動"),
                    NSlot + 1, *Name, Low.Blocks.Num() == 0 ? TEXT("沒有輸出積木") : TEXT("有不支援的組合"), Errs);
            }
            return true;
        });
        FSkEdHost::OnClosed().Clear();
        FSkEdHost::OnClosed().AddLambda([WeakThis]()
        {
            // 技能面板 BGM：離開時由音樂導演還原成當下該播的（可能是 T 面板曲，或草原白天／夜晚／地下）
            if (ASkillCreatorPlayerController* PCm = WeakThis.Get()) UMusicDirectorSubsystem::PanelOff(PCm, FName("SkillEditor"), 2.f);
            SC_DIAG(SkEdHost, Info, TEXT("面板已關閉，恢復輸入模式與玩家面板"));
            FSkEdHost::OnBeforeClose().Unbind();
            if (ASkillCreatorPlayerController* PC = WeakThis.Get()) PC->OnBlockEditorClosed();
        });

        // 開啟：已有新格式→載入；只有舊積木樹→遷移（完整才用）；否則空白新技能
        const FSpellArray& Cur = NLoadout.Slots[NSlot];
        USkEdPanelWidget* Panel = nullptr;
        FSpellGraphDocSaveData Doc;
        FSpellGraph LG; FSpellGraphContents LC; FString Err;
        if (Cur.HasGraphDoc() && FSpellSaveSystem::LoadGraphDocFromString(Cur.GraphDocJson, Doc) && FSpellGraphDocSaveData::ToParts(Doc, LG, LC, &Err))
        {
            Panel = USkEdPanelWidget::OpenWith(GetWorld(), LG, LC, Cur.Name, Cur.GraphLayoutJson);
            SC_DIAG(SkEdHost, Info, TEXT("槽位 %d 載入既有節點圖「%s」"), NSlot + 1, *Cur.Name);
        }
        else if (Cur.Blocks.IsValid() && !Cur.Blocks->IsEmpty())
        {
            const FMigrationResult R = FSpellMigrator::Migrate(Cur);
            if (R.bComplete && R.PointsMatch())
            {
                Panel = USkEdPanelWidget::OpenWith(GetWorld(), R.Graph, R.Contents, Cur.Name, FString());
                SC_DIAG(SkEdHost, Info, TEXT("槽位 %d 舊技能「%s」已遷移成節點圖並開啟"), NSlot + 1, *Cur.Name);
            }
            else
            {
                SC_DIAG(SkEdHost, Warn, TEXT("槽位 %d 舊技能「%s」遷移不完整（%s），改開空白新技能；舊技能保留不動（存檔會覆蓋積木樹，請留意）\n%s"),
                    NSlot + 1, *Cur.Name, !R.bComplete ? TEXT("有內容尚無法遷移") : TEXT("能力點對不上"), *FSpellMigrator::FormatReport(Cur.Name, R));
                Panel = USkEdPanelWidget::Open(GetWorld());
            }
        }
        else
        {
            Panel = USkEdPanelWidget::Open(GetWorld());
            SC_DIAG(SkEdHost, Info, TEXT("槽位 %d 是空的，開空白新技能"), NSlot + 1);
        }
        SC_DIAG(SkEdHost, Info, TEXT("面板開啟結果：Panel=%s"), Panel ? *Panel->GetName() : TEXT("失敗(nullptr)"));
        if (Panel)
        {
            // 技能面板 BGM（Music.SkillEditor，先播開場再接循環）：疊在 T 面板曲之上，關閉時由音樂導演還原
            UMusicDirectorSubsystem::PanelOn(this, FName("SkillEditor"), FName("Music.SkillEditor"), 1.5f);
            // ── 進入／離開技能面板一律用標準版大轉場（2027-01-01 使用者要求，取代 StyleA-SkillTransition 的 700/550ms）──
            // 進入：OnSpellListSlotClicked 在遮滿後才呼叫本函式；離開：綁外掛的「關閉前」掛點，遮滿後才呼叫 Proceed 真正關閉
            FSkEdHost::OnBeforeClose().Unbind();
            FSkEdHost::OnBeforeClose().BindLambda([WeakThis](TFunction<void()> Proceed)
            {
                ASkillCreatorPlayerController* PC = WeakThis.Get();
                UStyleAGrandTransitionSubsystem* Tr = PC ? UStyleAGrandTransitionSubsystem::Get(PC) : nullptr;
                if (!Tr || !Tr->Play(EGrandVariant::Creator, Proceed)) Proceed();
            });
            TWeakObjectPtr<UUserWidget> WP(Panel);
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WP, WeakThis](float) -> bool
            {
                UUserWidget* W = WP.Get(); ASkillCreatorPlayerController* PC = WeakThis.Get();
                if (!W || !PC) { SC_DIAG(SkEdHost, Info, TEXT("開面板後 1.5 秒：面板或控制器已不存在（面板被關閉或回收）")); return false; }
                const FGeometry G = W->GetCachedGeometry();
                SC_DIAG(SkEdHost, Info, TEXT("開面板後 1.5 秒：在視埠=%d 可見度=%d 大小=(%.0f,%.0f) 絕對位置=(%.0f,%.0f) 滑鼠游標=%d 暫停=%d 鍵盤焦點=%s bBlockEditorOpen 對應輸入模式請看 InputDiag"),
                    W->IsInViewport() ? 1 : 0, (int32)W->GetVisibility(), G.GetLocalSize().X, G.GetLocalSize().Y, G.GetAbsolutePosition().X, G.GetAbsolutePosition().Y,
                    PC->bShowMouseCursor ? 1 : 0, PC->IsPaused() ? 1 : 0,
                    FSlateApplication::IsInitialized() && FSlateApplication::Get().GetKeyboardFocusedWidget().IsValid() ? *FSlateApplication::Get().GetKeyboardFocusedWidget()->GetTypeAsString() : TEXT("無"));
                return false;
            }), 1.5f);
            bBlockEditorOpen = true;
            // 2027-01-02：技能面板是不透明全螢幕，背後的 3D 世界（約 2500 繪製呼叫、87 萬三角形）白白拖慢整個畫面。
            // 實測（ui40 log）開面板時動畫計時器只有 8～39 次/秒，面板的背景與外框特效就變成「幾秒才動一下」。開著時停掉世界算繪，關閉時還原。
            if (UGameViewportClient* GVC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr) GVC->bDisableWorldRendering = true;
            SC_DIAG(PanelAnimDiag, Info, TEXT("技能面板開啟：已停用世界算繪"));
            FInputModeUIOnly UISettings;
            UISettings.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
            SetInputMode(UISettings);
            SetShowMouseCursor(true);
            SC_EXIT(UiExit, "ASkillCreatorPlayerController::OpenBlockEditorForSlot", "Panel");
            return;
        }
        SC_DIAG(SkEdHost, Warn, TEXT("新面板開啟失敗，退回舊版積木編輯器"));
    }

    if (!BlockEditorWidget)
    {
        BlockEditorWidget = CreateWidget<UBlockEditorWidget>(this, UBlockEditorWidget::StaticClass());
        if (!BlockEditorWidget) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OpenBlockEditorForSlot", false, "BlockEditorWidget", TEXT("")); return; }
        BlockEditorWidget->OnSaveSpell.BindUObject(this, &ASkillCreatorPlayerController::OnBlockEditorSave);
        BlockEditorWidget->OnCloseRequested.BindUObject(this, &ASkillCreatorPlayerController::OnBlockEditorClosed);
        BlockEditorWidget->AddToViewport(20);
        BlockEditorWidget->SetAnchorsInViewport(FAnchors(0.f, 0.f, 1.f, 1.f));
    }

    // 載入指定槽位既有的積木樹 + 名稱（UBlockEditorWidget::SetEditingSpell 直接指向
    // Loadout.Slots[SlotIndex] 本體，不像舊版 Slate 需要 FromBlockNodes() 額外轉換）
    FSpellGroup& Groups = Char->SpellCasterComp->SpellGroups;
    FSpellLoadout& Loadout = Groups.GetActiveLoadout();
    const int32 ClampedSlot = FMath::Clamp(SlotIndex, 0, FSpellLoadout::MaxSlots - 1);
    Loadout.ActiveIndex = ClampedSlot; // 對應 Godot SelectEditorSlot/OpenSlot：_activeEditorSlot = i
    BlockEditorWidget->SetSpellGroups(&Groups);
    BlockEditorWidget->SetActiveSlot(ClampedSlot);
    BlockEditorWidget->SetEditingSpell(&Loadout.Slots[ClampedSlot]);

    BlockEditorWidget->SetVisibility(ESlateVisibility::Visible);
    bBlockEditorOpen = true;
    {
        FInputModeUIOnly UISettings;
        UISettings.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        SetInputMode(UISettings);
    }
    SetShowMouseCursor(true);
}

void ASkillCreatorPlayerController::OnBlockEditorClosed()
{
    if (BlockEditorWidget)
        BlockEditorWidget->SetVisibility(ESlateVisibility::Hidden);
    bBlockEditorOpen = false;
    if (UGameViewportClient* GVC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr) GVC->bDisableWorldRendering = false;   // 還原世界算繪（開面板時停用）

    const bool bRestorePanel = bPlayerPanelWasOpenBefore;
    if (bPlayerPanelWasOpenBefore)
    {
        bPlayerPanelWasOpenBefore = false;
        if (ASkillCreatorHUD* HUD = GetHUD<ASkillCreatorHUD>())
            if (HUD->PlayerPanel)
            {
                HUD->PlayerPanel->SetVisibility(ESlateVisibility::Visible);
                // 2026-12-27：技能列表只在「切換到技能創建空間分頁」時刷新，編輯器關閉後若面板本來就停在這一頁，
                // 列表不會更新，剛儲存的技能看起來沒出現。關閉編輯器時主動刷新一次。
                if (USpellListWidget* SL = HUD->PlayerPanel->GetSpellListWidget()) SL->RefreshSpellList();
            }
    }

    if (bRestorePanel)
    {
        FInputModeUIOnly UISettings;
        UISettings.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        SetInputMode(UISettings);
        SetShowMouseCursor(true);
    }
    else
    {
        SetShowMouseCursor(false);
        SetInputMode(FInputModeGameOnly());
    }
}

void ASkillCreatorPlayerController::ToggleCraftingPanel()
{
    if (ASkillCreatorHUD* HUD = GetHUD<ASkillCreatorHUD>())
        HUD->ToggleCraftingPanel();
}

void ASkillCreatorPlayerController::OnPickupOrPanel()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnPickupOrPanel", false, "Char", TEXT("")); return; }

    if (Char->bIsCarrying)
    {
        // 攜帶中 G → 存入物品欄
        IPhysicalPickable* P = Cast<APhysicalItemActor>(Char->CarriedActor.Get());
        if (!P) P = Cast<ADebrisActor>(Char->CarriedActor.Get());
        if (P && Char->InventoryComp && P->GetInventoryItemId() != EItemId::None)
            Char->InventoryComp->TryAdd(P->GetInventoryItemId(), P->GetInventoryCount());
        Char->EndCarry(FVector::ZeroVector);
        SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnPickupOrPanel", "Char_bIsCarrying");
        return;
    }

    // 搜尋附近可撿物
    if (AActor* Nearest = Char->FindNearestPickable())
    {
        Char->BeginCarry(Nearest);
        SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnPickupOrPanel", "AActor_Nearest_Char_FindNearestPickable");
        return;
    }

    // 附近無物 → 無操作（G 鍵只處理撿取/放下，開面板由 T 鍵負責）
}

void ASkillCreatorPlayerController::OnOpenSpellGroupPanel()
{
    SC_DIAG(PanelDiag, Info, TEXT("控制器 OnOpenSpellGroupPanel 被觸發（鍵盤事件有到玩家控制器）"));
    // 對應 Godot Main.cs:1430：!_editorOpen 才允許開技能組面板
    if (bBlockEditorOpen) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnOpenSpellGroupPanel", false, "bBlockEditorOpen", TEXT("")); return; }
    if (ASkillCreatorHUD* HUD = GetHUD<ASkillCreatorHUD>())
        HUD->ToggleSpellGroup();
}

void ASkillCreatorPlayerController::OnBlockEditorSave(const FString& SpellName, int32 SlotIndex)
{
    EmotionHooks::Send(GetPawn(), TEXT("skill_learned"));   // 情緒：存下新設計的技能
    if (APawn* FxPawn = GetPawn()) UEffectPlayer::PlayAttached(this, FName(EffectId::SkillLearned), FxPawn->GetRootComponent());   // 特效：學會技能（2027-01-02）
    // UMG 版本的 UBlockEditorWidget::SetEditingSpell 一開始就指向 Loadout.Slots[SlotIndex]
    // 本體（裸指標直接編輯），驗證通過時資料早已經是最新的，不需要像舊版 Slate
    // 那樣額外 GetBlockNodes()+SetBlocks() 寫回。
    // 寫入 in-memory SpellGroups 即可——FillSaveData() 在下一次定時/死亡/退出存檔時
    // 會把 SpellGroups 序列化進 SpellGroupJson（見 ASkillCreatorCharacter::FillSaveData）。
    SC_DIAG(SkillCreatorPlayerController, Info, TEXT("[儲存技能整構] 槽位 %d「%s」已存"), SlotIndex + 1, *SpellName);
}

// ── HUD 面板開關 ──────────────────────────────────────────────────────────

void ASkillCreatorPlayerController::OnOpenPlayerPanel()
{
    SC_DIAG(PanelDiag, Info, TEXT("控制器 OnOpenPlayerPanel 被觸發（鍵盤事件有到玩家控制器）"));
    ASkillCreatorHUD* HUD = GetHUD<ASkillCreatorHUD>();
    if (!HUD || !HUD->PlayerPanel) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnOpenPlayerPanel", false, "HUD_HUD_PlayerPanel", TEXT("")); return; }

    // SpellList delegate 一次性綁定（移自舊 OnOpenEditor()）
    if (!bSpellListSlotClickBound)
    {
        if (USpellListWidget* SpellList = HUD->PlayerPanel->GetSpellListWidget())
        {
            SpellList->OnSlotClicked.BindUObject(
                this, &ASkillCreatorPlayerController::OnSpellListSlotClicked);

            SpellList->OnAddSpellRequested.BindLambda([this]()
            {
                ASkillCreatorCharacter* Char = GetPawn()
                    ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
                if (!Char || !Char->SpellCasterComp) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnOpenPlayerPanel", false, "Char_Char_SpellCasterComp", TEXT("")); return; }
                const FSpellLoadout& Loadout =
                    Char->SpellCasterComp->SpellGroups.GetActiveLoadout();
                int32 EmptySlot = -1;
                for (int32 i = 0; i < FSpellLoadout::MaxSlots; ++i)
                {
                    if (!Loadout.Slots.IsValidIndex(i) || !Loadout.Slots[i].IsValid())
                    { EmptySlot = i; break; }
                }
                if (EmptySlot < 0) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnOpenPlayerPanel", false, "EmptySlot_0", TEXT("")); return; }
                // 開 BlockEditor 前先隱藏 PlayerPanel
                if (ASkillCreatorHUD* H = GetHUD<ASkillCreatorHUD>())
                {
                    bPlayerPanelWasOpenBefore =
                        H->PlayerPanel && H->PlayerPanel->GetVisibility() == ESlateVisibility::Visible;
                    if (H->PlayerPanel) H->PlayerPanel->SetVisibility(ESlateVisibility::Collapsed);
                }
                OpenBlockEditorForSlot(EmptySlot);
            });
            bSpellListSlotClickBound = true;
        }
    }

    HUD->TogglePlayerPanel();
}

void ASkillCreatorPlayerController::OnOpenInventoryAndEquipment()
{
    SC_DIAG(PanelDiag, Info, TEXT("控制器 OnOpenInventoryAndEquipment 被觸發（鍵盤事件有到玩家控制器）"));
    if (auto* H = GetHUD<ASkillCreatorHUD>()) H->ToggleInventoryAndEquipment();
}

void ASkillCreatorPlayerController::OnOpenShapeMenu()
{
    SC_DIAG(PanelDiag, Info, TEXT("控制器 OnOpenShapeMenu 被觸發（鍵盤事件有到玩家控制器）"));
    if (auto* H = GetHUD<ASkillCreatorHUD>()) H->ToggleShapeMenu();
}

// ── 動作快捷鍵 ───────────────────────────────────────────────────────────

void ASkillCreatorPlayerController::OnUsePotion()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (Char && Char->PotionBagComp)
        Char->PotionBagComp->UseAllBags();
}

void ASkillCreatorPlayerController::OnToggleLockTarget()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (Char) Char->ToggleAutoLockMode();   // E＝開關自動鎖定模式（預設關閉）
}

void ASkillCreatorPlayerController::OnSwitchLockTarget()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (Char) Char->SwitchToNextLockTarget();
}

// ── G-8 F 長/短按分離 ────────────────────────────────────────────────────

void ASkillCreatorPlayerController::OnDropPressed()
{
    FHoldStart = GetWorld()->GetTimeSeconds();

    // 攜帶中或持有物品欄物品時都預先啟動力量條，讓長按路徑（含 G-9 非攜帶投擲）能拿到正確 PowerPct
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnDropPressed", false, "Char", TEXT("")); return; }
    const bool bHasHotbarItem = Char->InventoryComp
        && Char->InventoryComp->Slots.IsValidIndex(Char->InventoryComp->ActiveHotbarIndex)
        && !Char->InventoryComp->Slots[Char->InventoryComp->ActiveHotbarIndex].IsEmpty();
    if (Char->bIsCarrying || bHasHotbarItem)
        if (ASkillCreatorHUD* HUD = GetHUD<ASkillCreatorHUD>())
            HUD->StartThrowCharge();
}

void ASkillCreatorPlayerController::OnDropReleased()
{
    if (FHoldStart < 0.f) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnDropReleased", false, "FHoldStart_0_f", TEXT("")); return; }
    const float HoldSec = GetWorld()->GetTimeSeconds() - FHoldStart;
    FHoldStart = -1.f;

    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnDropReleased", false, "Char", TEXT("")); return; }

    if (HoldSec < 0.2f)
    {
        // 短按路徑
        if (Char->bIsCarrying)
            Char->EndCarry(FVector::ZeroVector);  // 放下，無初速
        else
            OnDropCurrentItem();
    }
    else
    {
        // 長按路徑
        if (Char->bIsCarrying)
        {
            if (ASkillCreatorHUD* HUD = GetHUD<ASkillCreatorHUD>())
                HUD->FinishThrowCharge(Char);
        }
        else
        {
            // G-9：從物品欄生成實體物品後投擲
            OnThrowFromInventory(HoldSec);
        }
    }
}

void ASkillCreatorPlayerController::OnDropCurrentItem()
{
    ASkillCreatorCharacter* Char =
        GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char || !Char->InventoryComp) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnDropCurrentItem", false, "Char_Char_InventoryComp", TEXT("")); return; }

    const int32 Idx = Char->InventoryComp->ActiveHotbarIndex;
    if (!Char->InventoryComp->Slots.IsValidIndex(Idx)) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnDropCurrentItem", false, "Char_InventoryComp_Slots_IsValidIndex_Idx", TEXT("")); return; }
    const FItemStack Stack = Char->InventoryComp->Slots[Idx];
    if (Stack.IsEmpty()) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnDropCurrentItem", false, "Stack_IsEmpty", TEXT("")); return; }

    if (auto* DropMgr = GetWorld()->GetSubsystem<UDroppedItemManager>())
    {
        const FGridPos DropPos = WorldScale::WorldToTile(Char->GetActorLocation());
        DropMgr->SpawnDrop(Stack.ItemId, Stack.Count, DropPos);
    }
    Char->InventoryComp->Consume(Idx, Stack.Count);
}

// G-9：非攜帶狀態長按 F → 從物品欄生成實體物品 → 立刻投擲
void ASkillCreatorPlayerController::OnThrowFromInventory(float /*HoldSec*/)
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char || !Char->InventoryComp) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnThrowFromInventory", false, "Char_Char_InventoryComp", TEXT("")); return; }

    const int32 Idx = Char->InventoryComp->ActiveHotbarIndex;
    if (!Char->InventoryComp->Slots.IsValidIndex(Idx)) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnThrowFromInventory", false, "Char_InventoryComp_Slots_IsValidIndex_Idx", TEXT("")); return; }
    const FItemStack S = Char->InventoryComp->Slots[Idx];
    if (S.IsEmpty()) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnThrowFromInventory", false, "S_IsEmpty", TEXT("")); return; }

    // 在角色前方 0.75 格生成實體物品（原 1.5 tile＝9 cm，在膠囊裡面）
    FVector SpawnPos = Char->GetActorLocation()
        + Char->GetActorForwardVector() * WorldScale::GeCm(0.75f);
    APhysicalItemActor* PA = GetWorld()->SpawnActor<APhysicalItemActor>(
        APhysicalItemActor::StaticClass(), SpawnPos, FRotator::ZeroRotator);
    if (!PA) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnThrowFromInventory", false, "PA", TEXT("")); return; }

    PA->Init(S.ItemId, S.Count);
    Char->InventoryComp->Consume(Idx, S.Count);
    Char->BeginCarry(PA);

    // 力量條已在 OnDropPressed 開始計時，直接計算投擲
    if (ASkillCreatorHUD* HUD = GetHUD<ASkillCreatorHUD>())
        HUD->FinishThrowCharge(Char);
}

void ASkillCreatorPlayerController::OnCancelAction()
{
    ASkillCreatorCharacter* Char =
        GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (Char && Char->SpellCasterComp)
        Char->SpellCasterComp->CancelAll();
}

void ASkillCreatorPlayerController::OnSprintPressed()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnSprintPressed", false, "Char", TEXT("")); return; }
    // Z = toggle：疾跑/超速中再按一次取消；其他狀態按下則進入疾跑
    if (Char->MovementState == EPlayerMovementState::Sprinting
     || Char->MovementState == EPlayerMovementState::SuperSprinting)
        Char->EndSprint();
    else
        Char->StartSprint();
}

void ASkillCreatorPlayerController::OnGuardBreakOrFly()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnGuardBreakOrFly", false, "Char", TEXT("")); return; }

    // K+L 同時按下 → 前衝 stub（S-8 待實作）
    if (IsInputKeyDown(EKeys::L))
    {
        SC_DIAG(SkillCreatorPlayerController, Info, TEXT("[S-8] K+L 前衝 — stub, pending S-8 dash implementation"));
        return;
    }

    // 空中（含下落）→ 飛行切換
    if (Char->GetCharacterMovement()->IsFalling() || Char->IsFlying())
    {
        Char->ToggleFlight();
        SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnGuardBreakOrFly", "Char_GetCharacterMovement_IsFalling_Char_IsFlying");
        return;
    }

    // 地面有鎖定目標 → 破防 stub（S-2 攻擊框架 + 敵人防禦狀態完成後接上真正破防邏輯）
    if (Char->LockedTarget)
    {
        SC_DIAG(SkillCreatorPlayerController, Info, TEXT("[S-2] K 破防 — stub, pending enemy guard state + guard break implementation"));
        return;
    }

    // 地面無目標 → 直接進入飛行（ToggleFlight 現已允許從地面起飛，避免需要精確抓住空中幀）
    Char->ToggleFlight();
}

void ASkillCreatorPlayerController::OnXPressed()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnXPressed", false, "Char", TEXT("")); return; }

    // 飛行中 → 取消飛行 + 向下衝量
    if (Char->IsFlying())
    {
        Char->FlyDown();
        SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnXPressed", "Char_IsFlying");
        return;
    }
    // 空中下落 → 快速墜落衝量
    if (Char->GetCharacterMovement()->IsFalling())
    {
        Char->StartFastFall();
        SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnXPressed", "Char_GetCharacterMovement_IsFalling");
        return;
    }
    // 疾跑/超速 → 滑鏟
    if (Char->MovementState == EPlayerMovementState::Sprinting
     || Char->MovementState == EPlayerMovementState::SuperSprinting)
    {
        Char->PerformSlide();
        return;
    }
    // 地面蹲狀態 → 解除蹲（toggle off）
    if (Char->IsCrouching())
    {
        Char->EndCrouch();
        SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnXPressed", "Char_IsCrouching");
        return;
    }
    // 地面有水平速度 → 翻滾
    if (Char->GetVelocity().Size2D() > WorldScale::WalkSpeedCm * 0.15f)
    {
        Char->PerformRoll();
        SC_EXIT(UiExit, "ASkillCreatorPlayerController::OnXPressed", "Char_GetVelocity_Size2D_WorldScale_WalkSpeedCm_0_15f");
        return;
    }
    // 地面靜止 → 蹲
    Char->PerformCrouch();
}

void ASkillCreatorPlayerController::OnXReleased()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnXReleased", false, "Char", TEXT("")); return; }
    if (Char->IsGuarding())  Char->EndGuard();
    else if (Char->IsSliding()) Char->EndSlide();
}

void ASkillCreatorPlayerController::OnAttackPressed()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorPlayerController::OnAttackPressed", false, "Char", TEXT("")); return; }
    // X 同時按住（地面）→ 進入彈反窗口（S-4）
    if (!Char->IsFlying() && IsInputKeyDown(EKeys::X))
        Char->PerformGuard();
    else
        Char->StartChargingAttack();
}

void ASkillCreatorPlayerController::OnAttackReleased()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (Char) Char->ReleaseAttack();
}

void ASkillCreatorPlayerController::OnBackDash()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (Char) Char->PerformBackDash();
}

void ASkillCreatorPlayerController::OnOpenPotionPanel()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (Char && Char->PotionBagComp)
        Char->PotionBagComp->TogglePanel();
}

void ASkillCreatorPlayerController::OnOpenMap()
{
    ASkillCreatorCharacter* Char = GetPawn() ? Cast<ASkillCreatorCharacter>(GetPawn()) : nullptr;
    if (Char && Char->MapComp)
        Char->MapComp->ToggleMap();
}
