#pragma once
#include "MassEntityTypes.h"
#include "MassBehaviorFragments.generated.h"

/** Behavior owns targeting and active ability decisions; legacy automatic processors exclude these units. */
USTRUCT()
struct MASSBILITY_API FMassAIControlledTag : public FMassTag
{
	GENERATED_BODY()
};
