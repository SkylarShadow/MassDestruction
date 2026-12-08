#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "MassUnitAvoidanceTrait.generated.h"

/** Authoring policy. Null on the definition disables local avoidance. */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, BlueprintType)
class MASSBILITY_API UMassUnitAvoidanceTrait : public UObject
{
	GENERATED_BODY()
};

UCLASS(EditInlineNew, DefaultToInstanced, meta=(DisplayName="ORCA Avoidance"))
class MASSBILITY_API UMassUnitORCAAvoidanceTrait : public UMassUnitAvoidanceTrait
{
	GENERATED_BODY()
public:
	/** Zero inherits the movement shape. A positive radius cannot shrink the physical shape. */
	UPROPERTY(EditDefaultsOnly, Category="Avoidance", meta=(ClampMin="0", Units="cm"))
	float Radius = 0;
	UPROPERTY(EditDefaultsOnly, Category="Avoidance", meta=(ClampMin="1", Units="cm"))
	float NeighborDistance = 400;
	UPROPERTY(EditDefaultsOnly, Category="Avoidance", meta=(ClampMin="1", ClampMax="32"))
	int32 MaxNeighbors = 12;
	UPROPERTY(EditDefaultsOnly, Category="Avoidance", meta=(ClampMin="0.1", Units="s"))
	float TimeHorizon = 1.5f;
	UPROPERTY(EditDefaultsOnly, Category="Avoidance", meta=(ClampMin="0.1", Units="s"))
	float WallTimeHorizon = .5f;
};
