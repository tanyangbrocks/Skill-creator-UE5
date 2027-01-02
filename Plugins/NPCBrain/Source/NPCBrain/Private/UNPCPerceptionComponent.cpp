#include "UNPCPerceptionComponent.h"
#include "DiagLog.h"
#include "UNPCMemoryComponent.h"
#include "NPCMemoryTypes.h"
#include "IWorldInterface.h"
#include "ICreature.h"
#include "WorldScale.h"

UNPCPerceptionComponent::UNPCPerceptionComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // manually driven, see Tick()
}

void UNPCPerceptionComponent::TickPerception(float DeltaTime, FGridPos OwnerPos)
{
	if (!WorldInterface) { SC_EXIT(NpcExit, "UNPCPerceptionComponent::TickPerception", "WorldInterface"); return; }

	if (bScanActive)
	{
		StepScan();
		SC_EXIT(NpcExit, "UNPCPerceptionComponent::TickPerception", "bScanActive");
		return;
	}

	TimeAccumulator += DeltaTime;
	if (TimeAccumulator < PerceptionIntervalSeconds) { SC_EXIT(NpcExit, "UNPCPerceptionComponent::TickPerception", "TimeAccumulator_PerceptionIntervalSeconds"); return; }
	TimeAccumulator = 0.f;

	BeginScan(OwnerPos);
	StepScan();
}

void UNPCPerceptionComponent::BeginScan(FGridPos OwnerPos)
{
	ScanOrigin      = OwnerPos;
	ScanRadiusTiles = FMath::Max(1, WorldScale::UnitsI(PerceptionRadius));
	ScanNextY       = OwnerPos.Y - ScanRadiusTiles;
	ScanSnapshot    = FNPCWorldSnapshot();
	ScanMaterials.Reset();

	for (ICreature* C : WorldInterface->GetEntitiesNear(OwnerPos, (float)ScanRadiusTiles))
	{
		if (C && C->IsAlive())
			ScanSnapshot.NearbyCreatureIds.Add(C->GetCreatureId());
	}
	bScanActive = true;
}

// 每次呼叫掃幾層水平切片（約 50 萬格），整個立方體分成數幀掃完；Chebyshev 距離＝方盒。
void UNPCPerceptionComponent::StepScan()
{
	const int32 Side         = 2 * ScanRadiusTiles + 1;
	const int32 LayersPerRun = FMath::Max(1, 500000 / (Side * Side));
	const int32 LastY        = ScanOrigin.Y + ScanRadiusTiles;
	const int32 Y1           = FMath::Min(ScanNextY + LayersPerRun - 1, LastY);

	WorldInterface->CollectMaterialsInBox(
		FGridPos(ScanOrigin.X - ScanRadiusTiles, ScanNextY, ScanOrigin.Z - ScanRadiusTiles),
		FGridPos(ScanOrigin.X + ScanRadiusTiles, Y1,        ScanOrigin.Z + ScanRadiusTiles),
		ScanMaterials);

	ScanNextY = Y1 + 1;
	if (ScanNextY > LastY) FinishScan();
}

void UNPCPerceptionComponent::FinishScan()
{
	bScanActive = false;
	FNPCWorldSnapshot Current = MoveTemp(ScanSnapshot);
	for (EMaterialType Mat : ScanMaterials)
		if (FNPCPerceptionLogic::IsHazardMaterial(Mat))
			Current.HazardMaterials.AddUnique(Mat);

	if (bHasSnapshot)
	{
		const TArray<FString> Changes = FNPCPerceptionLogic::DescribeChanges(LastSnapshot, Current);
		if (Changes.Num() > 0)
		{
			UNPCMemoryComponent* Memory = GetOwner()
				? GetOwner()->FindComponentByClass<UNPCMemoryComponent>()
				: nullptr;
			if (Memory)
			{
				for (const FString& Desc : Changes)
					Memory->AddMemoryEvent(ENPCMemoryCategory::World, Desc);
			}
		}
	}

	LastSnapshot  = MoveTemp(Current);
	bHasSnapshot  = true;
}
