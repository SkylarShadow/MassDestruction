#include "Entity/MassUnitDefinition.h"
#include "Movement/MassUnitSeparationTrait.h"

void UMassUnitDefinition::PostLoad()
{
	Super::PostLoad();
	if (!AvoidanceTrait && SeparationTrait)
	{
		AvoidanceTrait = SeparationTrait;
		SeparationTrait = nullptr;
	}
}

const UMassUnitAvoidanceTrait* UMassUnitDefinition::GetAvoidanceTrait() const
{
	return AvoidanceTrait ? AvoidanceTrait.Get() : SeparationTrait.Get();
}
