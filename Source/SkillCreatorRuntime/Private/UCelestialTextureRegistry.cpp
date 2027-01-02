#include "UCelestialTextureRegistry.h"
#include "Engine/Texture2D.h"

const UCelestialTextureRegistry* UCelestialTextureRegistry::Get()
{
    static TWeakObjectPtr<UCelestialTextureRegistry> Cached;
    if (!Cached.IsValid())
    {
        Cached = LoadObject<UCelestialTextureRegistry>(nullptr, *DefaultPath());
        if (Cached.IsValid()) Cached->AddToRoot();
    }
    return Cached.Get();
}

UTexture2D* UCelestialTextureRegistry::Resolve(FName Id) const
{
    const TSoftObjectPtr<UTexture2D>* P = Textures.Find(Id);
    return P ? P->LoadSynchronous() : nullptr;
}
