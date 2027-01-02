#include "ASkillCreatorHUD.h"
#include "UStyleAGrandTransitionSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "USkillClusterWidget.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "InputKeyEventArgs.h"
#include "Slate/SObjectWidget.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "MaterialRegistry.h"
#include "ASkillCreatorCharacter.h"
#include "AEnemy.h"
#include "EngineUtils.h"
#include "ANPCCharacter.h"
#include "CreatureTypes.h"
#include "USpellCaster.h"
#include "UCharacterStateComponent.h"
#include "UInventoryComponent.h"
#include "UEquipmentComponent.h"
#include "BroadcastHooks.h"
#include "Engine/Engine.h"
#include "UPlayerPanelWidget.h"
#include "UPlayerSettingsWidget.h"
#include "UShapeMenuWidget.h"
#include "USpellGroupWidget.h"
#include "UInventoryWidget.h"
#include "UEquipmentWidget.h"
#include "UStyleACursorWidget.h"
#include "UMusicDirectorSubsystem.h"
#include "UQuestLogWidget.h"
#include "UMapWidget.h"
#include "UMapComponent.h"
#include "UDebugPaintWidget.h"
#include "UChestWidget.h"
#include "UCraftingPanelWidget.h"
#include "UCraftingHintCardWidget.h"
#include "UCraftingStationSubsystem.h"
#include "APlacedFixtureActor.h"
#include "ItemRegistry.h"
#include "APhysicalItemActor.h"
#include "IPhysicalPickable.h"
#include "USpecialStatusComponent.h"
#include "ADebrisActor.h"
#include "UPhysicalThrowWidget.h"
#include "WorldScale.h"
#include "AVoxelWorldActor.h"
#include "TileWorld3D.h"
#include "MaterialType.h"
#include "Engine/Canvas.h"
#include "Engine/GameViewportClient.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/PlayerController.h"
#include "DiagLog.h"

// ── 建構 ─────────────────────────────────────────────────────────────────

ASkillCreatorHUD::ASkillCreatorHUD()
{
    PrimaryActorTick.bCanEverTick = true;   // 面板滑動／縮放動畫（FUiAnimator）每幀補間
    HUDWidgetClass = UPlayerHUDWidget::StaticClass();
}

// ── 泛型面板建立 helper ───────────────────────────────────────────────────

template<typename T>
TObjectPtr<T> ASkillCreatorHUD::CreatePanel()
{
    APlayerController* PC = GetOwningPlayerController();
    if (!PC) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::CreatePanel", false, "PC", TEXT("")); return nullptr; }
    T* W = CreateWidget<T>(PC, T::StaticClass());
    if (W)
    {
        W->AddToViewport(10);   // 面板一律蓋過 HUD（HUD 為 0；使用者 2026-12-31：HUD 不可透出 T 面板）
        W->SetVisibility(ESlateVisibility::Collapsed);
    }
    return W;
}

// ── 視覺狀態 toggle ───────────────────────────────────────────────────────

// 面板本體＝最外層 canvas 的第一個子項（各面板 widget 都是「全螢幕 canvas＋一個主面板」的結構）
static UWidget* GetMainPanel(UUserWidget* W)
{
    if (!W || !W->WidgetTree) { SC_DECISION_CHANGE(UiExit, "GetMainPanel", false, "W_W_WidgetTree", TEXT("")); return nullptr; }
    UCanvasPanel* Root = Cast<UCanvasPanel>(W->WidgetTree->RootWidget);
    return (Root && Root->GetChildrenCount() > 0) ? Root->GetChildAt(0) : nullptr;
}

static void SetMainPanelRect(UUserWidget* W, const HudLayout::FRect& R)
{
    UWidget* Main = GetMainPanel(W);
    if (UCanvasPanelSlot* S = Main ? Cast<UCanvasPanelSlot>(Main->Slot) : nullptr)
    {
        S->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
        S->SetAlignment(FVector2D::ZeroVector);
        S->SetPosition(FVector2D(R.X, R.Y));
        S->SetSize(FVector2D(R.W, R.H));
    }
}

void ASkillCreatorHUD::SetPanelOpen(UUserWidget* Panel, bool bOpen, EUiAnimKind Kind, FVector2D SlideOffset)
{
    if (!Panel) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::SetPanelOpen", false, "Panel", TEXT("")); return; }
    UWidget* Main = GetMainPanel(Panel);
    Anim.Play(Main ? Main : Panel, Panel, bOpen, Kind, SlideOffset);
}

void ASkillCreatorHUD::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Anim.Tick(DeltaSeconds);
    if (CursorWidget) CursorWidget->UpdateState(DeltaSeconds);
    for (UStyleACursorWidget* Ex : ExtraCursorWidgets) if (Ex) Ex->UpdateState(DeltaSeconds);
    if (GEngine && GEngine->GameViewport)
    {
        FVector2D VS; GEngine->GameViewport->GetViewportSize(VS);
        const FIntPoint Now((int32)VS.X, (int32)VS.Y);
        if (Now != LastViewportSize && Now.X > 0 && Now.Y > 0) { LastViewportSize = Now; ApplyHudLayout(); }
    }
}

void ASkillCreatorHUD::ApplyHudLayout()
{
    if (!GEngine || !GEngine->GameViewport) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::ApplyHudLayout", false, "GEngine_GEngine_GameViewport", TEXT("")); return; }
    FVector2D VS; GEngine->GameViewport->GetViewportSize(VS);
    if (VS.X <= 0.f || VS.Y <= 0.f) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::ApplyHudLayout", false, "VS_X_0_f_VS_Y_0_f", TEXT("")); return; }
    const float Scale = FMath::Max(0.01f, UWidgetLayoutLibrary::GetViewportScale(this));
    HudLayout::FParams P;   // 邊距 16、面板間距 12、小間距 8、環與小地圖 120（打包版再調）
    Layout = HudLayout::Compute(VS.X / Scale, VS.Y / Scale, P);

    if (HUDWidget) HUDWidget->ApplyHudLayout(Layout);
    SetMainPanelRect(QuestLogPanel, Layout.Quest);
    SetMainPanelRect(EquipmentPanel, Layout.Equip);
    SetMainPanelRect(CraftingPanel, Layout.Crafting);
    if (InventoryPanel)
        InventoryPanel->ApplyLayoutRect(FVector2D(Layout.Inventory.X, Layout.Inventory.Y), FVector2D(Layout.Inventory.W, Layout.Inventory.H),
                                        Layout.InvCols, Layout.InvRows, Layout.InvCell, P.HeaderH);
}

static void TogglePanel(UWidget* W)
{
    if (!W) { SC_DECISION_CHANGE(UiExit, "TogglePanel", false, "W", TEXT("")); return; }
    bool bVisible = W->GetVisibility() == ESlateVisibility::Visible
                 || W->GetVisibility() == ESlateVisibility::SelfHitTestInvisible
                 || W->GetVisibility() == ESlateVisibility::HitTestInvisible;
    W->SetVisibility(bVisible ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
}

static TAutoConsoleVariable<int32> CVarGrandTPanel(TEXT("ui.GrandTransition.TPanel"), 1, TEXT("開關 T 面板是否播大轉場（標準版）；0＝直接開關"));

// 開關 T 面板：預設先播大轉場（標準版），雲遮滿後才真的開關；轉場進行中再按會被忽略（防重複切頁）
void ASkillCreatorHUD::TogglePlayerPanel()
{
    if (CVarGrandTPanel.GetValueOnGameThread() != 0)
        if (UStyleAGrandTransitionSubsystem* Sub = UStyleAGrandTransitionSubsystem::Get(this))
        {
            TWeakObjectPtr<ASkillCreatorHUD> Weak(this);
            Sub->Play(EGrandVariant::Standard, [Weak]() { if (ASkillCreatorHUD* H = Weak.Get()) H->TogglePlayerPanelNow(); });
            SC_EXIT(UiExit, "ASkillCreatorHUD::TogglePlayerPanel", "UStyleAGrandTransitionSubsystem_Sub_UStyleAGrandTransiti");
            return;
        }
    TogglePlayerPanelNow();
}

void ASkillCreatorHUD::TogglePlayerPanelNow()
{
    SC_DIAG(PanelDiag, Info, TEXT("TogglePlayerPanel() 被呼叫 t=%.2f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
    if (!PlayerPanel) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::TogglePlayerPanelNow", false, "PlayerPanel", TEXT("")); return; }
    const bool bWasVisible = PlayerPanel->GetVisibility() == ESlateVisibility::Visible;
    if (!bWasVisible)
    {
        PlayerPanel->SetVisibility(ESlateVisibility::Visible);
        // T 面板 BGM（Music.TPanel，先播開場再接循環）；從 T 面板進技能面板外掛時由 UMusicDirectorSubsystem 疊上技能編輯曲，外掛關閉回到這首
        UMusicDirectorSubsystem::PanelOn(this, FName("TPanel"), FName("Music.TPanel"), 1.5f);
        if (APlayerController* PC = GetOwningPlayerController())
        {
            // FInputModeUIOnly：把所有輸入路由給 Slate，GameViewport 不再攔截任何
            // mouse 事件（不存在 CaptureDuringMouseDown 問題），按鈕 OnClicked 正常觸發。
            // 面板開啟期間 WASD/鏡頭操作停用，符合 modal panel 設計（Godot 行為相同）。
            FInputModeUIOnly UISettings;
            UISettings.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
            UISettings.SetWidgetToFocus(PlayerPanel->TakeWidget());
            PC->SetInputMode(UISettings);
            PC->SetShowMouseCursor(true);
        }
    }
    else
    {
        PlayerPanel->SetVisibility(ESlateVisibility::Collapsed);
        UMusicDirectorSubsystem::PanelOff(this, FName("TPanel"), 2.f);   // 還原成當下該播的（草原白天／夜晚／地下）
        ApplyModalInputMode();   // 其他面板還開著就維持「遊戲加介面」，都關了才回到只給遊戲
    }
}

void ASkillCreatorHUD::ToggleMap()
{
    if (!MapPanel) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::ToggleMap", false, "MapPanel", TEXT("")); return; }
    APlayerController* PC = GetOwningPlayerController();
    const bool bWasVisible = MapPanel->GetVisibility() == ESlateVisibility::Visible;
    if (!bWasVisible)
    {
        if (ASkillCreatorCharacter* Char = PC ? Cast<ASkillCreatorCharacter>(PC->GetPawn()) : nullptr)
            MapPanel->Bind(Char->MapComp);
        MapPanel->SetVisibility(ESlateVisibility::Visible);
        if (PC)
        {
            // 與其他面板相同：UI 專用輸入模式（游標出現、按鈕收得到點擊）；再按 M 由 PanelKeyForwarder 轉送到這裡關閉
            FInputModeUIOnly UISettings;
            UISettings.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
            UISettings.SetWidgetToFocus(MapPanel->TakeWidget());
            PC->SetInputMode(UISettings);
            PC->SetShowMouseCursor(true);
        }
    }
    else
    {
        MapPanel->SetVisibility(ESlateVisibility::Collapsed);
        ApplyModalInputMode();
    }
}

void ASkillCreatorHUD::ToggleInventoryAndEquipment()
{
    SC_DIAG(PanelDiag, Info, TEXT("ToggleInventoryAndEquipment() 被呼叫 t=%.2f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
    // 以 InventoryPanel 可見性為準決定開或關
    const bool bCurrentlyVisible = InventoryPanel && Anim.IsOpen(InventoryPanel);
    // 滑動方向（設計像素；收起位置由版面算出）：物品欄從上、裝備欄從右、任務面板從左
    const FVector2D InvOff(0.f, Layout.InventoryHidden.Y - Layout.Inventory.Y);
    const FVector2D EqOff(Layout.EquipHidden.X - Layout.Equip.X, 0.f);
    const FVector2D QtOff(Layout.QuestHidden.X - Layout.Quest.X, 0.f);

    if (!bCurrentlyVisible)
    {
        ASkillCreatorCharacter* Char = GetOwningPlayerController()
            ? Cast<ASkillCreatorCharacter>(GetOwningPlayerController()->GetPawn()) : nullptr;
        if (Char)
        {
            if (InventoryPanel && Char->InventoryComp)
                InventoryPanel->Refresh(Char->InventoryComp);
            if (EquipmentPanel && Char->EquipmentComp)
                EquipmentPanel->Refresh(Char->EquipmentComp);
        }
        if (InventoryPanel) SetPanelOpen(InventoryPanel, true, EUiAnimKind::Slide, InvOff);
        if (EquipmentPanel) SetPanelOpen(EquipmentPanel, true, EUiAnimKind::Slide, EqOff);
        if (QuestLogPanel) { QuestLogPanel->Refresh(); SetPanelOpen(QuestLogPanel, true, EUiAnimKind::Slide, QtOff); }
    }
    else
    {
        if (InventoryPanel) SetPanelOpen(InventoryPanel, false, EUiAnimKind::Slide, InvOff);
        if (EquipmentPanel) SetPanelOpen(EquipmentPanel, false, EUiAnimKind::Slide, EqOff);
        if (QuestLogPanel) SetPanelOpen(QuestLogPanel, false, EUiAnimKind::Slide, QtOff);
    }
    ApplyModalInputMode();
}

void ASkillCreatorHUD::ToggleShapeMenu()       { if (ShapeMenuPanel) { SetPanelOpen(ShapeMenuPanel, !Anim.IsOpen(ShapeMenuPanel), EUiAnimKind::Pop); ApplyModalInputMode(); } }   // N 面板：中心縮放彈出

// 2026-12-28 使用者決定的輸入規則：
//  ‧全螢幕面板（T 玩家面板、M 地圖）：只給介面（擋鍵盤、不能走路與轉視角），游標出現。
//  ‧其他面板（R 背包與裝備、V 技能組、N 形狀選單、Shift 加工、Y 藥水袋）：遊戲加介面——游標出現、能點面板，
//    鍵盤照常到玩家控制器（能走路、再按同一個鍵就能關），但滑鼠移動不轉鏡頭（暫停視角輸入）。
//  ‧沒有面板開著：只給遊戲、游標隱藏、滑鼠鎖定轉鏡頭。
void ASkillCreatorHUD::CloseAllPanels()
{
    UUserWidget* const All[] = { PlayerPanel, ShapeMenuPanel, SpellGroupPanel, InventoryPanel, EquipmentPanel, MapPanel, QuestLogPanel,
                                 DebugPaintPanel, ChestPanel, CraftingPanel };
    int32 NClosed = 0;
    for (UUserWidget* P : All)
    {
        if (!P) { SC_EXIT(UiExit, "ASkillCreatorHUD::CloseAllPanels", "P"); continue; }
        const ESlateVisibility V = P->GetVisibility();
        if (V == ESlateVisibility::Collapsed || V == ESlateVisibility::Hidden) { SC_EXIT(UiExit, "ASkillCreatorHUD::CloseAllPanels", "V_ESlateVisibility_Collapsed_V_ESlateVisibility_Hidden"); continue; }
        UWidget* Main = GetMainPanel(P);
        Anim.SnapClose(Main ? Main : P, P);
        ++NClosed;
    }
    SC_DIAG(PanelDiag, Info, TEXT("CloseAllPanels：收起 %d 個面板"), NClosed);
    ApplyModalInputMode();   // 放掉「面板開著時暫停視角輸入」的那一次計數
}

void ASkillCreatorHUD::ApplyModalInputMode()
{
    APlayerController* PC = GetOwningPlayerController();
    if (!PC) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::ApplyModalInputMode", false, "PC", TEXT("")); return; }
    auto Open = [this](const UWidget* W) { return W && Anim.IsOpen(W); };   // 併入雲端動畫：用「開著且不在關閉動畫中」判斷
    const bool bFullscreen = IsAnyModalPanelOpen();
    const bool bCursorPanel = Open(SpellGroupPanel) || Open(InventoryPanel) || Open(EquipmentPanel) || Open(QuestLogPanel)
                           || Open(ShapeMenuPanel) || Open(CraftingPanel);

    // 視角輸入暫停是「計數」型（SetIgnoreLookInput 累加），用旗標確保只加減自己加的那一次，不影響死亡等其他系統
    static bool bLookIgnoredByPanel = false;
    const bool bWantLookIgnored = bCursorPanel && !bFullscreen;
    if (bWantLookIgnored && !bLookIgnoredByPanel) { PC->SetIgnoreLookInput(true);  bLookIgnoredByPanel = true; }
    if (!bWantLookIgnored && bLookIgnoredByPanel) { PC->SetIgnoreLookInput(false); bLookIgnoredByPanel = false; }

    if (bFullscreen)
    {
        FInputModeUIOnly UISettings;
        UISettings.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC->SetInputMode(UISettings);
        PC->SetShowMouseCursor(true);
    }
    else if (bCursorPanel)
    {
        FInputModeGameAndUI Mode;
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        Mode.SetHideCursorDuringCapture(false);
        PC->SetInputMode(Mode);
        PC->SetShowMouseCursor(true);
    }
    else
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
        if (UGameViewportClient* GVC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
            GVC->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently);
    }
}
void ASkillCreatorHUD::ToggleSpellGroup()
{
    SC_DIAG(PanelDiag, Info, TEXT("ToggleSpellGroup() 被呼叫 t=%.2f"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
    if (!SpellGroupPanel) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::ToggleSpellGroup", false, "SpellGroupPanel", TEXT("")); return; }
    const bool bCurrentlyVisible = Anim.IsOpen(SpellGroupPanel);
    SetPanelOpen(SpellGroupPanel, !bCurrentlyVisible, EUiAnimKind::Pop);   // V 面板：中心縮放彈出／縮回（雲端動畫）
    ApplyModalInputMode();   // 輸入模式統一由這裡決定（V 面板不擋鍵盤、不轉鏡頭）
}
void ASkillCreatorHUD::ToggleInventory()
{
    if (InventoryPanel) SetPanelOpen(InventoryPanel, !Anim.IsOpen(InventoryPanel), EUiAnimKind::Slide, FVector2D(0.f, Layout.InventoryHidden.Y - Layout.Inventory.Y));
}
void ASkillCreatorHUD::ToggleEquipment()
{
    if (EquipmentPanel) SetPanelOpen(EquipmentPanel, !Anim.IsOpen(EquipmentPanel), EUiAnimKind::Slide, FVector2D(Layout.EquipHidden.X - Layout.Equip.X, 0.f));
}
void ASkillCreatorHUD::ToggleDebugPaint()      { TogglePanel(DebugPaintPanel);     }

void ASkillCreatorHUD::ToggleCraftingPanel()
{
    if (!CraftingPanel) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::ToggleCraftingPanel", false, "CraftingPanel", TEXT("")); return; }
    const bool bCurrentlyVisible = Anim.IsOpen(CraftingPanel);
    const FVector2D CrOff(0.f, Layout.CraftingHidden.Y - Layout.Crafting.Y);   // 從下往上滑入、往下滑出
    SetPanelOpen(CraftingPanel, !bCurrentlyVisible, EUiAnimKind::Slide, CrOff);
    // 2026-12-27：加工面板可以和背包（R）同時開；輸入模式統一交給 ApplyModalInputMode 判斷
    ApplyModalInputMode();
}

void ASkillCreatorHUD::OpenChest(AChestActor* Chest)
{
    if (!Chest || !ChestPanel) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::OpenChest", false, "Chest_ChestPanel", TEXT("")); return; }

    // 再按一次右鍵（同一個寶箱）＝關閉，符合 AChestActor::OpenChestUI 的 toggle 語意
    const bool bAlreadyOpenForThisChest =
        ChestPanel->GetVisibility() == ESlateVisibility::Visible && CurrentChestActor == Chest;
    if (bAlreadyOpenForThisChest)
    {
        CloseChest();
        SC_EXIT(UiExit, "ASkillCreatorHUD::OpenChest", "bAlreadyOpenForThisChest");
        return;
    }

    ASkillCreatorCharacter* Char = GetOwningPlayerController()
        ? Cast<ASkillCreatorCharacter>(GetOwningPlayerController()->GetPawn()) : nullptr;
    if (!Char || !Char->InventoryComp) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::OpenChest", false, "Char_Char_InventoryComp", TEXT("")); return; }

    CurrentChestActor = Chest;
    ChestPanel->Setup(Char->InventoryComp, Chest->InventoryComp);
    ChestPanel->SetVisibility(ESlateVisibility::Visible);

    // 規格「玩家打開寶箱，玩家自己的物品欄也會自動打開」
    if (InventoryPanel)
    {
        InventoryPanel->Refresh(Char->InventoryComp);
        InventoryPanel->SetVisibility(ESlateVisibility::Visible);
    }
}

void ASkillCreatorHUD::CloseChest()
{
    CurrentChestActor = nullptr;
    if (ChestPanel) ChestPanel->SetVisibility(ESlateVisibility::Collapsed);
}

// ── 面板開著時，只把開關面板的按鍵轉給玩家控制器 ─────────────
// 全螢幕面板（T、M）用「只給介面」輸入模式（開著時不能走路、不能轉視角），代價是 T/M 到不了玩家控制器，
// 再按一次關不掉。這裡在 Slate 前置處理器攔這幾個鍵，轉成遊戲輸入事件；輸入框有焦點時不攔。
class FPanelKeyForwarder : public IInputProcessor
{
public:
    explicit FPanelKeyForwarder(ASkillCreatorHUD* InHud) : Hud(InHud) {}
    virtual void Tick(const float Dt, FSlateApplication& SlateApp, TSharedRef<ICursor>) override
    {
        // 診斷：面板開著時，每 2 秒記下「滑鼠底下是哪些控制項」與「鍵盤焦點在哪」，找出是什麼擋住點擊
        const bool bOpenNow = Hud.IsValid() && Hud->IsAnyModalPanelOpen();
        if (bOpenNow && !bWasOpen)
        {
            // 剛開面板：傾印所有 UserWidget 的狀態（誰在視窗上、可見度、大小），找出蓋在面板上的東西
            SC_DIAG(PanelDiag, Info, TEXT("===== 面板開啟，傾印所有在視窗上的 UserWidget ====="));
            for (TObjectIterator<UUserWidget> It; It; ++It)
            {
                UUserWidget* W = *It;
                if (!W || W->HasAnyFlags(RF_ClassDefaultObject) || !W->IsInViewport()) { SC_EXIT(UiExit, "ASkillCreatorHUD::CloseChest", "W_W_HasAnyFlags_RF_ClassDefaultObject_W_IsInViewport"); continue; }
                const FVector2D Sz = W->GetCachedGeometry().GetLocalSize();
                SC_DIAG(PanelDiag, Info, TEXT("  %s 可見度=%d 啟用=%d 大小=(%.0f,%.0f) 可聚焦=%d"),
                    *W->GetName(), (int32)W->GetVisibility(), W->GetIsEnabled() ? 1 : 0, Sz.X, Sz.Y, W->IsFocusable() ? 1 : 0);
            }
            if (APlayerController* PC0 = Hud->GetOwningPlayerController())
                SC_DIAG(PanelDiag, Info, TEXT("PC：顯示游標=%d 忽略移動=%d 忽略視角=%d 暫停=%d"),
                    PC0->bShowMouseCursor ? 1 : 0, PC0->IsMoveInputIgnored() ? 1 : 0, PC0->IsLookInputIgnored() ? 1 : 0, PC0->IsPaused() ? 1 : 0);
        }
        bWasOpen = bOpenNow;
        if (!bOpenNow) { SC_EXIT(UiExit, "ASkillCreatorHUD::CloseChest", "bOpenNow"); DiagTimer = 0.f; return; }
        DiagTimer += Dt;
        if (DiagTimer < 2.f) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::CloseChest", false, "DiagTimer_2_f", TEXT("")); return; }
        DiagTimer = 0.f;
        const FVector2D Pos = SlateApp.GetCursorPos();
        FWidgetPath Path = SlateApp.LocateWindowUnderMouse(Pos, SlateApp.GetInteractiveTopLevelWindows(), false);
        FString Chain;
        const int32 Num = Path.Widgets.Num();
        for (int32 i = FMath::Max(0, Num - 10); i < Num; ++i)
        {
            const TSharedRef<SWidget> W = Path.Widgets[i].Widget;
            FString Item = W->GetType().ToString();
            if (W->GetType() == FName("SObjectWidget"))
                if (UUserWidget* UW = StaticCastSharedRef<SObjectWidget>(W)->GetWidgetObject())
                    Item += TEXT("(") + UW->GetName() + TEXT(")");
            Chain += Item + TEXT(" > ");
        }
        TSharedPtr<SWidget> Focus = SlateApp.GetKeyboardFocusedWidget();
        SC_DIAG(PanelDiag, Info, TEXT("滑鼠(%.0f,%.0f) 底下共%d層；最底10層：%s｜鍵盤焦點=%s｜轉送器本期收到按鍵=%d"),
            Pos.X, Pos.Y, Num, *Chain, Focus.IsValid() ? *Focus->GetType().ToString() : TEXT("無"), KeysSeen);
        KeysSeen = 0;
    }
    virtual const TCHAR* GetDebugName() const override { return TEXT("PanelKeyForwarder"); }
    virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& E) override
    {
        if (Hud.IsValid() && Hud->IsAnyModalPanelOpen())
        {
            FWidgetPath Path = SlateApp.LocateWindowUnderMouse(E.GetScreenSpacePosition(), SlateApp.GetInteractiveTopLevelWindows(), false);
            FString Chain;
            for (int32 i = FMath::Max(0, Path.Widgets.Num() - 12); i < Path.Widgets.Num(); ++i)
            {
                const TSharedRef<SWidget> W = Path.Widgets[i].Widget;
                FString Item = W->GetType().ToString();
                if (W->GetType() == FName("SObjectWidget"))
                    if (UUserWidget* UW = StaticCastSharedRef<SObjectWidget>(W)->GetWidgetObject())
                        Item += TEXT("(") + UW->GetName() + TEXT(")");
                Chain += Item + TEXT(" > ");
            }
            SC_DIAG(PanelDiag, Info, TEXT("點擊 %s 位置(%.0f,%.0f) 命中=%d 層；%s"),
                *E.GetEffectingButton().ToString(), E.GetScreenSpacePosition().X, E.GetScreenSpacePosition().Y, Path.Widgets.Num(), *Chain);
        }
        return false;
    }
    virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& E) override
    {
        if (!E.IsRepeat() && Hud.IsValid() && Hud->IsAnyModalPanelOpen())
        {
            ++KeysSeen;
            SC_DIAG(PanelDiag, Info, TEXT("面板開著收到按鍵 %s"), *E.GetKey().ToString());
        }
        if (E.IsRepeat() || !Hud.IsValid() || !Hud->IsAnyModalPanelOpen()) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::CloseChest", false, "E_IsRepeat_Hud_IsValid_Hud_IsAnyModalPanelOpen", TEXT("")); return false; }
        const FKey K = E.GetKey();
        if (K != EKeys::T && K != EKeys::G && K != EKeys::M) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::CloseChest", false, "K_EKeys_T_K_EKeys_G_K_EKeys_M", TEXT("")); return false; }
        if (TSharedPtr<SWidget> Focus = SlateApp.GetKeyboardFocusedWidget())
        {
            const FName Type = Focus->GetType();
            if (Type == FName("SEditableText") || Type == FName("SMultiLineEditableText")
                || Type == FName("SEditableTextBox") || Type == FName("SMultiLineEditableTextBox"))
                SC_EXIT(UiExit, "ASkillCreatorHUD::CloseChest", "TSharedPtr_SWidget_Focus_SlateApp_GetKeyboardFocusedWidg");
                return false;   // 打字中，不當快捷鍵
        }
        // 面板用「只給介面」輸入模式，按鍵到不了玩家控制器；這裡直接呼叫「關閉」那一邊的切換函式。
        // （模擬按鍵 PC->InputKey 路徑實測不會觸發綁定函式，2026-12-26 log 確認，故不用）
        auto IsVis = [](const UWidget* W) { return W && W->GetVisibility() == ESlateVisibility::Visible; };
        bool bHandled = false;
        if ((K == EKeys::T || K == EKeys::G) && IsVis(Hud->PlayerPanel))      { Hud->TogglePlayerPanel();            bHandled = true; }
        else if (K == EKeys::M && IsVis(Hud->MapPanel))                       { Hud->ToggleMap();                    bHandled = true; }
        SC_DIAG(PanelDiag, Info, TEXT("轉送器處理按鍵 %s → %s"), *K.ToString(), bHandled ? TEXT("已呼叫對應面板的關閉函式") : TEXT("沒有對應的開著的面板，不處理"));
        if (!bHandled) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::CloseChest", false, "bHandled", TEXT("")); return false; }
        return true;
    }
private:
    TWeakObjectPtr<ASkillCreatorHUD> Hud;
    float DiagTimer = 0.f;
    bool  bWasOpen = false;
    int32 KeysSeen = 0;
};

bool ASkillCreatorHUD::IsAnyModalPanelOpen() const
{
    auto Open = [](const UWidget* W) { return W && W->GetVisibility() == ESlateVisibility::Visible; };
    return Open(PlayerPanel) || Open(MapPanel);   // 只有全螢幕面板（T、M）算「擋鍵盤」；其他面板見 ApplyModalInputMode
}

void ASkillCreatorHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (PanelKeyForwarder.IsValid() && FSlateApplication::IsInitialized())
        FSlateApplication::Get().UnregisterInputPreProcessor(PanelKeyForwarder);
    PanelKeyForwarder.Reset();
    Super::EndPlay(EndPlayReason);
}

// ── BeginPlay：建立所有 widget + 綁定 delegate ───────────────────────────

void ASkillCreatorHUD::BeginPlay()
{
    Super::BeginPlay();
    if (FSlateApplication::IsInitialized() && !PanelKeyForwarder.IsValid())
    {
        PanelKeyForwarder = MakeShared<FPanelKeyForwarder>(this);
        FSlateApplication::Get().RegisterInputPreProcessor(PanelKeyForwarder);
    }

    APlayerController* PC = GetOwningPlayerController();
    if (!PC) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::BeginPlay", false, "PC", TEXT("")); return; }

    // 常駐 HUD
    // 2026-06-23 診斷：使用者多次回報準心/物品熱鍵欄/生存條從未出現，懷疑 HUDWidgetClass
    // 在 Standalone 封裝版實際執行時並非預期的純 C++ UPlayerHUDWidget；先加 log 確認真相，
    // 而不是再猜一次（前幾輪 GameMode/PlayerController 鏈路檢查都顯示邏輯應該正確）。
    SC_DIAG(SkillCreatorHUD, Warn, TEXT("ASkillCreatorHUD::BeginPlay HUDWidgetClass=%s"),
        HUDWidgetClass ? *HUDWidgetClass->GetName() : TEXT("nullptr"));
    if (HUDWidgetClass)
    {
        HUDWidget = CreateWidget<UPlayerHUDWidget>(PC, HUDWidgetClass);
        SC_DIAG(SkillCreatorHUD, Warn, TEXT("ASkillCreatorHUD::BeginPlay HUDWidget created=%s class=%s"),
            HUDWidget ? TEXT("true") : TEXT("false"),
            HUDWidget ? *HUDWidget->GetClass()->GetName() : TEXT("n/a"));
        if (UGameViewportClient* GVC = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
        {   // Style A 游標四態：交給 viewport 當預設游標的軟體 widget（2026-12-31，GPT 包 StyleA-cursor-states-v1）
            CursorWidget = CreateWidget<UStyleACursorWidget>(PC, UStyleACursorWidget::StaticClass());
            if (CursorWidget) { GVC->SetUseSoftwareCursorWidgets(true); GVC->SetSoftwareCursorWidget(EMouseCursor::Default, CursorWidget); }
            // 任何 Slate 控制項只要 SetCursor(Hand／TextEditBeam…)，引擎就會改用該形狀的游標；沒登記軟體游標就露出 Windows 系統游標。
            // 每個形狀各一份 widget（同一個 widget 不能同時掛兩個形狀），狀態都由 Tick 更新（見 UpdateState 呼叫處）。
            if (CursorWidget)
                for (EMouseCursor::Type Shape : { EMouseCursor::Hand, EMouseCursor::TextEditBeam, EMouseCursor::GrabHand, EMouseCursor::GrabHandClosed, EMouseCursor::Crosshairs })
                    if (UStyleACursorWidget* Extra = CreateWidget<UStyleACursorWidget>(PC, UStyleACursorWidget::StaticClass()))
                    {
                        ExtraCursorWidgets.Add(Extra);
                        GVC->SetSoftwareCursorWidget(Shape, Extra);
                    }
            SC_DIAG(CursorDiag, Info, TEXT("額外游標形狀（手形／文字／抓取／十字）各建一份軟體游標 = %d 份"), ExtraCursorWidgets.Num());
            SC_DIAG(CursorDiag, Info, TEXT("建立游標 widget=%d、安裝到 viewport"), CursorWidget ? 1 : 0);
        }
        if (HUDWidget)
        {
            HUDWidget->AddToViewport(0);
            // HUD 本體預設 Visible 會整個螢幕攔住滑鼠，蓋在面板上面點不到；只讓子控制項可點
            HUDWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        }
    }

    // ── 面板 widget ────────────────────────────────────────────────────

    // PlayerPanel（G 鍵：4 Tab + 引導/圖鑑/設定）
    PlayerPanel = CreatePanel<UPlayerPanelWidget>();
    if (PlayerPanel) { PlayerPanel->RemoveFromParent(); PlayerPanel->AddToViewport(30); }   // 全螢幕 T 面板要蓋過任務／裝備等同層面板（使用者 2026-12-31）
    if (PlayerPanel)
    {
        // 填滿視窗（與 UBlockEditorWidget 相同做法）
        PlayerPanel->SetAnchorsInViewport(FAnchors(0.f, 0.f, 1.f, 1.f));
        PlayerPanel->SetAlignmentInViewport(FVector2D::ZeroVector);
        // 設定子面板 delegate（對應舊 SettingsPanel 的綁定）
        if (UPlayerSettingsWidget* SW = PlayerPanel->GetSettingsWidget())
        {
            SW->OnHoldToPlaceChanged.BindLambda(
                [this](bool b){ bHoldToPlace = b; });
            SW->OnPerfectRemoveChanged.BindLambda(
                [this](bool b){ bPerfectRemove = b; });
            SW->SyncState(bHoldToPlace, bPerfectRemove);
        }
    }

    // ShapeMenu
    ShapeMenuPanel = CreatePanel<UShapeMenuWidget>();
    if (ShapeMenuPanel)
    {
        ShapeMenuPanel->OnShapeSelected.BindLambda(
            [this](EPlacementShape S)
            {
                ActiveShape = S;
                if (HUDWidget) HUDWidget->SetActiveShape(S, PlaceSize);
            });
        ShapeMenuPanel->OnSizeSelected.BindLambda(
            [this](float Sz)
            {
                PlaceSize = Sz;
                if (HUDWidget) HUDWidget->SetActiveShape(ActiveShape, PlaceSize);
            });
        ShapeMenuPanel->SetActiveShape(ActiveShape);
        ShapeMenuPanel->SetActiveSize(PlaceSize);
        ShapeMenuPanel->OnCloseRequested.BindLambda(
            [this](){ if (ShapeMenuPanel) ShapeMenuPanel->SetVisibility(ESlateVisibility::Collapsed); ApplyModalInputMode(); });
    }

    // DebugPaint（K-12，F1 開關，無關閉按鈕——再按 F1 收起，對應 Godot 行為）
    DebugPaintPanel = CreatePanel<UDebugPaintWidget>();
    if (DebugPaintPanel)
    {
        DebugPaintPanel->ActiveMaterial = ActivePaintMaterial;
        DebugPaintPanel->BrushRadius    = PaintBrushRadius;
        DebugPaintPanel->OnMaterialSelected.BindLambda(
            [this](EMaterialType M){ ActivePaintMaterial = M; });
        DebugPaintPanel->OnBrushRadiusSelected.BindLambda(
            [this](int32 R){ PaintBrushRadius = R; });
    }

    // SpellGroup
    SpellGroupPanel = CreatePanel<USpellGroupWidget>();
    if (SpellGroupPanel)
    {
        SpellGroupPanel->OnGroupSelected.BindLambda(
            [this](int32 G)
            {
                APlayerController* PC = GetOwningPlayerController();
                ASkillCreatorCharacter* Char = PC ? Cast<ASkillCreatorCharacter>(PC->GetPawn()) : nullptr;
                if (Char && Char->SpellCasterComp)
                    Char->SpellCasterComp->SpellGroups.SetActiveGroup(G);
                if (SpellGroupPanel)
                    SpellGroupPanel->SetVisibility(ESlateVisibility::Collapsed);
                if (PC) PC->SetShowMouseCursor(false);
            });
        SpellGroupPanel->OnCloseRequested.BindLambda(
            [this]()
            {
                if (SpellGroupPanel) SpellGroupPanel->SetVisibility(ESlateVisibility::Collapsed);
                if (APlayerController* PC = GetOwningPlayerController()) PC->SetShowMouseCursor(false);
            });
    }

    // Inventory
    InventoryPanel = CreatePanel<UInventoryWidget>();
    if (InventoryPanel)
    {
        InventoryPanel->OnSlotSwapRequested.BindLambda(
            [this](int32 A, int32 B)
            {
                ASkillCreatorCharacter* Char = GetOwningPlayerController()
                    ? Cast<ASkillCreatorCharacter>(GetOwningPlayerController()->GetPawn()) : nullptr;
                if (Char && Char->InventoryComp)
                {
                    Char->InventoryComp->SwapSlots(A, B);
                    InventoryPanel->Refresh(Char->InventoryComp);
                }
            });
        InventoryPanel->OnSlotEquipRequested.BindLambda(
            [this](int32 Idx)
            {
                ASkillCreatorCharacter* Char = GetOwningPlayerController()
                    ? Cast<ASkillCreatorCharacter>(GetOwningPlayerController()->GetPawn()) : nullptr;
                if (Char && Char->InventoryComp && Char->EquipmentComp)
                {
                    Char->EquipmentComp->TryEquip(Char->InventoryComp, Idx);
                    InventoryPanel->Refresh(Char->InventoryComp);
                    if (EquipmentPanel) EquipmentPanel->Refresh(Char->EquipmentComp);
                }
            });
    }

    // Equipment
    EquipmentPanel = CreatePanel<UEquipmentWidget>();
    if (EquipmentPanel)
    {
        EquipmentPanel->OnUnequipRequested.BindLambda(
            [this](FName SlotId)
            {
                ASkillCreatorCharacter* Char = GetOwningPlayerController()
                    ? Cast<ASkillCreatorCharacter>(GetOwningPlayerController()->GetPawn()) : nullptr;
                if (Char && Char->EquipmentComp && Char->InventoryComp)
                {
                    Char->EquipmentComp->TryUnequip(Char->InventoryComp, SlotId);
                    EquipmentPanel->Refresh(Char->EquipmentComp);
                    if (InventoryPanel) InventoryPanel->Refresh(Char->InventoryComp);
                }
            });
    }

    // 地圖（HUD 面板；UI 專用輸入模式、游標、再按 M 由按鍵轉送器關閉）
    MapPanel = CreatePanel<UMapWidget>();
    if (MapPanel) { MapPanel->RemoveFromParent(); MapPanel->AddToViewport(30); }   // 全螢幕地圖同理

    // 任務日誌（第三個面板）與追蹤條
    QuestLogPanel = CreatePanel<UQuestLogWidget>();
    QuestTracker  = CreatePanel<UQuestTrackerWidget>();
    if (QuestTracker) QuestTracker->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

    // 拖曳裝備到裝備欄格子（2026-12-27）：物品的裝備欄位要等於目標格才裝，原本有裝備就換下退回背包
    if (InventoryPanel && EquipmentPanel)
    {
        InventoryPanel->SetEquipTarget(EquipmentPanel);
        EquipmentPanel->SetInventoryTarget(InventoryPanel);
        EquipmentPanel->OnUnequipDropRequested.BindLambda(
            [this](FName SlotId, int32 BagIdx)
            {
                ASkillCreatorCharacter* Char = GetOwningPlayerController()
                    ? Cast<ASkillCreatorCharacter>(GetOwningPlayerController()->GetPawn()) : nullptr;
                if (!Char || !Char->InventoryComp || !Char->EquipmentComp) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::BeginPlay", false, "Char_Char_InventoryComp_Char_EquipmentComp", TEXT("")); return; }
                if (Char->EquipmentComp->TryUnequipToBagSlot(Char->InventoryComp, SlotId, BagIdx))
                {
                    InventoryPanel->Refresh(Char->InventoryComp);
                    EquipmentPanel->Refresh(Char->EquipmentComp);
                }
            });
        InventoryPanel->OnEquipDropRequested.BindLambda(
            [this](int32 Idx, FName SlotId)
            {
                ASkillCreatorCharacter* Char = GetOwningPlayerController()
                    ? Cast<ASkillCreatorCharacter>(GetOwningPlayerController()->GetPawn()) : nullptr;
                if (!Char || !Char->InventoryComp || !Char->EquipmentComp) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::BeginPlay", false, "Char_Char_InventoryComp_Char_EquipmentComp", TEXT("")); return; }
                if (Char->EquipmentComp->TryEquipToSlot(Char->InventoryComp, Idx, SlotId))
                {
                    InventoryPanel->Refresh(Char->InventoryComp);
                    EquipmentPanel->Refresh(Char->EquipmentComp);
                }
                else
                    BroadcastHooks::Send(this, TEXT("equip_wrong_slot"));   // 事件播報：系統提示（2027-01-02）
            });
    }

    // 寶箱雙欄面板（docs/plan-item-crafting-system.md §六；非常駐 Toggle，由 OpenChest() 帶資料開啟）
    ChestPanel = CreatePanel<UChestWidget>();

    // 加工選單提示圖卡（常駐左側，HP 圓形下方；CreatePanel 預設 Collapsed，必須手動改回 Visible）
    CraftingHintCard = CreatePanel<UCraftingHintCardWidget>();
    // 提示卡常駐顯示，但它是撐滿整個螢幕的 UserWidget：Visible 會吃掉全螢幕的滑鼠點擊（面板按鈕點不到的真兇，
    // 2026-12-26 由 [PanelDiag] 點擊命中鏈確認）。SelfHitTestInvisible = 自己不擋，子控制項仍可點。
    if (CraftingHintCard) CraftingHintCard->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

    // 加工選單完整面板（Shift 展開/收起，預設 Collapsed）
    CraftingPanel = CreatePanel<UCraftingPanelWidget>();

    // 投擲力量條（F 長按時才顯示，預設 Collapsed）
    ThrowWidget = CreatePanel<UPhysicalThrowWidget>();

    ApplyHudLayout();   // 面板都建好之後套用版面（之後視窗大小改變時由 Tick 重算）
}

// ── DrawHUD：每幀餵資料 ───────────────────────────────────────────────────

void ASkillCreatorHUD::DrawHUD()
{
    Super::DrawHUD();

    if (!HUDWidget) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawHUD", false, "HUDWidget", TEXT("")); return; }

    APlayerController* PC = GetOwningPlayerController();
    if (!PC) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawHUD", false, "PC", TEXT("")); return; }

    ASkillCreatorCharacter* Char =
        PC->GetPawn() ? Cast<ASkillCreatorCharacter>(PC->GetPawn()) : nullptr;
    if (!Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawHUD", false, "Char", TEXT("")); return; }

    // ── HP / MP / Stamina / Mood ──────────────────────────────────────
    float StaminaPct = Char->StateComp
        ? Char->StateComp->Stamina / UCharacterStateComponent::MaxStamina : 1.f;
    float MoodPct    = Char->StateComp
        ? Char->StateComp->Mood / UCharacterStateComponent::MaxMood : 0.7f;

    HUDWidget->UpdateHpMp(
        Char->CurrentHp, Char->Stats.MaxHpBase,
        Char->CurrentMp, Char->GetMaxMp(),
        StaminaPct, MoodPct);

    // ── 法術熱鍵欄 ───────────────────────────────────────────────────
    if (Char->SpellCasterComp)
    {
        const FSpellLoadout& L = Char->SpellCasterComp->SpellGroups.GetActiveLoadout();
        HUDWidget->UpdateSpellHotBar(L.Slots, L.ActiveIndex);

        // 右下角技能 HUD：目前這組所有已儲存且有效的技能（主動欄位在前、被動在後，即技能頁面的順序）
        TArray<FSkillTileData> Tiles;
        auto AddTile = [&](const FSpellArray& S, bool bActive)
        {
            if (!S.IsValid()) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawHUD", false, "S_IsValid", TEXT("")); return; }
            USpellCaster::FSkillTileState St;
            Char->SpellCasterComp->GetSkillTileState(S, St);
            FSkillTileData T;
            T.Label = S.Name.IsEmpty() ? FString(TEXT("技")) : S.Name;
            T.bUsable = St.bUsable; T.bActive = bActive;
            T.CooldownRemaining = St.CooldownRemaining; T.GatherPct = St.GatherPct;
            T.Charges = St.Charges; T.MaxCharges = St.MaxCharges; T.bStageRing = St.bStageRing;
            T.bToggle = St.bToggle; T.bToggleOn = St.bToggleOn;
            Tiles.Add(T);
        };
        for (int32 i = 0; i < L.Slots.Num(); ++i) AddTile(L.Slots[i], i == L.ActiveIndex);
        for (const FSpellArray& P : L.PassiveSpells) AddTile(P, false);
        HUDWidget->UpdateSkillCluster(Tiles);
    }

    // ── 副手欄 + 物品熱鍵欄 + 拿取槽 ───────────────────────────────
    if (Char->InventoryComp)
    {
        HUDWidget->UpdateOffhandSlot(
            Char->InventoryComp->OffhandSlot, Char->InventoryComp->bOffhandActive);
        HUDWidget->UpdateItemHotbar(
            Char->InventoryComp->Slots, Char->InventoryComp->ActiveHotbarIndex);
    }
    {
        const bool bCarrying = Char->IsCarrying();
        EItemId CarryId = EItemId::None;
        if (bCarrying)
        {
            if (APhysicalItemActor* PhysItem = Cast<APhysicalItemActor>(Char->CarriedActor.Get()))
                CarryId = PhysItem->GetInventoryItemId();
        }
        HUDWidget->UpdateCarrySlot(bCarrying, CarryId);
    }

    // ── 加工選單（docs/plan-item-crafting-system.md §八）────────────────
    if (CraftingPanel && Char->InventoryComp)
    {
        UCraftingStationSubsystem* CraftSub = GetWorld()->GetSubsystem<UCraftingStationSubsystem>();
        const FVector PlayerLoc = Char->GetActorLocation();
        const uint8 StationMask = CraftSub ? CraftSub->GetNearbyStationMask(PlayerLoc) : 0;
        AChestActor* NearbyChest = CraftSub ? CraftSub->FindNearbyChest(PlayerLoc) : nullptr;
        CraftingPanel->RefreshCraftable(
            Char->InventoryComp,
            NearbyChest ? NearbyChest->InventoryComp : nullptr,
            StationMask);
        if (CraftingHintCard)
            CraftingHintCard->UpdateCount(CraftingPanel->GetCraftableCount());
    }

    // ── 生存條 ───────────────────────────────────────────────────────
    if (Char->StateComp)
        HUDWidget->UpdateSurvival(Char->StateComp);

    // ── 異常狀態圖示列（頂部中央）─────────────────────────────────────
    if (Char->SpecialStatusComp)
    {
        TArray<FStatusDisplaySnapshot> Snaps;
        Char->SpecialStatusComp->GetStatusSnapshots(Snaps);
        HUDWidget->UpdateAbnormalStatusBar(Snaps);
        HUDWidget->UpdateVisionOverlay(Char->SpecialStatusComp->bVisionFog,
                                       Char->SpecialStatusComp->VisionBlackLayers,
                                       Char->SpecialStatusComp->bBlind);
    }

    // ── 等級 / XP / 境界 ─────────────────────────────────────────────
    {
        FLinearColor TierCol(0.85f, 0.75f, 0.30f);
        HUDWidget->UpdateLevelHUD(
            Char->Level, Char->Xp, Char->XpRequired(Char->Level),
            Char->GetTierName(Char->Level), TierCol);
    }

    // ── 裝備標籤（2026-06-23：動態跑 FEquipmentSlotRegistry 全部欄位，不寫死武器/防具/飾品）──
    if (Char->EquipmentComp)
    {
        TArray<FString> Parts;
        for (const FEquipmentSlotDef& Def : FEquipmentSlotRegistry::GetAll())
        {
            const EItemId Eq = Char->EquipmentComp->GetEquipped(Def.Id);
            const FString Name = Eq != EItemId::None ? FItemRegistry::Get(Eq).DisplayName.ToString() : TEXT("─");
            Parts.Add(FString::Printf(TEXT("%s:%s"), *Def.DisplayName.ToString(), *Name));
        }
        HUDWidget->UpdateEquipLabel(FString::Join(Parts, TEXT("  ")));
    }

    // ── 法力條 ───────────────────────────────────────────────────────
    HUDWidget->UpdateManaSlots(Char->ActiveManaSlots);

    // ── 面板資料（若可見才刷新，避免不必要 CPU）─────────────────────
    // PlayerPanel Stats Tab（Stage 3 起 StatsContent 接上後才真正有效）
    if (PlayerPanel && PlayerPanel->GetVisibility() == ESlateVisibility::Visible)
        PlayerPanel->RefreshStatsTab(
            Char->Stats,
            Char->CurrentHp, Char->Stats.MaxHpBase,
            Char->CurrentMp, Char->GetMaxMp(),
            Char->Level, Char->GetTierName(Char->Level),
            Char->EquipmentComp);
    if (InventoryPanel && InventoryPanel->GetVisibility() == ESlateVisibility::Visible)
        InventoryPanel->Refresh(Char->InventoryComp);

    if (EquipmentPanel && EquipmentPanel->GetVisibility() == ESlateVisibility::Visible)
        EquipmentPanel->Refresh(Char->EquipmentComp);

    // 任務日誌與追蹤條：每 0.5 秒刷新（日誌只在開著時）
    QuestRefreshAccum += GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
    if (QuestRefreshAccum >= 0.5f)
    {
        QuestRefreshAccum = 0.f;
        if (QuestTracker) QuestTracker->Refresh();
        if (HUDWidget && Char->MapComp) HUDWidget->UpdateMinimap(Char->MapComp);   // 右上角小地圖即時顯示地圖中心區域
        if (QuestLogPanel && QuestLogPanel->GetVisibility() == ESlateVisibility::Visible) QuestLogPanel->Refresh();
    }

    // SpellListPanel 不在 DrawHUD 每幀刷新；RefreshSpellList 只在面板開啟和切換組別時呼叫。

    // ── NPC／Boss 名字（2026-12-27）：頭上顯示【身份】名字，任何情況下都顯示（只受 40 格遠近限制；鎖定中的目標由鎖定框顯示名字）──
    if (UWorld* NW = GetWorld())
    {
        const float NameRangeCm = WorldScale::Units(40.f) * WorldScale::TileSizeCm;
        auto DrawPlate = [&](const AActor* A, const FString& Text, const FColor& Col, float HeadCm)
        {
            if (Text.IsEmpty() || !A) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawHUD", false, "Text_IsEmpty_A", TEXT("")); return; }
            if (FVector::Dist(A->GetActorLocation(), Char->GetActorLocation()) > NameRangeCm) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawHUD", false, "FVector_Dist_A_GetActorLocation_Char_GetActorLocation_Na", TEXT("")); return; }
            FVector2D SP;
            if (!PC->ProjectWorldLocationToScreen(A->GetActorLocation() + FVector(0.f, 0.f, HeadCm), SP, true)) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawHUD", false, "PC_ProjectWorldLocationToScreen_A_GetActorLocation_FVect", TEXT("")); return; }
            float TW = 0.f, TH = 0.f;
            GetTextSize(Text, TW, TH, GEngine->GetSmallFont(), 1.1f);
            DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.45f), SP.X - TW * 0.5f - 4.f, SP.Y - TH - 2.f, TW + 8.f, TH + 4.f);   // 底色，背景亮也看得清
            DrawText(Text, Col, SP.X - TW * 0.5f, SP.Y - TH, GEngine->GetSmallFont(), 1.1f);
        };
        for (TActorIterator<ANPCCharacter> It(NW); It; ++It)
        {
            const ANPCCharacter* N = *It;
            if (!N || !N->IsAlive()) { SC_EXIT(UiExit, "ASkillCreatorHUD::DrawHUD", "N_N_IsAlive"); continue; }
            FColor Col = FColor::White;
            if (N->bUnconscious) Col = FColor(170, 170, 170);
            else if (N->Disposition == ENPCDisposition::Hostile) Col = FColor(255, 120, 120);
            else if (!N->Behavior.MerchantId.IsNone()) Col = FColor(255, 215, 90);
            else if (N->bCompanion) Col = FColor(130, 230, 255);   // 同行者
            DrawPlate(N, N->GetDisplayLabel(), Col, WorldScale::GeCm(1.5f));
        }
        for (TActorIterator<AEnemy> It(NW); It; ++It)
        {
            const AEnemy* E = *It;
            if (!E || !E->IsAlive() || E == Char->LockedTarget) { SC_EXIT(UiExit, "ASkillCreatorHUD::DrawHUD", "E_E_IsAlive_E_Char_LockedTarget"); continue; }
            DrawPlate(E, E->GetDisplayLabel(), E->Category == ESpawnCategory::Boss ? FColor(255, 90, 60) : FColor(255, 170, 90), WorldScale::GeCm(1.8f));
        }
    }

    // 自動鎖定模式開著時，畫面上方中間顯示小提示（目標還沒鎖上也看得到模式開著）
    if (Char->bAutoLockMode)
    {
        const FString Tip = Char->LockedTarget ? TEXT("自動鎖定中") : TEXT("自動鎖定：搜尋目標…");
        float TW = 0.f, TH = 0.f;
        GetTextSize(Tip, TW, TH, GEngine->GetSmallFont(), 1.1f);
        const float CW = Canvas ? Canvas.Get()->SizeX : 1280.f;
        DrawText(Tip, FColor(255, 90, 90), CW * 0.5f - TW * 0.5f, 54.f, GEngine->GetSmallFont(), 1.1f);
    }

    // ── S-3：鎖敵指示器（紅色方框跟隨鎖定目標）────────────────────────
    if (Char->LockedTarget && Char->LockedTarget->IsAlive())
    {
        FVector2D SP;
        const FVector TargetPos = Char->LockedTarget->GetActorLocation() + FVector(0.f, 0.f, 30.f);
        if (PC->ProjectWorldLocationToScreen(TargetPos, SP, true))
        {
            constexpr float S = 20.f;
            const FLinearColor LockCol(1.f, 0.2f, 0.2f, 0.85f);
            DrawRect(LockCol, SP.X - S,     SP.Y - S,     5.f,    S * 2.f); // 左邊
            DrawRect(LockCol, SP.X + S - 5, SP.Y - S,     5.f,    S * 2.f); // 右邊
            DrawRect(LockCol, SP.X - S,     SP.Y - S,     S * 2.f, 5.f);    // 上邊
            DrawRect(LockCol, SP.X - S,     SP.Y + S - 5, S * 2.f, 5.f);    // 下邊

            // 名字與血條（2026-12-27）：名字＝戰鬥型態＋種類（例如「近戰魔獸」），血條在方框上方，顏色隨血量由綠轉紅
            {
                const AEnemy* LT = Char->LockedTarget;
                FString TypeName, KindName;
                if (const UEnum* ET = StaticEnum<EEnemyType>()) TypeName = ET->GetDisplayNameTextByValue(static_cast<int64>(LT->Type)).ToString();
                if (const UEnum* EK = StaticEnum<EBeastKind>()) KindName = EK->GetDisplayNameTextByValue(static_cast<int64>(LT->BeastKind)).ToString();
                const float MaxHpV = FMath::Max(1.f, LT->MaxHp);
                const float Frac = FMath::Clamp(LT->Hp / MaxHpV, 0.f, 1.f);
                constexpr float BarW = 120.f, BarH = 10.f;
                const float BarX = SP.X - BarW * 0.5f, BarY = SP.Y - S - 18.f;
                DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.7f), BarX - 2.f, BarY - 2.f, BarW + 4.f, BarH + 4.f);   // 外框
                DrawRect(FLinearColor(0.25f, 0.05f, 0.05f, 0.9f), BarX, BarY, BarW, BarH);                    // 底
                DrawRect(FLinearColor(1.f - Frac, Frac, 0.15f, 0.95f), BarX, BarY, BarW * Frac, BarH);          // 血量
                const FString Given = LT->GetDisplayLabel();   // Boss／命名魔獸有名字就用名字
                const FString Label = FString::Printf(TEXT("%s　%d / %d"), Given.IsEmpty() ? *(TypeName + KindName) : *Given, FMath::CeilToInt(LT->Hp), FMath::RoundToInt(MaxHpV));
                float TW = 0.f, TH = 0.f;
                GetTextSize(Label, TW, TH, GEngine->GetSmallFont(), 1.1f);
                DrawText(Label, FColor::White, SP.X - TW * 0.5f, BarY - TH - 4.f, GEngine->GetSmallFont(), 1.1f);
            }
        }
    }

    // ── G-6 拿取提示（附近有可撿物時在畫面中下方顯示）────────────────
    if (!Char->bIsCarrying)
    {
        if (AActor* Near = Char->FindNearestPickable())
        {
            IPhysicalPickable* P = Cast<APhysicalItemActor>(Near);
            if (!P) P = Cast<ADebrisActor>(Near);
            FString Hint = P ? P->GetPickupHintText().ToString() : TEXT("G 拿取");
            const float CanvasW = Canvas ? Canvas.Get()->SizeX : 1280.f;
            const float CanvasH = Canvas ? Canvas.Get()->SizeY : 720.f;
            DrawText(Hint, FColor::White, CanvasW * 0.5f - 60.f, CanvasH * 0.72f, GEngine->GetSmallFont(), 1.2f);
        }
    }

    // ARC-3：投擲瞄準弧線（充電期間顯示）
    DrawThrowArc();
}

// ── G-7/G-8 投擲力量條 ────────────────────────────────────────────────────

void ASkillCreatorHUD::StartThrowCharge()
{
    if (ThrowWidget)
        ThrowWidget->StartCharging();
    bIsChargingThrow = true;  // ARC-1
}

void ASkillCreatorHUD::FinishThrowCharge(ASkillCreatorCharacter* Char)
{
    bIsChargingThrow = false;  // ARC-1
    if (!ThrowWidget || !Char) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::FinishThrowCharge", false, "ThrowWidget_Char", TEXT("")); return; }

    ThrowWidget->StopCharging();
    const float PowerPct = ThrowWidget->GetPowerPct();
    ThrowWidget->Reset();

    if (!Char->bIsCarrying) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::FinishThrowCharge", false, "Char_bIsCarrying", TEXT("")); return; }

    APlayerController* PC = GetOwningPlayerController();
    FVector AimDir = PC ? PC->GetControlRotation().Vector() : Char->GetActorForwardVector();

    IPhysicalPickable* P = Cast<APhysicalItemActor>(Char->CarriedActor.Get());
    if (!P) P = Cast<ADebrisActor>(Char->CarriedActor.Get());
    const float Mass     = P ? P->GetMass() : 1.f;
    const float Strength = Char->Stats.Strength;

    constexpr float BaseSpeed = 1250.f;   // 12.5 格/秒（原本 200×TileSizeCm，隨 Grain 變：Grain 6＝3333 cm/s）
    const float Speed = FMath::Clamp(
        BaseSpeed * PowerPct * Strength / FMath::Max(0.1f, Mass),
        0.f, 5000.f);

    Char->EndCarry(AimDir * Speed);
}

// ── ARC-2：投擲瞄準弧線 ───────────────────────────────────────────────────────
// 拋體模擬（60ms 步進），DrawLine 在 HUD 螢幕空間繪製折線 + 落點十字
// 不使用 Niagara Ribbon（需 Editor .uasset），純 C++ 零 Editor 操作

void ASkillCreatorHUD::DrawThrowArc()
{
    if (!bIsChargingThrow || !ThrowWidget) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawThrowArc", false, "bIsChargingThrow_ThrowWidget", TEXT("")); return; }

    APlayerController* PC = GetOwningPlayerController();
    ASkillCreatorCharacter* Char = PC ? PC->GetPawn<ASkillCreatorCharacter>() : nullptr;
    if (!Char || !Char->bIsCarrying) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawThrowArc", false, "Char_Char_bIsCarrying", TEXT("")); return; }

    const float ChargePct = ThrowWidget->GetCurrentChargePct();
    if (ChargePct < 0.01f) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawThrowArc", false, "ChargePct_0_01f", TEXT("")); return; }

    IPhysicalPickable* Pick = Cast<APhysicalItemActor>(Char->CarriedActor.Get());
    if (!Pick) Pick = Cast<ADebrisActor>(Char->CarriedActor.Get());
    const float Mass     = Pick ? Pick->GetMass() : 1.f;
    const float Strength = Char->Stats.Strength;

    constexpr float BaseSpeed = 1250.f;   // 12.5 格/秒（原本 200×TileSizeCm，隨 Grain 變：Grain 6＝3333 cm/s）
    const float Speed = FMath::Clamp(
        BaseSpeed * ChargePct * Strength / FMath::Max(0.1f, Mass),
        0.f, 5000.f);

    FVector AimDir = PC->GetControlRotation().Vector();
    FVector LaunchPos = Char->GetActorLocation()
        + AimDir * WorldScale::GeCm(0.75f)
        + FVector(0.f, 0.f, WorldScale::GeCm(0.25f));  // 略高於角色中心（原 2 tile／1 tile）

    // 拋體模擬（UE5 Z-up：GetGravityZ() ≈ -980 cm/s²）
    const FVector Gravity(0.f, 0.f, GetWorld()->GetGravityZ());
    constexpr float Dt      = 0.06f;
    constexpr float MaxTime = 5.f;

    TArray<FVector2D> ScreenPts;
    ScreenPts.Reserve(static_cast<int32>(MaxTime / Dt) + 2);

    AVoxelWorldActor* VWA = AVoxelWorldActor::FindInWorld(GetWorld());
    FVector LastPos = LaunchPos;
    bool bLanded = false;

    for (float T = Dt; T <= MaxTime; T += Dt)
    {
        const FVector Pos = LaunchPos + AimDir * Speed * T + 0.5f * Gravity * T * T;

        // 著地判斷：查 tile（非 Air、非 Water = 固體）
        if (VWA)
        {
            const FGridPos GP = WorldScale::WorldToTile(Pos, VWA->WorldHeight);
            const EMaterialType Mat = VWA->GetTileWorld()->GetTile(GP.X, GP.Y, GP.Z);
            if (Mat != EMaterialType::Air && !FMaterialRegistry::IsWater(Mat))
            {
                FVector2D FinalSP;
                if (PC->ProjectWorldLocationToScreen(LastPos, FinalSP, true))
                    ScreenPts.Add(FinalSP);
                bLanded = true;
                SC_EXIT(UiExit, "ASkillCreatorHUD::DrawThrowArc", "Mat_EMaterialType_Air_FMaterialRegistry_IsWater_Mat");
                break;
            }
        }

        FVector2D SP;
        if (PC->ProjectWorldLocationToScreen(Pos, SP, true))
            ScreenPts.Add(SP);

        LastPos = Pos;
    }

    if (ScreenPts.Num() < 2) { SC_DECISION_CHANGE(UiExit, "ASkillCreatorHUD::DrawThrowArc", false, "ScreenPts_Num_2", TEXT("")); return; }

    // ── 繪製弧線折線（黃色半透明）──────────────────────────────────────
    static const FLinearColor ArcColor(1.f, 0.85f, 0.1f, 0.85f);
    for (int32 i = 0; i + 1 < ScreenPts.Num(); ++i)
    {
        DrawLine(ScreenPts[i  ].X, ScreenPts[i  ].Y,
                 ScreenPts[i+1].X, ScreenPts[i+1].Y,
                 ArcColor, 2.f);
    }

    // ── 落點十字標記（橘紅色）────────────────────────────────────────────
    if (bLanded)
    {
        const FVector2D& Landing = ScreenPts.Last();
        static const FLinearColor LandColor(1.f, 0.3f, 0.1f, 1.f);
        constexpr float CR = 6.f;
        DrawLine(Landing.X - CR, Landing.Y,      Landing.X + CR, Landing.Y,      LandColor, 2.f);
        DrawLine(Landing.X,      Landing.Y - CR, Landing.X,      Landing.Y + CR, LandColor, 2.f);
    }
}
