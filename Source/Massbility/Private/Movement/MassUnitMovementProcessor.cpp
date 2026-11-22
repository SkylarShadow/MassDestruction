#include "Movement/MassUnitMovementProcessor.h"
#include "Movement/MassUnitMovementCollision.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Movement/MassForcedMovementFragments.h"
#include "Movement/MassForcedMovementSubsystem.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Mass/EntityFragments.h"
#include "MassExecutionContext.h"
#include "MassMovementFragments.h"
#include "Shape/MassUnitShapeFragments.h"
#include "Engine/World.h"

UMassUnitMovementProcessor::UMassUnitMovementProcessor() : MovementQuery(*this)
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
	MovementQuery.AddRequirement<FMassUnitMovementShapeFragment>(EMassFragmentAccess::ReadOnly);
	MovementQuery.AddRequirement<FMassVelocityFragment>(EMassFragmentAccess::ReadWrite);
	MovementQuery.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadWrite);
	MovementQuery.AddTagRequirement<FMassCustomMovementTag>(EMassFragmentPresence::All);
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
	MovementQuery.ForEachEntityChunk(Context, [World, Forced, Tick, Dt](FMassExecutionContext& Chunk)
	{
		const TConstArrayView<FMassStateFragment> States = Chunk.GetFragmentView<FMassStateFragment>();
		TArrayView<FMassForcedMovementFragment> ForcedStates = Chunk.GetMutableFragmentView<FMassForcedMovementFragment>();
		TArrayView<FMassUnitMovementFragment> Movements = Chunk.GetMutableFragmentView<FMassUnitMovementFragment>();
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
			if (bForced)
			{
				Forced->TickEntity(Tick, Dt, States[It], Start, ForcedState, Delta, bLastForcedTick);
			}
			else if (!bDead)
			{
				Delta = Movement.DesiredDelta;
			}
			FMassMovementResolveParams Params;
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
