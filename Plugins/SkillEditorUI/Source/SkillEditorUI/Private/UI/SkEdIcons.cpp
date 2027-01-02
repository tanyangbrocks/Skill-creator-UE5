#include "UI/SkEdIcons.h"
#include "DiagLog.h"

#include "SkEdAssetRegistry.h"

#include "Engine/Texture2D.h"
#include "Styling/SlateBrush.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	struct FIconEntry
	{
		const char* Key;
		const char* Asset;
	};
	const FIconEntry GIcons[] =
	{
#include "UI/SkEdIconManifest.inc"
	};
	// key → 筆刷（找不到存 nullptr，避免每幀重找）
	TMap<FString, TUniquePtr<FSlateBrush>>& BrushCache()
	{
		static TMap<FString, TUniquePtr<FSlateBrush>> Cache;
		return Cache;
	}
}

namespace SkEdUI
{
	const FSlateBrush* FindIconBrush(const FString& Key)
	{
		TMap<FString, TUniquePtr<FSlateBrush>>& Cache = BrushCache();
		if (const TUniquePtr<FSlateBrush>* Found = Cache.Find(Key))
		{
			SC_EXIT(SkEdExit, "檔案", "const_TUniquePtr_FSlateBrush_Found_Cache_Find_Key");
			return Found->Get();
		}
		TUniquePtr<FSlateBrush> Made;
		// 先查登記表（資料資產）；表裡沒有才退回慣例路徑
		UTexture2D* RegTex = nullptr;
		if (const USkEdAssetRegistry* Reg = USkEdAssetRegistry::Get()) { RegTex = Reg->ResolveIcon(FName(*Key)); }
		for (const FIconEntry& E : GIcons)
		{
			if (Key == UTF8_TO_TCHAR(E.Key))
			{
				const FString Asset = UTF8_TO_TCHAR(E.Asset);
				UTexture2D* Tex = RegTex ? RegTex : LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/UI/StyleA/EditorIcons/%s.%s"), *Asset, *Asset));   // Style A（橘色發光線條）優先
				if (!Tex) { Tex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/SkEdIcons/%s.%s"), *Asset, *Asset)); }   // 退回舊的白線圖示
				if (!Tex)
				{
					SC_DIAG(SkEdIcons, Warn, TEXT("載入貼圖失敗：key=%s asset=/Game/SkEdIcons/%s（還沒匯入？跑 scripts/import_skill_icons.py）"), *Key, *Asset);
				}
				if (Tex)
				{
					Tex->AddToRoot();   // 筆刷不會替它擋垃圾回收
					Made = MakeUnique<FSlateBrush>();
					Made->SetResourceObject(Tex);
					Made->ImageSize = FVector2D(128.0, 128.0);
					Made->DrawAs = ESlateBrushDrawType::Image;
				}
				SC_EXIT(SkEdExit, "檔案", "Key_UTF8_TO_TCHAR_E_Key");
				break;
			}
		}
		if (!Made.IsValid() && !Cache.Contains(Key))
		{
			static TSet<FString> Warned;
			bool bAlready = false;
			Warned.Add(Key, &bAlready);
			if (!bAlready) { SC_DIAG(SkEdIcons, Detail, TEXT("沒有這個 key 或貼圖：%s"), *Key); }
		}
		const FSlateBrush* Result = Made.Get();
		Cache.Add(Key, MoveTemp(Made));
		return Result;
	}

	FString GlyphFallback(const FString& Key, const FString& Hint)
	{
		if (!Hint.IsEmpty())
		{
			SC_EXIT(SkEdExit, "檔案", "Hint_IsEmpty");
			return Hint.Left(1);
		}
		int32 Colon = INDEX_NONE;
		if (Key.FindLastChar(TEXT(':'), Colon) && Colon + 1 < Key.Len())
		{
			SC_EXIT(SkEdExit, "檔案", "Key_FindLastChar_TEXT_Colon_Colon_1_Key_Len");
			return Key.Mid(Colon + 1, 1).ToUpper();
		}
		return Key.Left(1).ToUpper();
	}
}
