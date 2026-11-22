#pragma once

#include "CoreMinimal.h"
#include "MassForcedMovementTypes.h"

class UWorld;
struct FMassUnitMovementFragment;
struct FMassUnitShapeData;

namespace MassUnitMovementCollision
{
	/** Sweep only the world collision channel; Mass entities have no blocking bodies. */
	MASSBILITY_API FMassMovementResolveResult Resolve(UWorld& World,
		const FMassMovementResolveParams& Params, const FMassUnitMovementFragment& Movement,
		const FMassUnitShapeData& Shape);
	MASSBILITY_API bool FindGround(UWorld& World, const FTransform& Transform,
		const FMassUnitMovementFragment& Movement, const FMassUnitShapeData& Shape,
		FVector& OutGroundLocation);
}
