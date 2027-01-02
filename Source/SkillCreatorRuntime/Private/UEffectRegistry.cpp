#include "UEffectRegistry.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectGlobals.h"

const UEffectRegistry* UEffectRegistry::Get()
{
    static TWeakObjectPtr<UEffectRegistry> Cached;
    static bool bTried = false;
    if (!Cached.IsValid() && !bTried)
    {
        bTried = true;   // 找不到就別每次都再找一次
        UEffectRegistry* Loaded = LoadObject<UEffectRegistry>(nullptr, DefaultPath());
        if (Loaded)
        {
            Loaded->AddToRoot();
            Cached = Loaded;
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("[EffectRegistry] 找不到 %s，特效一律不播（跑 scripts/make_effect_registry.py 建立）"), DefaultPath());
        }
    }
    return Cached.Get();
}

UObject* UEffectRegistry::ResolveAsset(FName Id) const
{
    const FEffectEntry* E = Find(Id);
    return E ? E->Asset.LoadSynchronous() : nullptr;
}

UMaterialInterface* UEffectRegistry::ResolveMaterial(FName Id) const
{
    const FEffectEntry* E = Find(Id);
    return E ? E->Material.LoadSynchronous() : nullptr;
}

void UEffectRegistry::Summarize(int32& OutTotal, int32& OutWithAsset) const
{
    OutTotal = Effects.Num();
    OutWithAsset = 0;
    for (const TPair<FName, FEffectEntry>& P : Effects) if (P.Value.HasAsset()) ++OutWithAsset;
}

// Effect.DumpRegistry：列出登記表現況（原名 Effect.Dump 與 UEffectPlayer.cpp 的同名指令、同名靜態變數撞名，2027-01-02 改名）（每個 Id 的形態、批次、有沒有素材、來源），一次看完。固定前綴 [EffectRegistry]。
static FAutoConsoleCommand GEffectRegistryDumpCmd(TEXT("Effect.DumpRegistry"), TEXT("列出特效登記表：Id、形態、批次、是否已有素材"),
    FConsoleCommandDelegate::CreateLambda([]()
    {
        const UEffectRegistry* R = UEffectRegistry::Get();
        if (!R) { UE_LOG(LogTemp, Warning, TEXT("[EffectRegistry] 沒有登記表資產（%s）"), UEffectRegistry::DefaultPath()); return; }
        int32 Total = 0, With = 0;
        R->Summarize(Total, With);
        UE_LOG(LogTemp, Log, TEXT("[EffectRegistry] 共 %d 列，已有素材 %d、缺 %d"), Total, With, Total - With);
        TArray<FName> Ids;
        R->Effects.GetKeys(Ids);
        Ids.Sort(FNameLexicalLess());
        for (const FName& Id : Ids)
        {
            const FEffectEntry& E = R->Effects[Id];
            UE_LOG(LogTemp, Log, TEXT("[EffectRegistry]  %-24s 形態=%d 批次=%d 素材=%s 來源=%d 附著=%d 時間=%.2f 縮放=%.2f"),
                *Id.ToString(), int32(E.Kind), E.Batch, E.HasAsset() ? *E.Asset.ToSoftObjectPath().ToString() : TEXT("無"),
                int32(E.Source), E.bAttachToOwner ? 1 : 0, E.DefaultDuration, E.DefaultScale);
        }
    }));
