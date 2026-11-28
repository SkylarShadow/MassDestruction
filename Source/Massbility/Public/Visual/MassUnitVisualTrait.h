// Copyright MassDestruction. All Rights Reserved.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "MassUnitVisualTrait.generated.h"

/** Shared authoring configuration. Concrete backends live in presentation modules. */
UCLASS(Abstract, BlueprintType, EditInlineNew, DefaultToInstanced)
class MASSBILITY_API UMassUnitVisualTrait : public UObject
{

    GENERATED_BODY()
};
