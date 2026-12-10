#include "Navigation/MassbilityNavigationSubsystem.h"
#include "Navigation/MassbilityNavigationSettings.h"
#include "Shape/MassUnitShapeFragments.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshPath.h"
#include "NavMesh/RecastNavMesh.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Logging/LogMacros.h"

DEFINE_LOG_CATEGORY_STATIC(LogMassbilityNavigation, Log, All);

bool UMassbilityNavigationSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
	return Type == EWorldType::Game || Type == EWorldType::PIE;
}

void UMassbilityNavigationSubsystem::Deinitialize()
{
	if (auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
		for (const auto& Pair : Agents) if (Pair.Value.QueryId) Nav->AbortAsyncFindPathRequest(Pair.Value.QueryId);
	Agents.Reset(); Queue.Reset(); Cache.Reset(); QueueHead = 0; Stats = {}; bLoggedRuntimeAgentConfig = false; bLoggedRuntimeAgentMismatch = false; bLoggedSupportedAgents = false;
	Super::Deinitialize();
}

void UMassbilityNavigationSubsystem::Cancel(FMassEntityHandle Entity)
{
	if (const FAgent* Agent = Agents.Find(Entity))
	{
		if (Agent->QueryId)
		{
			if (auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld())) Nav->AbortAsyncFindPathRequest(Agent->QueryId);
			Stats.InFlight = FMath::Max(0, Stats.InFlight - 1);
		}
		if (Agent->bQueued) Stats.Queued = FMath::Max(0, Stats.Queued - 1);
		Agents.Remove(Entity);
	}
	Stats.ActiveAgents = Agents.Num();
}

bool UMassbilityNavigationSubsystem::UsablePath(const FNavPathSharedPtr& Path)
{
	return Path.IsValid() && Path->IsValid() && !Path->IsPartial();
}

bool UMassbilityNavigationSubsystem::SegmentClear(const FAgent& Agent, const FVector& Start, const FVector& End)
{
	const ARecastNavMesh* Data = Cast<ARecastNavMesh>(Agent.NavData.Get());
	if (!Data) return false;
	FVector Hit;
	ARecastNavMesh::FRaycastResult Result;
	const bool bHit = ARecastNavMesh::NavMeshRaycast(Data, Start, End, Hit, Agent.Filter, nullptr, Result);
	// Recast can report a hit at t ~= 1 for a segment ending exactly on an edge.
	// Permit only a millimeter of endpoint error; real obstacles still reject the segment.
	if (bHit && FVector::DistSquared2D(Hit, End) > .01f) return false;
	if (Result.bIsRaycastEndInCorridor) return true;
	// A point on a shared polygon edge can project onto the neighboring polygon although
	// the ray reaches it unobstructed. Check the actual last traversed polygon, including
	// height, rather than treating that polygon-ID mismatch as an obstacle or ignoring floors.
	FVector OnPoly;
	return Data->GetClosestPointOnPoly(Result.GetLastNodeRef(), End, OnPoly)
		&& FVector::DistSquared2D(OnPoly, End) <= 1.f
		&& FMath::Abs(OnPoly.Z - End.Z) <= FMath::Max(20.f, Data->GetCellHeight(ENavigationDataResolution::Default) * 2.f);
}

void UMassbilityNavigationSubsystem::Enqueue(FMassEntityHandle Entity, FAgent& Agent, double Now)
{
	if (Agent.bQueued || Agent.QueryId) return;
	Agent.Revision = ++NextRevision;
	Agent.bQueued = true;
	Agent.QueuedTime = Now;
	Agent.LastRequestTime = Now;
	Queue.Add({Entity, Agent.Revision});
	++Stats.Queued;
}

bool UMassbilityNavigationSubsystem::Prepare(FAgent& Agent)
{
	const auto* Config = Agent.Config.Get();
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav || !Config) { Agent.Failure = EMassNavigationFailure::NoNavigationData; return false; }
	if (!bLoggedSupportedAgents)
	{
		bLoggedSupportedAgents = true;
		const TArray<FNavDataConfig>& SupportedAgents = Nav->GetSupportedAgents();
		for (int32 Index = 0; Index < SupportedAgents.Num(); ++Index)
		{
			const FNavDataConfig& Supported = SupportedAgents[Index];
			UE_LOG(LogMassbilityNavigation, Log,
				TEXT("Supported Agent[%d]: Radius=%.1f Height=%.1f"),
				Index, Supported.AgentRadius, Supported.AgentHeight);
		}
	}
	if (Config->SupportedAgentIndex >= 0)
	{
		if (!Nav->GetSupportedAgents().IsValidIndex(Config->SupportedAgentIndex))
		{ Agent.Failure = EMassNavigationFailure::InvalidConfiguration; return false; }
		const FNavDataConfig& Selected = Nav->GetSupportedAgents()[Config->SupportedAgentIndex];
		if (Selected.AgentRadius + .1f < Agent.Properties.AgentRadius || Selected.AgentHeight + .1f < Agent.Properties.AgentHeight)
		{ Agent.Failure = EMassNavigationFailure::InvalidConfiguration; return false; }
		Agent.Properties = Selected;
	}
	const ANavigationData* Data = Nav->GetNavDataForProps(Agent.Properties, Agent.Feet);
	if (!Data || !Data->IsA<ARecastNavMesh>()) { Agent.Failure = EMassNavigationFailure::NoNavigationData; return false; }
	if (!bLoggedRuntimeAgentConfig)
	{
		bLoggedRuntimeAgentConfig = true;
		UE_LOG(LogMassbilityNavigation, Log,
			TEXT("Runtime NavData: %s Radius=%.1f Height=%.1f; Mass Shape Radius=%.1f Height=%.1f"),
			*Data->GetName(), Data->GetConfig().AgentRadius, Data->GetConfig().AgentHeight,
			Agent.Properties.AgentRadius, Agent.Properties.AgentHeight);
	}
	// GetNavDataForProps may return a nearest match; never navigate a large capsule through a smaller mesh.
	if (Data->GetConfig().AgentRadius + .1f < Agent.Properties.AgentRadius
		|| Data->GetConfig().AgentHeight + .1f < Agent.Properties.AgentHeight)
	{
		Agent.Failure = EMassNavigationFailure::InvalidConfiguration;
		if (!bLoggedRuntimeAgentMismatch)
		{
			bLoggedRuntimeAgentMismatch = true;
			UE_LOG(LogMassbilityNavigation, Warning,
				TEXT("NavData %s agent radius=%.1f height=%.1f is smaller than Mass shape radius=%.1f height=%.1f. Set Project Settings > Navigation System > Supported Agents to at least the Mass shape size, then rebuild navigation."),
				*Data->GetName(), Data->GetConfig().AgentRadius, Data->GetConfig().AgentHeight,
				Agent.Properties.AgentRadius, Agent.Properties.AgentHeight);
		}
		return false;
	}
	Agent.NavData = Data;
	Agent.Filter = Data->GetQueryFilter(Config->QueryFilter);
	FNavLocation Start, End;
	if (!Data->ProjectPoint(Agent.Feet, Start, Config->ProjectionExtent, Agent.Filter)
		|| !Data->ProjectPoint(Agent.Goal, End, Config->ProjectionExtent, Agent.Filter))
	{ Agent.Failure = EMassNavigationFailure::ProjectionFailed; return false; }
	// A large projection box must not silently teleport the start through a wall or to another floor.
	if (FVector::DistSquared2D(Start.Location, Agent.Feet) > FMath::Square(5.f)
		|| FMath::Abs(Start.Location.Z - Agent.Feet.Z) > 50.f)
	{ Agent.Failure = EMassNavigationFailure::ProjectionFailed; return false; }
	Agent.RequestedGoal = Agent.Goal;
	Agent.ProjectedGoal = End.Location;
	return true;
}

UMassbilityNavigationSubsystem::FCacheKey UMassbilityNavigationSubsystem::MakeKey(const FAgent& Agent) const
{
	const double Cell = FMath::Max(1.f, GetDefault<UMassbilityNavigationSettings>()->CacheCellSize);
	const auto Quantize = [Cell](const FVector& P) { return FIntVector(FMath::FloorToInt(P.X / Cell), FMath::FloorToInt(P.Y / Cell), FMath::FloorToInt(P.Z / Cell)); };
	const auto* Config = Agent.Config.Get();
	return { Quantize(Agent.Feet), Quantize(Agent.ProjectedGoal), Agent.NavData.Get(),
		Config && Config->QueryFilter ? Config->QueryFilter.GetDefaultObject() : nullptr };
}

bool UMassbilityNavigationSubsystem::AttachPath(FAgent& Agent, const FNavPathSharedPtr& Path)
{
	if (!UsablePath(Path)) return false;
	const auto& Points = Path->GetPathPoints();
	if (!SegmentClear(Agent, Agent.Feet, Points[1].Location)
		|| !SegmentClear(Agent, Points.Last().Location, Agent.ProjectedGoal)) return false;
	Agent.Path = Path;
	Agent.WallTime = -DBL_MAX;
	Agent.PathGoal = Agent.ProjectedGoal;
	Agent.Corner = 1;
	Agent.BestDistance = MAX_flt;
	Agent.ProgressLocation = Agent.Feet;
	Agent.ProgressTime = GetWorld()->GetTimeSeconds();
	return true;
}

void UMassbilityNavigationSubsystem::OnPathResult(uint32 QueryId, ENavigationQueryResult::Type Result,
	FNavPathSharedPtr Path, FMassEntityHandle Entity, uint64 Revision, FCacheKey Key)
{
	check(IsInGameThread());
	FAgent* Agent = Agents.Find(Entity);
	if (!Agent || Agent->Revision != Revision || Agent->QueryId != QueryId)
	{ ++Stats.StaleResults; return; }
	Agent->QueryId = 0;
	Stats.InFlight = FMath::Max(0, Stats.InFlight - 1);
	if (Result != ENavigationQueryResult::Success || !UsablePath(Path))
	{ Agent->Failure = EMassNavigationFailure::Unreachable; return; }
	Path->EnableRecalculationOnInvalidation(false); // All repaths go through our budget.
	for (const auto& Point : Path->GetPathPoints())
		if (FNavMeshNodeFlags(Point.Flags).IsNavLink())
		{ Agent->Failure = EMassNavigationFailure::UnsupportedLink; return; }
	if (auto* MeshPath = Path->CastPath<FNavMeshPath>()) MeshPath->OffsetFromCorners(5.f);
	// Movement may have advanced while this async request was running. Requeue instead of cutting across geometry.
	if (!AttachPath(*Agent, Path))
	{
		Agent->Path.Reset();
		// UpdateAgent retries after the normal interval. A bad join must not create an
		// unbounded callback -> query loop that bypasses throttling and stuck detection.
		const auto* Config = Agent->Config.Get();
		if (!Config || ++Agent->StuckRepaths > Config->MaxStuckRepaths)
		{ Agent->Failure = EMassNavigationFailure::Stuck; }
		return;
	}
	const auto* Settings = GetDefault<UMassbilityNavigationSettings>();
	if (Settings->MaxCachedPaths > 0)
	{
		while (Cache.Num() >= Settings->MaxCachedPaths)
		{
			auto Oldest = Cache.CreateIterator();
			FCacheKey OldKey = Oldest.Key(); double Time = Oldest.Value().Created;
			for (const auto& Entry : Cache) if (Entry.Value.Created < Time) { Time = Entry.Value.Created; OldKey = Entry.Key; }
			Cache.Remove(OldKey);
		}
		Cache.Add(Key, { Path, GetWorld()->GetTimeSeconds() });
	}
	Stats.CachedPaths = Cache.Num();
}

void UMassbilityNavigationSubsystem::DispatchRequests()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MassNavigationRequests);
	if (LastDispatchFrame == GFrameCounter) return;
	LastDispatchFrame = GFrameCounter;
	const auto* Settings = GetDefault<UMassbilityNavigationSettings>();
	const double Now = GetWorld()->GetTimeSeconds();
	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	for (auto& Pair : Agents)
	{
		auto& Agent = Pair.Value;
		if (Agent.QueryId && Now - Agent.QueryTime > FMath::Max(.1f, Settings->QueryTimeout))
		{
			if (Nav) Nav->AbortAsyncFindPathRequest(Agent.QueryId);
			Agent.QueryId = 0; Agent.Failure = EMassNavigationFailure::QueryTimeout;
			Stats.InFlight = FMath::Max(0, Stats.InFlight - 1);
		}
	}
	for (auto It = Cache.CreateIterator(); It; ++It)
		if (!UsablePath(It.Value().Path) || Now - It.Value().Created > FMath::Max(.1f, Settings->CacheLifetime)) It.RemoveCurrent();
	const int32 Budget = FMath::Max(1, Settings->MaxRequestsPerFrame);
	int32 Processed = 0, Inspected = 0;
	while (QueueHead < Queue.Num() && Processed < Budget && Inspected++ < Budget * 4
		&& Stats.InFlight < FMath::Max(1, Settings->MaxInFlightRequests))
	{
		const FRequest Request = Queue[QueueHead++];
		FAgent* Agent = Agents.Find(Request.Entity);
		if (!Agent || Agent->Revision != Request.Revision || !Agent->bQueued) continue;
		++Processed;
		Agent->bQueued = false; Stats.Queued = FMath::Max(0, Stats.Queued - 1);
		Stats.MaxQueueWaitSeconds = FMath::Max(Stats.MaxQueueWaitSeconds, Now - Agent->QueuedTime);
		if (!Prepare(*Agent)) { continue; }
		const FCacheKey Key = MakeKey(*Agent);
		if (const auto* Cached = Cache.Find(Key); Cached && AttachPath(*Agent, Cached->Path))
		{ ++Stats.CacheHits; continue; }
		FPathFindingQuery Query(this, *Agent->NavData.Get(), Agent->Feet, Agent->ProjectedGoal, Agent->Filter);
		Query.SetAllowPartialPaths(false).SetRequireNavigableEndLocation(true);
		Agent->QueryTime = Now;
		Agent->QueryId = Nav->FindPathAsync(Agent->Properties, Query,
			FNavPathQueryDelegate::CreateUObject(this, &UMassbilityNavigationSubsystem::OnPathResult, Request.Entity, Request.Revision, Key));
		if (Agent->QueryId) { ++Stats.Submitted; ++Stats.InFlight; }
		else { Agent->Failure = EMassNavigationFailure::Unreachable; }
	}
	if (QueueHead == Queue.Num()) { Queue.Reset(); QueueHead = 0; }
	else if (QueueHead > 4096 && QueueHead > Queue.Num() / 2) { Queue.RemoveAt(0, QueueHead, EAllowShrinking::No); QueueHead = 0; }
	Stats.ActiveAgents = Agents.Num(); Stats.CachedPaths = Cache.Num();
	if (Settings->bDrawPaths)
	{
		int32 Drawn = 0;
		for (const auto& Pair : Agents)
		{
			if (!UsablePath(Pair.Value.Path)) continue;
			if (Drawn++ >= FMath::Max(1, Settings->MaxDebugPaths)) break;
			const auto& Points = Pair.Value.Path->GetPathPoints();
			for (int32 I = 1; I < Points.Num(); ++I) DrawDebugLine(GetWorld(), Points[I-1].Location + FVector(0,0,10), Points[I].Location + FVector(0,0,10), FColor::Cyan, false, .1f);
		}
	}
}

void UMassbilityNavigationSubsystem::UpdateAgent(FMassEntityHandle Entity, FMassMoveIntentFragment& Intent,
	const UMassbilityNavMeshNavigationTrait* Config, const FMassUnitShapeData& Shape,
	const FTransform& Transform, const FVector& Goal, float Speed, float Dt, bool bForced, FVector& OutVelocity, bool bHoldPosition, bool bYielding)
{
	OutVelocity = FVector::ZeroVector;
	if (!Config || Goal.ContainsNaN())
	{ Cancel(Entity); Intent.bFailed = true; Intent.NavigationFailure = EMassNavigationFailure::InvalidConfiguration; return; }
	if (const FAgent* Existing = Agents.Find(Entity); Existing && Existing->OwnerSerial != Intent.OwnerSerial) Cancel(Entity);
	const double Now = GetWorld()->GetTimeSeconds();
	FAgent& Agent = Agents.FindOrAdd(Entity);
	Agent.OwnerSerial = Intent.OwnerSerial;
	Agent.Config = Config;
	Agent.Origin = Transform.GetLocation();
	Agent.Feet = Agent.Origin + Transform.GetRotation().RotateVector(Shape.LocalOffset) - FVector(0,0,Shape.GroundOffset());
	Agent.Goal = Goal;
	Agent.Properties.AgentRadius = FMath::Max(1.f, Shape.Radius);
	Agent.Properties.AgentHeight = FMath::Max(2.f, Shape.HalfHeight * 2.f);
	Agent.Properties.bCanWalk = true;
	Agent.bBoundaryActive = false;
	if (Agent.Failure != EMassNavigationFailure::None)
	{ Intent.bFailed = true; Intent.NavigationFailure = Agent.Failure; ++Stats.Failed; Cancel(Entity); return; }
	if (bForced)
	{ Agent.bForced = true; Agent.ProgressTime = Now; return; }
	const bool bForcedEnded = Agent.bForced;
	Agent.bForced = false;
	if (bForcedEnded) { Agent.Path.Reset(); Agent.ProgressTime = Now; }
	if (bHoldPosition) { Agent.ProgressTime = Now; Agent.YieldStartTime = -1; return; }
	if (bYielding)
	{
		if (Agent.YieldStartTime < 0) Agent.YieldStartTime = Now;
		// Brief crowd yielding is not a broken path. Bound the grace period so a
		// permanently blocked unit still reports the existing Stuck task failure.
		if (Now - Agent.YieldStartTime < 6.) Agent.ProgressTime = Now;
	}
	else Agent.YieldStartTime = -1;
	if (Intent.bFailed || Intent.bArrived) return;
	const bool bCanRequest = !Agent.bQueued && !Agent.QueryId && Now - Agent.LastRequestTime >= Config->RepathInterval;
	const auto RecoverPath = [&]()
	{
		Agent.Path.Reset();
		if (!bCanRequest) return;
		if (++Agent.StuckRepaths > Config->MaxStuckRepaths)
		{ Agent.Failure = EMassNavigationFailure::Stuck; return; }
		++Stats.Repaths;
		Enqueue(Entity, Agent, Now);
	};
	if (!UsablePath(Agent.Path))
	{
		Agent.Path.Reset();
		if (bCanRequest) Enqueue(Entity, Agent, Now);
		// Awaiting a first/new path must not drift under braking or separation.
		Agent.bBoundaryActive = true;
		return;
	}
	Agent.bBoundaryActive = true;
	const bool bGoalMoved = FVector::DistSquared(Agent.RequestedGoal, Goal) > FMath::Square(Config->TargetMoveThreshold);
	if (bGoalMoved && bCanRequest) { ++Stats.Repaths; Enqueue(Entity, Agent, Now); }
	const auto& Points = Agent.Path->GetPathPoints();
	// Reaching a radius through a wall, or on a different floor, is never success.
	const float GoalDistance = Intent.bUse2DDistance ? FVector::Dist2D(Agent.Feet, Goal) : FVector::Distance(Agent.Feet, Goal);
	if (GoalDistance <= Intent.StopDistance + 1.f && SegmentClear(Agent, Agent.Feet, Goal))
	{ Intent.bArrived = true; return; }
	const float CornerTolerance = FMath::Clamp(Speed * Dt * .5f, 2.f, 15.f);
	while (Agent.Corner + 1 < Points.Num()
		&& FVector::Dist2D(Agent.Feet, FMath::ClosestPointOnSegment(Agent.Feet,
			Points[Agent.Corner].Location, Points[Agent.Corner + 1].Location)) <= Config->PathDeviationDistance
		&& SegmentClear(Agent, Agent.Feet, Points[Agent.Corner + 1].Location))
	{ ++Agent.Corner; Agent.BestDistance = MAX_flt; }
	// Advance only when the new segment is also traversable; this prevents corner cutting.
	while (Agent.Corner < Points.Num() && FVector::DistSquared2D(Agent.Feet, Points[Agent.Corner].Location) <= FMath::Square(CornerTolerance))
	{
		const FVector Next = Agent.Corner + 1 < Points.Num() ? Points[Agent.Corner + 1].Location : Agent.PathGoal;
		if (!SegmentClear(Agent, Agent.Feet, Next)) break;
		++Agent.Corner; Agent.BestDistance = MAX_flt;
	}
	FVector Waypoint = Agent.Corner < Points.Num() ? Points[Agent.Corner].Location : Agent.PathGoal;
	if (Agent.Corner >= Points.Num())
	{
		if (SegmentClear(Agent, Agent.Feet, Goal)) Waypoint = Goal;
		else { RecoverPath(); return; }
	}
	const int32 Previous = FMath::Clamp(Agent.Corner - 1, 0, Points.Num() - 1);
	const float Deviation = FVector::Dist2D(Agent.Feet, FMath::ClosestPointOnSegment(Agent.Feet, Points[Previous].Location, Waypoint));
	if (Deviation > Config->PathDeviationDistance || !SegmentClear(Agent, Agent.Feet, Waypoint))
	{
		RecoverPath();
		return;
	}
	const FVector Delta = FVector(Waypoint.X - Agent.Feet.X, Waypoint.Y - Agent.Feet.Y, 0);
	const float Distance = Delta.Size();
	if (Speed <= UE_SMALL_NUMBER) { Agent.ProgressTime = Now; return; }
	if (Distance < Agent.BestDistance - 2.f)
	{ Agent.BestDistance = Distance; Agent.ProgressTime = Now; }
	if (Now - Agent.ProgressTime > Config->StuckTimeout)
	{
		if (Agent.StuckRepaths >= Config->MaxStuckRepaths)
		{ Agent.Failure = EMassNavigationFailure::Stuck; return; }
		if (bCanRequest)
		{ ++Agent.StuckRepaths; ++Stats.Repaths; Agent.Path.Reset(); Enqueue(Entity, Agent, Now); Agent.ProgressTime = Now; }
		return;
	}
	// No overshoot at corners; ground movement still owns acceleration and collision.
	OutVelocity = Delta.GetSafeNormal() * FMath::Min(Speed, Distance / FMath::Max(Dt, .001f));
}

bool UMassbilityNavigationSubsystem::ConstrainMovement(FMassEntityHandle Entity, const FVector& Feet, FVector& OutSafeOrigin) const
{
	const FAgent* Agent = Agents.Find(Entity);
	if (!Agent || !Agent->bBoundaryActive || Agent->bForced) return true;
	OutSafeOrigin = Agent->Origin;
	if (!UsablePath(Agent->Path)) return FVector::DistSquared2D(Feet, Agent->Feet) < .01;
	return SegmentClear(*Agent, Agent->Feet, Feet);
}

EMassNavigationBoundaryStatus UMassbilityNavigationSubsystem::GetBoundaryStatus(FMassEntityHandle Entity) const
{
	const FAgent* Agent = Agents.Find(Entity);
	if (!Agent || Agent->bForced) return EMassNavigationBoundaryStatus::Unavailable;
	if (!UsablePath(Agent->Path)) return EMassNavigationBoundaryStatus::WaitingForPath;
	return Agent->NavData.IsValid() ? EMassNavigationBoundaryStatus::Ready : EMassNavigationBoundaryStatus::Unavailable;
}

FMassLocalNavigationBoundary UMassbilityNavigationSubsystem::GetLocalNavigationBoundary(FMassEntityHandle Entity, float QueryRadius)
{
	FMassLocalNavigationBoundary Result;
	Result.Status = GetBoundaryStatus(Entity);
	if (Result.Status != EMassNavigationBoundaryStatus::Ready) return Result;
	FAgent* Agent = Agents.Find(Entity);
	const auto* Data = Cast<ARecastNavMesh>(Agent->NavData.Get());
	if (!Data || !FMath::IsFinite(QueryRadius) || QueryRadius <= 0)
	{ Result.Status = EMassNavigationBoundaryStatus::Unavailable; return Result; }
	TRACE_CPUPROFILER_EVENT_SCOPE(MassNavigationLocalBoundary);
	const double Now = GetWorld()->GetTimeSeconds();
	const float Range = QueryRadius;
	if (Agent->WallRange != Range || Now - Agent->WallTime > .25 + (uint32(Entity.Index) % 8) * .02
		|| FVector::DistSquared2D(Agent->WallCenter, Agent->Feet) > FMath::Square(Range * .25f))
	{
		Agent->WallRange = Range;
		Agent->WallTime = Now; Agent->WallCenter = Agent->Feet; Agent->WallSegments.Reset();
		TArray<FNavPoly> Polys;
		Data->GetPolysInBox(FBox(Agent->Feet - FVector(Range, Range, 40), Agent->Feet + FVector(Range, Range, 40)), Polys, Agent->Filter);
		// Prefer local polygons when the mesh is heavily tessellated.
		Polys.Sort([&](const FNavPoly& A, const FNavPoly& B) { return FVector::DistSquared(A.Center, Agent->Feet) < FVector::DistSquared(B.Center, Agent->Feet); });
		for (int32 I = 0; I < FMath::Min(Polys.Num(), 32); ++I)
		{
			TArray<FNavigationPortalEdge> Edges;
			Data->GetPolyWallSegments(Polys[I].Ref, Agent->Filter, nullptr, Edges);
			for (const auto& Edge : Edges) if (Edge.ToRef == INVALID_NAVNODEREF) Agent->WallSegments.Add(Edge);
		}
	}
	auto& Walls = Agent->VisibleWalls;
	Walls.Reset();
	for (const auto& Edge : Agent->WallSegments)
	{
		const FVector Point = FMath::ClosestPointOnSegment(Agent->Feet, Edge.Left, Edge.Right);
		if (FMath::Abs(Point.Z - Agent->Feet.Z) > 40) continue;
		const FVector2D Away(Agent->Feet.X - Point.X, Agent->Feet.Y - Point.Y);
		const double Distance = Away.Size();
		if (Distance > Range || Distance < .01) continue;
		// Reject boundaries belonging to a disconnected region behind another wall.
		if (!SegmentClear(*Agent, Agent->Feet, Point)) continue;
		Walls.Add({Edge.Left, Edge.Right, Distance, Away / Distance});
	}
	Walls.Sort([](const FMassNavigationBoundarySegment& A, const FMassNavigationBoundarySegment& B) { return A.Distance < B.Distance; });
	Result.AgentRadius = Data->GetConfig().AgentRadius;
	Result.Segments = MakeArrayView(Walls);
	return Result;
}
