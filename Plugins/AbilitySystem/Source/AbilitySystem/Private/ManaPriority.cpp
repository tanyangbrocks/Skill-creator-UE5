#include "ManaPriority.h"

namespace
{
    bool& Loaded() { static bool b = false; return b; }
    TMap<FName, int32>& Table() { static TMap<FName, int32> T; return T; }
    void EnsureLoaded() { if (!Loaded()) { Loaded() = true; FManaPriority::LoadDefaults(); } }
}

void FManaPriority::LoadDefaults()
{
    Loaded() = true;
    // 世界觀相關・之後會調整：18 種 MP 類型（對應見 docs/設定-能量層次.md）；沒列的（技能、職業、超能、概念、尋能、詭道）＝未定
    static const TPair<const TCHAR*, int32> Defaults[] = {
        { TEXT("wu_dao"), 1 }, { TEXT("fa_dao"), 1 },
        { TEXT("xian_dao"), 2 }, { TEXT("yi_dao"), 2 }, { TEXT("hun_dao"), 2 },
        { TEXT("mo_fa"), 2 }, { TEXT("yao_li"), 2 }, { TEXT("shen_sheng"), 2 }, { TEXT("yuan_neng"), 2 },
        { TEXT("ao_shu"), 3 }, { TEXT("xing_neng"), 4 }, { TEXT("shen_li"), 5 } };
    Table().Reset();
    for (const auto& D : Defaults) Table().Add(FName(D.Key), D.Value);
}

int32 FManaPriority::MaxOf(const TArray<FName>& ManaKeys)
{
    int32 Best = 0;
    for (const FName& K : ManaKeys) Best = FMath::Max(Best, Of(K));
    return Best;
}

int32 FManaPriority::Of(FName ManaKey)
{
    if (ManaKey.IsNone()) return 0;
    EnsureLoaded();
    const int32* P = Table().Find(ManaKey);
    return P ? *P : 0;
}
void FManaPriority::Set(FName ManaKey, int32 Priority) { EnsureLoaded(); if (!ManaKey.IsNone()) Table().Add(ManaKey, Priority); }
void FManaPriority::Reset() { Loaded() = true; Table().Reset(); }
