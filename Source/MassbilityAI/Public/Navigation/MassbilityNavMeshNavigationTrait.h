#pragma once
#include "Movement/MassUnitNavigationTrait.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "MassbilityNavMeshNavigationTrait.generated.h"

UCLASS(DisplayName = "NavMesh Navigation")
class MASSBILITYAI_API UMassbilityNavMeshNavigationTrait : public UMassUnitNavigationTrait
{
	GENERATED_BODY()
public:
	/** -1 selects navigation data by the unit's movement shape. Otherwise indexes Supported Agents. */
	UPROPERTY(EditAnywhere, Category = Navigation, meta = (ClampMin = "-1"))
	int32 SupportedAgentIndex = -1;
	UPROPERTY(EditAnywhere, Category = Navigation)
	TSubclassOf<UNavigationQueryFilter> QueryFilter;
	/** Projection is performed from the movement shape's feet, not the entity origin. */
	UPROPERTY(EditAnywhere, Category = Navigation)
	FVector ProjectionExtent = FVector(100, 100, 200);
	UPROPERTY(EditAnywhere, Category = Navigation, meta = (ClampMin = "0.05", Units = "s"))
	float RepathInterval = 0.5f;
	UPROPERTY(EditAnywhere, Category = Navigation, meta = (ClampMin = "1", Units = "cm"))
	float TargetMoveThreshold = 100.f;
	UPROPERTY(EditAnywhere, Category = Navigation, meta = (ClampMin = "0.1", Units = "s"))
	float StuckTimeout = 3.f;
	UPROPERTY(EditAnywhere, Category = Navigation, meta = (ClampMin = "0", ClampMax = "8"))
	int32 MaxStuckRepaths = 2;
	UPROPERTY(EditAnywhere, Category = "Navigation|Advanced", meta = (ClampMin = "1", Units = "cm"))
	float PathDeviationDistance = 200.f;
	bool Validate(FString& Error) const;
};
