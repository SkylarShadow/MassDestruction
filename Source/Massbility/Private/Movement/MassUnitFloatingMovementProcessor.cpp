#include "Movement/MassUnitFloatingMovementProcessor.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "MassExecutionContext.h"
#include "MassMovementFragments.h"

UMassUnitFloatingMovementProcessor::UMassUnitFloatingMovementProcessor() : EntityQuery(*this)
{
	bAutoRegisterWithProcessingPhases = true;
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::AllNetModes);
	ExecutionOrder.ExecuteInGroup = FName(TEXT("Massbility.FloatingMovement"));
	ExecutionOrder.ExecuteBefore.Add(FName(TEXT("Massbility.UnitMovement")));
}

void UMassUnitFloatingMovementProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager)
{
	EntityQuery.AddRequirement<FMassUnitMovementFragment>(EMassFragmentAccess::ReadWrite);
	EntityQuery.AddRequirement<FMassVitalFragment>(EMassFragmentAccess::ReadOnly);
	EntityQuery.AddRequirement<FMassDesiredMovementFragment>(EMassFragmentAccess::ReadOnly);
	EntityQuery.AddTagRequirement<FMassUnitFloatingMovementTag>(EMassFragmentPresence::All);
}

void UMassUnitFloatingMovementProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
	const UWorld* World = Context.GetWorld();
	const UMassRuntimeSubsystem* Runtime = World ? World->GetSubsystem<UMassRuntimeSubsystem>() : nullptr;
	if (!Runtime) return;
	const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
	if (Tick == LastProcessedTick) return;
	LastProcessedTick = Tick;
	const float Dt = 1.0f / Runtime->GetSimulationClock().GetTicksPerSecond();
	EntityQuery.ForEachEntityChunk(Context, [Dt](FMassExecutionContext& Chunk)
	{
		TArrayView<FMassUnitMovementFragment> Movements = Chunk.GetMutableFragmentView<FMassUnitMovementFragment>();
		const TConstArrayView<FMassVitalFragment> Vitals = Chunk.GetFragmentView<FMassVitalFragment>();
		const TConstArrayView<FMassDesiredMovementFragment> Inputs = Chunk.GetFragmentView<FMassDesiredMovementFragment>();
		for (FMassExecutionContext::FEntityIterator It = Chunk.CreateEntityIterator(); It; ++It)
		{
			FMassUnitMovementFragment& Movement = Movements[It];
			Movement.DesiredVelocity = Inputs[It].DesiredVelocity;
			const FVector Desired = Movement.DesiredVelocity.GetClampedToMaxSize(FMath::Max(0.0f, Vitals[It].MoveSpeed));
			const float Rate = Desired.IsNearlyZero() ? Movement.BrakingDeceleration : Movement.Acceleration;
			const FVector Next = FMath::VInterpConstantTo(Movement.Velocity, Desired, Dt, FMath::Max(0.0f, Rate));
			Movement.DesiredDelta = Next * Dt;
		}
	});
}
