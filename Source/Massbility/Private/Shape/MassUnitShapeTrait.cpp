#include "Shape/MassUnitShapeTrait.h"

FMassUnitShapeData UMassUnitPointShapeTrait::CompileShape() const
{
	FMassUnitShapeData Result;
	Result.LocalOffset = LocalOffset;
	Result.HitTolerance = FMath::Max(0.0f, HitTolerance);
	return Result;
}

FMassUnitShapeData UMassUnitCapsuleShapeTrait::CompileShape() const
{
	FMassUnitShapeData Result;
	Result.Kind = EMassUnitShapeKind::Capsule;
	Result.LocalOffset = LocalOffset;
	Result.Radius = FMath::Max(1.0f, Radius);
	Result.HalfHeight = FMath::Max(Result.Radius, HalfHeight);
	return Result;
}
