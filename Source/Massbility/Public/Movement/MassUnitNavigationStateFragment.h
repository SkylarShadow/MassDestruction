#pragma once
#include "MassEntityTypes.h"
#include "MassUnitNavigationStateFragment.generated.h"

USTRUCT()
struct MASSBILITY_API FMassUnitNavigationStateFragment : public FMassFragment
{
	GENERATED_BODY()
	bool bNavigationWaiting = false;
};
