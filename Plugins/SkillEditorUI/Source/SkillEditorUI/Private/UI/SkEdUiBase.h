// 原型截出的元件底圖（scripts/ui-bases.json → capture-ui-bases.js → import_ui_bases.py → /Game/SkEdUiBases/UIB_*）。
// 九宮格邊界由 SkEdUiBases.inc 提供（邊界 0＝整張圖原樣繪製，如頂冠）。圖是 2x 截的。引擎九宮格邊界以貼圖實際像素計算（不看 ImageSize），所以九宮格圖一律用 0.5 倍縮放繪製（P.ImageHalf／SDPIScaler 0.5），1 個 CSS px 才會對應 1 個 UE 單位。
// 找不到貼圖回傳 nullptr，呼叫端退回舊的程式疊層。
#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "SkEdAssetRegistry.h"
#include "Styling/SlateBrush.h"

namespace SkEdUI
{
	inline const FSlateBrush* UiBase(const TCHAR* Name)
	{
		static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
		if (const TUniquePtr<FSlateBrush>* F = Cache.Find(Name)) { return F->Get(); }
		TUniquePtr<FSlateBrush> Made;
		// 先查登記表（資料資產）；表裡沒有才退回慣例路徑
		UTexture2D* Tex = nullptr;
		if (const USkEdAssetRegistry* Reg = USkEdAssetRegistry::Get()) { Tex = Reg->ResolveUiBase(FName(Name)); }
		if (!Tex) { Tex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/SkEdUiBases/%s.%s"), Name, Name)); }
		if (Tex)
		{
			Tex->AddToRoot();
			Made = MakeUnique<FSlateBrush>();
			Made->SetResourceObject(Tex);
			struct FBaseMargin { const TCHAR* Name; float Px; int32 W; int32 H; };
			static const FBaseMargin Margins[] = {
#include "UI/SkEdUiBases.inc"
			};
			float Px = 40.f;
			// 不用 Tex->GetSizeX()：貼圖非同步編譯完成前它會回傳 32，九宮格邊界會算成 >1 而整張糊掉。大小以清單為準。
			float TexW = 224.f, TexH = 224.f;
			for (const FBaseMargin& M : Margins) { if (FCString::Strcmp(M.Name, Name) == 0) { Px = M.Px; TexW = static_cast<float>(M.W); TexH = static_cast<float>(M.H); break; } }
			Made->ImageSize = FVector2D(TexW, TexH);
			if (Px <= 0.f)
			{
				Made->DrawAs = ESlateBrushDrawType::Image;
			}
			else
			{
				Made->DrawAs = ESlateBrushDrawType::Box;
				Made->Margin = FMargin(Px / TexW, Px / TexH);
			}
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[SkEdUiBase] 載入底圖失敗：%s（跑 scripts/sync-ui-bases.ps1）"), Name);
		}
		const FSlateBrush* R = Made.Get();
		Cache.Add(Name, MoveTemp(Made));
		return R;
	}
}
