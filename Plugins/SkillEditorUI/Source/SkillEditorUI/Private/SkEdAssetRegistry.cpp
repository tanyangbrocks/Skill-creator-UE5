#include "SkEdAssetRegistry.h"
#include "UObject/UObjectGlobals.h"
#include "DiagLog.h"

const USkEdAssetRegistry* USkEdAssetRegistry::Get()
{
	static TWeakObjectPtr<USkEdAssetRegistry> Cached;
	static bool bTried = false;
	if (!Cached.IsValid() && !bTried)
	{
		bTried = true;   // 找不到就別每次都再找一次
		USkEdAssetRegistry* Loaded = LoadObject<USkEdAssetRegistry>(nullptr, DefaultPath());
		if (Loaded)
		{
			Loaded->AddToRoot();   // 不讓垃圾回收收掉
			Cached = Loaded;
		}
		else
		{
			SC_DIAG(SkEdAssetRegistry, Warn, TEXT("找不到 %s，改用慣例路徑（跑 scripts/make_skedit_registry.py 建立）"), DefaultPath());
		}
	}
	return Cached.Get();
}

UTexture2D* USkEdAssetRegistry::ResolveIcon(FName Key) const
{
	const TSoftObjectPtr<UTexture2D>* P = Icons.Find(Key);
	return P ? P->LoadSynchronous() : nullptr;
}

UTexture2D* USkEdAssetRegistry::ResolveUiBase(FName Name) const
{
	const TSoftObjectPtr<UTexture2D>* P = UiBases.Find(Name);
	return P ? P->LoadSynchronous() : nullptr;
}
