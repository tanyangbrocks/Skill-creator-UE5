#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GridPos.h"
#include "WorldSnapshot.h"
#include "UNPCPerceptionComponent.generated.h"

class IWorldInterface;

// M-NPC-3: periodically scans the world around the owning NPC and writes
// notable changes into a sibling UNPCMemoryComponent (if present) as World
// category memory events.
//
// IWorldInterface currently has zero concrete implementations anywhere in the
// codebase (AVoxelWorldActor/AEnemyManager don't implement it yet — a
// pre-existing gap, not new tech debt from this work). Until something calls
// SetWorldInterface() with a real adapter, this component is an inert no-op;
// the diffing/description logic (FNPCPerceptionLogic) is fully unit-tested
// independent of that wiring.
//
// Driven by an explicit TickPerception(DeltaTime, OwnerPos) call from the
// owner, not engine TickComponent — matches this project's manual-accumulator
// convention (see SpellRunner) and keeps this component testable without a
// live world. Named TickPerception rather than Tick to avoid hiding
// UActorComponent::Tick(float), which is declared final.
UCLASS(ClassGroup = SkillCreator, meta = (BlueprintSpawnableComponent))
class NPCBRAIN_API UNPCPerceptionComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UNPCPerceptionComponent();

	// Sensing range in 格 (= game units = 1 m; Chebyshev distance, i.e. a cube). Converted to tiles with WorldScale::Units().
	// 2026-12-25: was 8 tiles (50 cm at Grain 16, a pre-Grain number); now 4 格 = 4 m. Set per-species by the spawner.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception")
	float PerceptionRadius = 4.f;

	// How often a perception scan starts. A scan visits every tile in the cube (O(Radius^3)), reading chunk material
	// arrays directly and spread over several frames (see StepScan), so it never stalls a frame.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception")
	float PerceptionIntervalSeconds = 2.f;

	// Dependency injection point — see class comment.
	void SetWorldInterface(IWorldInterface* InWorld) { WorldInterface = InWorld; }

	// M-NPC-4: read the most recent snapshot for prompt assembly.
	const FNPCWorldSnapshot& GetLastSnapshot() const { return LastSnapshot; }

	void TickPerception(float DeltaTime, FGridPos OwnerPos);

private:
	IWorldInterface* WorldInterface = nullptr;
	FNPCWorldSnapshot   LastSnapshot;
	float            TimeAccumulator = 0.f;
	bool             bHasSnapshot = false;

	// Time-sliced scan state
	bool              bScanActive = false;
	FGridPos          ScanOrigin;
	int32             ScanRadiusTiles = 0;
	int32             ScanNextY = 0;
	FNPCWorldSnapshot ScanSnapshot;
	TSet<EMaterialType> ScanMaterials;

	void BeginScan(FGridPos OwnerPos);
	void StepScan();
	void FinishScan();
};
