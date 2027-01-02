#include "UGameFlowWidget.h"
#include "Kismet/KismetSystemLibrary.h"
#include "WorldScale.h"
#include "UFlowCardWidget.h"
#include "UPlayerCreateWidget.h"
#include "FlowSaveSystem.h"
#include "WorldSaveData.h"
#include "TileWorld3D.h"
#include "MapGenerator3D.h"
#include "UGameSessionSubsystem.h"
#include "ASkillCreatorGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BorderSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/EditableText.h"
#include "Components/ScrollBox.h"
#include "Components/ProgressBar.h"
#include "SlateBrushHelpers.h"
#include "Misc/CommandLine.h"
#include "UUiRibbonWidget.h"
#include "Misc/Parse.h"
#include "UiStyleAssets.h"
#include "UStyleATitleArtWidget.h"
#include "UStyleAGrandTransitionSubsystem.h"
#include "UAudioSubsystem.h"
#include "AVoxelWorldActor.h"
#include "Components/ScaleBox.h"
#include "UiButtonFx.h"
#include "Components/ButtonSlot.h"
#include "DiagLog.h"

namespace
{
    // 按鈕文字水平垂直置中（橘火按鈕圖上緣的火焰較重，視覺中心略低，所以往下推 3 像素）
    void CenterButtonText(UWidget* Txt)
    {
        if (UButtonSlot* BS = Txt ? Cast<UButtonSlot>(Txt->Slot) : nullptr)
        {
            BS->SetHorizontalAlignment(HAlign_Center);
            BS->SetVerticalAlignment(VAlign_Center);
            BS->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));   // 2027-01-01：原上邊距 6 讓字比橘火環的洞心低約 5px（環洞心在圖高 49%），改成略上提
        }
    }
}

// 定義在這裡（不是標頭檔 inline）：這個翻譯單元已經 #include "TileWorld3D.h" /
// "MapGenerator3D.h"，delete 完整型別的指標才合法。
UGameFlowWidget::~UGameFlowWidget()
{
    delete PendingGenWorld;
    delete PendingGenGen;
}

// ── 內部轉換 ──────────────────────────────────────────────────────────────

static FWorldSaveInfo ToInfo(const FWorldSaveData& D)
{
    FWorldSaveInfo I;
    I.Id       = D.Id;
    I.Name     = D.Name;
    I.Seed     = D.Seed;
    I.WorldDir = D.WorldDir;
    return I;
}

static FCharacterSummaryInfo ToSummary(const FCharacterSaveData& D)
{
    FCharacterSummaryInfo I;
    I.Id    = D.Id;
    I.Name  = D.CharacterName;
    I.Level = D.Level;
    return I;
}

// 統一的標題文字 helper（對應 Godot MakeLabel，GameFlowUI.cs:63-70）
static UTextBlock* MakeTitleLabel(UWidgetTree* Tree, const FString& Text, int32 FontSize, const FLinearColor& Color)
{
    UTextBlock* Lbl = Tree->ConstructWidget<UTextBlock>();
    Lbl->SetText(FText::FromString(Text));
    FSlateFontInfo F = Lbl->GetFont();
    F.Size = FontSize;
    Lbl->SetFont(F);
    Lbl->SetColorAndOpacity(FSlateColor(Color));
    return Lbl;
}

// ── Widget 樹建構 ─────────────────────────────────────────────────────────
//
// 對齊 Godot GameFlowUI 的 5 畫面（GameFlowUI.cs:19-24）：標題 / 角色選擇 / 角色創建 /
// 世界選擇 / 世界創建，疊在同一個 UOverlay，靠 ShowScreen() 切換可見性（對應 Godot ShowScreen，
// GameFlowUI.cs:90-97）。版面用 UMG 自動排版容器（VerticalBox/HorizontalBox/ScrollBox）而非
// Godot 原本的 800×600 絕對座標——GameFlowWidget 先前已因「子項用固定尺寸、外層又設 Fill」
// 撞過一次 0×0 collapse bug（見 commit ce56c44），這裡延續同一套已驗證安全的排版慣例。


// ── A 風格畫面裝飾（2026-12-29 使用者決定的分配；GPT 拆層零件 asset/ui-proc-samples/gpt-parts/A）──
// 把「畫面 Border（含內容）」包成 Overlay：底色 → 飄散幾何 → 雲漂移 → 薄霧 → 角落筆勢 → 徽記 → 內容。
// 裝飾層一律 HitTestInvisible，不影響點擊。零件載不到就略過該層（不會壞畫面）。
namespace
{
    struct FScreenDecor
    {
        const TCHAR* Left = nullptr;     // 左下角筆勢
        const TCHAR* Right = nullptr;    // 右下角筆勢
        bool bEmblem = false;            // 標題徽記
        bool bMist = false;              // 頂緣薄霧
        bool bCloud = false;             // 雲漂移
        bool bGeo = true;                // 飄散幾何
        FVector2D LeftSize  = FVector2D(900.f, 450.f);
        FVector2D RightSize = FVector2D(900.f, 450.f);
        FVector2D EmblemSize = FVector2D(420.f, 420.f);
        float EmblemLift = 360.f;        // 徽記中心往上抬的距離（Padding.Bottom）
        float EmblemOpacity = 1.f;
    };

    // GPT 流帶包 v1 的主按鈕筆勢：左筆勢錨點(24,68)、右筆勢錨點(94,76)，對高 72 的按鈕貼到 (6,58)、(W-14,66)（INTEGRATION.md §6），依高度等比縮放
    /** 第三輪素材（GPT StyleA-ribbon-kit-r3-v1）做的圖片按鈕樣式：Normal／Hovered／Pressed 同一張圖，只改色調。bBox＝九宮格（左右 96、上下 32 資產像素，資產→native 0.5）。 */
    FButtonStyle R3ImageButtonStyle(const TCHAR* Key, FVector2D DrawSize, bool bBox = false)
    {
        FButtonStyle St;
        UTexture2D* T = UiStyle::Tex(FName(Key));
        auto Make = [&](float Tint)
        {
            FSlateBrush B = UiStyle::ImageBrush(T, DrawSize);
            B.TintColor = FSlateColor(FLinearColor(Tint, Tint, Tint, 1.f));
            if (bBox && T)
            {
                B.DrawAs = ESlateBrushDrawType::Box;
                B.ImageSize = FVector2D(T->GetSizeX() * 0.5f, T->GetSizeY() * 0.5f);   // 角落以 native 尺寸畫
                B.Margin = FMargin(96.f / T->GetSizeX(), 32.f / T->GetSizeY());
            }
            return B;
        };
        St.SetNormal(Make(1.f)); St.SetHovered(Make(1.15f)); St.SetPressed(Make(0.85f)); St.SetDisabled(Make(0.5f));
        St.SetNormalPadding(FMargin(0.f)); St.SetPressedPadding(FMargin(0.f));
        return St;
    }

    UWidget* WispWrap(UWidgetTree* Tree, UButton* Btn, float W, float H, bool bTopCurl = false, bool bFlameEdge = false, bool bWisps = true)
    {
        if (!bWisps)   // 標題進入遊戲：示意圖 A_01 沒有左右筆勢，只有右上小捲
        {
            UCanvasPanel* C0 = Tree->ConstructWidget<UCanvasPanel>();
            if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(C0->AddChild(Btn))) { S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f)); S->SetOffsets(FMargin(0.f)); }
            if (bTopCurl)
                if (UImage* Cu = UiStyle::TexImage(Tree, TEXT("A_v3_tab_upper"), FVector2D(110.f, 62.f)))
                {
                    Cu->SetVisibility(ESlateVisibility::HitTestInvisible);
                    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(C0->AddChild(Cu))) { S->SetAutoSize(false); S->SetPosition(FVector2D(W - 84.f, -4.f - 0.45f * 62.f)); S->SetSize(FVector2D(110.f, 62.f)); S->SetZOrder(2); }
                }
            if (bTopCurl)   // A_01：按鈕正下方有一條橘色垂直亮線，中間與末端各一個亮點
            {
                auto Solid = [&](float X, float Y, float Wd, float Ht, FLinearColor Col, float Rad)
                {
                    UBorder* B = Tree->ConstructWidget<UBorder>();
                    FSlateBrush Br; Br.DrawAs = ESlateBrushDrawType::RoundedBox; Br.TintColor = FSlateColor(Col);
                    Br.OutlineSettings.CornerRadii = FVector4(Rad, Rad, Rad, Rad); Br.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
                    B->SetBrush(Br); B->SetVisibility(ESlateVisibility::HitTestInvisible);
                    if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(C0->AddChild(B))) { S->SetAutoSize(false); S->SetPosition(FVector2D(X, Y)); S->SetSize(FVector2D(Wd, Ht)); S->SetZOrder(1); }
                };
                Solid(W * 0.5f - 1.f, H, 2.f, 18.f, FLinearColor(1.f, 0.55f, 0.25f, 0.55f), 1.f);   // 線長＝按鈕間距 18，五顆按鈕的間距全部相同（使用者 2026-12-31）
                Solid(W * 0.5f - 4.f, H - 3.f, 8.f, 8.f, FLinearColor(1.f, 0.6f, 0.3f, 1.f), 4.f);
                Solid(W * 0.5f - 4.f, H + 14.f, 8.f, 8.f, FLinearColor(1.f, 0.6f, 0.3f, 1.f), 4.f);
            }
            SC_EXIT(UiExit, "MakeTitleLabel", "bWisps");
            return C0;
        }
        UImage* L = UiStyle::TexImage(Tree, TEXT("R_btn_primary_wisp_left_v2"), FVector2D(125.f, 96.f) * (H / 72.f));
        UImage* R = UiStyle::TexImage(Tree, TEXT("R_btn_primary_wisp_right_v2"), FVector2D(118.f, 96.f) * (H / 72.f));
        if (!L || !R) { SC_DECISION_CHANGE(UiExit, "MakeTitleLabel", false, "L_R", TEXT("")); return Btn; }
        UCanvasPanel* C = Tree->ConstructWidget<UCanvasPanel>();
        if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(C->AddChild(Btn))) { S->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f)); S->SetOffsets(FMargin(0.f)); }
        const float k = H / 72.f;
        auto Put = [&](UImage* I, float X, float Y, FVector2D Sz)
        {
            I->SetVisibility(ESlateVisibility::HitTestInvisible);
            if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(C->AddChild(I))) { S->SetAutoSize(false); S->SetPosition(FVector2D(X, Y)); S->SetSize(Sz); S->SetZOrder(2); }
        };
        Put(L, (6.f - 24.f) * k, (58.f - 68.f) * k, FVector2D(125.f, 96.f) * k);
        Put(R, W - (14.f + 94.f) * k, (66.f - 76.f) * k, FVector2D(118.f, 96.f) * k);
        if (bFlameEdge)   // GPT r2 火焰筋（512×48，錨點 (0,24)）：A_07 確認鈕下緣右段，來源 170×22 位於按鈕內 x 110 起、離底緣約 5
            if (UImage* Fe = UiStyle::TexImage(Tree, TEXT("R_btn_primary_flame_edge_v2"), FVector2D(170.f, 48.f * 170.f / 512.f) * k))
                Put(Fe, 110.f * k, H - (5.f + 8.f) * k, FVector2D(170.f, 48.f * 170.f / 512.f) * k);
        if (bTopCurl)   // 示意圖 A_01：進入遊戲按鈕右上角有一枚橘色小捲，略超出按鈕上緣與右緣
            if (UImage* Cu = UiStyle::TexImage(Tree, TEXT("A_v3_tab_upper"), FVector2D(66.f, 37.f)))
                Put(Cu, W + 4.f - 66.f, 10.f - 37.f, FVector2D(66.f, 37.f));
        return C;
    }

    // 在 Content 的右下角（bTop=false）或右上角疊一枚橘色小捲，略超出邊緣；找不到貼圖就原樣回傳 Content。
    // 用於返回按鈕（A_07 右下小捲）。Content 為 Button 等會填滿 Overlay 的控件。
    UWidget* CurlOverlay(UWidgetTree* Tree, UWidget* Content, FVector2D Size, bool bTop, FVector2D CurlSize)
    {
        UImage* Cu = UiStyle::TexImage(Tree, bTop ? TEXT("A_v3_tab_upper") : TEXT("A_v3_tab_lower"), CurlSize);
        if (!Cu) { SC_DECISION_CHANGE(UiExit, "MakeTitleLabel", false, "Cu", TEXT("")); return Content; }
        USizeBox* Box = Tree->ConstructWidget<USizeBox>();
        Box->SetWidthOverride(Size.X); Box->SetHeightOverride(Size.Y);
        UOverlay* Ov = Tree->ConstructWidget<UOverlay>();
        Box->SetContent(Ov);
        if (UOverlaySlot* CS = Ov->AddChildToOverlay(Content)) { CS->SetHorizontalAlignment(HAlign_Fill); CS->SetVerticalAlignment(VAlign_Fill); }
        Cu->SetVisibility(ESlateVisibility::HitTestInvisible);
        if (UOverlaySlot* S = Ov->AddChildToOverlay(Cu))
        {
            S->SetHorizontalAlignment(HAlign_Right);
            S->SetVerticalAlignment(bTop ? VAlign_Top : VAlign_Bottom);
            S->SetPadding(bTop ? FMargin(0.f, -CurlSize.Y * 0.4f, -6.f, 0.f) : FMargin(0.f, 0.f, -CurlSize.X * 0.15f, -CurlSize.Y * 0.25f));
        }
        return Box;
    }

    // 標題兩側的橘色細線＋端點小圓點（A_07「─•  創建世界  •─」）：左側點在最外端、右側點在最外端
    UWidget* TitleFlank(UWidgetTree* Tree, bool bLeftSide)
    {
        USizeBox* Box = Tree->ConstructWidget<USizeBox>();
        Box->SetWidthOverride(120.f); Box->SetHeightOverride(8.f);
        UOverlay* Ov = Tree->ConstructWidget<UOverlay>();
        Box->SetContent(Ov);
        UBorder* Ln = Tree->ConstructWidget<UBorder>();
        Ln->SetBrush(MakeSolidBrush(FLinearColor(1.f, 0.50f, 0.25f, 1.f)));
        Ln->SetVisibility(ESlateVisibility::HitTestInvisible);
        USizeBox* LnH = Tree->ConstructWidget<USizeBox>(); LnH->SetHeightOverride(2.2f); LnH->SetContent(Ln);
        if (UOverlaySlot* S = Ov->AddChildToOverlay(LnH)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Center); S->SetPadding(bLeftSide ? FMargin(0.f) : FMargin(0.f)); }
        UBorder* Dot = Tree->ConstructWidget<UBorder>();
        FSlateBrush DB; DB.DrawAs = ESlateBrushDrawType::RoundedBox; DB.TintColor = FSlateColor(FLinearColor(1.f, 0.62f, 0.38f, 1.f));
        DB.OutlineSettings.CornerRadii = FVector4(4.f, 4.f, 4.f, 4.f); DB.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
        Dot->SetBrush(DB); Dot->SetVisibility(ESlateVisibility::HitTestInvisible);
        USizeBox* DotS = Tree->ConstructWidget<USizeBox>(); DotS->SetWidthOverride(7.f); DotS->SetHeightOverride(7.f); DotS->SetContent(Dot);
        if (UOverlaySlot* S = Ov->AddChildToOverlay(DotS)) { S->SetHorizontalAlignment(bLeftSide ? HAlign_Left : HAlign_Right); S->SetVerticalAlignment(VAlign_Center); }
        return Box;
    }

    // 輸入欄框：膠囊形暗底＋細粉紫邊＋淡外暈（EnergyBrush 副按鈕款），文字內縮；找不到材質就原樣回傳輸入欄（示意圖 A_07 #輸入欄）
    UWidget* FieldFrame(UWidgetTree* Tree, UObject* Outer, UWidget* Input, FVector2D Size)
    {
        FSlateBrush B;
        if (!UiStyle::EnergyBrush(Outer, Size, 10, B)) { SC_DECISION_CHANGE(UiExit, "MakeTitleLabel", false, "UiStyle_EnergyBrush_Outer_Size_10_B", TEXT("")); return Input; }
        USizeBox* Box = Tree->ConstructWidget<USizeBox>();
        Box->SetWidthOverride(Size.X); Box->SetHeightOverride(Size.Y);
        UOverlay* Ov = Tree->ConstructWidget<UOverlay>();
        Box->SetContent(Ov);
        UImage* Bg = Tree->ConstructWidget<UImage>();
        Bg->SetBrush(B); Bg->SetColorAndOpacity(FLinearColor(0.55f, 0.5f, 0.7f, 1.f)); Bg->SetVisibility(ESlateVisibility::HitTestInvisible);   // 示意圖欄內底色比現在深
        Ov->AddChildToOverlay(Bg);
        if (UImage* Silk = UiStyle::TexImage(Tree, TEXT("A_R3_A07_input_silk_mesh"), Size))   // 第三輪 R3-5：右密左疏細網，放在底色之上、字之下
        {
            Silk->SetVisibility(ESlateVisibility::HitTestInvisible);
            if (UOverlaySlot* S = Ov->AddChildToOverlay(Silk)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
        }
        if (UOverlaySlot* S = Ov->AddChildToOverlay(Input)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(22.f, 0.f, 22.f, 0.f)); }
        if (UImage* Cu = UiStyle::TexImage(Tree, TEXT("A_v3_tab_upper"), FVector2D(100.f, 56.f)))   // A_07：輸入欄右上橘色小捲，超出上緣（圖內容在 x .06～.80、y .22～.68）
        {
            Cu->SetVisibility(ESlateVisibility::HitTestInvisible);
            if (UOverlaySlot* S = Ov->AddChildToOverlay(Cu)) { S->SetHorizontalAlignment(HAlign_Right); S->SetVerticalAlignment(VAlign_Top); S->SetPadding(FMargin(0.f, -23.f, -24.f, 0.f)); }
        }
        return Box;
    }

    UWidget* DecorateScreen(UWidgetTree* Tree, UObject* Outer, UBorder* Content, const FScreenDecor& D, TArray<FDecorDrift>& Drift, int32 RibbonKind = 0)
    {
        UOverlay* Stack = Tree->ConstructWidget<UOverlay>();
        auto Add = [&](UWidget* W, float AX, float AY, float Period, float Phase, float Rot, float Sc)
        {
            if (!W) { SC_DECISION_CHANGE(UiExit, "MakeTitleLabel", false, "W", TEXT("")); return; }
            FDecorDrift Dr; Dr.W = W; Dr.AmpX = AX; Dr.AmpY = AY; Dr.PeriodSec = Period; Dr.Phase = Phase; Dr.RotDeg = Rot; Dr.ScaleAmp = Sc;
            Drift.Add(Dr);
        };
        auto AddLayer = [&](UWidget* W, EHorizontalAlignment H, EVerticalAlignment V, FMargin Pad = FMargin(0.f))
        {
            if (!W) { SC_DECISION_CHANGE(UiExit, "MakeTitleLabel", false, "W", TEXT("")); return; }
            if (!Cast<UBorder>(W)) W->SetVisibility(ESlateVisibility::HitTestInvisible);
            if (UOverlaySlot* S = Stack->AddChildToOverlay(W)) { S->SetHorizontalAlignment(H); S->SetVerticalAlignment(V); S->SetPadding(Pad); }
        };
        UBorder* Solid = Tree->ConstructWidget<UBorder>();
        Solid->SetBrush(MakeSolidBrush(FLinearColor::FromSRGBColor(FColor(10, 8, 52))));   // 示意圖中下實測約 (12,10,64)
        AddLayer(Solid, HAlign_Fill, VAlign_Fill);

        if (D.bGeo)
        {
            UMaterialInstanceDynamic* MID = nullptr;
            if (UImage* Img = UiStyle::MatImage(Tree, Outer, TEXT("M_UI_GeoDrift"), FVector2D(1920.f, 1080.f), &MID))
            {
                MID->SetScalarParameterValue(TEXT("Aspect"), 1.78f);
                AddLayer(Img, HAlign_Fill, VAlign_Fill);
            }
        }
        // 白霧與雲氣：整頁流動的特效（GPT 示意圖的霧遍佈整頁，貼圖拼不出來），改用 M_UI_MistFlow 兩層反向捲動
        // GPT 代表素材 A03 霧條（橫向無縫，鏡射取樣）：有貼圖就取代舊霧；舊霧留作退路
        UImage* RepMistTop = UiStyle::StripFlowLayer(Tree, Outer, TEXT("A_rep_mist_tile_v1"), FVector2D(1920.f, 240.f), 1.0f, 0.6f, 0.16f, 0.02f, 0.3f);
        UImage* RepMistMid = UiStyle::StripFlowLayer(Tree, Outer, TEXT("A_rep_mist_tile_v1"), FVector2D(1920.f, 240.f), 1.2f, -0.5f, 0.10f, 0.02f, 0.7f);
        // 白霧統一用 T 面板的第三輪三件絲帶霧（A_R3_fog_*，不透明度 .9／.85／.8），所有 A 風格畫面同一濃度（使用者 2027-01-01 要求）。
        // 版面以參考畫布 1586×992 換算到 1920×1080（橫 ×1.2106、縱 ×1.0887）；沒有貼圖才退回舊的薄霧
        bool bR3Fog = false;
        {
            struct FFogDef { const TCHAR* Key; FVector2D Size; EHorizontalAlignment H; EVerticalAlignment V; FMargin Pad; float Op; };
            const FFogDef Fogs[] = {
                { TEXT("A_R3_fog_top_ribbon"), FVector2D(1920.f, 240.f), HAlign_Fill, VAlign_Top, FMargin(0.f), 0.9f },
                { TEXT("A_R3_fog_bottom_left_ribbon"), FVector2D(678.f, 457.f), HAlign_Left, VAlign_Bottom, FMargin(27.f, 0.f, 0.f, 24.f), 0.85f },
                { TEXT("A_R3_fog_left_ribbon"), FVector2D(169.f, 1080.f), HAlign_Left, VAlign_Fill, FMargin(27.f, 0.f, 0.f, 0.f), 0.8f } };
            for (const FFogDef& F : Fogs)
                if (UImage* Fg = UiStyle::TexImage(Tree, F.Key, F.Size)) { Fg->SetRenderOpacity(F.Op); AddLayer(Fg, F.H, F.V, F.Pad); bR3Fog = true; }
        }
        if (!bR3Fog && RepMistTop && RepMistMid)
        {
            if (D.bMist) AddLayer(RepMistTop, HAlign_Fill, VAlign_Top);
            if (D.bCloud && RibbonKind == 0) AddLayer(RepMistMid, HAlign_Fill, VAlign_Center, FMargin(0.f, 160.f, 0.f, 0.f));   // 有流帶的畫面（A07）示意圖沒有中段橫霧帶
        }
        if (D.bCloud && !RepMistTop)   // 中段與下緣的雲氣（粉紫）
        {
            AddLayer(UiStyle::MistLayer(Tree, Outer, TEXT("A_mist_v1"), 1.f, 0.6f, 0.10f, FLinearColor(0.78f, 0.58f, 1.f)), HAlign_Fill, VAlign_Center, FMargin(0.f, 120.f, 0.f, 0.f));
            AddLayer(UiStyle::MistLayer(Tree, Outer, TEXT("A_mist_v1"), 1.f, 0.9f, 0.12f, FLinearColor(0.85f, 0.62f, 0.95f)), HAlign_Fill, VAlign_Bottom);
        }
        if (D.bMist && !RepMistTop)    // 頂緣白霧
            AddLayer(UiStyle::MistLayer(Tree, Outer, TEXT("A_mist_v2"), 1.f, 1.0f, 0.14f, FLinearColor(0.92f, 0.90f, 1.f)), HAlign_Fill, VAlign_Top);
        // GPT 代表素材 v1：流動雲帶（A01，鏡射取樣＋UV 扭曲）＋固定的左捲頭（A02，右側鏡射）；缺貼圖時退回舊的左右雲圖
        bool bRepClouds = false;
        if (D.Left && D.Right && RibbonKind == 0)
        {
            // v2 雲帶 1774×300：高 260 → 縮放 0.8667；要保持比例，1920 寬內重複 1920×300/(1774×260)＝1.25 次（INTEGRATION.md）
            if (UImage* Band = UiStyle::StripFlowLayer(Tree, Outer, TEXT("A_rep_cloud_body_v2"), FVector2D(1920.f, 260.f), 1.25f, 1.0f, 0.38f, 0.02f))   // 示意圖下緣只是局部的紫色流帶，原本滿版不透明太厚

            {
                AddLayer(Band, HAlign_Fill, VAlign_Bottom, FMargin(0.f, 0.f, 0.f, 24.f));
                // 右捲頭 A08（1970×724，接頸高 286）縮放 ＝ 雲身縮放 × 187/286，接頸中心對齊雲帶中心（距底 24+130）
                UImage* HL = UiStyle::TexImage(Tree, TEXT("A_rep_cloud_head_left_v1"), FVector2D(840.f, 240.f));
                UImage* HR = UiStyle::EdgeFadeImage(Tree, Outer, TEXT("A_rep_cloud_head_right_v1"), FVector2D(837.f, 307.f), 0.28f, 0.f);
                if (HL && HR)
                {
                    HL->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.45f));
                    AddLayer(HL, HAlign_Left, VAlign_Bottom, FMargin(0.f, 0.f, 0.f, 34.f));
                    HR->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.55f));
                    AddLayer(HR, HAlign_Right, VAlign_Bottom, FMargin(0.f, 0.f, 0.f, 38.f));
                    // GPT 更正補件 v2：從示意圖分離的右下橘色墨帶（A14 版），疊在雲帶上
                    if (UImage* Ink = UiStyle::TexImage(Tree, TEXT("A_v2_A14_bottom_ink"), FVector2D(900.f, 335.f)))
                        AddLayer(Ink, HAlign_Right, VAlign_Bottom, FMargin(0.f, 0.f, 0.f, 6.f));
                    bRepClouds = true;
                }
            }
        }
        if (D.Left && !bRepClouds && RibbonKind == 0)
        {
            UImage* L = UiStyle::RuyiLayer(Tree, Outer, FName(D.Left), D.LeftSize, 0.9f, 1.1f);
            AddLayer(L, HAlign_Left, VAlign_Bottom); Add(L, 14.f, 7.f, 17.f, 0.f, 0.5f, 0.012f);
        }
        if (D.Right && !bRepClouds && RibbonKind == 0)
        {
            UImage* Rg = UiStyle::RuyiLayer(Tree, Outer, FName(D.Right), D.RightSize, 0.7f, 1.3f);
            AddLayer(Rg, HAlign_Right, VAlign_Bottom); Add(Rg, 20.f, 9.f, 23.f, 2.1f, 0.4f, 0.015f);
        }
        if (RibbonKind > 0)
        {   // GPT 流帶零件 v1（未驗收）：A07 路徑，身條＋單捲頭；紫紗淡款墊底
            // GPT r2 左右側紫霧（各 430×992，朝中央羽化；A07 左放 (0,0)、右放 (1156,0)；依頁高等比放大）：墊在流帶下方
            const float FogW = 430.f * 1080.f / 992.f;
            if (UImage* FogL = UiStyle::TexImage(Tree, TEXT("R_side_fog_left_v1"), FVector2D(FogW, 1080.f))) AddLayer(FogL, HAlign_Left, VAlign_Fill);
            if (UImage* FogL2 = UiStyle::TexImage(Tree, TEXT("R_side_fog_left_v1"), FVector2D(FogW, 1080.f))) { FogL2->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.7f)); AddLayer(FogL2, HAlign_Left, VAlign_Fill); }   // 左側第一次打包太淡，疊第二層
            if (UImage* FogR = UiStyle::TexImage(Tree, TEXT("R_side_fog_right_v1"), FVector2D(FogW, 1080.f))) AddLayer(FogR, HAlign_Right, VAlign_Fill);
            UUiRibbonWidget* Rb = CreateWidget<UUiRibbonWidget>(Cast<UUserWidget>(Outer), UUiRibbonWidget::StaticClass());
            if (Rb)
            {
                UUiRibbonWidget::FConfig C;
                const float P[][2] = { {0,668},{50,697},{98,750},{86,792},{125,828},{205,846},{268,905},{340,944},{450,952},{560,935},{650,940},{730,938} };
                for (auto& Q : P) C.Pts.Add(FVector2f(Q[0], Q[1]));
                C.BodyKey = TEXT("R_body_med_v2"); C.HeadKey = RibbonKind == 2 ? TEXT("R_head_double_v1") : TEXT("R_head_single_v1");
                if (RibbonKind == 2) C.HeadEntry = FVector2f(0.f, 590.f);
                Rb->Setup(C);
                AddLayer(Rb, HAlign_Fill, VAlign_Fill);
            }
        }
        if (D.bEmblem)
        {
            UImage* Em = UiStyle::TexImage(Tree, TEXT("A_title_emblem_v1"), D.EmblemSize);
            if (Em) Em->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, D.EmblemOpacity));
            AddLayer(Em, HAlign_Center, VAlign_Center, FMargin(0.f, 0.f, 0.f, D.EmblemLift));
            Add(Em, 0.f, 6.f, 29.f, 0.7f, 2.5f, 0.025f);
        }

        if (FParse::Param(FCommandLine::Get(), TEXT("UiRepTest")))   // 代表素材測試：A04 密度雲帶、A05 小雲角三種尺寸、A06 節點框兩種寬度
        {
            UVerticalBox* VB = Tree->ConstructWidget<UVerticalBox>();
            auto Row = [&](UWidget* W, float PadTop = 8.f)
            {
                if (!W) { SC_DECISION_CHANGE(UiExit, "MakeTitleLabel", false, "W", TEXT("")); return; }
                if (UVerticalBoxSlot* S = VB->AddChildToVerticalBox(W)) { S->SetPadding(FMargin(0.f, PadTop, 0.f, 0.f)); }
            };
            Row(UiStyle::DensityInkLayer(Tree, Outer, FVector2D(900.f, 110.f), 1.0f, 1.0f, 1.0f));
            if (UTexture2D* Ruyi = UiStyle::Tex(TEXT("A_rep_ruyi_corner_v1")))
            {
                UHorizontalBox* HB = Tree->ConstructWidget<UHorizontalBox>();
                for (const FVector2D& Sz : { FVector2D(64.f, 28.f), FVector2D(96.f, 42.f), FVector2D(128.f, 56.f) })
                {
                    UImage* I = UiStyle::TexImage(Tree, TEXT("A_rep_ruyi_corner_v1"), Sz);
                    if (UHorizontalBoxSlot* S = HB->AddChildToHorizontalBox(I)) S->SetPadding(FMargin(0.f, 0.f, 24.f, 0.f));
                }
                Row(HB);
            }
            for (float W : { 360.f, 560.f })
            {
                if (UTexture2D* NodeT = UiStyle::Tex(TEXT("A_rep_node_frame_v2")))
                {
                    UImage* N = Tree->ConstructWidget<UImage>();
                    FSlateBrush B; B.DrawAs = ESlateBrushDrawType::Box; B.ImageSize = FVector2D(868.8f, 120.f);   // v2 細框 2172×300，LTRB 64/44/64/44，q=0.4
                    B.Margin = FMargin(64.f / 2172.f, 44.f / 300.f); B.SetResourceObject(NodeT);
                    N->SetBrush(B);
                    USizeBox* SB = Tree->ConstructWidget<USizeBox>(); SB->SetWidthOverride(W); SB->SetHeightOverride(120.f); SB->AddChild(N);
                    Row(SB);
                }
            }
            AddLayer(VB, HAlign_Left, VAlign_Top, FMargin(30.f, 30.f, 0.f, 0.f));
        }

        Content->SetBrush(MakeSolidBrush(FLinearColor(0.f, 0.f, 0.f, 0.f)));   // 底色改由最底層提供
        AddLayer(Content, HAlign_Fill, VAlign_Fill);
        return Stack;
    }
}

void UGameFlowWidget::BuildLayout()
{
    UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
    Background->SetBrush(MakeSolidBrush(FLinearColor(0.f, 0.f, 0.f, 1.f)));
    WidgetTree->RootWidget = Background;

    UOverlay* ScreenStack = WidgetTree->ConstructWidget<UOverlay>();
    Background->SetContent(ScreenStack);

    TitleScreen       = BuildTitleScreen();
    CharSelectScreen  = BuildCharSelectScreen();
    WorldSelectScreen = BuildWorldSelectScreen();
    WorldCreateScreen = BuildWorldCreateScreen();

    // W-10：角色創建精靈（取代原本一頁式 CharCreateScreen）。跟其他畫面一樣 eager 建立、
    // 加進同一個 ScreenStack，靠 ShowScreen() 切換可見性。
    PlayerCreateScreen = CreateWidget<UPlayerCreateWidget>(GetOwningPlayer(), UPlayerCreateWidget::StaticClass());
    TWeakObjectPtr<UGameFlowWidget> WeakThis(this);
    PlayerCreateScreen->OnFinished = [WeakThis](const FCharacterSaveData& Data)
    {
        UGameFlowWidget* Self = WeakThis.Get();
        if (!Self) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::BuildLayout", false, "Self", TEXT("")); return; }
        FCharacterSaveData Saved;
        FFlowSaveSystem::CreateNewCharacter(Data, Saved);
        // 人物存好回列表：標準版大轉場，遮滿後才換畫面（轉場進行中或沒有轉場時直接換）
        auto Swap = [WeakThis]() { if (UGameFlowWidget* S = WeakThis.Get()) { S->RefreshCharacterList(); S->ShowScreen(S->CharSelectScreen); } };
        UStyleAGrandTransitionSubsystem* Tr = UStyleAGrandTransitionSubsystem::Get(Self);
        if (!Tr || !Tr->Play(EGrandVariant::Creator, Swap)) Swap();
    };
    PlayerCreateScreen->OnCancelled = [WeakThis]()
    {
        UGameFlowWidget* Self = WeakThis.Get();
        if (!Self) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::BuildLayout", false, "Self", TEXT("")); return; }
        Self->RefreshCharacterList();
        Self->ShowScreen(Self->CharSelectScreen);
    };

    UWidget* Screens[] = { TitleScreen, CharSelectScreen, PlayerCreateScreen, WorldSelectScreen, WorldCreateScreen };
    for (UWidget* Screen : Screens)
    {
        if (UOverlaySlot* S = ScreenStack->AddChildToOverlay(Screen))
        {
            S->SetHorizontalAlignment(HAlign_Fill);
            S->SetVerticalAlignment(VAlign_Fill);
        }
    }

    ShowScreen(TitleScreen);
    {   // 截圖／測試用：-Screen=title|charselect|charcreate|worldselect|worldcreate 直接開某一頁
        FString Want;
        if (FParse::Value(FCommandLine::Get(), TEXT("-Screen="), Want))
        {
            if (Want == TEXT("charselect"))  ShowScreen(CharSelectScreen);
            else if (Want == TEXT("charcreate")) OnCharCreateNavClicked();
            else if (Want == TEXT("worldselect")) ShowScreen(WorldSelectScreen);
            else if (Want == TEXT("worldcreate")) ShowScreen(WorldCreateScreen);
        }
    }

    // ── 世界生成 loading 遮罩（對應 Godot _genLoadingOverlay，GameFlowUI.cs:464-480）──
    UBorder* LoadingBg = WidgetTree->ConstructWidget<UBorder>();
    LoadingBg->SetBrush(MakeSolidBrush(FLinearColor(0.f, 0.f, 0.f, 0.82f)));

    UVerticalBox* LoadingStack = WidgetTree->ConstructWidget<UVerticalBox>();
    if (UBorderSlot* S = Cast<UBorderSlot>(LoadingBg->SetContent(LoadingStack)))
    {
        S->SetHorizontalAlignment(HAlign_Center);
        S->SetVerticalAlignment(VAlign_Center);
    }

    WorldGenLoadingLabel = MakeTitleLabel(WidgetTree, TEXT("正在生成世界…"), 28, FLinearColor(1.f, 0.90f, 0.74f));
    WorldGenLoadingLabel->SetJustification(ETextJustify::Center);
    LoadingStack->AddChildToVerticalBox(WorldGenLoadingLabel);

    UTextBlock* GenSubLbl = WidgetTree->ConstructWidget<UTextBlock>();
    GenSubLbl->SetText(FText::FromString(TEXT("請稍候，正在為您的世界生成地形…")));
    GenSubLbl->SetColorAndOpacity(FSlateColor(FLinearColor(0.78f, 0.74f, 0.92f)));
    GenSubLbl->SetJustification(ETextJustify::Center);
    if (UVerticalBoxSlot* S = LoadingStack->AddChildToVerticalBox(GenSubLbl))
        S->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));

    // 進度條（使用者要求「請稍候」那行底下要有，之前漏放）。寬度用 SizeBox 固定，
    // 否則 ProgressBar 在 VerticalBox 裡預設只會撐到文字寬度，看起來像一條細線。
    UProgressBar* GenProgressBar = WidgetTree->ConstructWidget<UProgressBar>();
    GenProgressBar->SetPercent(0.f);
    GenProgressBar->SetFillColorAndOpacity(FLinearColor(0.45f, 0.75f, 0.95f));
    USizeBox* ProgressBarBox = WidgetTree->ConstructWidget<USizeBox>();
    ProgressBarBox->SetWidthOverride(420.f);
    ProgressBarBox->SetHeightOverride(18.f);
    ProgressBarBox->AddChild(GenProgressBar);
    if (UVerticalBoxSlot* S = LoadingStack->AddChildToVerticalBox(ProgressBarBox))
    {
        S->SetPadding(FMargin(0.f, 16.f, 0.f, 0.f));
        S->SetHorizontalAlignment(HAlign_Center);
    }
    UiStyle::StyleProgressBar(GenProgressBar);
    WorldGenProgressBar = GenProgressBar;

    LoadingBg->SetBrush(MakeSolidBrush(FLinearColor(0.f, 0.f, 0.f, 0.f)));   // 底色改由裝飾層的 A 風格背景提供（畫面 08）
    WorldGenLoadingOverlay = DecorateScreen(WidgetTree, this, LoadingBg, FScreenDecor{ TEXT("A_corner_left_1_v1"), TEXT("A_corner_right_2_v1"), false, false, false, true }, DriftLayers);
    if (UOverlaySlot* S = ScreenStack->AddChildToOverlay(WorldGenLoadingOverlay))
    {
        S->SetHorizontalAlignment(HAlign_Fill);
        S->SetVerticalAlignment(VAlign_Fill);
    }
    WorldGenLoadingOverlay->SetVisibility(ESlateVisibility::Collapsed);

    // ── 確認刪除彈窗（對應 Godot BuildConfirmDialog，GameFlowUI.cs:101-144）────────
    UBorder* ConfirmBg = WidgetTree->ConstructWidget<UBorder>();
    ConfirmBg->SetBrush(MakeSolidBrush(FLinearColor(0.13f, 0.13f, 0.18f, 1.f)));

    UVerticalBox* ConfirmBox = WidgetTree->ConstructWidget<UVerticalBox>();
    ConfirmBg->SetContent(ConfirmBox);

    ConfirmMsgText = WidgetTree->ConstructWidget<UTextBlock>();
    ConfirmMsgText->SetText(FText::FromString(TEXT("確定要刪除？")));
    if (UVerticalBoxSlot* S = ConfirmBox->AddChildToVerticalBox(ConfirmMsgText))
        S->SetPadding(FMargin(20.f, 20.f, 20.f, 4.f));

    // 對應 Godot subMsg「此操作無法復原。」（GameFlowUI.cs:126-128）
    UTextBlock* ConfirmSubText = WidgetTree->ConstructWidget<UTextBlock>();
    ConfirmSubText->SetText(FText::FromString(TEXT("此操作無法復原。")));
    ConfirmSubText->SetColorAndOpacity(FSlateColor(FLinearColor(0.70f, 0.40f, 0.40f)));
    if (UVerticalBoxSlot* S = ConfirmBox->AddChildToVerticalBox(ConfirmSubText))
        S->SetPadding(FMargin(20.f, 0.f, 20.f, 16.f));

    UHorizontalBox* ConfirmBtns = WidgetTree->ConstructWidget<UHorizontalBox>();
    if (UVerticalBoxSlot* S = ConfirmBox->AddChildToVerticalBox(ConfirmBtns))
        S->SetPadding(FMargin(20.f, 0.f, 20.f, 20.f));

    UButton* CancelBtn = WidgetTree->ConstructWidget<UButton>();
    UTextBlock* CancelTxt = WidgetTree->ConstructWidget<UTextBlock>();
    CancelTxt->SetText(FText::FromString(TEXT("取消")));
    CancelBtn->AddChild(CancelTxt);
    CancelBtn->OnClicked.AddDynamic(this, &UGameFlowWidget::OnConfirmDeleteNo);
    if (UHorizontalBoxSlot* S = ConfirmBtns->AddChildToHorizontalBox(CancelBtn))
        S->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));

    UButton* OkBtn = WidgetTree->ConstructWidget<UButton>();
    OkBtn->SetBackgroundColor(FLinearColor(0.50f, 0.12f, 0.12f, 1.f));
    UTextBlock* OkTxt = WidgetTree->ConstructWidget<UTextBlock>();
    OkTxt->SetText(FText::FromString(TEXT("確定刪除")));
    OkBtn->AddChild(OkTxt);
    OkBtn->OnClicked.AddDynamic(this, &UGameFlowWidget::OnConfirmDeleteYes);
    ConfirmBtns->AddChildToHorizontalBox(OkBtn);

    ConfirmOverlay = ConfirmBg;
    if (UOverlaySlot* S = ScreenStack->AddChildToOverlay(ConfirmOverlay))
    {
        S->SetHorizontalAlignment(HAlign_Center);
        S->SetVerticalAlignment(VAlign_Center);
    }
    ConfirmOverlay->SetVisibility(ESlateVisibility::Collapsed);
}

// ── 標題畫面（對應 Godot BuildTitleScreen，GameFlowUI.cs:155-177）─────────────────

// 封面：GPT 指示「不對稱」的橘色水墨雲紋捲在下緣——左小右大、用不同造型（left_2＋right_1），中央大幾何徽記淡淡襯在字標後；不放雲帶材質。
static FScreenDecor FTitleDecor()
{
    FScreenDecor D{ TEXT("A_corner_left_2_v1"), TEXT("A_corner_right_1_v1"), true, true, true, true };
    D.LeftSize = FVector2D(1000.f, 500.f);     // v5 規格：左右筆勢各占下緣半邊（960 寬），兩團尾端在中央接成一條
    D.RightSize = FVector2D(1000.f, 500.f);
    D.EmblemSize = FVector2D(720.f, 720.f);   // v5 規格 emblem 720x720，位置 (600,80)，中心距頂 440/1200
    D.EmblemLift = 140.f;
    D.EmblemOpacity = 0.55f;
    return D;
}

UWidget* UGameFlowWidget::BuildTitleScreen()
{
    UBorder* Bg = WidgetTree->ConstructWidget<UBorder>();
    Bg->SetBrush(MakeSolidBrush(FLinearColor(0.07f, 0.07f, 0.11f, 1.f)));

    UVerticalBox* Stack = WidgetTree->ConstructWidget<UVerticalBox>();
    UScaleBox* FitBox = WidgetTree->ConstructWidget<UScaleBox>();   // 視窗矮時整疊只縮小，不放大
    FitBox->SetStretch(EStretch::ScaleToFit);
    FitBox->SetStretchDirection(EStretchDirection::DownOnly);
    FitBox->AddChild(Stack);
    if (UBorderSlot* S = Cast<UBorderSlot>(Bg->SetContent(FitBox)))
    {
        S->SetHorizontalAlignment(HAlign_Center);
        S->SetVerticalAlignment(VAlign_Center);
    }

    // 標題字：GPT 標題包 v2「技能創造者」（22 個圖層，2048x1024 畫布等比縮進 800x400；2026-12-31）
    {
        UStyleATitleArtWidget* Art = CreateWidget<UStyleATitleArtWidget>(GetOwningPlayer(), UStyleATitleArtWidget::StaticClass());
        UScaleBox* ArtScale = WidgetTree->ConstructWidget<UScaleBox>();
        ArtScale->SetStretch(EStretch::ScaleToFit);
        ArtScale->AddChild(Art);
        USizeBox* ArtSize = WidgetTree->ConstructWidget<USizeBox>();
        ArtSize->SetWidthOverride(1200.f);   // 800x400 放大 1.5 倍（使用者 2026-12-31），特效隨整塊一起放大
        ArtSize->SetHeightOverride(600.f);
        ArtSize->SetContent(ArtScale);
        if (UVerticalBoxSlot* S = Stack->AddChildToVerticalBox(ArtSize))
        {
            S->SetHorizontalAlignment(HAlign_Center);
            S->SetPadding(FMargin(0.f, -10.f, 0.f, -100.f));   // 畫布上下是透明留白（字身在 y 305～845／1024），讓出來給按鈕，整疊縮放後字仍有 1.5 倍
        }
    }

    USizeBox* Spacer = WidgetTree->ConstructWidget<USizeBox>();
    Spacer->SetHeightOverride(8.f);
    Stack->AddChildToVerticalBox(Spacer);

    UButton* EnterBtn = WidgetTree->ConstructWidget<UButton>();
    EnterBtn->SetStyle(UiStyle::FlameButtonStyle(FVector2D(320.f, 80.f)));   // 橘火按鈕（2027-01-01 使用者定名並指定標題畫面套用）   // 比例剛好 4:1，整張圖直接畫，不切九宮格   // 第三輪 R3-4：灰綠薄膜＋細脈（含薄金邊）
    UTextBlock* EnterTxt = MakeTitleLabel(WidgetTree, TEXT("進入遊戲"), 20, FLinearColor::White);
    EnterTxt->SetJustification(ETextJustify::Center);
    EnterTxt->SetFont(UiStyle::SerifFont(15, EnterTxt->GetFont()));
    EnterTxt->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.95f, 0.85f)));
    EnterBtn->AddChild(EnterTxt);
    CenterButtonText(EnterTxt);
    EnterBtn->OnClicked.AddDynamic(this, &UGameFlowWidget::OnTitleEnterClicked);

    USizeBox* BtnSize = WidgetTree->ConstructWidget<USizeBox>();
    BtnSize->SetWidthOverride(320.f);
    BtnSize->SetHeightOverride(80.f);
    BtnSize->SetContent(EnterBtn);
    if (UVerticalBoxSlot* S = Stack->AddChildToVerticalBox(BtnSize))
        S->SetHorizontalAlignment(HAlign_Center);

    // 標題按鈕共用同一個建立函式（樣式一起變）：綠底、200×52、白字 20；彼此垂直間距相等（12）
    auto AddTitleButton = [&](const TCHAR* Label, float TopPad) -> UButton*
    {
        UButton* Btn = WidgetTree->ConstructWidget<UButton>();
        Btn->SetStyle(UiStyle::FlameButtonStyle(FVector2D(320.f, 80.f)));   // 橘火按鈕   // 寬度與進入遊戲相同（使用者 2026-12-31）   // 與「進入遊戲」同一張第三輪圖（九宮格；2026-12-31 使用者要求同款）
        UTextBlock* Txt = MakeTitleLabel(WidgetTree, Label, 20, FLinearColor::White);
        Txt->SetJustification(ETextJustify::Center);
        Txt->SetFont(UiStyle::SerifFont(15, Txt->GetFont()));   // 五顆標題按鈕字級一致（同「進入遊戲」）
        Txt->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.95f, 0.85f)));
        Btn->AddChild(Txt);
        CenterButtonText(Txt);
        USizeBox* BtnSize = WidgetTree->ConstructWidget<USizeBox>();
        BtnSize->SetWidthOverride(320.f);
        BtnSize->SetHeightOverride(80.f);
        BtnSize->SetContent(Btn);
        if (UVerticalBoxSlot* S = Stack->AddChildToVerticalBox(BtnSize))
        {
            S->SetHorizontalAlignment(HAlign_Center);
            S->SetPadding(FMargin(0.f, TopPad, 0.f, 0.f));   // 第一顆留 84：進入遊戲下方的垂直線與圓點長 70，不壓到按鈕
        }
        return Btn;
    };
    AddTitleButton(TEXT("遊戲設定"), -13.f)->OnClicked.AddDynamic(this, &UGameFlowWidget::OnTitleSettingsClicked);
    AddTitleButton(TEXT("遊戲教學"), -13.f)->OnClicked.AddDynamic(this, &UGameFlowWidget::OnTitleTutorialClicked);
    AddTitleButton(TEXT("技能競技"), -13.f)->OnClicked.AddDynamic(this, &UGameFlowWidget::OnTitleArenaClicked);
    AddTitleButton(TEXT("退出遊戲"), -13.f)->OnClicked.AddDynamic(this, &UGameFlowWidget::OnTitleQuitClicked);

    return DecorateScreen(WidgetTree, this, Bg, FTitleDecor(), DriftLayers);
}

void UGameFlowWidget::OnTitleSettingsClicked() { SC_DIAG(GameFlow, Info, TEXT("遊戲設定（內容尚未實作）")); }
void UGameFlowWidget::OnTitleTutorialClicked() { SC_DIAG(GameFlow, Info, TEXT("遊戲教學（內容尚未實作）")); }
void UGameFlowWidget::OnTitleArenaClicked()    { SC_DIAG(GameFlow, Info, TEXT("技能競技（內容尚未實作）")); }
void UGameFlowWidget::OnTitleQuitClicked()
{
    UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);   // 直接關閉遊戲
}

// ── 角色選擇畫面（對應 Godot BuildCharSelectScreen，GameFlowUI.cs:181-202）──────────

UWidget* UGameFlowWidget::BuildCharSelectScreen()
{
    UBorder* Bg = WidgetTree->ConstructWidget<UBorder>();
    Bg->SetBrush(MakeSolidBrush(FLinearColor(0.09f, 0.09f, 0.14f, 1.f)));

    UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>();
    Bg->SetContent(Root);

    // 標題與 A_07 同款：兩側橘色細線加端點小圓點，字為暖橘奶油色襯線（舊的「───」文字線質感太差，使用者 2027-01-01 指出）
    UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    UTextBlock* Title = MakeTitleLabel(WidgetTree, TEXT("選擇角色"), 30, FLinearColor(1.f, 0.86f, 0.70f));
    Title->SetFont(UiStyle::SerifFont(34, Title->GetFont()));
    if (UHorizontalBoxSlot* S = TitleRow->AddChildToHorizontalBox(TitleFlank(WidgetTree, true))) S->SetVerticalAlignment(VAlign_Center);
    if (UHorizontalBoxSlot* S = TitleRow->AddChildToHorizontalBox(Title)) { S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(14.f, 0.f)); }
    if (UHorizontalBoxSlot* S = TitleRow->AddChildToHorizontalBox(TitleFlank(WidgetTree, false))) S->SetVerticalAlignment(VAlign_Center);
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(TitleRow))
    {
        S->SetHorizontalAlignment(HAlign_Left);
        S->SetPadding(FMargin(0.f, 16.f, 0.f, 8.f));
    }

    UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(Scroll))
    {
        S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        S->SetPadding(FMargin(20.f, 0.f, 20.f, 0.f));
    }

    CharListContainer = WidgetTree->ConstructWidget<UVerticalBox>();
    Scroll->AddChild(CharListContainer);

    // 「創建角色」按鈕（對應 Godot createBtn，GameFlowUI.cs:198-201，左下角）
    UButton* CreateBtn = WidgetTree->ConstructWidget<UButton>();
    CreateBtn->SetStyle(UiStyle::FlameButtonStyle(FVector2D(320.f, 88.f)));   // 和「確認創建世界」同一張火焰環（九宮格），使用者 2027-01-01 要求
    UTextBlock* CreateTxt = WidgetTree->ConstructWidget<UTextBlock>();
    CreateTxt->SetText(FText::FromString(TEXT("創建角色")));
    CreateTxt->SetJustification(ETextJustify::Center);
    CreateTxt->SetFont(UiStyle::SerifFont(26, CreateTxt->GetFont()));   // 與上方「旅者」「新世界」列同大（320×88）
    CreateBtn->AddChild(CreateTxt);
    CenterButtonText(CreateTxt);
    CreateBtn->OnClicked.AddDynamic(this, &UGameFlowWidget::OnCharCreateNavClicked);

    USizeBox* BtnSize = WidgetTree->ConstructWidget<USizeBox>();
    BtnSize->SetWidthOverride(320.f);
    BtnSize->SetHeightOverride(88.f);
    BtnSize->SetContent(CreateBtn);
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(BtnSize))
    {
        S->SetHorizontalAlignment(HAlign_Left);
        S->SetPadding(FMargin(20.f, 8.f, 0.f, 16.f));
    }

    return DecorateScreen(WidgetTree, this, Bg, FScreenDecor{ TEXT("A_corner_left_2_v1"), TEXT("A_corner_right_1_v1"), false, true, true, true }, DriftLayers);
}

// ── 世界選擇畫面（對應 Godot BuildWorldSelectScreen，GameFlowUI.cs:307-338）─────────

UWidget* UGameFlowWidget::BuildWorldSelectScreen()
{
    UBorder* Bg = WidgetTree->ConstructWidget<UBorder>();
    Bg->SetBrush(MakeSolidBrush(FLinearColor(0.07f, 0.11f, 0.09f, 1.f)));

    UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>();
    Bg->SetContent(Root);

    UTextBlock* Title = MakeTitleLabel(WidgetTree, TEXT("─── 選擇世界 ───"), 30, FLinearColor(0.80f, 0.95f, 0.68f));
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(Title))
        S->SetPadding(FMargin(20.f, 16.f, 0.f, 8.f));

    // 返回按鈕（對應 Godot backBtn，GameFlowUI.cs:317-324，回角色選擇 + 重建角色清單）
    UButton* BackBtn = WidgetTree->ConstructWidget<UButton>();
    BackBtn->SetStyle(UiStyle::FlameButtonStyle(FVector2D(280.f, 78.f), false));   // 橘火按鈕（同「確認創建世界」整張圖）
    UTextBlock* BackTxt = WidgetTree->ConstructWidget<UTextBlock>();
    BackTxt->SetText(FText::FromString(TEXT("← 返回角色選擇")));
    BackTxt->SetJustification(ETextJustify::Center);
    BackTxt->SetFont(UiStyle::SerifFont(18, BackTxt->GetFont()));
    BackBtn->AddChild(BackTxt);
    BackBtn->OnClicked.AddDynamic(this, &UGameFlowWidget::OnWorldSelectBackClicked);
    USizeBox* BackSize1 = WidgetTree->ConstructWidget<USizeBox>();
    BackSize1->SetWidthOverride(280.f); BackSize1->SetHeightOverride(78.f); BackSize1->SetContent(BackBtn);
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(BackSize1))
    {
        S->SetHorizontalAlignment(HAlign_Left);
        S->SetPadding(FMargin(20.f, 0.f, 0.f, 8.f));
    }

    UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(Scroll))
    {
        S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        S->SetPadding(FMargin(20.f, 0.f, 20.f, 0.f));
    }

    WorldListContainer = WidgetTree->ConstructWidget<UVerticalBox>();
    Scroll->AddChild(WorldListContainer);

    // 「創建世界」按鈕（對應 Godot createBtn，GameFlowUI.cs:334-337，左下角）
    UButton* CreateBtn = WidgetTree->ConstructWidget<UButton>();
    CreateBtn->SetStyle(UiStyle::FlameButtonStyle(FVector2D(320.f, 88.f)));   // 同「創建角色」：火焰環九宮格
    UTextBlock* CreateTxt = WidgetTree->ConstructWidget<UTextBlock>();
    CreateTxt->SetText(FText::FromString(TEXT("創建世界")));
    CreateTxt->SetJustification(ETextJustify::Center);
    CreateTxt->SetFont(UiStyle::SerifFont(26, CreateTxt->GetFont()));   // 與上方「旅者」「新世界」列同大（320×88）
    CreateBtn->AddChild(CreateTxt);
    CenterButtonText(CreateTxt);
    CreateBtn->OnClicked.AddDynamic(this, &UGameFlowWidget::OnWorldCreateNavClicked);

    USizeBox* BtnSize = WidgetTree->ConstructWidget<USizeBox>();
    BtnSize->SetWidthOverride(320.f);
    BtnSize->SetHeightOverride(88.f);
    BtnSize->SetContent(CreateBtn);
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(BtnSize))
    {
        S->SetHorizontalAlignment(HAlign_Left);
        S->SetPadding(FMargin(20.f, 8.f, 0.f, 16.f));
    }

    return DecorateScreen(WidgetTree, this, Bg, FScreenDecor{ TEXT("A_corner_left_2_v1"), TEXT("A_corner_right_1_v1"), false, true, true, true }, DriftLayers, 2);
}

// ── 世界創建畫面（對應 Godot BuildWorldCreateScreen，GameFlowUI.cs:403-481）─────────

UWidget* UGameFlowWidget::BuildWorldCreateScreen()
{
    UBorder* Bg = WidgetTree->ConstructWidget<UBorder>();
    Bg->SetBrush(MakeSolidBrush(FLinearColor(0.07f, 0.11f, 0.09f, 1.f)));

    UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>();
    Bg->SetContent(Root);

    // A_07：標題兩側是橘色細線加端點小圓點，字為暖橘奶油色襯線
    UHorizontalBox* TitleRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    UTextBlock* Title = MakeTitleLabel(WidgetTree, TEXT("創建世界"), 30, FLinearColor(1.f, 0.86f, 0.70f));
    Title->SetFont(UiStyle::SerifFont(34, Title->GetFont()));
    if (UHorizontalBoxSlot* S = TitleRow->AddChildToHorizontalBox(TitleFlank(WidgetTree, true))) S->SetVerticalAlignment(VAlign_Center);
    if (UHorizontalBoxSlot* S = TitleRow->AddChildToHorizontalBox(Title)) { S->SetVerticalAlignment(VAlign_Center); S->SetPadding(FMargin(14.f, 0.f)); }
    if (UHorizontalBoxSlot* S = TitleRow->AddChildToHorizontalBox(TitleFlank(WidgetTree, false))) S->SetVerticalAlignment(VAlign_Center);
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(TitleRow))
    {
        S->SetHorizontalAlignment(HAlign_Left);
        S->SetPadding(FMargin(0.f, 16.f, 0.f, 8.f));
    }

    UButton* BackBtn = WidgetTree->ConstructWidget<UButton>();
    BackBtn->SetStyle(UiStyle::FlameButtonStyle(FVector2D(200.f, 68.f), false));   // 橘火按鈕（同「確認創建世界」整張圖）
    UTextBlock* BackTxt = WidgetTree->ConstructWidget<UTextBlock>();
    BackTxt->SetText(FText::FromString(TEXT("← 返回")));
    BackTxt->SetJustification(ETextJustify::Center);
    BackTxt->SetFont(UiStyle::SerifFont(18, BackTxt->GetFont()));
    BackBtn->AddChild(BackTxt);
    BackBtn->OnClicked.AddDynamic(this, &UGameFlowWidget::OnWorldCreateBackClicked);
    USizeBox* BackSize2 = WidgetTree->ConstructWidget<USizeBox>();
    BackSize2->SetWidthOverride(200.f); BackSize2->SetHeightOverride(68.f); BackSize2->SetContent(BackBtn);
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(BackSize2))
    {
        S->SetHorizontalAlignment(HAlign_Left);
        S->SetPadding(FMargin(20.f, 0.f, 0.f, 24.f));
    }

    UHorizontalBox* NameRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(NameRow))
        S->SetPadding(FMargin(20.f, 0.f, 20.f, 0.f));

    UTextBlock* NameLbl = WidgetTree->ConstructWidget<UTextBlock>();
    NameLbl->SetText(FText::FromString(TEXT("世界名稱：")));
    NameLbl->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.93f, 0.8f)));
    if (UHorizontalBoxSlot* S = NameRow->AddChildToHorizontalBox(NameLbl))
        S->SetVerticalAlignment(VAlign_Center);

    WorldNameInput = WidgetTree->ConstructWidget<UEditableText>();
    WorldNameInput->SetHintText(FText::FromString(TEXT("新世界")));
    if (UHorizontalBoxSlot* S = NameRow->AddChildToHorizontalBox(FieldFrame(WidgetTree, this, WorldNameInput, FVector2D(520.f, 62.f))))
        S->SetVerticalAlignment(VAlign_Center);

    // 種子碼輸入列
    UHorizontalBox* SeedRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(SeedRow))
        S->SetPadding(FMargin(20.f, 12.f, 20.f, 0.f));

    UTextBlock* SeedLbl = WidgetTree->ConstructWidget<UTextBlock>();
    SeedLbl->SetText(FText::FromString(TEXT("種子碼：")));
    SeedLbl->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.93f, 0.8f)));
    if (UHorizontalBoxSlot* S = SeedRow->AddChildToHorizontalBox(SeedLbl))
        S->SetVerticalAlignment(VAlign_Center);

    WorldSeedInput = WidgetTree->ConstructWidget<UEditableText>();
    WorldSeedInput->SetHintText(FText::FromString(TEXT("留空則隨機生成")));
    if (UHorizontalBoxSlot* S = SeedRow->AddChildToHorizontalBox(FieldFrame(WidgetTree, this, WorldSeedInput, FVector2D(520.f, 62.f))))
        S->SetVerticalAlignment(VAlign_Center);

    // 彈性空白：把下面的確認鈕推到畫面最底，理由同 BuildCharCreateScreen()
    USpacer* FillSpacer = WidgetTree->ConstructWidget<USpacer>();
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(FillSpacer))
        S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

    // 確認創建世界（對應 Godot confirmBtn，GameFlowUI.cs:429-462，含 loading 遮罩 + 預生成）
    UButton* ConfirmBtn = WidgetTree->ConstructWidget<UButton>();
    ConfirmBtn->SetStyle(R3ImageButtonStyle(TEXT("A_R3_confirm_flame_ring"), FVector2D(360.f, 100.f)));   // 第三輪 R3-1：整圈火焰環，不再疊舊筆勢
    UTextBlock* ConfirmTxt = WidgetTree->ConstructWidget<UTextBlock>();
    ConfirmTxt->SetText(FText::FromString(TEXT("確認創建世界")));
    ConfirmBtn->AddChild(ConfirmTxt);
    ConfirmBtn->OnClicked.AddDynamic(this, &UGameFlowWidget::OnWorldCreateConfirmClicked);

    USizeBox* BtnSize = WidgetTree->ConstructWidget<USizeBox>();
    BtnSize->SetWidthOverride(360.f);
    BtnSize->SetHeightOverride(100.f);
    BtnSize->SetContent(ConfirmBtn);
    if (UVerticalBoxSlot* S = Root->AddChildToVerticalBox(BtnSize))
    {
        S->SetHorizontalAlignment(HAlign_Right);
        S->SetPadding(FMargin(0.f, 0.f, 20.f, 70.f));   // 離底緣，示意圖按鈕在右下偏上
    }

    return DecorateScreen(WidgetTree, this, Bg, FScreenDecor{ TEXT("A_corner_left_1_v1"), TEXT("A_corner_right_2_v1"), false, true, true, true }, DriftLayers, 0);   // 示意圖 A_07 頂緣與兩側有白霧；底部改用雲帶＋左右捲頭＋橘墨（舊流帶筆形狀太硬，2027-01-01）
}

// 選單音樂（2027-01-01）：標題＝Music.Title；建立角色／選角色＝Music.Menu.Character；建立世界／選世界＝Music.Menu.World。
// 在「按下按鈕的瞬間」就切（不等大轉場遮滿）；ShowScreen 也會依畫面補一次，所以任何路徑（返回、取消、除錯跳頁）都一致。同一首已在播會略過。
static void SetMenuMusic(const UObject* Ctx, const TCHAR* Id, float FadeSec)
{
    if (UAudioSubsystem* Audio = UAudioSubsystem::Get(Ctx)) Audio->PlayMusic(FName(Id), FadeSec);
}

void UGameFlowWidget::ShowScreen(UWidget* Target)
{
    if (Target == TitleScreen) SetMenuMusic(this, TEXT("Music.Title"), 1.5f);
    else if (Target == CharSelectScreen || Target == PlayerCreateScreen) SetMenuMusic(this, TEXT("Music.Menu.Character"), 1.5f);
    else if (Target == WorldSelectScreen || Target == WorldCreateScreen) SetMenuMusic(this, TEXT("Music.Menu.World"), 1.5f);
    UWidget* Screens[] = { TitleScreen, CharSelectScreen, PlayerCreateScreen, WorldSelectScreen, WorldCreateScreen };
    for (UWidget* Screen : Screens)
        if (Screen)
            Screen->SetVisibility(Screen == Target ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

// ── UUserWidget overrides ─────────────────────────────────────────────────
//
// 用 NativeOnInitialized()，不是 NativeConstruct()：UWidget::TakeWidget_Private()
// 第一次呼叫時，會先呼叫 RebuildWidget()（讀取 WidgetTree->RootWidget，當時若是
// null 就回退成空的 SNew(SSpacer)，見 UserWidget.cpp:1203），事後才呼叫
// OnWidgetRebuilt() → NativeConstruct()——這代表「在 NativeConstruct() 裡才設定
// RootWidget」對第一次 AddToViewport() 必定太晚，整個畫面會是空的，且 MyWidget
// 快取後不會再重新 take，永遠卡死在空畫面。NativeOnInitialized() 是在
// UUserWidget::Initialize() 裡呼叫（CreateWidget() 當下就執行，早於
// AddToViewport()），確認 CreateWidgetInstance(APlayerController&,...) 會先
// SetPlayerContext() 才 Initialize()，所以 PlayerContext.IsValid() 一定為真，
// NativeOnInitialized() 保證會在這裡觸發。
void UGameFlowWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    BuildLayout();
    UiButtonFx::AttachAll(this);   // 共用按鈕特效（放大、發光、點擊彈跳）
}

void UGameFlowWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);

    // 裝飾層慢速漂移（只動 RenderTransform，不影響版面與點擊）
    DriftTime += InDeltaTime;
    for (const FDecorDrift& Dr : DriftLayers)
    {
        UWidget* W = Dr.W.Get();
        if (!W) { SC_EXIT(UiExit, "UGameFlowWidget::NativeTick", "W"); continue; }
        const float T = 2.f * PI * DriftTime / FMath::Max(Dr.PeriodSec, 1.f) + Dr.Phase;
        W->SetRenderTranslation(FVector2D(FMath::Sin(T) * Dr.AmpX, FMath::Cos(T * 0.8f) * Dr.AmpY));
        if (Dr.RotDeg != 0.f) W->SetRenderTransformAngle(FMath::Sin(T * 0.7f) * Dr.RotDeg);
        if (Dr.ScaleAmp != 0.f) { const float Sc = 1.f + FMath::Sin(T * 0.9f) * Dr.ScaleAmp; W->SetRenderScale(FVector2D(Sc, Sc)); }
    }
    if (bIsGeneratingWorld)
        PollWorldGeneration();
}

// ── BlueprintNativeEvent 預設實作 ─────────────────────────────────────────
//
// 清單卡片用 UFlowCardWidget（對應 Godot MakeCharCard/MakeWorldCard 整塊可點擊卡片 +
// 獨立 🗑 刪除鈕，GameFlowUI.cs:220-253 / 356-395），取代先前「文字列 + 手動輸入 ID」的暫代版。

void UGameFlowWidget::OnWorldListRefreshed_Implementation(const TArray<FWorldSaveInfo>& Worlds)
{
    if (!WorldListContainer) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::OnWorldListRefreshed_Implementation", false, "WorldListContainer", TEXT("")); return; }
    WorldListContainer->ClearChildren();

    if (Worlds.IsEmpty())
    {
        UTextBlock* Empty = WidgetTree->ConstructWidget<UTextBlock>();
        Empty->SetText(FText::FromString(TEXT("尚無世界，請點擊下方「創建世界」。")));
        Empty->SetColorAndOpacity(FSlateColor(FLinearColor(0.55f, 0.55f, 0.55f)));
        WorldListContainer->AddChildToVerticalBox(Empty);
        SC_EXIT(UiExit, "UGameFlowWidget::OnWorldListRefreshed_Implementation", "Worlds_IsEmpty");
        return;
    }

    for (const FWorldSaveInfo& W : Worlds)
    {
        UFlowCardWidget* Card = CreateWidget<UFlowCardWidget>(this, UFlowCardWidget::StaticClass());
        const FString Name = W.Name;
        Card->Setup(W.Id, FText::FromString(FString::Printf(TEXT("  %s"), *W.Name)),
            FLinearColor(0.16f, 0.26f, 0.20f, 1.f),
            [this](const FString& InId) { EnterWorld(InId); },
            [this, Name](const FString& InId) { ShowConfirmDelete(InId, Name, /*bIsChar=*/false); }, true, true);
        if (UVerticalBoxSlot* S = WorldListContainer->AddChildToVerticalBox(Card))
        {
            S->SetHorizontalAlignment(HAlign_Fill);
            S->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
        }
    }
}

void UGameFlowWidget::OnCharacterListRefreshed_Implementation(const TArray<FCharacterSummaryInfo>& Characters)
{
    if (!CharListContainer) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::OnCharacterListRefreshed_Implementation", false, "CharListContainer", TEXT("")); return; }
    CharListContainer->ClearChildren();

    if (Characters.IsEmpty())
    {
        UTextBlock* Empty = WidgetTree->ConstructWidget<UTextBlock>();
        Empty->SetText(FText::FromString(TEXT("尚無角色，請點擊下方「創建角色」。")));
        Empty->SetColorAndOpacity(FSlateColor(FLinearColor(0.55f, 0.55f, 0.55f)));
        CharListContainer->AddChildToVerticalBox(Empty);
        SC_EXIT(UiExit, "UGameFlowWidget::OnCharacterListRefreshed_Implementation", "Characters_IsEmpty");
        return;
    }

    for (const FCharacterSummaryInfo& C : Characters)
    {
        UFlowCardWidget* Card = CreateWidget<UFlowCardWidget>(this, UFlowCardWidget::StaticClass());
        const FString Name = C.Name;
        Card->Setup(C.Id, FText::FromString(FString::Printf(TEXT("  %s    LV %d"), *C.Name, C.Level)),
            FLinearColor(0.16f, 0.20f, 0.28f, 1.f),
            [this](const FString& InId) { SelectCharacter(InId); },
            [this, Name](const FString& InId) { ShowConfirmDelete(InId, Name, /*bIsChar=*/true); }, true, true);
        if (UVerticalBoxSlot* S = CharListContainer->AddChildToVerticalBox(Card))
        {
            S->SetHorizontalAlignment(HAlign_Fill);
            S->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
        }
    }
}

void UGameFlowWidget::OnEnterGame_Implementation(const FWorldSaveInfo& SelectedWorld)
{
    // 單一地圖（MainMap）兼當選單與遊戲關卡，不需要 OpenLevel 換關卡；
    // EnterWorld() 已經把選好的 FWorldSaveData + SelectedCharacter 寫進
    // UGameSessionSubsystem，這裡直接讀出來交給 GameMode。
    UGameInstance* GI = UGameplayStatics::GetGameInstance(this);
    UGameSessionSubsystem* Sub = GI ? GI->GetSubsystem<UGameSessionSubsystem>() : nullptr;
    if (Sub && Sub->HasPendingWorld() && Sub->HasPendingCharacter())
    {
        if (ASkillCreatorGameMode* GM = Cast<ASkillCreatorGameMode>(UGameplayStatics::GetGameMode(this)))
            GM->StartGameplayWithWorld(Sub->GetPendingWorld(), Sub->GetPendingCharacter());
    }
}

// ── 按鈕回呼 ───────────────────────────────────────────────────────────────

void UGameFlowWidget::OnTitleEnterClicked()
{
    // 對應 Godot 標題畫面 btn.Pressed（GameFlowUI.cs:171-176）
    // 標題→選擇角色：標準版大轉場（2027-01-01 使用者指出進入遊戲沒套到），遮滿後才換畫面；轉場進行中忽略重複點擊
    TWeakObjectPtr<UGameFlowWidget> WeakThis(this);
    auto Swap = [WeakThis]() { if (UGameFlowWidget* S = WeakThis.Get()) { S->RefreshCharacterList(); S->ShowScreen(S->CharSelectScreen); } };
    UStyleAGrandTransitionSubsystem* Tr = UStyleAGrandTransitionSubsystem::Get(this);
    if (Tr && Tr->IsActive()) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::OnTitleEnterClicked", false, "Tr_Tr_IsActive", TEXT("")); return; }
    SetMenuMusic(this, TEXT("Music.Menu.Character"), 1.0f);   // 點下「進入遊戲」的瞬間就切到建立／選角色的音樂
    if (!Tr || !Tr->Play(EGrandVariant::Creator, Swap)) Swap();
}

void UGameFlowWidget::OnCharCreateNavClicked()
{
    if (PlayerCreateScreen) PlayerCreateScreen->ResetAndShowFirstStep();
    ShowScreen(PlayerCreateScreen);
}

void UGameFlowWidget::OnWorldSelectBackClicked()
{
    // 對應 Godot backBtn.Pressed（GameFlowUI.cs:319-323）
    // 返回角色選擇也播大轉場（2027-01-01 使用者要求）；轉場進行中忽略重複點擊
    TWeakObjectPtr<UGameFlowWidget> WeakThis(this);
    auto Swap = [WeakThis]() { if (UGameFlowWidget* S = WeakThis.Get()) { S->RefreshCharacterList(); S->ShowScreen(S->CharSelectScreen); } };
    UStyleAGrandTransitionSubsystem* Tr = UStyleAGrandTransitionSubsystem::Get(this);
    if (Tr && Tr->IsActive()) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::OnWorldSelectBackClicked", false, "Tr_Tr_IsActive", TEXT("")); return; }
    SetMenuMusic(this, TEXT("Music.Menu.Character"), 1.0f);   // 返回選角：音樂跟著切回
    if (!Tr || !Tr->Play(EGrandVariant::Creator, Swap)) Swap();
}

void UGameFlowWidget::OnWorldCreateNavClicked()
{
    ShowScreen(WorldCreateScreen);
}

void UGameFlowWidget::OnWorldCreateBackClicked()
{
    ShowScreen(WorldSelectScreen);
}

void UGameFlowWidget::OnWorldCreateConfirmClicked()
{
    // 對應 Godot confirmBtn.Pressed（GameFlowUI.cs:431-461）：空白名稱預設「新世界」。
    // 2026-06-21 改為逐 tick 輪詢（StartWorldGeneration/PollWorldGeneration/
    // FinishWorldGeneration），不再同步 busy-wait——原本的寫法會讓整個視窗在生成期間
    // 完全沒有訊息迴圈可跑，使用者實測回報「畫面卡住，搞不清楚是真的在算還是死掉」，
    // 詳見 docs/開發血汗錄.md 第 2 案。
    FString Name = WorldNameInput ? WorldNameInput->GetText().ToString().TrimStartAndEnd() : FString();
    if (Name.IsEmpty())
        Name = TEXT("新世界");

    // 種子碼：有輸入且為合法整數就用，否則隨機
    int32 Seed = FMath::RandRange(1000, 99999);
    if (WorldSeedInput)
    {
        const FString SeedStr = WorldSeedInput->GetText().ToString().TrimStartAndEnd();
        if (!SeedStr.IsEmpty() && SeedStr.IsNumeric())
            Seed = FCString::Atoi(*SeedStr);
    }

    if (WorldGenLoadingLabel)
        WorldGenLoadingLabel->SetText(FText::FromString(FString::Printf(TEXT("正在生成世界「%s」（種子：%d）…"), *Name, Seed)));
    if (WorldGenLoadingOverlay)
        WorldGenLoadingOverlay->SetVisibility(ESlateVisibility::Visible);

    StartWorldGeneration(Name, Seed);
}

void UGameFlowWidget::StartWorldGeneration(const FString& Name, int32 Seed)
{
    FWorldSaveData NewWorld;
    if (!FFlowSaveSystem::CreateNewWorld(Name, Seed, NewWorld))
    {
        if (WorldGenLoadingOverlay) WorldGenLoadingOverlay->SetVisibility(ESlateVisibility::Collapsed);
        if (WorldNameInput) WorldNameInput->SetText(FText::GetEmpty());
        ShowScreen(WorldSelectScreen);
        SC_EXIT(UiExit, "UGameFlowWidget::StartWorldGeneration", "FFlowSaveSystem_CreateNewWorld_Name_Seed_NewWorld");
        return;
    }

    // 同 CreateWorld()：此時玩家還在選單流程，沒有 AVoxelWorldActor，用獨立 standalone 物件
    PendingGenWorld = new FTileWorld3D();
    PendingGenWorld->Width     = 0;
    PendingGenWorld->Height    = WorldScale::DefaultWorldHeight; // 對應 AVoxelWorldActor::WorldHeight 預設值
    PendingGenWorld->Depth     = 0;
    PendingGenWorld->WorldSeed = NewWorld.Seed;

    PendingGenGen = new FMapGenerator3D();
    PendingGenGen->InitTerrainParams(PendingGenWorld->Width, PendingGenWorld->Height,
                                      PendingGenWorld->Depth, PendingGenWorld->WorldSeed);

    PendingGenMeta = NewWorld;

    FFlowSaveSystem::StartPregenerateSpawnArea(*PendingGenWorld, *PendingGenGen, PendingGenMeta);
    PendingGenTotalChunks = PendingGenGen->GetPendingChunkCount();

    if (WorldGenProgressBar) WorldGenProgressBar->SetPercent(0.f);
    bIsGeneratingWorld = true;
}

void UGameFlowWidget::PollWorldGeneration()
{
    if (!PendingGenGen || !PendingGenWorld) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::PollWorldGeneration", false, "PendingGenGen_PendingGenWorld", TEXT("")); return; }

    PendingGenGen->ApplyPendingChunks(*PendingGenWorld, /*MaxPerFrame=*/999);

    if (PendingGenTotalChunks > 0)
    {
        const int32 Remaining = PendingGenGen->GetPendingChunkCount();
        const int32 Done      = FMath::Clamp(PendingGenTotalChunks - Remaining, 0, PendingGenTotalChunks);
        if (WorldGenLoadingLabel)
            WorldGenLoadingLabel->SetText(FText::FromString(FString::Printf(
                TEXT("正在生成世界「%s」…（%d / %d 區塊）"),
                *PendingGenMeta.Name, Done, PendingGenTotalChunks)));
        if (WorldGenProgressBar)
            WorldGenProgressBar->SetPercent(static_cast<float>(Done) / static_cast<float>(PendingGenTotalChunks));
    }

    if (!PendingGenGen->HasPendingChunks())
        FinishWorldGeneration();
}

void UGameFlowWidget::FinishWorldGeneration()
{
    bIsGeneratingWorld = false;

    if (PendingGenWorld)
        FFlowSaveSystem::FinishPregenerateSpawnArea(*PendingGenWorld, PendingGenMeta);

    delete PendingGenWorld;
    delete PendingGenGen;
    PendingGenWorld = nullptr;
    PendingGenGen   = nullptr;
    PendingGenTotalChunks = 0;

    RefreshWorldList();

    if (WorldGenLoadingOverlay)
        WorldGenLoadingOverlay->SetVisibility(ESlateVisibility::Collapsed);
    if (WorldNameInput)
        WorldNameInput->SetText(FText::GetEmpty());
    if (WorldSeedInput)
        WorldSeedInput->SetText(FText::GetEmpty());
    ShowScreen(WorldSelectScreen);
}

void UGameFlowWidget::ShowConfirmDelete(const FString& Id, const FString& Name, bool bIsChar)
{
    // 對應 Godot ShowConfirm（GameFlowUI.cs:146-151），訊息格式對齊 GameFlowUI.cs:249/391
    PendingDeleteId      = Id;
    bPendingDeleteIsChar = bIsChar;
    if (ConfirmMsgText)
    {
        const FString TypeName = bIsChar ? TEXT("角色") : TEXT("世界");
        ConfirmMsgText->SetText(FText::FromString(
            FString::Printf(TEXT("確定要刪除%s「%s」嗎？"), *TypeName, *Name)));
    }
    if (ConfirmOverlay)
        ConfirmOverlay->SetVisibility(ESlateVisibility::Visible);
}

void UGameFlowWidget::OnConfirmDeleteYes()
{
    if (ConfirmOverlay)
        ConfirmOverlay->SetVisibility(ESlateVisibility::Collapsed);

    if (bPendingDeleteIsChar)
        RemoveCharacter(PendingDeleteId);
    else
        RemoveWorld(PendingDeleteId);

    PendingDeleteId.Empty();
}

void UGameFlowWidget::OnConfirmDeleteNo()
{
    if (ConfirmOverlay)
        ConfirmOverlay->SetVisibility(ESlateVisibility::Collapsed);
    PendingDeleteId.Empty();
}

// ── BlueprintCallable（角色）─────────────────────────────────────────────

void UGameFlowWidget::RefreshCharacterList()
{
    TArray<FCharacterSaveData> All;
    FFlowSaveSystem::ListAllCharacters(All);

    CachedCharacters.Reset(All.Num());
    for (const FCharacterSaveData& D : All)
        CachedCharacters.Add(ToSummary(D));

    OnCharacterListRefreshed(CachedCharacters);
}

bool UGameFlowWidget::CreateCharacter(const FString& Name)
{
    FCharacterSaveData NewChar;
    if (!FFlowSaveSystem::CreateNewCharacter(Name, NewChar)) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::CreateCharacter", false, "FFlowSaveSystem_CreateNewCharacter_Name_NewChar", TEXT("")); return false; }
    RefreshCharacterList();
    return true;
}

bool UGameFlowWidget::RemoveCharacter(const FString& CharacterId)
{
    if (!FFlowSaveSystem::DeleteCharacter(CharacterId)) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::RemoveCharacter", false, "FFlowSaveSystem_DeleteCharacter_CharacterId", TEXT("")); return false; }
    RefreshCharacterList();
    return true;
}

void UGameFlowWidget::SelectCharacter(const FString& CharacterId)
{
    FCharacterSaveData Loaded;
    if (!FFlowSaveSystem::LoadCharacter(CharacterId, Loaded)) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::SelectCharacter", false, "FFlowSaveSystem_LoadCharacter_CharacterId_Loaded", TEXT("")); return; }

    SelectedCharacter = Loaded;

    if (UGameInstance* GI = UGameplayStatics::GetGameInstance(this))
        if (UGameSessionSubsystem* Sub = GI->GetSubsystem<UGameSessionSubsystem>())
            Sub->SetPendingCharacter(SelectedCharacter);

    // 對應 Godot clickBtn.Pressed（GameFlowUI.cs:241）：選好角色後切到世界選擇畫面
    // 標準版大轉場（2027-01-01 使用者要求選角→選世界也要完整大轉場），遮滿後才換畫面；轉場進行中忽略重複點擊
    TWeakObjectPtr<UGameFlowWidget> WeakThis(this);
    auto Swap = [WeakThis]() { if (UGameFlowWidget* S = WeakThis.Get()) { S->RefreshWorldList(); S->ShowScreen(S->WorldSelectScreen); } };
    UStyleAGrandTransitionSubsystem* Tr = UStyleAGrandTransitionSubsystem::Get(this);
    if (Tr && Tr->IsActive()) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::SelectCharacter", false, "Tr_Tr_IsActive", TEXT("")); return; }
    SetMenuMusic(this, TEXT("Music.Menu.World"), 1.0f);   // 選好角色的瞬間就切到建立／選世界的音樂
    if (!Tr || !Tr->Play(EGrandVariant::Creator, Swap)) Swap();
}

// ── BlueprintCallable（世界）─────────────────────────────────────────────

void UGameFlowWidget::RefreshWorldList()
{
    TArray<FWorldSaveData> All;
    FFlowSaveSystem::ListAllWorlds(All);

    CachedWorlds.Reset(All.Num());
    for (const FWorldSaveData& D : All)
        CachedWorlds.Add(ToInfo(D));

    OnWorldListRefreshed(CachedWorlds);
}

bool UGameFlowWidget::CreateWorld(const FString& Name, int32 Seed)
{
    FWorldSaveData NewWorld;
    if (!FFlowSaveSystem::CreateNewWorld(Name, Seed, NewWorld)) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::CreateWorld", false, "FFlowSaveSystem_CreateNewWorld_Name_Seed_NewWorld", TEXT("")); return false; }

    // Godot GameFlowUI.cs:436-461（PregenerateWorld）：建立世界時立即預生成出生區地形，
    // 之後永遠走磁碟讀取/懶生成路徑。此時玩家還在選單流程，沒有 AVoxelWorldActor 可用，
    // 用獨立 standalone FTileWorld3D/FMapGenerator3D（與 ASkillCreatorGameMode 首次進入時
    // 共用同一套 FFlowSaveSystem::PregenerateSpawnArea，避免兩處各自維護一份相同邏輯）。
    FTileWorld3D TempWorld;
    TempWorld.Width     = 0;
    TempWorld.Height    = WorldScale::DefaultWorldHeight; // 對應 AVoxelWorldActor::WorldHeight 預設值
    TempWorld.Depth     = 0;
    TempWorld.WorldSeed = NewWorld.Seed;

    FMapGenerator3D TempGen;
    TempGen.InitTerrainParams(TempWorld.Width, TempWorld.Height, TempWorld.Depth, TempWorld.WorldSeed);

    FFlowSaveSystem::PregenerateSpawnArea(TempWorld, TempGen, NewWorld);

    RefreshWorldList();
    return true;
}

bool UGameFlowWidget::RemoveWorld(const FString& WorldId)
{
    if (!FFlowSaveSystem::DeleteWorld(WorldId)) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::RemoveWorld", false, "FFlowSaveSystem_DeleteWorld_WorldId", TEXT("")); return false; }
    RefreshWorldList();
    return true;
}

void UGameFlowWidget::EnterWorld(const FString& WorldId)
{
    UStyleAGrandTransitionSubsystem* Tr = UStyleAGrandTransitionSubsystem::Get(this);
    if (Tr && Tr->IsActive()) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::EnterWorld", false, "Tr_Tr_IsActive", TEXT("")); return; }
    const FWorldSaveInfo* Found = CachedWorlds.FindByPredicate(
        [&WorldId](const FWorldSaveInfo& I){ return I.Id == WorldId; });
    if (!Found) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::EnterWorld", false, "Found", TEXT("")); return; }

    FWorldSaveData Meta;
    if (!FFlowSaveSystem::LoadWorldMeta(Found->WorldDir, Meta)) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::EnterWorld", false, "FFlowSaveSystem_LoadWorldMeta_Found_WorldDir_Meta", TEXT("")); return; }
    Meta.WorldDir = Found->WorldDir;

    // Godot GameFlowUI.cs:379 — 進入世界時更新最後遊玩時間並落地存檔
    Meta.LastPlayed = FDateTime::Now();
    Meta.SaveMeta(FFlowSaveSystem::MetaPath(Meta.WorldDir));

    if (UGameInstance* GI = UGameplayStatics::GetGameInstance(this))
        if (UGameSessionSubsystem* Sub = GI->GetSubsystem<UGameSessionSubsystem>())
            Sub->SetPendingWorld(Meta);

    // 進入世界：創世神版大轉場，遮滿後才開局（StartGameplayWithWorld 會移除本畫面）。
    // ready＝AVoxelWorldActor::IsTerrainReady()（開局凍結玩家流程：腳下地形碰撞或資料就緒、或該流程自己的逾時）且 commit 後至少 5 幀
    if (Tr)
    {
        // 音樂：整段轉場與載入期間維持「建立世界／選世界」的音樂，地形載入完成後才由 UMusicDirectorSubsystem 換成當前地形的（2027-01-01 使用者要求，取代先前「轉場一開始就切」）
        TWeakObjectPtr<UGameFlowWidget> Weak(this);
        const FWorldSaveInfo Info = *Found;
        TWeakObjectPtr<UWorld> WeakWorld(GetWorld());
        TSharedRef<int32> Frames = MakeShared<int32>(0);
        const double WaitStart = FPlatformTime::Seconds();
        Tr->Play(EGrandVariant::Creator, [Weak, Info]() { if (UGameFlowWidget* S = Weak.Get()) S->OnEnterGame(Info); },
            [WeakWorld, Frames, WaitStart]()
            {
                if (FPlatformTime::Seconds() - WaitStart > 45.0) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::EnterWorld", false, "FPlatformTime_Seconds_WaitStart_45_0", TEXT("")); return true; }
                const int32 F = ++(*Frames);
                UWorld* W = WeakWorld.Get();
                AVoxelWorldActor* VW = W ? AVoxelWorldActor::FindInWorld(W) : nullptr;
                if (F % 60 == 0) SC_DIAG(GrandTransDiag, Info, TEXT("等世界 ready：commit 後 %d 幀 世界物件=%d 腳下地形就緒=%d"), F, VW ? 1 : 0, (VW && VW->IsTerrainReady()) ? 1 : 0);
                if (!VW) { SC_DECISION_CHANGE(UiExit, "UGameFlowWidget::EnterWorld", false, "VW", TEXT("")); return F >= 300; }
                return F >= 5 && VW->IsTerrainReady();
            });
        SC_EXIT(UiExit, "UGameFlowWidget::EnterWorld", "Tr");
        return;
    }
    OnEnterGame(*Found);
}
