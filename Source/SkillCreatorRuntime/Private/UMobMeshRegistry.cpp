#include "UMobMeshRegistry.h"
#include "DiagLog.h"
#include "UObject/StrongObjectPtr.h"

UDataTable* FMobMeshRegistry::GetTable()
{
    // 必須是強參照：LoadObject 回傳的物件沒有 UPROPERTY／Root 持有時，一輪 GC 就會被回收，
    // 靜態裸指標變懸空，下次 FindRow 就 access violation（2026-12-27 打包後敵人生成時崩潰）。
    static TStrongObjectPtr<UDataTable> Table;
    if (!Table.IsValid())
    {
        Table.Reset(LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_MobMeshRegistry.DT_MobMeshRegistry")));
    }
    return Table.Get();
}

FMobMeshResolved FMobMeshRegistry::Find(FName Key)
{
    FMobMeshResolved Out;
    UDataTable* Table = GetTable();
    if (!Table) { SC_EXIT(RuntimeExit, "FMobMeshRegistry::Find", "Table"); return Out; }

    const FMobMeshEntry* Row = Table->FindRow<FMobMeshEntry>(Key, TEXT("FMobMeshRegistry::Find"));
    if (!Row) { SC_EXIT(RuntimeExit, "FMobMeshRegistry::Find", "Row"); return Out; }

    Out.Mesh        = Row->Mesh.LoadSynchronous();
    Out.Material    = Row->Material.LoadSynchronous();
    Out.AnimBPClass = Row->AnimBPClass.LoadSynchronous();
    return Out;
}
