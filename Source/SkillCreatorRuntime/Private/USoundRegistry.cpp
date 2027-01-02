#include "USoundRegistry.h"
#include "UObject/UObjectGlobals.h"
#include "DiagLog.h"

const USoundRegistry* USoundRegistry::Get()
{
    static TWeakObjectPtr<USoundRegistry> Cached;
    static bool bTried = false;
    if (!Cached.IsValid() && !bTried)
    {
        bTried = true;   // 找不到就別每次都再找一次
        USoundRegistry* Loaded = LoadObject<USoundRegistry>(nullptr, DefaultPath());
        if (Loaded)
        {
            Loaded->AddToRoot();
            Cached = Loaded;
        }
        else
        {
            SC_DIAG(Audio, Warn, TEXT("找不到 %s，音訊全部靜音（跑 scripts/make_sound_registry.py 建立）"), DefaultPath());
        }
    }
    return Cached.Get();
}
