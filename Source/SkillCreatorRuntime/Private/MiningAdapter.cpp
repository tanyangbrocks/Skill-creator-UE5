#include "MiningAdapter.h"
#include "DiagLog.h"
#include "UInventoryComponent.h"
#include "ItemRegistry.h"
#include "MaterialRegistry.h"
#include "TileWorld3D.h"
#include "PlacedObjectRegistry.h"
#include "PlacedUnit.h"
#include "WorldScale.h"
#include "ASkillCreatorCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include <utility>

DEFINE_LOG_CATEGORY_STATIC(LogMining, Log, All);

static TAutoConsoleVariable<float> CVarMiningSpeedScale(TEXT("Mining.SpeedScale"), 1.0f,
    TEXT("採掘整體速度倍率（1＝正常；2＝快一倍；測手感用）"), ECVF_Default);

float MiningAdapter::GlobalSpeedScale() { return FMath::Max(0.05f, CVarMiningSpeedScale.GetValueOnGameThread()); }

Mining::ShapeKind MiningAdapter::KindOf(EPlacementShape S)
{
    switch (S)
    {
    case EPlacementShape::Single:   return Mining::ShapeKind::Single;
    case EPlacementShape::Sphere:   return Mining::ShapeKind::Sphere;
    case EPlacementShape::Cylinder: return Mining::ShapeKind::Cylinder;
    case EPlacementShape::Flat:     return Mining::ShapeKind::Flat;
    default:                        return Mining::ShapeKind::Cube;
    }
}

// 材質名稱（EMaterialType 的值名稱，例：Leaves）；查表用，快取
static const std::string& MatName(EMaterialType M)
{
    static TArray<std::string> Cache;
    if (Cache.Num() == 0)
    {
        const UEnum* E = StaticEnum<EMaterialType>();
        Cache.SetNum(256);
        for (int32 i = 0; i < 256; ++i)
            if (E) { const FString N = E->GetNameStringByValue(i); if (!N.IsEmpty()) Cache[i] = std::string(TCHAR_TO_UTF8(*N)); }
    }
    return Cache[static_cast<int32>(M) & 0xFF];
}

bool MiningAdapter::Evaluate(FTileWorld3D* TW, FPlacedObjectRegistry* Reg, const FIntVector& Center, EPlacementShape Shape, float SizeUnits,
                             bool bPerfectRemove, const UInventoryComponent* Inv, float SpeedMul, FMineEval& Out)
{
    Out = FMineEval();
    if (!TW) { SC_EXIT(RuntimeExit, "MiningAdapter::Evaluate", "TW"); return false; }
    const EMaterialType CenterMat = TW->GetTile(Center.X, Center.Y, Center.Z);
    if (CenterMat == EMaterialType::Air) { SC_EXIT(RuntimeExit, "MiningAdapter::Evaluate", "CenterMat_EMaterialType_Air"); return false; }

    // 工具與採集力
    float PickP = 0.f, AxeP = 0.f, DrillP = 0.f;
    Mining::FToolInfo Tl;
    if (Inv)
    {
        Inv->GetActiveHarvestPowers(PickP, AxeP, DrillP);
        Tl = Inv->GetActiveMiningTool();
    }

    // 要處理的格子：完美移除整個放置物，或形狀內的格子
    TArray<FIntVector> Cells;
    FPlacedUnit* Unit = (bPerfectRemove && Reg) ? Reg->FindAtTile(Center) : nullptr;
    if (Unit)
    {
        Out.PerfectUnitId = Unit->PlacedUnitId;
        Cells = Unit->Tiles.Array();
        Out.Kind = Mining::ShapeKind::Cube;
    }
    else
    {
        Cells.Add(Center);
        for (const FIntVector& Off : FPlacementShape::GetAlignedOffsets(Shape, SizeUnits, Center))
            if (Off != FIntVector::ZeroValue) Cells.Add(Center + Off);
        Out.Kind = KindOf(Shape);
    }

    // 形狀範圍（含空氣格；色塊用）
    FIntVector Lo = Center, Hi = Center;
    std::vector<Mining::FCell> Vec;
    Vec.reserve(static_cast<size_t>(Cells.Num()));
    Out.Tiles.Add(FGridPos(Center.X, Center.Y, Center.Z));
    for (const FIntVector& P : Cells)
    {
        Lo = FIntVector(FMath::Min(Lo.X, P.X), FMath::Min(Lo.Y, P.Y), FMath::Min(Lo.Z, P.Z));
        Hi = FIntVector(FMath::Max(Hi.X, P.X), FMath::Max(Hi.Y, P.Y), FMath::Max(Hi.Z, P.Z));
        const EMaterialType M = TW->GetTile(P.X, P.Y, P.Z);
        if (M == EMaterialType::Air) { SC_EXIT(RuntimeExit, "MiningAdapter::Evaluate", "M_EMaterialType_Air"); continue; }
        if (P != Center) Out.Tiles.Add(FGridPos(P.X, P.Y, P.Z));
        const FMaterialData& D = FMaterialRegistry::Get(M);
        if (!D.bIsMineable && P != Center) { SC_EXIT(RuntimeExit, "MiningAdapter::Evaluate", "D_bIsMineable_P_Center"); continue; }
        Mining::FCell C;
        C.Mat = MatName(M);
        C.C = static_cast<Mining::Cat>(FMath::Clamp(static_cast<int32>(FMaterialRegistry::GetCategory(M)), 0, static_cast<int32>(Mining::Cat::Count) - 1));
        C.Hardness = TW->GetEffectiveHardness(P.X, P.Y, P.Z, D);   // 含臨時覆蓋（蝕金、凍土等）
        C.bHarvestable = D.bIsMineable && FMaterialRegistry::CanHarvest(M, PickP, AxeP, DrillP);
        if (!C.bHarvestable && Out.BlockedMatName.IsEmpty()) Out.BlockedMatName = UTF8_TO_TCHAR(C.Mat.c_str());
        Vec.push_back(std::move(C));
    }
    Out.MinCell = Lo; Out.MaxCell = Hi;
    const float G = static_cast<float>(WorldScale::GrainCurrent);
    Out.R = Mining::Evaluate(Vec, Tl, G * G * G, SpeedMul * GlobalSpeedScale());
    Out.bValid = Vec.size() > 0;
    return Out.bValid;
}

// ── Mining.Dump：列出玩家現在準心對準的目標的採掘資料（固定前綴 [Mining]）──
static FAutoConsoleCommandWithWorldAndArgs GMiningDumpCmd(TEXT("Mining.Dump"), TEXT("列出準心目標的採掘時間、工具效率、匹配係數、採集力是否足夠"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
    {
        ASkillCreatorCharacter* P = W ? Cast<ASkillCreatorCharacter>(UGameplayStatics::GetPlayerPawn(W, 0)) : nullptr;
        if (!P) { SC_EXIT(RuntimeExit, "MiningAdapter::Evaluate", "P"); UE_LOG(LogMining, Log, TEXT("[Mining] 找不到玩家")); return; }
        P->DumpMiningTarget();
    }));
