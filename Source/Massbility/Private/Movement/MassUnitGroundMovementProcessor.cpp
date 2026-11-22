#include "Movement/MassUnitGroundMovementProcessor.h"
#include "Movement/MassUnitMovementFragments.h"
#include "Movement/MassUnitMovementCollision.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Mass/EntityFragments.h"
#include "MassExecutionContext.h"
#include "MassMovementFragments.h"
#include "Shape/MassUnitShapeFragments.h"
#include "Engine/World.h"

UMassUnitGroundMovementProcessor::UMassUnitGroundMovementProcessor() : EntityQuery(*this)
{
	bAutoRegisterWithProcessingPhases = true;
	bRequiresGameThreadExecution = true;
	ExecutionFlags = static_cast<int32>(EProcessorExecutionFlags::AllNetModes);
	ExecutionOrder.ExecuteInGroup = FName(TEXT("Massbility.GroundMovement"));
	ExecutionOrder.ExecuteBefore.Add(FName(TEXT("Massbility.UnitMovement")));
}

void UMassUnitGroundMovementProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager)
{
	EntityQuery.AddRequirement<FMassUnitMovementFragment>(EMassFragmentAccess::ReadWrite);
	EntityQuery.AddRequirement<FMassVitalFragment>(EMassFragmentAccess::ReadOnly);
	EntityQuery.AddRequirement<FTransformFragment>(EMassFragmentAccess::ReadOnly);
	EntityQuery.AddRequirement<FMassUnitMovementShapeFragment>(EMassFragmentAccess::ReadOnly);
	EntityQuery.AddRequirement<FMassDesiredMovementFragment>(EMassFragmentAccess::ReadOnly);
	EntityQuery.AddTagRequirement<FMassUnitGroundMovementTag>(EMassFragmentPresence::All);
}

void UMassUnitGroundMovementProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
	UWorld* World = Context.GetWorld();
	const UMassRuntimeSubsystem* Runtime = World ? World->GetSubsystem<UMassRuntimeSubsystem>() : nullptr;
	if (!Runtime) return;
	const uint32 Tick = Runtime->GetSimulationClock().GetCurrentTick();
	if (Tick == LastProcessedTick) return;
	LastProcessedTick = Tick;
	const float Dt = 1.0f / Runtime->GetSimulationClock().GetTicksPerSecond();
	EntityQuery.ForEachEntityChunk(Context, [World, Dt](FMassExecutionContext& Chunk)
	{
		TArrayView<FMassUnitMovementFragment> Movements = Chunk.GetMutableFragmentView<FMassUnitMovementFragment>();
		const TConstArrayView<FMassVitalFragment> Vitals = Chunk.GetFragmentView<FMassVitalFragment>();
		const TConstArrayView<FTransformFragment> Transforms = Chunk.GetFragmentView<FTransformFragment>();
		const TConstArrayView<FMassUnitMovementShapeFragment> Shapes = Chunk.GetFragmentView<FMassUnitMovementShapeFragment>();
		const TConstArrayView<FMassDesiredMovementFragment> Inputs = Chunk.GetFragmentView<FMassDesiredMovementFragment>();
		for (FMassExecutionContext::FEntityIterator It = Chunk.CreateEntityIterator(); It; ++It)
		{
			FMassUnitMovementFragment& Movement = Movements[It];
			Movement.DesiredVelocity = Inputs[It].DesiredVelocity;
			const FVector Desired = FVector(Movement.DesiredVelocity.X, Movement.DesiredVelocity.Y, 0).GetClampedToMaxSize(FMath::Max(0.0f, Vitals[It].MoveSpeed));
			const FVector Horizontal(Movement.Velocity.X, Movement.Velocity.Y, 0);
			const float Rate = Desired.IsNearlyZero() ? Movement.BrakingDeceleration : Movement.Acceleration;
			const FVector Next = FMath::VInterpConstantTo(Horizontal, Desired, Dt, FMath::Max(0.0f, Rate));
			const FVector Location = Transforms[It].GetTransform().GetLocation();
			const FVector Predicted = Location + Next * Dt;
			FVector Ground;
			FTransform PredictedTransform = Transforms[It].GetTransform();
			PredictedTransform.SetLocation(Predicted);
			const bool bGround = MassUnitMovementCollision::FindGround(*World, PredictedTransform,
				Movement, Shapes[It].Shape, Ground);
			const float DeltaZ = bGround ? Ground.Z - Location.Z : (Movement.Velocity.Z - 980.0f * Dt) * Dt;
			Movement.DesiredDelta = Next * Dt + FVector(0, 0, DeltaZ);
		}
	});
}
