#pragma once

#include "CoreMinimal.h"
#include "Shape/MassUnitShapeFragments.h"
#include "MassUnitShapeTrait.generated.h"

/** Asset-side geometry configuration; no per-entity UObject is created. */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, BlueprintType)
class MASSBILITY_API UMassUnitShapeTrait : public UObject
{
	GENERATED_BODY()
public:
	virtual FMassUnitShapeData CompileShape() const PURE_VIRTUAL(UMassUnitShapeTrait::CompileShape, return {};);

	UPROPERTY(EditDefaultsOnly, Category = "Shape")
	FVector LocalOffset = FVector::ZeroVector;
};

/** Zero-volume movement shape; hit queries use a small tolerance. */
UCLASS(EditInlineNew, DefaultToInstanced, BlueprintType)
class MASSBILITY_API UMassUnitPointShapeTrait : public UMassUnitShapeTrait
{
	GENERATED_BODY()
public:
	virtual FMassUnitShapeData CompileShape() const override;

	UPROPERTY(EditDefaultsOnly, Category = "Shape|Hit", meta = (ClampMin = "0"))
	float HitTolerance = 1.0f;
};

UCLASS(EditInlineNew, DefaultToInstanced, BlueprintType)
class MASSBILITY_API UMassUnitCapsuleShapeTrait : public UMassUnitShapeTrait
{
	GENERATED_BODY()
public:
	virtual FMassUnitShapeData CompileShape() const override;

	UPROPERTY(EditDefaultsOnly, Category = "Shape", meta = (ClampMin = "0"))
	float Radius = 34.0f;
	UPROPERTY(EditDefaultsOnly, Category = "Shape", meta = (ClampMin = "0"))
	float HalfHeight = 88.0f;
};
