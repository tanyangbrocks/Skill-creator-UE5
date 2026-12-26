#include "FactionRelation.h"

FFactionRelationRegistry& FFactionRelationRegistry::Get()
{
    static FFactionRelationRegistry Instance;
    return Instance;
}

void FFactionRelationRegistry::SetRelation(FName A, FName B, EFactionRelation Relation)
{
    if (A.IsNone() || B.IsNone()) return;
    Relations.FindOrAdd(A).FindOrAdd(B) = Relation;
    Relations.FindOrAdd(B).FindOrAdd(A) = Relation;
}

TOptional<EFactionRelation> FFactionRelationRegistry::GetRelation(FName A, FName B) const
{
    if (A.IsNone() || B.IsNone()) return TOptional<EFactionRelation>();
    if (const TMap<FName, EFactionRelation>* Row = Relations.Find(A))
        if (const EFactionRelation* R = Row->Find(B)) return *R;
    return TOptional<EFactionRelation>();
}
