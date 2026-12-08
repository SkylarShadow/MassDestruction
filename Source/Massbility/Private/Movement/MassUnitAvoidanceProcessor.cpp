#include "Movement/MassUnitAvoidanceProcessor.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Movement/MassUnitAvoidanceFragments.h"
#include "Movement/MassUnitNavigationStateFragment.h"
#include "Movement/MassORCA.h"
#include "Movement/MassUnitMovementCollision.h"
#include "Movement/MassForcedMovementFragments.h"
#include "Agent/MassUnitAgentFragments.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Shape/MassUnitShapeFragments.h"
#include "Mass/EntityFragments.h"
#include "MassMovementFragments.h"
#include "MassExecutionContext.h"
#include "Async/ParallelFor.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

UMassUnitAvoidanceProcessor::UMassUnitAvoidanceProcessor() : Query(*this)
{
	bAutoRegisterWithProcessingPhases = true;
	bRequiresGameThreadExecution = true;
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::Standalone | EProcessorExecutionFlags::Server);
	ExecutionOrder.ExecuteInGroup = TEXT("Massbility.Avoidance");
	ExecutionOrder.ExecuteAfter.Add(TEXT("Massbility.GroundMovement"));
	ExecutionOrder.ExecuteAfter.Add(TEXT("Massbility.FloatingMovement"));
	ExecutionOrder.ExecuteBefore.Add(TEXT("Massbility.UnitMovement"));
}

void UMassUnitAvoidanceProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>&)
{
	Query.AddRequirement<FMassUnitMovementFragment>(EMassFragmentAccess::ReadWrite);
	Query.AddRequirement<FMassUnitORCAFragment>(EMassFragmentAccess::ReadOnly, EMassFragmentPresence::Optional);
	Query.AddRequirement<FMassUnitAvoidanceFragment>(EMassFragmentAccess::ReadWrite, EMassFragmentPresence::Optional);
	Query.AddRequirement<FMassUnitNavigationStateFragment>(EMassFragmentAccess::ReadOnly, EMassFragmentPresence::Optional);
	Query.AddRequirement<FMassUnitMovementShapeFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassStateFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassVitalFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassAbilityFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassForcedMovementFragment>(EMassFragmentAccess::ReadOnly);
	Query.AddRequirement<FMassDesiredMovementFragment>(EMassFragmentAccess::ReadOnly);
}

void UMassUnitAvoidanceProcessor::Execute(FMassEntityManager&, FMassExecutionContext& Context)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MassORCAAvoidance);
	UWorld* World = Context.GetWorld();
	const auto* Runtime = World->GetSubsystem<UMassRuntimeSubsystem>();
	if (!Runtime) return;
	const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
	if (LastTick == Tick) return;
	LastTick = Tick;
	const float Dt = 1.f / Runtime->GetSimulationClock().GetTicksPerSecond();
	struct FItem { FMassORCASample Agent; TArray<FMassORCAPlane> Walls; bool bApply = false; };
	TArray<FItem> Items;
	TMap<FMassEntityHandle, int32> Indices;
	float CellSize = 1;
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		const auto Movements = Chunk.GetFragmentView<FMassUnitMovementFragment>();
		const auto ORCAs = Chunk.GetFragmentView<FMassUnitORCAFragment>();
		const auto Navigation = Chunk.GetFragmentView<FMassUnitNavigationStateFragment>();
		const auto Shapes = Chunk.GetFragmentView<FMassUnitMovementShapeFragment>();
		const auto Transforms = Chunk.GetFragmentView<FTransformFragment>();
		const auto States = Chunk.GetFragmentView<FMassStateFragment>();
		const auto Vitals = Chunk.GetFragmentView<FMassVitalFragment>();
		const auto Abilities = Chunk.GetFragmentView<FMassAbilityFragment>();
		const auto Forced = Chunk.GetFragmentView<FMassForcedMovementFragment>();
		const auto Inputs = Chunk.GetFragmentView<FMassDesiredMovementFragment>();
		const bool bOwner = Chunk.DoesArchetypeHaveTag<FMassOwnerDrivenAgentTag>();
		const bool bGround = Chunk.DoesArchetypeHaveTag<FMassUnitGroundMovementTag>();
		for (auto It = Chunk.CreateEntityIterator(); It; ++It)
		{
			if (EnumHasAnyFlags(States[It].StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead)) continue;
			const auto& M = Movements[It];
			const FMassUnitORCAFragment EmptyORCA;
			const auto& O = ORCAs.IsEmpty() ? EmptyORCA : ORCAs[It];
			const auto& Shape = Shapes[It].Shape;
			FItem& Item = Items.AddDefaulted_GetRef();
			auto& A = Item.Agent;
			A.Entity = Chunk.GetEntity(It);
			A.Center = Transforms[It].GetTransform().TransformPosition(Shape.LocalOffset);
			A.Velocity = FVector2D(M.Velocity.X, M.Velocity.Y);
			A.Preferred = FVector2D(M.DesiredDelta.X, M.DesiredDelta.Y) / Dt;
			A.Radius = FMath::Max(1.f, O.Settings.bEnabled ? O.Settings.Radius : Shape.Radius);
			A.HalfHeight = FMath::Max(A.Radius, Shape.HalfHeight);
			A.MaxSpeed = FMath::Max(0.f, Vitals[It].MoveSpeed);
			A.Settings = O.Settings;
			Item.bApply = O.Settings.bEnabled && bGround && !bOwner && !Forced[It].bActive;
			A.bReciprocal = Item.bApply && A.MaxSpeed > 0 && (Navigation.IsEmpty() || !Navigation[It].bNavigationWaiting)
				&& !Inputs[It].DesiredVelocity.IsNearlyZero() && Abilities[It].ActiveInstanceId == 0
				&& !EnumHasAnyFlags(States[It].StateFlags, EMassStateFlags::MovementBlocked);
			Item.Walls.Append(O.NavigationWalls, O.NavigationWallCount);
			if (Item.bApply && !A.bReciprocal) { A.Velocity = FVector2D::ZeroVector; A.Preferred = FVector2D::ZeroVector; }
			if (O.Settings.bEnabled) CellSize = FMath::Max(CellSize, O.Settings.NeighborDistance);
			Indices.Add(A.Entity, Items.Num() - 1);
		}
	});
	if (CellSize <= 1) return;
	const auto Cell = [CellSize](const FVector& P) { return FIntVector(FMath::FloorToInt(P.X / CellSize), FMath::FloorToInt(P.Y / CellSize), 0); };
	TMap<FIntVector, TArray<int32>> Grid;
	for (int32 I = 0; I < Items.Num(); ++I) Grid.FindOrAdd(Cell(Items[I].Agent.Center)).Add(I);
	TArray<FVector2D> Results; Results.SetNumZeroed(Items.Num());
	TArray<TArray<int32>> NeighborLists; NeighborLists.SetNum(Items.Num());
	ParallelFor(Items.Num(), [&](int32 I)
	{
		const auto& Self = Items[I].Agent;
		if (!Self.bReciprocal) return;
		TArray<TPair<double, int32>, TInlineAllocator<32>> Neighbors;
		const auto Origin = Cell(Self.Center);
		int32 Tested = 0;
		// Bound candidate work in dense cells; rotate sampling so no neighbor is starved forever.
		for (int32 C = 0; C < 9 && Tested < 128; ++C)
		{
			const int32 Offset = (C + Tick % 9) % 9;
			const auto* Bucket = Grid.Find(Origin + FIntVector(Offset % 3 - 1, Offset / 3 - 1, 0));
			if (!Bucket) continue;
			for (int32 K = 0; K < Bucket->Num() && Tested < 128; ++K)
			{
				const int32 J = (*Bucket)[(K + Tick + uint32(Self.Entity.Index)) % Bucket->Num()];
				++Tested;
				if (I == J) continue;
				const auto& Other = Items[J].Agent;
				if (FMath::Abs(Self.Center.Z - Other.Center.Z) >= Self.HalfHeight + Other.HalfHeight) continue;
				const double D = FVector::DistSquared2D(Self.Center, Other.Center);
				if (D > FMath::Square(Self.Settings.NeighborDistance)) continue;
				Neighbors.Emplace(D, J);
			}
		}
		Neighbors.Sort([](const auto& A, const auto& B) { return A.Key == B.Key ? A.Value < B.Value : A.Key < B.Key; });
		for (int32 K = 0; K < FMath::Min(Neighbors.Num(), Self.Settings.MaxNeighbors); ++K)
			NeighborLists[I].Add(Neighbors[K].Value);
	});
	ParallelFor(Items.Num(), [&](int32 I)
	{
		const auto& Self = Items[I].Agent;
		if (!Self.bReciprocal) return;
		TArray<FMassORCAPlane> Planes = Items[I].Walls;
		for (const int32 J : NeighborLists[I])
		{
			auto Other = Items[J].Agent;
			// Split only when both bounded neighbor lists actually include the pair.
			Other.bReciprocal &= NeighborLists[J].Contains(I);
			Planes.Add(MassORCA::AgentPlane(Self, Other, Dt));
		}
		const FVector2D Preferred = NeighborLists[I].IsEmpty() ? Self.Preferred : MassORCA::PassingPreference(Self.Preferred);
		if (!MassORCA::Solve(Planes, Preferred, Self.MaxSpeed, Results[I]))
		{
			// Infeasible crowds yield. Never discard wall constraints to force progress.
			Results[I] = FVector2D::ZeroVector;
		}
	});
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		auto Movements = Chunk.GetMutableFragmentView<FMassUnitMovementFragment>();
		auto Avoidance = Chunk.GetMutableFragmentView<FMassUnitAvoidanceFragment>();
		if (Avoidance.IsEmpty()) return;
		const auto Shapes = Chunk.GetFragmentView<FMassUnitMovementShapeFragment>();
		const auto Transforms = Chunk.GetFragmentView<FTransformFragment>();
		for (auto It = Chunk.CreateEntityIterator(); It; ++It)
		{
			auto& M = Movements[It]; Avoidance[It].bAvoidanceYielding = false;
			const int32* Index = Indices.Find(Chunk.GetEntity(It));
			if (!Index || !Items[*Index].bApply) continue;
			const FVector2D V = Results[*Index];
			Avoidance[It].bAvoidanceYielding = Items[*Index].Agent.bReciprocal && V.SizeSquared() < 25;
			const FVector Location = Transforms[It].GetTransform().GetLocation();
			FTransform Next = Transforms[It].GetTransform();
			Next.AddToTranslation(FVector(V.X, V.Y, 0) * Dt);
			FVector Ground;
			const float Z = MassUnitMovementCollision::FindGround(*World, Next, M, Shapes[It].Shape, Ground)
				? Ground.Z - Location.Z : M.DesiredDelta.Z;
			M.DesiredDelta = FVector(V.X * Dt, V.Y * Dt, Z);
		}
	});
}
