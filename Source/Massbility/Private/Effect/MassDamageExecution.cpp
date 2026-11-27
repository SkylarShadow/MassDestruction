#include "Effect/MassDamageExecution.h"
#include "Effect/MassDamageFormula.h"
#include "NativeGameplayTags.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_MassDamageMagnitude, "Massbility.Data.Damage");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_MassDamageExecution, "Massbility.Execution.Damage");

UMassDamageExecution::UMassDamageExecution()
{
    ExecutionTag = TAG_MassDamageExecution;
    FMassExecutionParameterDefinition Parameter;
    Parameter.DataTag = TAG_MassDamageMagnitude;
    Parameters.Add(Parameter);
}

bool UMassDamageExecution::Validate(FString& OutError) const
{
    if (!Super::Validate(OutError)) { return false; }
    if (!AttributeBindings.IsEmpty() || Parameters.Num() != 1)
    { OutError = TEXT("Basic Damage binds Health internally and requires exactly one damage parameter."); return false; }
    return true;
}

bool UMassDamageExecution::Compile(const UMassRuntimeSubsystem& Runtime, uint16 LayoutId,
    TConstArrayView<FGameplayTag> ParameterTags, FMassCompiledExecution& OutBinding, FString& OutError) const
{
    if (!Super::Compile(Runtime, LayoutId, ParameterTags, OutBinding, OutError)) { return false; }
    OutBinding.AttributeCount = 1;
    OutBinding.Attributes[0] = {EMassAttributeStorage::Vital, static_cast<uint8>(EMassVitalAttribute::Health)};
    return true;
}

bool UMassDamageExecution::Execute(const FMassExecutionParameters& Input, FMassExecutionResult& Output) const
{
    float Damage = 0;
    float Delta = 0;
    return Input.ReadParameter(0, Damage) && EvaluateMassBasicDamage(Damage, Delta) && Output.Add(0, Delta);
}
