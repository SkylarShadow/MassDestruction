#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Movement/MassUnitSeparation.h"
#include "Movement/MassUnitAvoidanceTrait.h"
#include "MassUnitSeparationTrait.generated.h"

UCLASS(EditInlineNew, DefaultToInstanced, BlueprintType)
class MASSBILITY_API UMassUnitSeparationTrait : public UMassUnitAvoidanceTrait
{
	GENERATED_BODY()
public:
	/** Zero inherits MovementShape radius. Point shapes need an explicit radius. */
	UPROPERTY(EditDefaultsOnly, Category="Separation", meta=(ClampMin="0"))
	float Radius = 0;
	/** Zero inherits movement half-height, falling back to the separation radius. */
	UPROPERTY(EditDefaultsOnly, Category="Separation", meta=(ClampMin="0"))
	float HalfHeight = 0;
	UPROPERTY(EditDefaultsOnly, Category="Separation", meta=(ClampMin="0"))
	float Strength = 6;
	UPROPERTY(EditDefaultsOnly, Category="Separation", meta=(ClampMin="0"))
	float MaxSpeed = 120;
	/** Zero is immovable by separation, but still pushes movable neighbors. */
	UPROPERTY(EditDefaultsOnly, Category="Separation", meta=(ClampMin="0"))
	float PushWeight = 1;
	/** Allowed overlap as a fraction of combined radii. */
	UPROPERTY(EditDefaultsOnly, Category="Separation", meta=(ClampMin="0", ClampMax="0.9"))
	float Tolerance = 0.1f;

	FMassUnitSeparationData Compile(float ShapeRadius, float ShapeHalfHeight) const
	{
		FMassUnitSeparationData Result;
		Result.Radius = FMath::Max(0.f, Radius > 0 ? Radius : ShapeRadius);
		Result.HalfHeight = FMath::Max(Result.Radius, HalfHeight > 0 ? HalfHeight : ShapeHalfHeight);
		Result.Strength = FMath::Max(0.f, Strength);
		Result.MaxSpeed = FMath::Max(0.f, MaxSpeed);
		Result.PushWeight = FMath::Max(0.f, PushWeight);
		Result.Tolerance = FMath::Clamp(Tolerance, 0.f, .9f);
		Result.bEnabled = Result.Radius > 0;
		return Result;
	}
};
