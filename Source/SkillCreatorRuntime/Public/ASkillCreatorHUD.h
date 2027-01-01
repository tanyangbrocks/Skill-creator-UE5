#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "UPlayerHUDWidget.h"
#include "UiAnimator.h"
#include "HudLayout.h"
#include "PlacementShape.h"
#include "EquipmentSlot.h"
#include "MaterialType.h"
#include "ASkillCreatorHUD.generated.h"

class UPlayerPanelWidget;
class UShapeMenuWidget;
class USpellGroupWidget;
class UInventoryWidget;
class UEquipmentWidget;
class UDebugPaintWidget;
class UChestWidget;
class AChestActor;
class UCraftingPanelWidget;
class UCraftingHintCardWidget;
class UPhysicalThrowWidget;
class ASkillCreatorCharacter;

// 玩家 HUD 生命週期管理 + 每幀資料餵送。
// 所有面板 widget 在 BeginPlay() 建立，預設隱藏；各 Toggle*() 切換顯示狀態。
UCLASS()
class SKILLCREATORRUNTIME_API ASkillCreatorHUD : public AHUD
{
    GENERATED_BODY()
public:
    ASkillCreatorHUD();

    // ── 常駐 HUD widget（血條、準心…） ──────────────────────────────
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="HUD")
    TSubclassOf<UPlayerHUDWidget> HUDWidgetClass;

    UPROPERTY(BlueprintReadOnly, Category="HUD")
    TObjectPtr<UPlayerHUDWidget> HUDWidget;

    // Style A 游標四態（軟體游標 widget，EMouseCursor::Default）；在 Tick 更新狀態
    UPROPERTY() TObjectPtr<class UStyleACursorWidget> CursorWidget;
    UPROPERTY() TArray<TObjectPtr<class UStyleACursorWidget>> ExtraCursorWidgets;   // 手形、文字輸入游標等其他系統游標形狀也換成同款軟體游標（2027-01-01：技能編輯器的頁籤會要求「手形」，原本會露出系統游標）

    // ── 面板 widget（開關式面板）────────────────────────────────────
    // G 鍵主面板（整合 Stats / SpellList / Settings）
    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<UPlayerPanelWidget> PlayerPanel;

    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<UShapeMenuWidget>  ShapeMenuPanel;

    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<USpellGroupWidget> SpellGroupPanel;

    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<UInventoryWidget>  InventoryPanel;

    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<UEquipmentWidget>  EquipmentPanel;

    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<class UMapWidget> MapPanel;

    // 任務日誌（R 開背包與裝備欄時的第三個面板）與追蹤條（常駐右側）；2026-12-27
    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<class UQuestLogWidget> QuestLogPanel;
    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<class UQuestTrackerWidget> QuestTracker;
    float QuestRefreshAccum = 0.f;

    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<UDebugPaintWidget> DebugPaintPanel;

    // 寶箱雙欄面板（docs/plan-item-crafting-system.md §六）：不是常駐 Toggle 面板，
    // 由 AChestActor::Interact() 帶著該寶箱的 InventoryComponent 開啟，再按一次右鍵關閉
    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<UChestWidget> ChestPanel;
    UPROPERTY() TObjectPtr<AChestActor> CurrentChestActor;
    void OpenChest(AChestActor* Chest);
    void CloseChest();

    // 加工選單提示圖卡（常駐左側，顯示可加工數量）
    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<UCraftingHintCardWidget> CraftingHintCard;

    // 加工選單完整面板（Shift 展開/收起，可捲動圖卡列表）
    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<UCraftingPanelWidget> CraftingPanel;

    // 投擲力量條（F 長按時顯示，G-7）
    UPROPERTY(BlueprintReadOnly, Category="HUD|Panels")
    TObjectPtr<UPhysicalThrowWidget> ThrowWidget;

    // ── 全域放置狀態（PlayerController 切換，VoxelWorld 讀取）───────
    bool bHoldToPlace    = true;   // Godot Main.cs:124 _holdToPlace = true
    bool bPerfectRemove  = true;   // K-5：Godot Main.cs:125 _perfectRemove = true（原 UE5 誤設 false，從未接通）
    // 2026-12-27：預設立方、大小 1 格（＝Grain 個 tile，對齊格線；見 FPlacementShape::GetAlignedOffsets）。
    EPlacementShape ActiveShape = EPlacementShape::Cube;
    float PlaceSize = 1.f;   // 邊長（格），可為 0.5、1.5…

    // K-12：F1 開發者筆刷狀態（對應 Godot Main.cs:550 _activePaintMat / brush size）
    EMaterialType ActivePaintMaterial = EMaterialType::Sand;
    int32         PaintBrushRadius    = 2;

    // ── 面板開關 API（PlayerController 呼叫）────────────────────────
    void TogglePlayerPanelNow();        // 不經轉場直接開關（大轉場遮滿時呼叫）
    // 死亡時呼叫：背包、裝備、任務日誌、T 面板、地圖、箱子、加工、法術組…所有開著的面板立刻收起（不播動畫），並恢復視角輸入
    void CloseAllPanels();
    void TogglePlayerPanel();           // T 鍵（原 G 鍵，2026-06-26 改綁，見 plan-physical-item.md G-0）
    void ToggleMap();                   // M 鍵：地圖（UI 專用輸入模式＋游標；2026-12-27）
    void ToggleInventoryAndEquipment(); // R 鍵：物品欄 + 裝備欄同時開關
    void ToggleShapeMenu();
    void ToggleSpellGroup();
    void ToggleInventory();
    void ToggleEquipment();
    void ToggleDebugPaint();
    void ToggleCraftingPanel();  // Shift 鍵：展開/收起加工選單 + 顯示/隱藏游標

    // G-7/G-8：投擲力量條操作
    void StartThrowCharge();
    void FinishThrowCharge(ASkillCreatorCharacter* Char);  // 停止計時 + 投擲

    // ── 版面與動畫（docs/plan-hud-ui-layout.md）──
    FUiAnimator       Anim;
    HudLayout::FResult Layout;        // 目前版面（設計像素）
    void ApplyHudLayout();            // 依視窗大小重算並套用到環、小地圖、各面板
    // 開關面板（有動畫）：Panel＝最外層 widget；面板本體（第一個子項）才是被補間的對象
    void SetPanelOpen(class UUserWidget* Panel, bool bOpen, EUiAnimKind Kind, FVector2D SlideOffset = FVector2D::ZeroVector);
    virtual void Tick(float DeltaSeconds) override;

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    // 面板開著（只給介面輸入模式）時，把「開關面板的按鍵」轉給玩家控制器，其他按鍵不動
    TSharedPtr<class IInputProcessor> PanelKeyForwarder;
    bool IsAnyModalPanelOpen() const;
    // 依「有沒有面板開著」切換輸入模式與游標：有＝只給介面＋顯示游標；沒有＝回到只給遊戲。
    // N（形狀選單）、R（物品／裝備）只改可見度、原本沒切輸入模式，所以游標不出現、按鍵選不了。
    void ApplyModalInputMode();
    virtual void DrawHUD() override;

private:
    FIntPoint LastViewportSize = FIntPoint::ZeroValue;
    // ARC-1：投擲充電中旗標，StartThrowCharge 設 true，FinishThrowCharge 清 false
    bool bIsChargingThrow = false;
    void DrawThrowArc();  // ARC-2：DrawHUD() 呼叫，充電期間繪製拋物線預覽

    template<typename T>
    TObjectPtr<T> CreatePanel();
};
