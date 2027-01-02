#include "DecorationRegistry.h"
#include "DiagLog.h"

TArray<FDecorationDef> FDecorationRegistry::Defs;
bool FDecorationRegistry::bInitialized = false;

// ============================================================
// DECO-1：初始裝飾登錄
// 新增裝飾物件 SOP：
//   1. 在 UE Editor 匯入 FBX 到 /Game/Decorations/SM_YourProp（一次性）
//   2. 在此函式加一行 Register({...})
//   3. Build（.cpp 改，可 Live Coding）
// ============================================================

void FDecorationRegistry::Initialize()
{
    if (bInitialized) { SC_EXIT(VoxelExit, "FDecorationRegistry::Initialize", "bInitialized"); return; }
    bInitialized = true;
    Defs.Empty();

    // ── 小石頭（草地 / 乾土）────────────────────────────────────────────
    {
        FDecorationDef D;
        D.PropId = "Rock_Small";
        D.DebrisMaterial = EMaterialType::Stone_Cobble;
        D.DebrisFill     = 0.6f;
        D.MeshPath = FSoftObjectPath(TEXT("/Game/Decorations/SM_Rock_Small.SM_Rock_Small"));
        D.ValidSurfaces.Add(EMaterialType::Grass);
        D.ValidSurfaces.Add(EMaterialType::Dirt_Dry);
        D.Density      = 0.04f;
        D.ScaleRange   = FVector2D(0.8f, 1.4f);
        D.MaxSlopeDeg  = 30.f;
        Register(D);
    }

    // ── 蘑菇（草地）──────────────────────────────────────────────────────
    {
        FDecorationDef D;
        D.PropId = "Mushroom_Red";
        D.DebrisMaterial = EMaterialType::Moss;
        D.DebrisFill     = 0.35f;
        D.MeshPath = FSoftObjectPath(TEXT("/Game/Decorations/SM_Mushroom_Red.SM_Mushroom_Red"));
        D.ValidSurfaces.Add(EMaterialType::Grass);
        D.Density      = 0.02f;
        D.ScaleRange   = FVector2D(0.6f, 1.2f);
        D.MaxSlopeDeg  = 15.f;
        Register(D);
    }

    // ── 仙人掌（沙地）────────────────────────────────────────────────────
    {
        FDecorationDef D;
        D.PropId = "Cactus";
        D.DebrisMaterial = EMaterialType::Leaves;
        D.DebrisFill     = 0.45f;
        D.MeshPath = FSoftObjectPath(TEXT("/Game/Decorations/SM_Cactus.SM_Cactus"));
        D.ValidSurfaces.Add(EMaterialType::Sand);
        D.Density      = 0.06f;
        D.ScaleRange   = FVector2D(1.0f, 1.8f);
        D.MaxSlopeDeg  = 10.f;
        Register(D);
    }

    // ── 魔法水晶（石頭地表）──────────────────────────────────────────────
    {
        FDecorationDef D;
        D.PropId = "Crystal_Blue";
        D.DebrisMaterial = EMaterialType::Crystal;
        D.DebrisFill     = 0.4f;
        D.MeshPath = FSoftObjectPath(TEXT("/Game/Decorations/SM_Crystal_Blue.SM_Crystal_Blue"));
        D.ValidSurfaces.Add(EMaterialType::Stone_Cobble);
        D.Density      = 0.015f;
        D.ScaleRange   = FVector2D(0.5f, 1.5f);
        D.MaxSlopeDeg  = 45.f;
        Register(D);
    }

    // ── 雜草（只由元素反應「紮根」在執行期放置；Density＝0＝不會自動生成）──────────
    // 資產 /Game/Decorations/SM_Weed_Grass 還沒有（要匯入）；沒有資產時靜默略過，不影響其他裝飾。
    {
        FDecorationDef D;
        D.PropId = "Weed_Grass";
        D.DebrisMaterial = EMaterialType::Leaves;
        D.DebrisFill     = 0.2f;
        D.MeshPath = FSoftObjectPath(TEXT("/Game/Decorations/SM_Weed_Grass.SM_Weed_Grass"));
        D.ValidSurfaces.Add(EMaterialType::Grass);
        D.Density      = 0.f;
        D.ScaleRange   = FVector2D(0.7f, 1.3f);
        D.MaxSlopeDeg  = 90.f;
        Register(D);
    }
}

void FDecorationRegistry::Register(const FDecorationDef& Def)
{
    Defs.Add(Def);
}

const TArray<FDecorationDef>& FDecorationRegistry::GetAll()
{
    return Defs;
}
