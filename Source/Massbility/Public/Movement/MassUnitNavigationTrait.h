#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "MassUnitNavigationTrait.generated.h"

/** Optional navigation authoring. Navigation is activated by a behavior task, never by movement. */
UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced)
class MASSBILITY_API UMassUnitNavigationTrait : public UObject
{
	GENERATED_BODY()
};
