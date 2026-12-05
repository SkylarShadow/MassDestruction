#pragma once

#include "MassEntityTypes.h"
#include "MassUnitAgentFragments.generated.h"

/** Entity position and presentation are owned by an Actor. */
USTRUCT()
struct MASSBILITY_API FMassOwnerDrivenAgentTag : public FMassTag
{
	GENERATED_BODY()
};

/** Prevents the ISM presentation backend from duplicating the owning Actor. */
USTRUCT()
struct MASSBILITY_API FMassActorPresentationTag : public FMassTag
{
	GENERATED_BODY()
};

/** Effects may still change non-vital attributes, but cannot change health. */
USTRUCT()
struct MASSBILITY_API FMassAgentHealthDisabledTag : public FMassTag
{
	GENERATED_BODY()
};
