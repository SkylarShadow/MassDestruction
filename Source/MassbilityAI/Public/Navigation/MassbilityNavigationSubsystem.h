#pragma once
#include "Subsystems/WorldSubsystem.h"
#include "Mass/EntityHandle.h"
#include "NavigationData.h"
#include "Navigation/MassNavigationBoundary.h"
#include "Behavior/MassAIFragments.h"
#include "Navigation/MassbilityNavMeshNavigationTrait.h"
#include "MassbilityNavigationSubsystem.generated.h"

struct FMassUnitShapeData;
struct FMassNavigationStats
{
	uint64 Submitted = 0, CacheHits = 0, Failed = 0, Repaths = 0, StaleResults = 0;
	int32 ActiveAgents = 0, Queued = 0, InFlight = 0, CachedPaths = 0;
	double MaxQueueWaitSeconds = 0;
};

/** Game-thread service. Async callbacks publish results only; never access Mass entities. */
UCLASS()
class MASSBILITYAI_API UMassbilityNavigationSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
	virtual void Deinitialize() override;
	void Cancel(FMassEntityHandle Entity);
	void UpdateAgent(FMassEntityHandle Entity, FMassMoveIntentFragment& Intent,
		const UMassbilityNavMeshNavigationTrait* Config, const FMassUnitShapeData& Shape,
		const FTransform& Transform, const FVector& Goal, float Speed, float Dt,
		bool bForced, FVector& OutVelocity, bool bHoldPosition = false, bool bYielding = false);
	void DispatchRequests();
	EMassNavigationBoundaryStatus GetBoundaryStatus(FMassEntityHandle Entity) const;
	FMassLocalNavigationBoundary GetLocalNavigationBoundary(FMassEntityHandle Entity, float QueryRadius);
	/** Validate the final displacement including separation and collision sliding. Forced movement bypasses this. */
	bool ConstrainMovement(FMassEntityHandle Entity, const FVector& Feet, FVector& OutSafeOrigin) const;
	const FMassNavigationStats& GetStats() const { return Stats; }

private:
	friend class FMassNavigationLifecycleTest;
	friend class FMassNavigationScaleTest;
	struct FAgent
	{
		uint32 OwnerSerial = 0, QueryId = 0;
		uint64 Revision = 0;
		bool bQueued = false, bForced = false, bBoundaryActive = false;
		FVector Origin = FVector::ZeroVector, Feet = FVector::ZeroVector, Goal = FVector::ZeroVector;
		FVector RequestedGoal = FVector::ZeroVector, ProjectedGoal = FVector::ZeroVector;
		FVector PathGoal = FVector::ZeroVector;
		FVector ProgressLocation = FVector::ZeroVector;
		double LastRequestTime = -DBL_MAX, QueuedTime = 0, QueryTime = 0, ProgressTime = 0;
		float BestDistance = MAX_flt;
		int32 Corner = 1, StuckRepaths = 0;
		TWeakObjectPtr<const UMassbilityNavMeshNavigationTrait> Config;
		TWeakObjectPtr<const ANavigationData> NavData;
		FNavAgentProperties Properties;
		FSharedConstNavQueryFilter Filter;
		FNavPathSharedPtr Path;
		TArray<FNavigationPortalEdge> WallSegments;
		TArray<FMassNavigationBoundarySegment> VisibleWalls;
		float WallRange = 0;
		FVector WallCenter = FVector::ZeroVector;
		double WallTime = -DBL_MAX;
		double YieldStartTime = -1;
		EMassNavigationFailure Failure = EMassNavigationFailure::None;
	};
	struct FRequest { FMassEntityHandle Entity; uint64 Revision = 0; };
	struct FCacheKey
	{
		FIntVector Start, End;
		const ANavigationData* NavData = nullptr;
		const UNavigationQueryFilter* FilterCDO = nullptr;
		bool operator==(const FCacheKey& Other) const
		{ return Start == Other.Start && End == Other.End && NavData == Other.NavData && FilterCDO == Other.FilterCDO; }
		friend uint32 GetTypeHash(const FCacheKey& K)
		{ return HashCombine(HashCombine(GetTypeHash(K.Start), GetTypeHash(K.End)), HashCombine(PointerHash(K.NavData), PointerHash(K.FilterCDO))); }
	};
	struct FCachedPath { FNavPathSharedPtr Path; double Created = 0; };
	TMap<FMassEntityHandle, FAgent> Agents;
	TArray<FRequest> Queue;
	int32 QueueHead = 0;
	TMap<FCacheKey, FCachedPath> Cache;
	uint64 NextRevision = 0, LastDispatchFrame = MAX_uint64;
	FMassNavigationStats Stats;
	bool bLoggedRuntimeAgentConfig = false;
	bool bLoggedRuntimeAgentMismatch = false;
	bool bLoggedSupportedAgents = false;
	void Enqueue(FMassEntityHandle Entity, FAgent& Agent, double Now);
	void OnPathResult(uint32 QueryId, ENavigationQueryResult::Type Result, FNavPathSharedPtr Path,
		FMassEntityHandle Entity, uint64 Revision, FCacheKey Key);
	bool Prepare(FAgent& Agent);
	bool AttachPath(FAgent& Agent, const FNavPathSharedPtr& Path);
	FCacheKey MakeKey(const FAgent& Agent) const;
	static bool SegmentClear(const FAgent& Agent, const FVector& Start, const FVector& End);
	static bool UsablePath(const FNavPathSharedPtr& Path);
};
