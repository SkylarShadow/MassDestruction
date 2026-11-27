#include "Core/MassGASBridgeDefinition.h"
#include "Execution/MassGASExecution.h"
#include "Core/MassRuntimeSettings.h"

bool UMassGASBridgeDefinition::Validate(FString& Error) const
{
    TSet<FGameplayTag> Tags;
    TSet<UClass*> Classes;
    for (const auto& Entry : Executions)
    {
        const auto* GAS = Entry.GASExecution ? Entry.GASExecution->GetDefaultObject<UMassGASExecution>() : nullptr;
        const auto* Mass = Entry.MassExecution.Get();
        if (!Entry.ExecutionTag.IsValid() || Tags.Contains(Entry.ExecutionTag) || !GAS || !Mass
            || Classes.Contains(Entry.GASExecution.Get()) || GAS->ExecutionTag != Entry.ExecutionTag
            || Mass->ExecutionTag != Entry.ExecutionTag || !Mass->Validate(Error))
        { Error = TEXT("Invalid/duplicate execution registration or identity mismatch."); return false; }
        if (GAS->Parameters.Num() != Mass->Parameters.Num() || GAS->AttributeBindings.Num() != Mass->AttributeBindings.Num())
        { Error = TEXT("GAS/Mass execution contracts differ."); return false; }
        for (int32 I = 0; I < Mass->Parameters.Num(); ++I)
            if (GAS->Parameters[I].DataTag != Mass->Parameters[I].DataTag
                || GAS->Parameters[I].DefaultValue != Mass->Parameters[I].DefaultValue)
            { Error = TEXT("GAS/Mass parameter contracts differ."); return false; }
        for (int32 I = 0; I < Mass->AttributeBindings.Num(); ++I)
        {
            const auto& A = Mass->AttributeBindings[I]; const auto& B = GAS->AttributeBindings[I];
            if (A.AttributeTag != B.AttributeTag || A.bSource != B.bSource || A.bOptional != B.bOptional)
            { Error = TEXT("GAS/Mass attribute contracts differ."); return false; }
        }
        Tags.Add(Entry.ExecutionTag); Classes.Add(Entry.GASExecution.Get());
    }
    Tags.Reset();
    TSet<FGameplayAttribute> GASAttributes;
    for (const auto& Entry : Attributes)
    {
        if (!Entry.AttributeTag.IsValid() || !Entry.GASAttribute.IsValid()
            || Tags.Contains(Entry.AttributeTag) || GASAttributes.Contains(Entry.GASAttribute))
        { Error = TEXT("Invalid/ambiguous attribute binding."); return false; }
        Tags.Add(Entry.AttributeTag); GASAttributes.Add(Entry.GASAttribute);
    }
    for (const auto& Entry : Executions)
    {
        if (Entry.GASExecution->IsChildOf(UMassGASDamageExecution::StaticClass())
            && !Tags.Contains(GetDefault<UMassRuntimeSettings>()->HealthAttributeTag))
        { Error = TEXT("Basic damage requires a GAS binding for the configured Health attribute."); return false; }
        for (const auto& Attribute : Entry.MassExecution->AttributeBindings)
            if (!Tags.Contains(Attribute.AttributeTag))
            { Error = TEXT("Execution attribute has no GAS binding."); return false; }
    }
    return true;
}
