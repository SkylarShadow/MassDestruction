#include "Execution/MassGASExecution.h"
#include "AbilitySystemComponent.h"
#include "Core/MassGASSubsystem.h"
#include "Core/MassRuntimeSettings.h"
#include "Context/MassGASGameplayEffectContext.h"
#include "Effect/MassDamageExecution.h"
#include "Effect/MassDamageFormula.h"
#include "MassGAS.h"

bool FMassGASExecutionInput::ReadParameter(FGameplayTag Tag, float& Value) const
{
    const auto* Found = Spec.SetByCallerTagMagnitudes.Find(Tag);
    if (!Found) return false;
    Value = *Found;
    return FMath::IsFinite(Value);
}
bool FMassGASExecutionInput::ReadSourceAttribute(FGameplayTag Tag, float& Value) const
{
    const auto* Raw = Spec.GetContext().Get();
    if (Raw && Raw->GetScriptStruct()->IsChildOf(FMassGASGameplayEffectContext::StaticStruct()))
        return Bridge.ReadMassAttribute(static_cast<const FMassGASGameplayEffectContext*>(Raw)->SourceMassEntity, Tag, Value);
    return Bridge.ReadGASAttribute(Source, Tag, Value);
}
bool FMassGASExecutionInput::ReadTargetAttribute(FGameplayTag Tag, float& Value) const
{
    return Bridge.ReadGASAttribute(Target, Tag, Value);
}
bool UMassGASExecution::ValidateParameters(const FGameplayEffectSpec&, FString&) const { return true; }
bool UMassGASExecution::Evaluate(const FMassGASExecutionInput&, TArray<FGameplayModifierEvaluatedData>&) const { return false; }

void UMassGASExecution::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Input,
    FGameplayEffectCustomExecutionOutput& Output) const
{
    auto* Target = Input.GetTargetAbilitySystemComponent();
    const auto* Bridge = Target ? UMassGASSubsystem::Get(Target) : nullptr;
    if (!Bridge || !Target->IsOwnerActorAuthoritative()) return;
    const auto& Spec = Input.GetOwningSpec();
    FString Error;
    if (!ValidateParameters(Spec, Error))
    { UE_LOG(LogMassbilityGAS, Warning, TEXT("Execution rejected: %s"), *Error); return; }
    FMassGASExecutionInput Values{*Bridge, Spec, Input.GetSourceAbilitySystemComponent(), Target};
    TArray<FGameplayModifierEvaluatedData> Results;
    if (!Evaluate(Values, Results))
    { UE_LOG(LogMassbilityGAS, Warning, TEXT("Execution %s failed to evaluate inputs."), *GetClass()->GetName()); return; }
    for (const auto& Result : Results)
        if (!Result.Attribute.IsValid() || !Target->HasAttributeSetForAttribute(Result.Attribute)
            || !FMath::IsFinite(Result.Magnitude)) return;
    for (const auto& Result : Results) Output.AddOutputModifier(Result);
}
bool UMassGASDamageExecution::ValidateParameters(const FGameplayEffectSpec& Spec, FString& Error) const
{
    const auto* Damage = Spec.SetByCallerTagMagnitudes.Find(UMassDamageExecution::DamageParameterTag());
    float Delta;
    if (Damage && EvaluateMassBasicDamage(*Damage, Delta)) return true;
    Error = TEXT("Required Massbility.Data.Damage is missing, nonfinite or negative.");
    return false;
}
bool UMassGASDamageExecution::Evaluate(const FMassGASExecutionInput& Input,
    TArray<FGameplayModifierEvaluatedData>& Results) const
{
    float Damage = 0, Delta = 0;
    const auto Health = Input.Bridge.FindGASAttribute(GetDefault<UMassRuntimeSettings>()->HealthAttributeTag);
    if (!Health.IsValid() || !Input.ReadParameter(UMassDamageExecution::DamageParameterTag(), Damage)
        || !EvaluateMassBasicDamage(Damage, Delta)) return false;
    Results.Emplace(Health, EGameplayModOp::Additive, Delta);
    return true;
}
void UMassGASDispatchExecution::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Input,
    FGameplayEffectCustomExecutionOutput& Output) const
{
    const auto* Raw = Input.GetOwningSpec().GetContext().Get();
    auto* Target = Input.GetTargetAbilitySystemComponent();
    const auto* Bridge = Target ? UMassGASSubsystem::Get(Target) : nullptr;
    if (!Bridge || !Raw || !Raw->GetScriptStruct()->IsChildOf(FMassGASGameplayEffectContext::StaticStruct())) return;
    if (const auto* Execution = Bridge->FindExecution(static_cast<const FMassGASGameplayEffectContext*>(Raw)->ExecutionIndex))
        Execution->Execute_Implementation(Input, Output);
}
