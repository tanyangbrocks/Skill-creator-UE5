#include "FactionRelation.h"
#include "DiagLog.h"

FFactionRelationRegistry& FFactionRelationRegistry::Get()
{
    static FFactionRelationRegistry Instance;
    return Instance;
}

void FFactionRelationRegistry::SetRelation(FName A, FName B, EFactionRelation Relation)
{
    if (A.IsNone() || B.IsNone()) { SC_EXIT(CoreExit, "FFactionRelationRegistry::SetRelation", "A_IsNone_B_IsNone"); return; }
    Relations.FindOrAdd(A).FindOrAdd(B) = Relation;
    Relations.FindOrAdd(B).FindOrAdd(A) = Relation;
}

TOptional<EFactionRelation> FFactionRelationRegistry::GetRelation(FName A, FName B) const
{
    if (A.IsNone() || B.IsNone()) { SC_EXIT(CoreExit, "FFactionRelationRegistry::GetRelation", "A_IsNone_B_IsNone"); return TOptional<EFactionRelation>(); }
    if (const TMap<FName, EFactionRelation>* Row = Relations.Find(A))
        if (const EFactionRelation* R = Row->Find(B)) { SC_EXIT(CoreExit, "FFactionRelationRegistry::GetRelation", "const_EFactionRelation_R_Row_Find_B"); return *R; }
    return TOptional<EFactionRelation>();
}
