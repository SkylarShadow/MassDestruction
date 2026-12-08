#pragma once
#include "CoreMinimal.h"
#include "MassEntityTypes.h"
#include "Movement/MassORCAData.h"
#include "Movement/MassUnitSeparationData.h"
#include "MassUnitAvoidanceFragments.generated.h"

enum class EMassUnitAvoidanceMode : uint8 { Separation, ORCA };

USTRUCT()
struct MASSBILITY_API FMassUnitAvoidanceFragment : public FMassFragment
{
	GENERATED_BODY()
	EMassUnitAvoidanceMode Mode = EMassUnitAvoidanceMode::Separation;
	bool bAvoidanceYielding = false;
};

USTRUCT()
struct MASSBILITY_API FMassUnitSeparationFragment : public FMassFragment
{
	GENERATED_BODY()
	FMassUnitSeparationData Settings;
	FVector SeparationVelocity = FVector::ZeroVector;
};

USTRUCT()
struct MASSBILITY_API FMassUnitORCAFragment : public FMassFragment
{
	GENERATED_BODY()
	FMassORCASettings Settings;
	FMassORCAPlane NavigationWalls[16];
	uint8 NavigationWallCount = 0;
};
