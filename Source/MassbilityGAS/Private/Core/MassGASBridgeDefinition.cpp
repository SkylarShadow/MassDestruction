#include "Core/MassGASBridgeDefinition.h"
#include "Execution/MassGASExecution.h"

bool UMassGASBridgeDefinition::Validate(FString& Error) const
{
    TSet<UClass*> GASClasses, MassClasses;
    for (const auto& Entry : Executions)
    {
        if (!Entry.GASExecution || !Entry.MassExecution
            || Entry.GASExecution->HasAnyClassFlags(CLASS_Abstract) || Entry.MassExecution->HasAnyClassFlags(CLASS_Abstract)
            || GASClasses.Contains(Entry.GASExecution.Get()) || MassClasses.Contains(Entry.MassExecution.Get()))
        { Error = TEXT("Execution classes must be concrete, non-null and uniquely paired."); return false; }
        GASClasses.Add(Entry.GASExecution.Get()); MassClasses.Add(Entry.MassExecution.Get());
    }
    TSet<FGameplayTag> Tags;
    TSet<FGameplayAttribute> GASAttributes;
    for (const auto& Entry : Attributes)
    {
        if (!Entry.AttributeTag.IsValid() || !Entry.GASAttribute.IsValid()
            || Tags.Contains(Entry.AttributeTag) || GASAttributes.Contains(Entry.GASAttribute))
        { Error = TEXT("Invalid or ambiguous attribute binding."); return false; }
        Tags.Add(Entry.AttributeTag); GASAttributes.Add(Entry.GASAttribute);
    }
    return true;
}
