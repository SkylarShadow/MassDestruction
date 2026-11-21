#include "Movement/MassUnitMovementTrait.h"
#include "Movement/MassUnitMovementFragments.h"
#include "MassEntityManager.h"

void UMassUnitMovementTrait::InitializeEntity(FMassEntityManager& EntityManager,
	FMassEntityHandle Entity, FMassUnitMovementFragment& Movement) const
{
	if (bOverrideMovementShape)
	{
		Movement.Radius = FMath::Max(0.0f, MovementRadius);
		Movement.HalfHeight = FMath::Max(Movement.Radius, MovementHalfHeight);
	}
	Movement.Acceleration = FMath::Max(0.0f, Acceleration);
	Movement.BrakingDeceleration = FMath::Max(0.0f, BrakingDeceleration);
	Movement.WorldCollisionChannel = WorldCollisionChannel;
}

void UMassUnitGroundMovementTrait::InitializeEntity(FMassEntityManager& EntityManager,
	FMassEntityHandle Entity, FMassUnitMovementFragment& Movement) const
{
	Super::InitializeEntity(EntityManager, Entity, Movement);
	Movement.GroundTraceDepth = FMath::Max(0.0f, GroundTraceDepth);
	EntityManager.AddTagToEntity(Entity, FMassUnitGroundMovementTag::StaticStruct());
}

void UMassUnitFloatingMovementTrait::InitializeEntity(FMassEntityManager& EntityManager,
	FMassEntityHandle Entity, FMassUnitMovementFragment& Movement) const
{
	Super::InitializeEntity(EntityManager, Entity, Movement);
	EntityManager.AddTagToEntity(Entity, FMassUnitFloatingMovementTag::StaticStruct());
}
