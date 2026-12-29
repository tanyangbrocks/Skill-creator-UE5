#pragma once
// 介面換皮素材的查表與小工具（星墨幻能 A／B 風格）。
// 依 docs/plan-asset-registry.md：先查 UGameAssetRegistry 的 UiTextures／UiMaterials（key＝資產名），
// 查不到才退回「/Game/UI/Style{A,B}/Parts」「/Game/VFX」的慣例路徑（登記表還沒建好也不會壞）。
#include "CoreMinimal.h"
#include "UGameAssetRegistry.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Styling/SlateBrush.h"
#include "Components/Image.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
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

    /** 貼圖（透明底）做成 UImage；找不到貼圖回傳 nullptr */
    inline UImage* TexImage(UWidgetTree* Tree, const FName Key, FVector2D Size)
    {
        UTexture2D* T = Tex(Key);
        if (!T || !Tree) return nullptr;
        UImage* Img = Tree->ConstructWidget<UImage>();
        Img->SetBrush(ImageBrush(T, Size));
        return Img;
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
}
