#pragma once

#include "CoreMinimal.h"
#include "MassEntityTypes.h"
#include "Engine/EngineTypes.h"
#include "MassUnitMovementFragments.generated.h"

/** Physical sweep shape, separate from the query-only weapon hit shape. */
USTRUCT()
struct MASSBILITY_API FMassUnitMovementFragment : public FMassFragment
{
	GENERATED_BODY()
	FVector Velocity = FVector::ZeroVector;
	FVector DesiredVelocity = FVector::ZeroVector;
	FVector DesiredDelta = FVector::ZeroVector;
	float Radius = 34.0f;
	float HalfHeight = 88.0f;
	float Acceleration = 3200.0f;
	float BrakingDeceleration = 4200.0f;
	float GroundTraceDepth = 100.0f;
	TEnumAsByte<ECollisionChannel> WorldCollisionChannel = ECC_WorldStatic;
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
