#include "Movement/MassUnitMovementProcessor.h"
#include "Agent/MassUnitAgentFragments.h"
#include "Movement/MassUnitMovementCollision.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Movement/MassUnitAvoidanceFragments.h"
#include "Movement/MassUnitSeparation.h"
#include "Movement/MassForcedMovementFragments.h"
#include "Movement/MassForcedMovementSubsystem.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Mass/EntityFragments.h"
#include "MassExecutionContext.h"
#include "MassMovementFragments.h"
#include "Shape/MassUnitShapeFragments.h"
#include "Engine/World.h"
#include "Async/ParallelFor.h"
#include "HAL/IConsoleManager.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace
{
	TAutoConsoleVariable<int32> SeparationCandidates(TEXT("mass.Separation.Candidates"), 64, TEXT("Maximum candidate tests per separation update."));
	TAutoConsoleVariable<int32> SeparationNeighbors(TEXT("mass.Separation.Neighbors"), 12, TEXT("Maximum overlapping neighbors per separation update."));
	TAutoConsoleVariable<int32> SeparationInterval(TEXT("mass.Separation.Interval"), 1, TEXT("Update each unit every N simulation ticks; staggered by entity index."));
}

UMassUnitMovementProcessor::UMassUnitMovementProcessor() : MovementQuery(*this), AgentQuery(*this)
{
	bAutoRegisterWithProcessingPhases = true;
	bRequiresGameThreadExecution = true;
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::AllNetModes);
	ExecutionOrder.ExecuteInGroup = FName(TEXT("Massbility.UnitMovement"));
	ExecutionOrder.ExecuteAfter.Add(FName(TEXT("Massbility.GroundMovement")));
	ExecutionOrder.ExecuteAfter.Add(FName(TEXT("Massbility.FloatingMovement")));
	ExecutionOrder.ExecuteBefore.Add(FName(TEXT("Massbility.SpatialBuild")));
}

bool UMassUnitMovementProcessor::ShouldAllowQueryBasedPruning(const bool bRuntimeMode) const
{
	return false;
}

void UMassUnitMovementProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager)
{
	MovementQuery.AddRequirement<FMassStateFragment>(EMassFragmentAccess::ReadOnly);
	MovementQuery.AddRequirement<FMassForcedMovementFragment>(EMassFragmentAccess::ReadWrite);
	MovementQuery.AddRequirement<FMassUnitMovementFragment>(EMassFragmentAccess::ReadWrite);
	MovementQuery.AddRequirement<FMassUnitSeparationFragment>(EMassFragmentAccess::ReadWrite, EMassFragmentPresence::Optional);
	MovementQuery.AddRequirement<FMassUnitMovementShapeFragment>(EMassFragmentAccess::ReadOnly);
	MovementQuery.AddRequirement<FMassVelocityFragment>(EMassFragmentAccess::ReadWrite);
	MovementQuery.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadWrite);
	MovementQuery.AddTagRequirement<FMassCustomMovementTag>(EMassFragmentPresence::All);
	AgentQuery.AddRequirement<FMassStateFragment>(EMassFragmentAccess::ReadOnly);
	AgentQuery.AddRequirement<FMassUnitMovementFragment>(EMassFragmentAccess::ReadWrite);
	AgentQuery.AddRequirement<FMassUnitSeparationFragment>(EMassFragmentAccess::ReadWrite, EMassFragmentPresence::Optional);
	AgentQuery.AddRequirement<FMassUnitMovementShapeFragment>(EMassFragmentAccess::ReadOnly);
	AgentQuery.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadOnly);
	AgentQuery.AddTagRequirement<FMassOwnerDrivenAgentTag>(EMassFragmentPresence::All);
}

void UMassUnitMovementProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
	UWorld* World = Context.GetWorld();
	UMassRuntimeSubsystem* Runtime = World ? World->GetSubsystem<UMassRuntimeSubsystem>() : nullptr;
	UMassForcedMovementSubsystem* Forced = World ? World->GetSubsystem<UMassForcedMovementSubsystem>() : nullptr;
	if (!Runtime || !Forced) return;
	const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
	if (Tick == LastProcessedTick) return;
	LastProcessedTick = Tick;
	Forced->Stats.Active = 0;
	Forced->FlushRequests(EntityManager, Context, Tick);
	const float Dt = 1.0f / Runtime->GetSimulationClock().GetTicksPerSecond();
	TRACE_CPUPROFILER_EVENT_SCOPE(MassUnitMovement);
	FMassSeparationGrid Grid;
	TArray<FMassSeparationSample> Samples;
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(MassSeparationSnapshot);
		MovementQuery.ForEachEntityChunk(Context, [&Samples](FMassExecutionContext& Chunk)
		{
			const auto Separations = Chunk.GetFragmentView<FMassUnitSeparationFragment>();
			if (Separations.IsEmpty()) return;
			const auto States = Chunk.GetFragmentView<FMassStateFragment>();
			const auto Transforms = Chunk.GetFragmentView<FTransformFragment>();
			const auto Shapes = Chunk.GetFragmentView<FMassUnitMovementShapeFragment>();
			for (auto It = Chunk.CreateEntityIterator(); It; ++It)
			{
				const auto& Settings = Separations[It].Settings;
				if (!Settings.bEnabled || Settings.bSuppressed || EnumHasAnyFlags(States[It].StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead)) continue;
				FMassSeparationSample Sample;
				Sample.Entity = Chunk.GetEntity(It);
				Sample.Center = Transforms[It].GetTransform().GetLocation()
					+ Transforms[It].GetTransform().GetRotation().RotateVector(Shapes[It].Shape.LocalOffset);
				Sample.Settings = Settings;
				Samples.Add(Sample);
			}
		});
		AgentQuery.ForEachEntityChunk(Context, [&Samples](FMassExecutionContext& Chunk)
		{
			const auto Separations = Chunk.GetFragmentView<FMassUnitSeparationFragment>();
			if (Separations.IsEmpty()) return;
			const auto States = Chunk.GetFragmentView<FMassStateFragment>();
			const auto Transforms = Chunk.GetFragmentView<FTransformFragment>();
			const auto Shapes = Chunk.GetFragmentView<FMassUnitMovementShapeFragment>();
			for (auto It = Chunk.CreateEntityIterator(); It; ++It)
			{
				const auto& Settings = Separations[It].Settings;
				if (!Settings.bEnabled || Settings.bSuppressed || EnumHasAnyFlags(States[It].StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead)) continue;
				FMassSeparationSample Sample;
				Sample.Entity = Chunk.GetEntity(It);
				Sample.Center = Transforms[It].GetTransform().GetLocation()
					+ Transforms[It].GetTransform().GetRotation().RotateVector(Shapes[It].Shape.LocalOffset);
				Sample.Settings = Settings;
				Samples.Add(Sample);
			}
		});
		Grid.Build(MoveTemp(Samples));
	}
	const int32 Interval = FMath::Clamp(SeparationInterval.GetValueOnGameThread(), 1, 16);
	const int32 Candidates = FMath::Clamp(SeparationCandidates.GetValueOnGameThread(), 1, 256);
	const int32 Neighbors = FMath::Clamp(SeparationNeighbors.GetValueOnGameThread(), 1, 64);
	TArray<FVector> Corrections;
	Corrections.SetNumZeroed(Grid.Samples.Num());
	TMap<FMassEntityHandle, int32> SampleIndices;
	SampleIndices.Reserve(Grid.Samples.Num());
	for (int32 I = 0; I < Grid.Samples.Num(); ++I) SampleIndices.Add(Grid.Samples[I].Entity, I);
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(MassSeparationSolve);
		ParallelFor(Grid.Samples.Num(), [&](int32 I)
		{
			if ((static_cast<uint32>(Grid.Samples[I].Entity.Index) + Tick) % Interval == 0)
				Corrections[I] = Grid.Solve(I, Tick, Candidates, Neighbors);
		});
	}
	AgentQuery.ForEachEntityChunk(Context, [Tick, Dt, Interval, &SampleIndices, &Corrections](FMassExecutionContext& Chunk)
	{
		auto Separations = Chunk.GetMutableFragmentView<FMassUnitSeparationFragment>();
		if (Separations.IsEmpty()) return;
		for (auto It = Chunk.CreateEntityIterator(); It; ++It)
		{
			auto& Separation = Separations[It];
			if (const int32* Index = SampleIndices.Find(Chunk.GetEntity(It)))
			{
				if ((static_cast<uint32>(Chunk.GetEntity(It).Index) + Tick) % Interval == 0)
					Separation.SeparationVelocity = Corrections[*Index];
				else Separation.SeparationVelocity *= FMath::Exp(-6.f * Dt);
			}
			else Separation.SeparationVelocity = FVector::ZeroVector;
		}
	});
	MovementQuery.ForEachEntityChunk(Context, [World, Forced, Tick, Dt, Interval, &SampleIndices, &Corrections](FMassExecutionContext& Chunk)
	{
		const TConstArrayView<FMassStateFragment> States = Chunk.GetFragmentView<FMassStateFragment>();
		TArrayView<FMassForcedMovementFragment> ForcedStates = Chunk.GetMutableFragmentView<FMassForcedMovementFragment>();
		TArrayView<FMassUnitMovementFragment> Movements = Chunk.GetMutableFragmentView<FMassUnitMovementFragment>();
		auto Separations = Chunk.GetMutableFragmentView<FMassUnitSeparationFragment>();
		const TConstArrayView<FMassUnitMovementShapeFragment> Shapes = Chunk.GetFragmentView<FMassUnitMovementShapeFragment>();
		TArrayView<FMassVelocityFragment> Velocities = Chunk.GetMutableFragmentView<FMassVelocityFragment>();
		TArrayView<FTransformFragment> Transforms = Chunk.GetMutableFragmentView<FTransformFragment>();
		for (FMassExecutionContext::FEntityIterator It = Chunk.CreateEntityIterator(); It; ++It)
		{
			const FMassEntityHandle Entity = Chunk.GetEntity(It);
			FMassUnitMovementFragment& Movement = Movements[It];
			FMassForcedMovementFragment& ForcedState = ForcedStates[It];
			const FVector Start = Transforms[It].GetTransform().GetLocation();
			const bool bDead = EnumHasAnyFlags(States[It].StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead);
			FVector Delta = FVector::ZeroVector;
			bool bLastForcedTick = false;
			const bool bForced = ForcedState.bActive;
			Movement.bForcedThisTick = bForced;
			FVector SeparationVelocity = FVector::ZeroVector;
			if (!Separations.IsEmpty())
			{
				auto& Separation = Separations[It];
				if (const int32* SampleIndex = SampleIndices.Find(Entity))
				{
					if ((static_cast<uint32>(Entity.Index) + Tick) % Interval == 0)
						Separation.SeparationVelocity = Corrections[*SampleIndex];
					else Separation.SeparationVelocity *= FMath::Exp(-6.f * Dt);
				}
				else Separation.SeparationVelocity = FVector::ZeroVector;
				SeparationVelocity = Separation.SeparationVelocity;
			}
			if (bForced)
			{
				Forced->TickEntity(Tick, Dt, States[It], Start, ForcedState, Delta, bLastForcedTick);
			}
			else if (!bDead)
			{
				Delta = Movement.DesiredDelta;
			}
			FMassMovementResolveParams Params;
			// Applied after forced/ordinary selection so knockback also participates.
			Delta += SeparationVelocity * Dt;
			Params.Entity = Entity;
			Params.CurrentLocation = Start;
			Params.CurrentRotation = Transforms[It].GetTransform().GetRotation();
			Params.DesiredDelta = Delta;
			Params.CollisionPolicy = bForced ? ForcedState.CollisionPolicy : EMassForcedMovementCollisionPolicy::Slide;
			FMassMovementResolveResult Result;
			if (!Forced->MovementAdapter
				|| !Forced->MovementAdapter->ResolveMovement(Params, Result))
			{
				Result = MassUnitMovementCollision::Resolve(*World, Params, Movement, Shapes[It].Shape);
			}
			if (Result.AppliedDelta.ContainsNaN())
			{
				Result = {};
				Result.bBlocked = true;
				Result.bFinished = true;
			}
			FTransform Next = Transforms[It].GetTransform();
			Next.AddToTranslation(Result.AppliedDelta);
			Transforms[It].SetTransform(Next);
			Movement.Velocity = Result.AppliedDelta / Dt;
			Velocities[It].Value = Movement.Velocity;
			Movement.DesiredDelta = FVector::ZeroVector;
			if (bForced && (bLastForcedTick || Result.bFinished || bDead))
			{
				ForcedState.Reset();
				++Forced->Stats.Completed;
			}
			if (bForced && Result.bBlocked) ++Forced->Stats.Blocked;
		}
	});
}
