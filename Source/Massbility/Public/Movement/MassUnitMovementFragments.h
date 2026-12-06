#pragma once

#include "CoreMinimal.h"
#include "MassEntityTypes.h"
#include "Engine/EngineTypes.h"
#include "Movement/MassUnitSeparation.h"
#include "MassUnitMovementFragments.generated.h"

/** Physical sweep shape, separate from the query-only weapon hit shape. */
USTRUCT()
struct MASSBILITY_API FMassUnitMovementFragment : public FMassFragment
{
	GENERATED_BODY()
	FVector Velocity = FVector::ZeroVector;
	FMassUnitSeparationData Separation;
	FVector SeparationVelocity = FVector::ZeroVector;
	FVector DesiredVelocity = FVector::ZeroVector;
	FVector DesiredDelta = FVector::ZeroVector;
	/** Includes the last forced step, even when its active state was cleared during movement. */
	bool bForcedThisTick = false;
	float Acceleration = 3200.0f;
	float BrakingDeceleration = 4200.0f;
	float GroundTraceDepth = 100.0f;
	TEnumAsByte<ECollisionChannel> WorldCollisionChannel = ECC_WorldStatic;
	/** Set only for a Definition-backed Actor agent; world sweeps must not hit its own Actor. */
	TWeakObjectPtr<AActor> OwnerActor;
};

USTRUCT()
struct FMassUnitGroundMovementTag : public FMassTag
{
	GENERATED_BODY()
};

USTRUCT()
struct FMassUnitFloatingMovementTag : public FMassTag
{
	GENERATED_BODY()
};
