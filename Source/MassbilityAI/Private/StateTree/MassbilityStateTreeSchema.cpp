#include "StateTree/MassbilityStateTreeSchema.h"
#include "StateTree/MassAIStateTreeTasks.h"
#include "StateTree/MassAIStateTreeConditions.h"

bool UMassbilityStateTreeSchema::IsStructAllowed(const UScriptStruct* Struct) const
{
	return Struct->IsChildOf(FMassbilityTaskBase::StaticStruct()) || Struct->IsChildOf(FMassAITargetCondition::StaticStruct());
}
bool UMassbilityStateTreeSchema::IsExternalItemAllowed(const UStruct& Struct) const
{
	return Struct.IsChildOf(FMassFragment::StaticStruct()) || Struct.IsChildOf(UWorldSubsystem::StaticClass());
}
