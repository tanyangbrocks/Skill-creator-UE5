#include "ExecutionContext.h"
#include "DiagLog.h"

FExecutionContext::FExecutionContext(TArray<FInstruction> InCode)
    : Code(MoveTemp(InCode))
{}

TArray<float>& FExecutionContext::GetOrCreateList(FName Name, bool bGlobal)
{
    auto& Dict = bGlobal ? Globals->Lists : InstanceLists;
    if (TArray<float>* L = Dict.Find(Name)) { SC_EXIT(SpellExit, "FExecutionContext::GetOrCreateList", "TArray_float_L_Dict_Find_Name"); return *L; }
    return Dict.Add(Name);
}

TArray<float>* FExecutionContext::GetList(FName Name, bool bGlobal)
{
    return (bGlobal ? Globals->Lists : InstanceLists).Find(Name);
}
