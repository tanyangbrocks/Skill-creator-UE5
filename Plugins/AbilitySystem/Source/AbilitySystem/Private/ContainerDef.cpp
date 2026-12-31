#include "ContainerDef.h"

const TArray<FContainerDef>& FContainerRegistry::All()
{
    static const TArray<FContainerDef> Table = []()
    {
        TArray<FContainerDef> T;
        auto Add = [&T](const TCHAR* Id, const TCHAR* Name, uint32 Rgb, const TCHAR* Glyph, std::initializer_list<const TCHAR*> Actions)
        {
            FContainerDef D; D.Id = FName(Id); D.Name = Name; D.Rgb = Rgb; D.Glyph = Glyph;
            for (const TCHAR* A : Actions) D.ExclusiveActions.Add(FName(A));
            T.Add(MoveTemp(D));
        };
        // 顏色與字樣沿用面板原本「特殊修飾」各手風琴的設定
        Add(TEXT("technique"),  TEXT("戰技"),   0xC98A4B, TEXT("技"), {});
        Add(TEXT("projectile"), TEXT("投射物"), 0x35D6C4, TEXT("射"), { TEXT("proj_split"), TEXT("proj_wait_hit"), TEXT("proj_rotate"), TEXT("proj_phase"), TEXT("proj_accel") });
        Add(TEXT("zone"),       TEXT("領域"),   0x4FA3E8, TEXT("域"), {});
        Add(TEXT("summon"),     TEXT("召喚物"), 0x8FCB5A, TEXT("召"), {});
        Add(TEXT("mark"),       TEXT("標記"),   0xE06FA0, TEXT("標"), {});
        Add(TEXT("form"),       TEXT("型態"),   0xD9B24A, TEXT("型"), {});
        return T;
    }();
    return Table;
}

const FContainerDef* FContainerRegistry::Find(FName Id)
{
    for (const FContainerDef& D : All()) if (D.Id == Id) return &D;
    return nullptr;
}

FName FContainerRegistry::ContainerOfAction(FName EngineActionId)
{
    for (const FContainerDef& D : All()) if (D.ExclusiveActions.Contains(EngineActionId)) return D.Id;
    return NAME_None;
}
