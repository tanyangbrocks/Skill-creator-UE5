#include "ManaPriority.h"

namespace
{
    TMap<FName, int32>& Table() { static TMap<FName, int32> T; return T; }
}

int32 FManaPriority::Of(FName ManaKey)
{
    if (ManaKey.IsNone()) return 0;
    const int32* P = Table().Find(ManaKey);
    return P ? *P : 0;
}
void FManaPriority::Set(FName ManaKey, int32 Priority) { if (!ManaKey.IsNone()) Table().Add(ManaKey, Priority); }
void FManaPriority::Reset() { Table().Reset(); }
