#pragma once

#include "CoreMinimal.h"
#include "MassEntityTypes.h"
#include "MassUnitShapeFragments.generated.h"

/** Runtime representation only; assets select a derived shape trait, not this enum. */
enum class EMassUnitShapeKind : uint8
{
	Point,
	Capsule,
};

struct MASSBILITY_API FMassUnitShapeData
{
	FVector LocalOffset = FVector::ZeroVector;
	float Radius = 0.0f;
	float HalfHeight = 0.0f;
	float HitTolerance = 1.0f;
	EMassUnitShapeKind Kind = EMassUnitShapeKind::Point;

	float GroundOffset() const { return Kind == EMassUnitShapeKind::Capsule ? HalfHeight : 0.0f; }
	float QueryRadius() const { return Kind == EMassUnitShapeKind::Capsule ? Radius : HitTolerance; }
};

USTRUCT()
struct MASSBILITY_API FMassUnitMovementShapeFragment : public FMassFragment
{
	GENERATED_BODY()
	FMassUnitShapeData Shape;
};

USTRUCT()
struct MASSBILITY_API FMassUnitHitShapeFragment : public FMassFragment
{
	GENERATED_BODY()
	FMassUnitShapeData Shape;
};
