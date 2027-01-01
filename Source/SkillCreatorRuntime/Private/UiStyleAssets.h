#pragma once
// 介面換皮素材的查表與小工具（星墨幻能 A／B 風格）。
// 依 docs/plan-asset-registry.md：先查 UGameAssetRegistry 的 UiTextures／UiMaterials（key＝資產名），
// 查不到才退回「/Game/UI/Style{A,B}/Parts」「/Game/VFX」的慣例路徑（登記表還沒建好也不會壞）。
#include "UFrameKitBox.h"
#include "CoreMinimal.h"
#include "UGameAssetRegistry.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "Components/Image.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/FontFace.h"
#include "Fonts/SlateFontInfo.h"
#include "Fonts/CompositeFont.h"
#include "Components/Overlay.h"
#include "Components/ProgressBar.h"
#include "Styling/SlateTypes.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/OverlaySlot.h"

namespace UiStyle
{
    inline UTexture2D* Tex(const FName Key)
    {
        if (const UGameAssetRegistry* Reg = UGameAssetRegistry::Get())
            if (UTexture2D* T = Reg->ResolveUiTexture(Key)) return T;
        const FString K = Key.ToString();
        const TCHAR* Style = K.StartsWith(TEXT("B_")) ? TEXT("StyleB") : TEXT("StyleA");
        const FString Path = FString::Printf(TEXT("/Game/UI/%s/Parts/%s.%s"), Style, *K, *K);
        UTexture2D* T = LoadObject<UTexture2D>(nullptr, *Path);
        if (!T) UE_LOG(LogTemp, Warning, TEXT("[UiStyle] 找不到貼圖 %s"), *K);
        return T;
    }

    inline UMaterialInterface* Mat(const FName Key)
    {
        if (const UGameAssetRegistry* Reg = UGameAssetRegistry::Get())
            if (UMaterialInterface* M = Reg->ResolveUiMaterial(Key)) return M;
        const FString K = Key.ToString();
        const FString Path = FString::Printf(TEXT("/Game/VFX/%s.%s"), *K, *K);
        UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path);
        if (!M) UE_LOG(LogTemp, Warning, TEXT("[UiStyle] 找不到材質 %s"), *K);
        return M;
    }

    inline FSlateBrush ImageBrush(UObject* Resource, FVector2D Size)
    {
        FSlateBrush B;
        B.DrawAs = ESlateBrushDrawType::Image;
        B.ImageSize = Size;
        B.SetResourceObject(Resource);
        return B;
    }

    /** 「橘火按鈕」（使用者 2027-01-01 命名）：GPT r3 的 A_R3_confirm_flame_ring。bBox＝九宮格（兩端各 96×32 資產像素，資產→native 0.5；
     *  兩端含火焰與捲尾不可拉伸，最小寬約 160）。Normal／Hovered／Pressed 同一張圖只改色調。所有橘火按鈕都從這裡取樣式，要換圖只改這個 Key。 */
    inline FButtonStyle FlameButtonStyle(FVector2D DrawSize, bool bBox = true)
    {
        FButtonStyle St;
        UTexture2D* T = Tex(TEXT("A_R3_confirm_flame_ring"));
        auto Make = [&](float Tint)
        {
            FSlateBrush B = ImageBrush(T, DrawSize);
            B.TintColor = FSlateColor(FLinearColor(Tint, Tint, Tint, 1.f));
            if (bBox && T)
            {
                B.DrawAs = ESlateBrushDrawType::Box;
                B.ImageSize = FVector2D(T->GetSizeX() * 0.5f, T->GetSizeY() * 0.5f);
                B.Margin = FMargin(96.f / T->GetSizeX(), 32.f / T->GetSizeY());
            }
            return B;
        };
        St.SetNormal(Make(1.f)); St.SetHovered(Make(1.15f)); St.SetPressed(Make(0.85f)); St.SetDisabled(Make(0.5f));
        St.SetNormalPadding(FMargin(0.f)); St.SetPressedPadding(FMargin(0.f));
        return St;
    }

    /** 貼圖（透明底）做成 UImage；找不到貼圖回傳 nullptr */
    inline UImage* TexImage(UWidgetTree* Tree, const FName Key, FVector2D Size)
    {
        UTexture2D* T = Tex(Key);
        if (!T || !Tree) return nullptr;
        UImage* Img = Tree->ConstructWidget<UImage>();
        Img->SetBrush(ImageBrush(T, Size));
        return Img;
    }

    /**
     * Style A 按鈕／頁籤的材質筆刷（M_UI_EnergyBtn，算式見 scripts/ui-proc/btn_proto.py）。
     * Preset：0 副按鈕 1 副按鈕 hover 2 副按鈕 pressed 3 選中頁籤 4 未選頁籤 5 主按鈕 6 選中頁籤（帶淡橘輪廓，A15）（確認／進入） 7 技能槽選中 8 技能槽未選 9 標題進入遊戲（灰綠底）。找不到材質回傳 false。
     */
    inline bool EnergyBrush(UObject* Outer, FVector2D Size, int32 Preset, FSlateBrush& Out)
    {
        UMaterialInterface* M = Mat(TEXT("M_UI_EnergyBtn"));
        if (!M) return false;
        UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, Outer);
        auto S = [&](const TCHAR* N, float V) { D->SetScalarParameterValue(N, V); };
        auto C = [&](const TCHAR* N, float R, float G, float B) { D->SetVectorParameterValue(N, FLinearColor(R, G, B, 1.f)); };
        S(TEXT("SizeX"), Size.X); S(TEXT("SizeY"), Size.Y);
        const bool bTab = Preset == 3 || Preset == 4 || Preset == 6;
        if (bTab)
        {
            S(TEXT("Radius"), 8.f); S(TEXT("OutlineW"), 0.f); S(TEXT("InnerStr"), 0.f);
            C(TEXT("FillTop"), 0.15f, 0.09f, 0.38f); C(TEXT("FillBottom"), 0.14f, 0.08f, 0.34f);
            S(TEXT("FillA"), Preset == 4 ? 0.10f : 0.55f);
            if (Preset == 6)   // A15 選中頁籤：外圍一圈很淡的橘色圓角輪廓（v9 A15 #6）
            { S(TEXT("Radius"), 22.f); S(TEXT("OutlineW"), 1.0f); S(TEXT("OutlineA"), 0.45f); C(TEXT("OutlineTop"), 1.f, 0.62f, 0.38f); C(TEXT("OutlineBottom"), 1.f, 0.62f, 0.38f); }
            if (Preset == 4) { C(TEXT("FillTop"), 0.10f, 0.07f, 0.30f); C(TEXT("FillBottom"), 0.09f, 0.06f, 0.26f); }
            else
            {
                S(TEXT("UnderStr"), 1.15f); S(TEXT("UnderThick"), 2.0f); S(TEXT("UnderGlowW"), 7.0f); S(TEXT("UnderOffset"), 2.6f);
                S(TEXT("HazeStr"), 0.38f); S(TEXT("HazeH"), 0.6f);
            }
        }
        else if (Preset == 5 || Preset == 9)
        {
            S(TEXT("Radius"), 40.f); S(TEXT("Inset"), 10.f); S(TEXT("OutlineW"), 2.4f); S(TEXT("OutlineA"), 1.f); S(TEXT("FillA"), 0.96f);
            C(TEXT("OutlineTop"), 1.f, 0.42f, 0.28f); C(TEXT("OutlineBottom"), 1.f, 0.34f, 0.22f);
            C(TEXT("FillTop"), 0.014f, 0.005f, 0.055f); C(TEXT("FillBottom"), 0.026f, 0.006f, 0.055f);   // 向量參數是線性色，暗靛底要用很小的值
            C(TEXT("InnerColor"), 1.f, 0.30f, 0.16f); S(TEXT("InnerW"), 5.f); S(TEXT("InnerStr"), 0.18f);
            C(TEXT("OuterColor"), 1.f, 0.32f, 0.18f); S(TEXT("OuterW"), 10.f); S(TEXT("OuterStr"), 0.95f);
            if (Preset == 9)   // 標題「進入遊戲」：示意圖底色是偏灰綠半透明，邊為金橘細線（A_01）
            {
                S(TEXT("FillA"), 0.82f); S(TEXT("Radius"), 14.f); S(TEXT("OutlineW"), 1.3f);
                C(TEXT("FillTop"), 0.042f, 0.075f, 0.066f); C(TEXT("FillBottom"), 0.030f, 0.056f, 0.052f);
                C(TEXT("OutlineTop"), 1.f, 0.72f, 0.42f); C(TEXT("OutlineBottom"), 1.f, 0.60f, 0.34f);
                S(TEXT("InnerStr"), 0.25f); S(TEXT("OuterStr"), 0.45f);
            }
        }
        else if (Preset == 10)
        {   // 輸入欄：示意圖是亮紫漸層半透明膠囊＋粉紫細邊（A_07）
            S(TEXT("Radius"), Size.Y * 0.5f); S(TEXT("Inset"), 4.f); S(TEXT("OutlineW"), 1.2f); S(TEXT("OutlineA"), 0.95f); S(TEXT("FillA"), 0.78f);
            C(TEXT("FillTop"), 0.10f, 0.045f, 0.30f); C(TEXT("FillBottom"), 0.07f, 0.03f, 0.22f);
            C(TEXT("OutlineTop"), 0.78f, 0.40f, 0.85f); C(TEXT("OutlineBottom"), 0.85f, 0.40f, 0.70f);
            C(TEXT("OuterColor"), 0.75f, 0.35f, 0.9f); S(TEXT("OuterW"), 5.f); S(TEXT("OuterStr"), 0.35f);
            C(TEXT("InnerColor"), 0.6f, 0.3f, 0.85f); S(TEXT("InnerW"), 6.f); S(TEXT("InnerStr"), 0.3f);
        }
        else if (Preset == 7 || Preset == 8)
        {   // A15 技能槽：7 選中（亮橘框帶外暈）、8 未選（低亮紫紅細邊、無外暈）；Inset 5 留給外暈
            const bool bOn = Preset == 7;
            S(TEXT("Radius"), 8.f); S(TEXT("Inset"), 5.f); S(TEXT("OutlineW"), bOn ? 2.2f : 1.3f); S(TEXT("OutlineA"), 1.f);
            S(TEXT("FillA"), bOn ? 0.80f : 0.70f);
            if (bOn) { C(TEXT("FillTop"), 0.060f, 0.018f, 0.075f); C(TEXT("FillBottom"), 0.050f, 0.014f, 0.070f); C(TEXT("OutlineTop"), 1.f, 0.62f, 0.30f); C(TEXT("OutlineBottom"), 1.f, 0.52f, 0.28f); }
            else { C(TEXT("FillTop"), 0.010f, 0.006f, 0.050f); C(TEXT("FillBottom"), 0.010f, 0.006f, 0.050f); C(TEXT("OutlineTop"), 0.50f, 0.22f, 0.48f); C(TEXT("OutlineBottom"), 0.50f, 0.22f, 0.48f); }
            C(TEXT("OuterColor"), 1.f, 0.50f, 0.22f); S(TEXT("OuterW"), 7.f); S(TEXT("OuterStr"), bOn ? 1.0f : 0.f);
            C(TEXT("InnerColor"), 1.f, 0.55f, 0.25f); S(TEXT("InnerW"), 4.f); S(TEXT("InnerStr"), bOn ? 0.25f : 0.f);
        }
        else
        {
            // 副按鈕：膠囊形（圓角＝半高）、暗靛底、細粉紫邊、外圈很淡的紫粉光暈（2026-12-31 並排比對：舊版圓角小、填色偏亮、無外暈）
            S(TEXT("Radius"), Size.Y * 0.5f); S(TEXT("Inset"), 5.f); S(TEXT("OutlineW"), 1.0f); S(TEXT("OutlineA"), Preset == 1 ? 1.f : 0.85f);
            S(TEXT("FillA"), 0.62f); C(TEXT("FillTop"), 0.012f, 0.006f, 0.045f); C(TEXT("FillBottom"), 0.02f, 0.008f, 0.05f);
            C(TEXT("OutlineTop"), 0.88f, 0.45f, 0.70f); C(TEXT("OutlineBottom"), 0.95f, 0.55f, 0.55f);
            C(TEXT("OuterColor"), 0.80f, 0.38f, 0.85f); S(TEXT("OuterW"), 5.f); S(TEXT("OuterStr"), Preset == 1 ? 0.5f : 0.28f);
            S(TEXT("InnerStr"), Preset == 1 ? 0.35f : 0.12f); S(TEXT("InnerW"), 4.f);
            if (Preset == 1) { C(TEXT("InnerColor"), 0.62f, 0.34f, 0.80f); }
            if (Preset == 2) { C(TEXT("FillTop"), 0.06f, 0.03f, 0.20f); C(TEXT("FillBottom"), 0.06f, 0.03f, 0.18f); }
        }
        Out = FSlateBrush(); Out.DrawAs = ESlateBrushDrawType::Image; Out.ImageSize = Size; Out.SetResourceObject(D);
        return true;
    }

    /** 動態材質做成 UImage（回傳 MID 以便更新參數）；找不到材質回傳 nullptr */
    inline UImage* MatImage(UWidgetTree* Tree, UObject* Outer, const FName Key, FVector2D Size,
                            UMaterialInstanceDynamic** OutMID = nullptr)
    {
        UMaterialInterface* M = Mat(Key);
        if (!M || !Tree) return nullptr;
        UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(M, Outer);
        UImage* Img = Tree->ConstructWidget<UImage>();
        Img->SetBrush(ImageBrush(MID, Size));
        if (OutMID) *OutMID = MID;
        return Img;
    }

    /**
     * 把 Panel 包上「可九宮格伸展的純外框」（GPT 的 *_outer_nine）。回傳 Overlay：Panel 在下、外框在上（不擋點擊）。
     * 九宮格的固定邊寬依 layout.json（來源像素）；Scale 把來源像素縮成顯示像素（固定角飾與線寬跟著縮）。
     * 來源圖四周有透明留邊（InsetPx），用負的 padding 讓框線貼齊 Panel 邊緣。找不到貼圖就原樣回傳 Panel。
     */
    inline UWidget* FrameOverlay(UWidgetTree* Tree, UWidget* Panel, const FName Key, FVector2D SrcSize,
                                 FVector4 MarginLTRBPx, float Scale, float InsetPx)
    {
        UTexture2D* T = Tex(Key);
        if (!T || !Tree || !Panel) return Panel;
        UOverlay* O = Tree->ConstructWidget<UOverlay>();
        if (UOverlaySlot* S = O->AddChildToOverlay(Panel)) { S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill); }
        FSlateBrush B;
        B.DrawAs = ESlateBrushDrawType::Box;
        B.ImageSize = SrcSize * Scale;
        B.Margin = FMargin(MarginLTRBPx.X / SrcSize.X, MarginLTRBPx.Y / SrcSize.Y, MarginLTRBPx.Z / SrcSize.X, MarginLTRBPx.W / SrcSize.Y);
        B.SetResourceObject(T);
        UImage* Img = Tree->ConstructWidget<UImage>();
        Img->SetBrush(B);
        Img->SetVisibility(ESlateVisibility::HitTestInvisible);
        if (UOverlaySlot* S = O->AddChildToOverlay(Img))
        {
            S->SetHorizontalAlignment(HAlign_Fill); S->SetVerticalAlignment(VAlign_Fill);
            S->SetPadding(FMargin(-InsetPx * Scale));
        }
        return O;
    }

    /**
     * 整頁流動的霧／雲（特效，不是貼圖拼貼）：M_UI_MistFlow 以兩層反向捲動的 MistTex 取樣；
     * MistKey 為 A_mist_v1／A_mist_v2 等貼圖，Tint 控制色（白＝霧、粉紫＝雲氣）。找不到材質回傳 nullptr。
     */
    inline UImage* MistLayer(UWidgetTree* Tree, UObject* Outer, const FName MistKey, float Tile, float Speed, float Opacity, const FLinearColor& Tint)
    {
        // 霧貼圖是約 5.7:1 的橫帶：做成 1920×337 的橫條（上／中／下各放一條），整頁拉伸會變成直條紋
        UMaterialInstanceDynamic* MID = nullptr;
        UImage* Img = MatImage(Tree, Outer, TEXT("M_UI_MistFlow"), FVector2D(1920.f, 337.f), &MID);
        if (!Img || !MID) return nullptr;
        if (UTexture2D* T = Tex(MistKey)) MID->SetTextureParameterValue(TEXT("MistTex"), T);
        MID->SetScalarParameterValue(TEXT("Tile"), Tile);
        MID->SetScalarParameterValue(TEXT("Speed"), Speed);
        MID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
        MID->SetVectorParameterValue(TEXT("Tint"), Tint);
        Img->SetVisibility(ESlateVisibility::HitTestInvisible);
        return Img;
    }

    /**
     * 橘色水墨雲（流動特效）：M_UI_RuyiFlow 以雲圖本身當 RuyiTex，雲上有一道緩慢掃過的光與脈動，
     * 搭配呼叫端的 RenderTransform 漂移。找不到材質或貼圖時回傳 nullptr（呼叫端可退回靜態貼圖）。
     */
    inline UImage* RuyiLayer(UWidgetTree* Tree, UObject* Outer, const FName TexKey, FVector2D Size, float Speed, float Glow)
    {
        UTexture2D* T = Tex(TexKey);
        UMaterialInstanceDynamic* MID = nullptr;
        UImage* Img = T ? MatImage(Tree, Outer, TEXT("M_UI_RuyiFlow"), Size, &MID) : nullptr;
        if (!Img || !MID) return T ? TexImage(Tree, TexKey, Size) : nullptr;
        MID->SetTextureParameterValue(TEXT("RuyiTex"), T);
        MID->SetScalarParameterValue(TEXT("Speed"), Speed);
        MID->SetScalarParameterValue(TEXT("Glow"), Glow);
        MID->SetScalarParameterValue(TEXT("Warp"), 0.045f);   // UV 噪聲扭曲幅度：雲邊緣會翻捲變形
        MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, 0.78f, 0.55f));
        return Img;
    }

    /**
     * 整頁橫跨的橘色水墨雲帶（程式生成的流動特效 M_UI_InkBand）：放在左右雲團後面，把兩邊的尾巴連成一條。
     * 1920×300 橫條，貼畫面下緣；找不到材質回傳 nullptr。
     */
    inline UImage* InkBandLayer(UWidgetTree* Tree, UObject* Outer, float Speed, float Opacity)
    {
        UMaterialInstanceDynamic* MID = nullptr;
        UImage* Img = MatImage(Tree, Outer, TEXT("M_UI_InkBand"), FVector2D(1920.f, 300.f), &MID);
        if (!Img || !MID) return nullptr;
        MID->SetScalarParameterValue(TEXT("Speed"), Speed);
        MID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
        Img->SetVisibility(ESlateVisibility::HitTestInvisible);
        return Img;
    }

    /**
     * GPT 代表素材的橫向流動條（M_UI_StripFlow）：鏡射取樣＋慢速橫移＋UV 扭曲＋清除低透明度雜點。
     * TexKey 例：A_rep_cloud_body_v1（雲帶）、A_rep_mist_tile_v1（霧）。Repeat 為畫面內重複次數。找不到回傳 nullptr。
     */
    inline UImage* StripFlowLayer(UWidgetTree* Tree, UObject* Outer, const FName TexKey, FVector2D Size, float Repeat, float Speed, float Opacity, float WarpY = 0.03f, float Phase = 0.f)
    {
        UTexture2D* T = Tex(TexKey);
        UMaterialInstanceDynamic* MID = nullptr;
        UImage* Img = T ? MatImage(Tree, Outer, TEXT("M_UI_StripFlow"), Size, &MID) : nullptr;
        if (!Img || !MID) return nullptr;
        MID->SetTextureParameterValue(TEXT("StripTex"), T);
        MID->SetScalarParameterValue(TEXT("Repeat"), Repeat);
        MID->SetScalarParameterValue(TEXT("Speed"), Speed);
        MID->SetScalarParameterValue(TEXT("Phase"), Phase);
        MID->SetScalarParameterValue(TEXT("WarpY"), WarpY);
        MID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
        Img->SetVisibility(ESlateVisibility::HitTestInvisible);
        return Img;
    }

    /** 邊緣淡出的圖（M_UI_EdgeFade）：FadeL／FadeR 為左右淡出佔寬度的比例，用在捲頭接頸，避免硬切邊。找不到材質退回一般貼圖。 */
    inline UImage* EdgeFadeImage(UWidgetTree* Tree, UObject* Outer, const FName TexKey, FVector2D Size, float FadeL, float FadeR)
    {
        UTexture2D* T = Tex(TexKey);
        UMaterialInstanceDynamic* MID = nullptr;
        UImage* Img = T ? MatImage(Tree, Outer, TEXT("M_UI_EdgeFade"), Size, &MID) : nullptr;
        if (!Img || !MID) return T ? TexImage(Tree, TexKey, Size) : nullptr;
        MID->SetTextureParameterValue(TEXT("FadeTex"), T);
        MID->SetScalarParameterValue(TEXT("FadeL"), FadeL);
        MID->SetScalarParameterValue(TEXT("FadeR"), FadeR);
        return Img;
    }

    /** A04 灰階密度圖驅動的雲帶（M_UI_DensityInk）：形狀由密度圖決定，顏色由材質上，邊緣有雜訊擾動。找不到回傳 nullptr。 */
    inline UImage* DensityInkLayer(UWidgetTree* Tree, UObject* Outer, FVector2D Size, float Repeat, float Speed, float Opacity)
    {
        UTexture2D* T = Tex(TEXT("A_rep_density_v1"));
        UMaterialInstanceDynamic* MID = nullptr;
        UImage* Img = T ? MatImage(Tree, Outer, TEXT("M_UI_DensityInk"), Size, &MID) : nullptr;
        if (!Img || !MID) return nullptr;
        MID->SetTextureParameterValue(TEXT("DensTex"), T);
        MID->SetScalarParameterValue(TEXT("Repeat"), Repeat);
        MID->SetScalarParameterValue(TEXT("Speed"), Speed);
        MID->SetScalarParameterValue(TEXT("Opacity"), Opacity);
        Img->SetVisibility(ESlateVisibility::HitTestInvisible);
        return Img;
    }

    /** 進度條改用 A 風格軌道／填充貼圖（640×28，左右各 0.04 為不伸展的收邊）。找不到貼圖就不動。 */
    inline void StyleProgressBar(UProgressBar* Bar)
    {
        UTexture2D* Track = Tex(TEXT("A_progress_track_v1"));
        UTexture2D* Fill = Tex(TEXT("A_progress_fill_v1"));
        if (!Bar || !Track || !Fill) return;
        auto Make = [](UTexture2D* T)
        {
            FSlateBrush B; B.DrawAs = ESlateBrushDrawType::Box; B.ImageSize = FVector2D(640.f, 28.f);
            B.Margin = FMargin(0.04f, 0.f); B.SetResourceObject(T); return B;
        };
        FProgressBarStyle St = Bar->GetWidgetStyle();
        St.BackgroundImage = Make(Track);
        St.FillImage = Make(Fill);
        Bar->SetWidgetStyle(St);
        Bar->SetFillColorAndOpacity(FLinearColor::White);
    }

    /**
     * 在 CanvasPanel 內、Panel 的同位置同大小加一層「九宮格外框」（B 範本 frame_nine，不擋點擊）。
     * Panel 必須已在 Root 內且用 CanvasPanelSlot 定位。找不到貼圖就什麼都不做。
     */
    inline void AddPanelFrame(UWidgetTree* Tree, UCanvasPanel* Root, UWidget* Panel, const FName Key = TEXT("B_frame_nine_v1"))
    {
        UTexture2D* T = Tex(Key);
        UCanvasPanelSlot* PS = Panel ? Cast<UCanvasPanelSlot>(Panel->Slot) : nullptr;
        if (!T || !Tree || !Root || !PS) return;
        FSlateBrush B;
        B.DrawAs = ESlateBrushDrawType::Box;
        B.Margin = FMargin(0.10f);
        B.ImageSize = FVector2D(256.f, 256.f);
        B.SetResourceObject(T);
        UImage* Img = Tree->ConstructWidget<UImage>();
        Img->SetBrush(B);
        Img->SetVisibility(ESlateVisibility::HitTestInvisible);
        Root->AddChild(Img);
        if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(Img->Slot))
        {
            S->SetAnchors(PS->GetAnchors());
            S->SetPosition(PS->GetPosition());
            S->SetSize(PS->GetSize());
            S->SetAlignment(PS->GetAlignment());
            S->SetZOrder(PS->GetZOrder() + 1);
        }
    }

    /**
     * 把內容包進 Overlay，並在上層疊一張「九宮格外框」（B 範本 frame_nine，不擋點擊）。外框是面板的子元件，
     * 所以面板被 ApplyLayoutRect 重排、滑入滑出、縮放時外框一起動（舊的 AddPanelFrame 只在建立當下抄一次面板的位置，
     * 面板後來被 HUD 版面改位置就跑版，使用者 2027-01-01 截圖指出）。Outset＝外框往面板外擴出的像素（面板有 Padding 時填同值，外框仍貼著面板邊）。
     * 找不到貼圖就原樣回傳 Content。
     */
    inline UWidget* WrapWithFrame(UWidgetTree* Tree, UWidget* Content, float Outset = 0.f, const FName Key = TEXT("B_frame_nine_v1"))
    {
        if (!Tree || !Content) return Content;
        // 第六輪外框零件組可用就走它：角固定、邊只沿長度平鋪，框跟著面板實際大小即時組裝（不再拉伸一張九宮格）；載不到才退回下面的九宮格
        if (Key == FName(TEXT("B_frame_nine_v1")) && UFrameKitBox::KitAvailable())
        {
            UOverlay* Ov = Tree->ConstructWidget<UOverlay>();
            if (UOverlaySlot* CS = Ov->AddChildToOverlay(Content)) { CS->SetHorizontalAlignment(HAlign_Fill); CS->SetVerticalAlignment(VAlign_Fill); }
            UFrameKitBox* Kit = Tree->ConstructWidget<UFrameKitBox>();
            if (UOverlaySlot* FS = Ov->AddChildToOverlay(Kit)) { FS->SetHorizontalAlignment(HAlign_Fill); FS->SetVerticalAlignment(VAlign_Fill); FS->SetPadding(FMargin(-Outset)); }
            return Ov;
        }
        UTexture2D* T = Tex(Key);
        if (!T) return Content;
        UOverlay* Ov = Tree->ConstructWidget<UOverlay>();
        if (UOverlaySlot* CS = Ov->AddChildToOverlay(Content)) { CS->SetHorizontalAlignment(HAlign_Fill); CS->SetVerticalAlignment(VAlign_Fill); }
        FSlateBrush B;
        B.DrawAs = ESlateBrushDrawType::Box;
        B.Margin = FMargin(0.10f);
        B.ImageSize = FVector2D(256.f, 256.f);
        B.SetResourceObject(T);
        UImage* Img = Tree->ConstructWidget<UImage>();
        Img->SetBrush(B);
        Img->SetVisibility(ESlateVisibility::HitTestInvisible);
        if (UOverlaySlot* FS = Ov->AddChildToOverlay(Img)) { FS->SetHorizontalAlignment(HAlign_Fill); FS->SetVerticalAlignment(VAlign_Fill); FS->SetPadding(FMargin(-Outset)); }
        return Ov;
    }

    /** 宋體（思源宋體 TC Medium，OFL 1.1；/Game/UI/Fonts/FF_NotoSerifTC，由 scripts/ui-proc/import_font.py 匯入）。找不到就回傳預設字型。
     *  UFontFace 不能直接丟給 FSlateFontInfo（會整段顯示缺字框），要包成 FCompositeFont。 */
    inline FSlateFontInfo SerifFont(int32 Size, const FSlateFontInfo& Fallback)
    {
        static TSharedPtr<FStandaloneCompositeFont> Composite;
        static bool bTried = false;
        if (!bTried)
        {
            bTried = true;
            if (UFontFace* Face = LoadObject<UFontFace>(nullptr, TEXT("/Game/UI/Fonts/FF_NotoSerifTC.FF_NotoSerifTC")))
            {
                Face->AddToRoot();
                Composite = MakeShared<FStandaloneCompositeFont>();
                FTypefaceEntry& E = Composite->DefaultTypeface.Fonts.Emplace_GetRef(FName(TEXT("Default")));
                E.Font = FFontData(Face);
            }
        }
        if (!Composite.IsValid()) { FSlateFontInfo F = Fallback; F.Size = Size; return F; }   // 取不到字型：仍套用指定字級，不退回預設的 24
        return FSlateFontInfo(Composite, Size);
    }

    /** GPT 示意圖風格的能量按鈕：半透明青綠底、橘色細邊、圓角（程式畫，不用貼圖）。 */
    inline FButtonStyle EnergyButtonStyle()
    {
        auto Mk = [](FLinearColor Fill, FLinearColor Edge)
        {
            FSlateBrush B;
            B.DrawAs = ESlateBrushDrawType::RoundedBox;
            B.TintColor = FSlateColor(Fill);
            B.OutlineSettings.CornerRadii = FVector4(10.f, 10.f, 10.f, 10.f);
            B.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
            B.OutlineSettings.Color = FSlateColor(Edge);
            B.OutlineSettings.Width = 1.5f;
            return B;
        };
        // GPT 的膠囊按鈕（A_button_pill_normal／hover／pressed，256×64）：載得到就用貼圖，否則維持程式畫的圓角框
        auto Pill = [](const TCHAR* Key, FSlateBrush& Out) -> bool
        {
            UTexture2D* T = UiStyle::Tex(Key);
            if (!T) return false;
            Out = FSlateBrush(); Out.DrawAs = ESlateBrushDrawType::Box; Out.ImageSize = FVector2D(256.f, 64.f);
            Out.Margin = FMargin(0.30f, 0.45f); Out.SetResourceObject(T); return true;
        };
        FButtonStyle St;
        St.Normal  = Mk(FLinearColor(0.12f, 0.30f, 0.30f, 0.70f), FLinearColor(0.95f, 0.65f, 0.35f, 0.9f));
        St.Hovered = Mk(FLinearColor(0.16f, 0.40f, 0.38f, 0.85f), FLinearColor(1.00f, 0.80f, 0.50f, 1.0f));
        St.Pressed = Mk(FLinearColor(0.08f, 0.22f, 0.22f, 0.90f), FLinearColor(1.00f, 0.70f, 0.40f, 1.0f));
        St.Disabled= Mk(FLinearColor(0.10f, 0.12f, 0.14f, 0.50f), FLinearColor(0.5f, 0.5f, 0.5f, 0.5f));
        // GPT 代表素材 A07 主按鈕框（2108×450，九宮格 LTRB 300/80/300/80）：載得到就優先用（hover 提亮、pressed 壓暗）
        if (UTexture2D* Prim = UiStyle::Tex(TEXT("A_rep_button_primary_v2")))   // v2：2120×300 細直框，九宮格 LTRB 64/44/64/44，高 72 → q=0.24
        {
            FSlateBrush B; B.DrawAs = ESlateBrushDrawType::Box; B.ImageSize = FVector2D(508.8f, 72.f);
            B.Margin = FMargin(64.f / 2120.f, 44.f / 300.f); B.SetResourceObject(Prim);
            FSlateBrush Hv = B; Hv.TintColor = FSlateColor(FLinearColor(1.25f, 1.15f, 1.05f, 1.f));
            FSlateBrush Pr = B; Pr.TintColor = FSlateColor(FLinearColor(0.75f, 0.70f, 0.75f, 1.f));
            St.SetNormal(B); St.SetHovered(Hv); St.SetPressed(Pr);
        }
        else { FSlateBrush B; if (Pill(TEXT("A_button_pill_normal_v1"), B)) St.SetNormal(B); if (Pill(TEXT("A_button_pill_hover_v1"), B)) St.SetHovered(B); if (Pill(TEXT("A_button_pill_pressed_v1"), B)) St.SetPressed(B); }
        St.NormalPadding = FMargin(0.f);
        St.PressedPadding = FMargin(0.f, 1.f, 0.f, 0.f);
        return St;
    }
    /** 材質版按鈕樣式：Primary＝主按鈕（進入遊戲、確認創建世界），否則副按鈕；找不到材質退回 EnergyButtonStyle() */
    inline FButtonStyle EnergyMatStyle(UObject* Outer, FVector2D Size, bool bPrimary, int32 PrimaryPreset = 5)
    {
        FButtonStyle St = EnergyButtonStyle();
        FSlateBrush N, H, P;
        if (bPrimary)
        {
            if (!EnergyBrush(Outer, Size, PrimaryPreset, N)) return St;
            H = N; H.TintColor = FSlateColor(FLinearColor(1.2f, 1.15f, 1.1f, 1.f));
            P = N; P.TintColor = FSlateColor(FLinearColor(0.75f, 0.7f, 0.75f, 1.f));
        }
        else if (!(EnergyBrush(Outer, Size, 0, N) && EnergyBrush(Outer, Size, 1, H) && EnergyBrush(Outer, Size, 2, P))) return St;
        St.SetNormal(N); St.SetHovered(H); St.SetPressed(P);
        return St;
    }
}
