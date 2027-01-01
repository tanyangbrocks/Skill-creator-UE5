#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UPlayerPanelWidget.generated.h"

class UCanvasPanel;
class UBorder;
class UImage;
class UWidget;
class USizeBox;
class UTextBlock;
class UButton;
class UHorizontalBox;
class UVerticalBox;
class UOverlay;
class UStyleAMinorTransitionWidget;

class UStatsWidget;
class USpellListWidget;
class UOccupationWidget;
class UInnerWorldWidget;
class UGuideWidget;
class UCompendiumWidget;
class UPlayerSettingsWidget;

// 玩家個人面板（G 鍵開關）。
// 上方 4 個 Tab：個人資訊面板 / 職業能力 / 技能創建空間 / 內部空間
// 右上角 3 個圓形按鈕：引導 / 圖鑑 / 設定（點擊後切換整個畫面，左上角顯示返回鍵）
UCLASS()
class SKILLCREATORRUNTIME_API UPlayerPanelWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    // ASkillCreatorHUD::DrawHUD() 每幀呼叫（僅在面板可見時）
    void RefreshStatsTab(const struct FCharacterStats& Stats,
                         float Hp, float MaxHp, float Mp, float MaxMp,
                         int32 Level, const FString& TierName,
                         const class UEquipmentComponent* Equip);

    // 供 PlayerController / HUD 一次性綁定 delegate
    USpellListWidget*       GetSpellListWidget()   const { return SpellListContent;  }
    UPlayerSettingsWidget*  GetSettingsWidget()    const { return SettingsContent;   }

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
    // ── 頁面枚舉 ────────────────────────────────────────────────────
    enum class EPage : uint8
    {
        Stats       = 0,
        Occupation  = 1,
        SpellEditor = 2,
        InnerWorld  = 3,
        Guide       = 4,
        Compendium  = 5,
        Settings    = 6,
    };

    EPage CurrentPage  = EPage::Stats;
    EPage LastTabPage  = EPage::Stats;   // 返回鍵要回到哪個 Tab

    void SwitchPage(EPage Page);
    void ApplyPageContent(EPage Page);   // 換內容（淡出到一半時才呼叫）

    // 頁籤切換動畫（docs/plan-hud-ui-layout.md U6）：頁籤底線左右滑到新頁籤（0.2 秒）；內容淡出再淡入（各 0.06 秒）
    EPage PrevPageForSlide = EPage::Stats;
    EPage PendingPage = EPage::Stats;
    int32 FadePhase = 0;          // 0＝沒在淡；1＝淡出；2＝淡入
    float FadeT = 0.f;
    int32 SlideIdx = -1;          // 正在滑動的頁籤底線
    float SlideT = 0.f, SlideFromX = 0.f;
    void UpdateTabHighlight();

    // ── 頂部列：一般模式（Tab + 圓鈕） ─────────────────────────────
    UPROPERTY() TObjectPtr<UHorizontalBox> NormalHeader    = nullptr;
    UPROPERTY() TObjectPtr<USizeBox>       NormalHeaderBox = nullptr; // 控高度 + 顯示/隱藏
    UPROPERTY() TArray<TObjectPtr<UButton>>    TabButtons;
    UPROPERTY() TArray<TObjectPtr<UBorder>>    TabUnderlines;
    UPROPERTY() TArray<TObjectPtr<UWidget>>    NonStatsGeo; // 非第 0 頁才顯示的裝飾（A_15 用的頂筆等）
    UPROPERTY() TArray<TObjectPtr<UWidget>>    Page0Geo;   // A_14 專屬裝飾（只在第 0 頁顯示）
    UPROPERTY() TArray<TObjectPtr<UImage>>     TabRuyi;   // A_14 第 14 項：選中頁籤右下小雲

    // ── 頂部列：子頁模式（返回鍵 + 標題） ──────────────────────────
    UPROPERTY() TObjectPtr<UHorizontalBox> PageHeader    = nullptr;
    UPROPERTY() TObjectPtr<USizeBox>       PageHeaderBox = nullptr; // 控高度 + 顯示/隱藏
    UPROPERTY() TObjectPtr<UButton>        BackButton    = nullptr;
    UPROPERTY() TObjectPtr<UTextBlock>     PageTitle     = nullptr;

    // ── 內容區：7 個頁面，每次只顯示一個 ───────────────────────────
    UPROPERTY() TObjectPtr<UBorder>         ContentAreaBorder = nullptr;
    UPROPERTY() TArray<TObjectPtr<UBorder>> PageContainers;
    // 小轉場（StyleA-MinorTransition 內容版）：頁籤切換時，新舊頁面疊在 ContentStack，由 MinorTrans 掃過；ShownPageIdx＝目前留在 ContentStack 的頁面
    UPROPERTY() TObjectPtr<UOverlay>        ContentStack = nullptr;
    UPROPERTY() TObjectPtr<UStyleAMinorTransitionWidget> MinorTrans = nullptr;
    int32 ShownPageIdx = 0;

    // ── 子 Widget（Stage 3 建立）────────────────────────────────────
    UPROPERTY() TObjectPtr<UStatsWidget>          StatsContent      = nullptr;
    UPROPERTY() TObjectPtr<USpellListWidget>      SpellListContent  = nullptr;
    UPROPERTY() TObjectPtr<UOccupationWidget>     OccupationContent = nullptr;
    UPROPERTY() TObjectPtr<UInnerWorldWidget>     InnerWorldContent = nullptr;
    UPROPERTY() TObjectPtr<UGuideWidget>          GuideContent      = nullptr;
    UPROPERTY() TObjectPtr<UCompendiumWidget>     CompendiumContent = nullptr;
    UPROPERTY() TObjectPtr<UPlayerSettingsWidget> SettingsContent   = nullptr;

    // ── 建構 helper ─────────────────────────────────────────────────
    void BuildLayout();
    void BuildNormalHeader(UVerticalBox* Root);
    void BuildPageHeader(UVerticalBox* Root);
    void BuildContentArea(UVerticalBox* Root);
    void CreateSubWidgets();
    static UBorder* MakeCircleButton(UButton*& OutBtn,
                                     const FString& Label,
                                     FLinearColor BgColor);

    // ── Tab/按鈕 UFUNCTION ───────────────────────────────────────────
    UFUNCTION() void OnTabStats();
    UFUNCTION() void OnTabOccupation();
    UFUNCTION() void OnTabSpellEditor();
    UFUNCTION() void OnTabInnerWorld();
    UFUNCTION() void OnGuideClicked();
    UFUNCTION() void OnCompendiumClicked();
    UFUNCTION() void OnSettingsClicked();
    UFUNCTION() void OnBackClicked();
};
