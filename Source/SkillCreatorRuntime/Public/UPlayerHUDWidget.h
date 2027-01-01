#pragma once
#include "HudLayout.h"
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "SpellArray.h"
#include "ManaSlot.h"
#include "PlacementShape.h"
#include "ItemId.h"
#include "SpecialStatusTypes.h"
#include "UPlayerHUDWidget.generated.h"

class UHpMpCircleWidget;
class UComboWidget;
class UWeatherOverlayWidget;
class UAbnormalStatusBarWidget;
class UVisionOverlayWidget;

class UCharacterStateComponent;
class UCanvasPanel;
class UImage;
class UMaterialInstanceDynamic;
class UHorizontalBox;

// 玩家常駐 HUD：血條 / 法力 / 生存條 / 熱鍵欄 / 等級 / 準心 / 死亡遮罩
// 所有元素純 C++ 程式化建構，不需要 WBP Blueprint
UCLASS(BlueprintType, Blueprintable)
class SKILLCREATORRUNTIME_API UPlayerHUDWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // 2026-12-27：畫面下方熱鍵欄「滑鼠底下是第幾格」（0～9；沒有則 -1）。背包面板（R）開著時，
    // 背包與這條熱鍵欄之間可以互相拖曳換位，由 UInventoryWidget 呼叫。
    int32 GetHotbarSlotAtScreenPos(const FVector2D& ScreenPos) const;

    // ── 基本血魔（向後相容）──────────────────────────────────────────
    UPROPERTY(BlueprintReadOnly, Category="HUD|HP") float HpPercent    = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="HUD|HP") FText HpText;
    UPROPERTY(BlueprintReadOnly, Category="HUD|MP") float MpPercent    = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="HUD|MP") FText MpText;
    UPROPERTY(BlueprintReadOnly, Category="HUD|State") float StaminaPercent = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="HUD|State") float MoodPercent    = 0.7f;

    // ── 法術熱鍵欄（Spell slot 文字）────────────────────────────────
    UPROPERTY(BlueprintReadOnly, Category="HUD|Spells") TArray<FText> HotBarNames;
    UPROPERTY(BlueprintReadOnly, Category="HUD|Spells") int32 ActiveSpellIndex = 0;
    UPROPERTY(BlueprintReadOnly, Category="HUD|Spells") TArray<FText> ActiveSlotList;

    // ── Blueprint widget 綁定（可選）────────────────────────────────
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> HpBar;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> MpBar;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> StaminaBar;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> MoodBar;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock>   HpTextBlock;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock>   MpTextBlock;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UVerticalBox> HotBarBox;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UVerticalBox> ActiveSlotBox;

    // ── C++ update API（ASkillCreatorHUD 每幀呼叫）───────────────────

    void UpdateHpMp(float Hp, float MaxHp, float Mp, float MaxMp,
                    float StaminaPct, float MoodPct);

    void UpdateSpellHotBar(const TArray<FSpellArray>& HotBar, int32 ActiveIdx);

    // 右下角技能 HUD（2026-12-27）：所有已儲存且有效的技能（主動、被動）統一顯示，排列依數量
    void UpdateSkillCluster(const TArray<struct FSkillTileData>& Tiles);

    // 物品熱鍵欄（10 格）
    void UpdateItemHotbar(const TArray<struct FItemStack>& Slots, int32 ActiveIdx);

    // 副手欄（圓形單槽，熱鍵欄左側）
    void UpdateOffhandSlot(const struct FItemStack& ItemSlot, bool bActive);

    // 生存條（StateComp 資料）
    void UpdateSurvival(const UCharacterStateComponent* State);

    // 拿取槽（熱鍵欄右側圓形，顯示 APhysicalItemActor 攜帶圖示）
    void UpdateCarrySlot(bool bIsCarrying, EItemId ItemId = EItemId::None);

    // 異常狀態圖示列（頂部中央）
    void UpdateAbnormalStatusBar(const TArray<FStatusDisplaySnapshot>& Snaps);

    // 視覺類異常狀態疊層（霧／黑／失明；放在最底層，HUD 在其上不被遮）
    void UpdateVisionOverlay(bool bFog, int32 BlackLayers, bool bBlind);

    // 等級 HUD
    void UpdateLevelHUD(int32 Level, float Xp, int32 XpReq,
                        const FString& TierName, FLinearColor TierColor);

    // 裝備標籤（單一已組好的字串，2026-06-23 改成動態欄位數後由呼叫端組裝）
    void UpdateEquipLabel(const FString& Summary);

    // 多重法力條（動態條數）
    void UpdateManaSlots(const TArray<FManaSlot>& Slots);

    // 死亡遮罩
    void ShowDeathScreen(bool bVisible);

    // HUD 版面（docs/plan-hud-ui-layout.md U2）：HP/MP 環與小地圖同大小、離邊緣等距
    void ApplyHudLayout(const HudLayout::FResult& L);

    // GameMode 綁定此 delegate，死亡遮罩「重生」按鈕按下後觸發
    FSimpleDelegate OnRespawnRequested;

    // 境界突破通知（3 秒後自動淡出）
    void ShowBreakthrough(const FString& TierName, FLinearColor Color);

    // 形狀指示器（左下角）
    void SetActiveShape(EPlacementShape Shape, float SizeUnits = 1.f);

    // 浮動 tooltip（跟隨滑鼠；傳入螢幕座標）
    void ShowFloatTooltip(const FString& Text, FVector2D ScreenPos);
    void HideFloatTooltip();

    UFUNCTION(BlueprintImplementableEvent, Category="HUD|Spells")
    void OnActiveSlotChanged(int32 NewSlot);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geo, float Delta) override;

private:
    // ── HP/MP 圓形水缸 + MP 外環（左上角）──────────────────────────────
    TObjectPtr<UHpMpCircleWidget>       HpMpCircle       = nullptr;

    // ── 異常狀態圖示列（頂部中央）───────────────────────────────────────
    TObjectPtr<UAbnormalStatusBarWidget> AbnormalStatusBar = nullptr;

    // ── 視覺類異常狀態疊層（全螢幕，最底層）──────────────────────────────
    TObjectPtr<UVisionOverlayWidget> VisionOverlay = nullptr;

    // ── 基本血魔 bars（左上角或舊版）────────────────────────────────
    // （保留供舊版 Blueprint 子類使用，NativeOnInitialized 自動建立）

    // ── 副手欄（熱鍵欄左側，圓形單槽）────────────────────────────
    TObjectPtr<UBorder>    OffhandBorder     = nullptr;
    TObjectPtr<UBorder>    OffhandIconBorder = nullptr;
    TObjectPtr<UTextBlock> OffhandCountLabel = nullptr;
    TObjectPtr<UTextBlock> OffhandKeyLabel   = nullptr;

    // ── 物品熱鍵欄（底部）──────────────────────────────────────────
    TArray<TObjectPtr<UBorder>>    ItemSlotBorders;
    TArray<TObjectPtr<UBorder>>    ItemIconBorders;
    TArray<TObjectPtr<UTextBlock>> ItemCountLabels;
    TArray<TObjectPtr<UTextBlock>> ItemKeyLabels;

    UFUNCTION() void OnRespawnButtonClicked();

    // ── HP 文字標籤（左下角）───────────────────────────────────────
    TObjectPtr<UTextBlock> HpLabel = nullptr;

    // ── 生存條（B 風格框＋動態材質：溫度、飢餓、口渴、氧氣、體力）────
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> SurvivalMIDs;  // 0＝溫度（M_UI_SurvivalTemp），1~4＝飢餓/口渴/氧氣/體力（M_UI_SurvivalFill）
    bool bSurvivalMaterial = false;

    // ── 生存條（舊版純色條；材質或框貼圖載不到時的退路）──────────
    TArray<TObjectPtr<UBorder>>    SurvivalBarFills;   // index 0~3: 飢餓/口渴/氧氣/體力
    TArray<TObjectPtr<UTextBlock>> SurvivalValLabels;  // 名稱標籤（危急時變紅）
    TObjectPtr<UTextBlock>         BodyTempLabel = nullptr;   // 保留供舊版相容
    // 體溫雙向條（從中線分別向上/下填充）
    TObjectPtr<UBorder> TempBarBg    = nullptr;
    TObjectPtr<UBorder> TempHotFill  = nullptr;
    TObjectPtr<UBorder> TempColdFill = nullptr;

    // ── 拿取槽（熱鍵欄右側圓形）────────────────────────────────────
    TObjectPtr<UBorder>    CarryBorder     = nullptr;
    TObjectPtr<UBorder>    CarryIconBorder = nullptr;

    // ── 等級 / XP / 境界（底部中央）────────────────────────────────
    TObjectPtr<UTextBlock> LevelLabel    = nullptr;
    TObjectPtr<UTextBlock> TierLabel     = nullptr;
    TObjectPtr<UTextBlock> XpLabel       = nullptr;
    TObjectPtr<UBorder>    XpBarFill     = nullptr;
    float                  XpBarMaxWidth = 520.f;

    // ── 裝備標籤（左下角）──────────────────────────────────────────
    TObjectPtr<UTextBlock> EquipLabel = nullptr;

    // ── 動態法力條（左下角 VBox，由底向上）─────────────────────────
    TObjectPtr<UVerticalBox>       ManaHudVBox      = nullptr;
    TArray<TObjectPtr<UBorder>>    ManaBarFills;
    TArray<TObjectPtr<UTextBlock>> ManaValLabels;
    TArray<FName>                  ManaCachedKeys;

    // ── 形狀指示器（左下角）────────────────────────────────────────
    TObjectPtr<UTextBlock> ShapeLabel = nullptr;
    TObjectPtr<class USkillClusterWidget> SkillCluster = nullptr;
    UPROPERTY() TObjectPtr<class UChainStackWidget> ChainStackUI = nullptr;   // 連鎖 UI

    // ── 準心（中央）────────────────────────────────────────────────
    // (4 個 Border panels 組成 + 形）

    // ── 死亡遮罩（全螢幕）──────────────────────────────────────────
    TObjectPtr<UBorder> DeathScreen = nullptr;

    // ── 境界突破通知（中央，timed）──────────────────────────────────
    TObjectPtr<UTextBlock> BreakthroughLabel = nullptr;
    float                  BreakthroughTimer = 0.f;
    FLinearColor           BreakthroughBaseColor;

    // ── 浮動 Tooltip ────────────────────────────────────────────────
    TObjectPtr<UBorder>    FloatTooltipPanel = nullptr;
    TObjectPtr<UTextBlock> FloatTooltipText  = nullptr;

    // ── 提示文字（底部中央）────────────────────────────────────────
    TObjectPtr<UTextBlock> HintLabel = nullptr;

    // ── 遊戲時鐘（右上角）──────────────────────────────────────────
    TObjectPtr<UTextBlock> ClockText       = nullptr;
    int64                  LastClockMinute = -1;

    // ── 私有建構 helper ─────────────────────────────────────────────
    void BuildHpMpCircle(UCanvasPanel* Root);
    void BuildAbnormalStatusBar(UCanvasPanel* Root);
    void BuildVisionOverlay(UCanvasPanel* Root);
    void BuildCrosshair(UCanvasPanel* Root);
    void BuildOffhandSlot(UCanvasPanel* Root);
    void BuildItemHotbar(UCanvasPanel* Root);
    void BuildCarrySlot(UCanvasPanel* Root);
    void BuildSurvivalBars(UCanvasPanel* Root);
    void BuildLevelHud(UCanvasPanel* Root);
    void BuildManaHud(UCanvasPanel* Root);
    void BuildMinimap(UCanvasPanel* Root);
    void BuildComboWidget(UCanvasPanel* Root);
    void BuildWeatherHud(UCanvasPanel* Root);   // 天氣畫面疊層（最底層）與預報文字（時鐘下方）
    UPROPERTY() TObjectPtr<UWeatherOverlayWidget> WeatherOverlay;
    UPROPERTY() TObjectPtr<UTextBlock> WeatherText;    // 預報第一行（日期時間下方）
    UPROPERTY() TObjectPtr<UTextBlock> WeatherText2;   // 預報第二行
    FString LastWeatherText, LastWeatherText2;   // 連擊畫面（右上角、小地圖左邊）
    UPROPERTY() TObjectPtr<UComboWidget> ComboWidget;
public:
    // 右上角小地圖（2026-12-27）：以玩家為中心的即時視圖（約 80 格見方）、圓形；由 HUD 每 0.5 秒呼叫
    void UpdateMinimap(class UMapComponent* Map);
private:
    UPROPERTY() TObjectPtr<class UImage> MinimapImage;
    UPROPERTY() TObjectPtr<class UImage> HpMpFrameRef;       // 外框跟著環走（ApplyHudLayout 以環中心重排）
    UPROPERTY() TObjectPtr<class UWidget> MinimapRingRef;     // 小地圖外環
    UPROPERTY() TObjectPtr<class UImage> ClockPlateRef;      // 日期底板
    UPROPERTY() TObjectPtr<class UTextBlock> ClockTextRef;
    UPROPERTY() TObjectPtr<class UBorder> MinimapCircleRef;   // 版面用（ApplyHudLayout 改大小與圓角）
    UPROPERTY() TObjectPtr<class UTexture2D> MinimapTex;
    static constexpr int32 MinimapPx = 80;
    void BuildDeathScreenOverlay(UCanvasPanel* Root);
    void BuildFloatTooltip(UCanvasPanel* Root);
    void BuildBreakthroughLabel(UCanvasPanel* Root);
    void BuildHintLabel(UCanvasPanel* Root);
    void BuildClock(UCanvasPanel* Root);

    void RebuildManaRows();

    static FLinearColor ManaColor(FName Key);
    static FString      ManaAbbrev(FName Key);
    static FLinearColor ItemIconColor(EItemId Id);

    // Godot-style pin helper
    static void Pin(UWidget* W, FVector2D Pos, FVector2D Size,
                    FAnchors Anchors = FAnchors(0.f, 0.f),
                    FVector2D Align  = FVector2D::ZeroVector);
};
