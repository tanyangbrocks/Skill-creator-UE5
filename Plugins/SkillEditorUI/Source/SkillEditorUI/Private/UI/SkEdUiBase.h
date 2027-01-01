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
	// 橘火按鈕九宮格（/Game/UI/StyleA/Parts/A_R3_confirm_flame_ring；與遊戲端 UiStyle::FlameButtonStyle 同樣的切法）。找不到貼圖回傳 nullptr。
	inline const FSlateBrush* FlameButtonBrush()
	{
		static TUniquePtr<FSlateBrush> Made;
		static bool bTried = false;
		if (!bTried)
		{
			bTried = true;
			if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/StyleA/Parts/A_R3_confirm_flame_ring.A_R3_confirm_flame_ring")))
			{
				Tex->AddToRoot();
				Made = MakeUnique<FSlateBrush>();
				Made->SetResourceObject(Tex);
				Made->DrawAs = ESlateBrushDrawType::Image;   // 整張圖（同遊戲端「確認創建世界」）；九宮格拉伸會把兩端拉成蝴蝶結，使用者 2027-01-01 指出
				Made->ImageSize = FVector2f(static_cast<float>(Tex->GetSizeX()) * 0.5f, static_cast<float>(Tex->GetSizeY()) * 0.5f);
			}
		}
		return Made.Get();
	}
	// 貼圖寬高比（寬／高）；不是貼圖或讀不到時回傳 1
	inline float BrushAspect(const FSlateBrush* B)
	{
		if (B) { if (const UTexture2D* T = Cast<UTexture2D>(B->GetResourceObject())) { if (T->GetSizeY() > 0) { return static_cast<float>(T->GetSizeX()) / static_cast<float>(T->GetSizeY()); } } }
		return 1.f;
	}
	// Style A 零件貼圖（/Game/UI/StyleA/Parts/<Name>，找不到再找 /Game/UI/StyleA/<Name>）。Margin 全 0＝整張圖原樣繪製；否則九宮格（邊界為 0~1 的貼圖比例）。找不到回傳 nullptr。
	inline const FSlateBrush* StylePart(const TCHAR* Name, const FMargin& NineSlice = FMargin(0.f))
	{
		static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
		const FString CacheKey = FString::Printf(TEXT("%s|%.3f,%.3f,%.3f,%.3f"), Name, NineSlice.Left, NineSlice.Top, NineSlice.Right, NineSlice.Bottom);   // 同一張圖不同九宮格邊界要分開快取
		if (const TUniquePtr<FSlateBrush>* F = Cache.Find(CacheKey)) { return F->Get(); }
		TUniquePtr<FSlateBrush> Made;
		UTexture2D* PartTex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/UI/StyleA/Parts/%s.%s"), Name, Name));
		if (!PartTex) { PartTex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/UI/StyleA/%s.%s"), Name, Name)); }   // 底圖、雲霧、按鈕膠囊、輸入框、頁籤列、上下緣筆觸在根目錄（2027-01-01）
		if (UTexture2D* Tex = PartTex)
		{
			Tex->AddToRoot();
			Made = MakeUnique<FSlateBrush>();
			Made->SetResourceObject(Tex);
			Made->ImageSize = FVector2D(256.0, 256.0);   // 九宮格時邊界以貼圖實際像素計算，ImageSize 只影響整張圖的預設大小
			if (NineSlice.Left > 0.f || NineSlice.Top > 0.f || NineSlice.Right > 0.f || NineSlice.Bottom > 0.f)
			{
				Made->DrawAs = ESlateBrushDrawType::Box;
				Made->Margin = NineSlice;
			}
			else
			{
				Made->DrawAs = ESlateBrushDrawType::Image;
			}
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[SkEdUiBase] 載入 Style A 零件失敗：%s"), Name);
		}
		const FSlateBrush* R = Made.Get();
		Cache.Add(CacheKey, MoveTemp(Made));
		return R;
	}
	// 第五輪「原圖分離」素材（A_R5_*，GPT 包 SkillCreator_StyleA_R5_SourceSeparated_v1，未驗收）。貼圖四周有 16px 透明邊，
	// 這裡依 SkEdR5Parts.inc 的可見範圍裁切 UV，回傳的 brush 只含可見部分；OutAspect 是裁切後的寬／高。找不到貼圖回傳 nullptr。
	inline const FSlateBrush* R5Part(const TCHAR* Name, float* OutAspect = nullptr)
	{
		struct FR5Row { const TCHAR* Name; int32 W; int32 H; int32 X0; int32 Y0; int32 X1; int32 Y1; };
		static const FR5Row Rows[] = {
#include "UI/SkEdR5Parts.inc"
		};
		static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
		static TMap<FString, float> Aspects;
		const FString Key(Name);
		if (const TUniquePtr<FSlateBrush>* F = Cache.Find(Key)) { if (OutAspect) { *OutAspect = Aspects.FindRef(Key); } return F->Get(); }
		TUniquePtr<FSlateBrush> Made;
		float Aspect = 1.f;
		for (const FR5Row& R : Rows)
		{
			if (FCString::Strcmp(R.Name, Name) != 0) { continue; }
			if (UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/UI/StyleA/Parts/%s.%s"), Name, Name)))
			{
				Tex->AddToRoot();
				Made = MakeUnique<FSlateBrush>();
				Made->SetResourceObject(Tex);
				Made->DrawAs = ESlateBrushDrawType::Image;
				Made->ImageSize = FVector2D(R.X1 - R.X0, R.Y1 - R.Y0);
				Made->SetUVRegion(FBox2f(FVector2f(static_cast<float>(R.X0) / R.W, static_cast<float>(R.Y0) / R.H), FVector2f(static_cast<float>(R.X1) / R.W, static_cast<float>(R.Y1) / R.H)));
				Aspect = static_cast<float>(R.X1 - R.X0) / static_cast<float>(FMath::Max(1, R.Y1 - R.Y0));
			}
			break;
		}
		if (!Made) { UE_LOG(LogTemp, Warning, TEXT("[SkEdUiBase] 第五輪素材載入失敗：%s"), Name); }
		const FSlateBrush* Out = Made.Get();
		Aspects.Add(Key, Aspect);
		Cache.Add(Key, MoveTemp(Made));
		if (OutAspect) { *OutAspect = Aspect; }
		return Out;
	}
	// 第五輪素材可見範圍的水平切片（Fx0～Fx1 為 0~1，相對可見範圍寬）：頁籤選中件「兩端固定、中段延伸」用三片畫，不用九宮格（九宮格在 UV 裁切下邊界的算法沒驗證過）。
	inline const FSlateBrush* R5PartSlice(const TCHAR* Name, float Fx0, float Fx1)
	{
		static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
		const FString Key = FString::Printf(TEXT("%s|%.3f|%.3f"), Name, Fx0, Fx1);
		if (const TUniquePtr<FSlateBrush>* F = Cache.Find(Key)) { return F->Get(); }
		TUniquePtr<FSlateBrush> Made;
		if (const FSlateBrush* Full = R5Part(Name))
		{
			const FBox2f Uv = Full->GetUVRegion();
			const float W = Uv.Max.X - Uv.Min.X;
			Made = MakeUnique<FSlateBrush>(*Full);
			Made->SetUVRegion(FBox2f(FVector2f(Uv.Min.X + W * Fx0, Uv.Min.Y), FVector2f(Uv.Min.X + W * Fx1, Uv.Max.Y)));
			Made->ImageSize = FVector2D(Full->ImageSize.X * (Fx1 - Fx0), Full->ImageSize.Y);
		}
		const FSlateBrush* Out = Made.Get();
		Cache.Add(Key, MoveTemp(Made));
		return Out;
	}
	// 圖騰 Key（emb:Energy 等）對應的第五輪圖騰名稱（不含 _selected）；沒有對應回傳 nullptr
	inline const TCHAR* R5TotemName(const FString& IconKey)
	{
		static const TMap<FString, const TCHAR*> M = {
			{ TEXT("emb:Energy"), TEXT("A_R5_totem_energy") }, { TEXT("emb:Define"), TEXT("A_R5_totem_definition") }, { TEXT("emb:If"), TEXT("A_R5_totem_if") },
			{ TEXT("emb:Repeat"), TEXT("A_R5_totem_repeat") }, { TEXT("emb:Branch"), TEXT("A_R5_totem_branch") }, { TEXT("emb:Execute"), TEXT("A_R5_totem_execute") },
			{ TEXT("emb:Choice"), TEXT("A_R5_totem_select") }, { TEXT("emb:Require"), TEXT("A_R5_totem_conditions") },
			{ TEXT("act_dash"), TEXT("A_R5_node_dash") } };
		const TCHAR* const* P = M.Find(IconKey);
		return P ? *P : nullptr;
	}
	inline const FSlateBrush* UiBase(const TCHAR* Name)
	{
		static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
		if (const TUniquePtr<FSlateBrush>* F = Cache.Find(Name)) { return F->Get(); }
		TUniquePtr<FSlateBrush> Made;
		// 先查登記表（資料資產）；表裡沒有才退回慣例路徑
		UTexture2D* Tex = nullptr;
		if (const USkEdAssetRegistry* Reg = USkEdAssetRegistry::Get()) { Tex = Reg->ResolveUiBase(FName(Name)); }
		// Style A 底圖（/Game/UI/StyleA/EditorBases，尺寸與舊圖相同、九宮格邊界通用）優先；沒有才退回舊的網頁原型截圖（2027-01-01）
		if (!Tex) { Tex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/UI/StyleA/EditorBases/%s.%s"), Name, Name)); }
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
