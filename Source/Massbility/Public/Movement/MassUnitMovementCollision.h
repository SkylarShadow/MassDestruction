#pragma once

#include "CoreMinimal.h"
#include "MassForcedMovementTypes.h"

class UWorld;
struct FMassUnitMovementFragment;

namespace MassUnitMovementCollision
{
	/** Sweep only the world collision channel; Mass entities have no blocking bodies. */
	MASSBILITY_API FMassMovementResolveResult Resolve(UWorld& World,
		const FMassMovementResolveParams& Params, const FMassUnitMovementFragment& Movement);
	MASSBILITY_API bool FindGround(UWorld& World, const FVector& Location,
		const FMassUnitMovementFragment& Movement, FVector& OutGroundLocation);
}
