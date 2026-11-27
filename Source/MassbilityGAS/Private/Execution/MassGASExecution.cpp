#include "Execution/MassGASExecution.h"
#include "AbilitySystemComponent.h"
#include "Core/MassGASSubsystem.h"
#include "Core/MassRuntimeSettings.h"
#include "Context/MassGASGameplayEffectContext.h"
#include "Effect/MassDamageExecution.h"
#include "Effect/MassDamageFormula.h"

bool FMassGASExecutionInput::ReadParameter(FGameplayTag Tag, float& Value) const
{
    if (const float* Found = Spec.SetByCallerTagMagnitudes.Find(Tag))
    { Value = *Found; return FMath::IsFinite(Value); }
    return false;
}

bool FMassGASExecutionInput::ReadAttribute(FGameplayTag Tag, bool bSource, float& Value) const
{
    const auto* Raw = Spec.GetContext().Get();
    if (bSource && Raw && Raw->GetScriptStruct()->IsChildOf(FMassGASGameplayEffectContext::StaticStruct()))
    {
        const auto& Snapshot = static_cast<const FMassGASGameplayEffectContext*>(Raw)->SourceSnapshot;
        if (Snapshot.bSourceCaptured)
        {
            for (uint8 I = 0; I < Snapshot.SourceAttributeCount; ++I)
                if (Snapshot.SourceAttributeTags[I] == Tag)
                { Value = Snapshot.SourceAttributeValues[I]; return FMath::IsFinite(Value); }
            return false;
        }
    }
    return Bridge.ReadGASAttribute(bSource ? Source : Target, Tag, Value);
}

bool UMassGASExecution::Evaluate(const FMassGASExecutionInput&, TArray<FGameplayModifierEvaluatedData>&) const
{
    return false;
}

void UMassGASExecution::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& Input,
    FGameplayEffectCustomExecutionOutput& Output) const
{
    auto* Target = Input.GetTargetAbilitySystemComponent();
    const auto* Bridge = Target ? UMassGASSubsystem::Get(Target) : nullptr;
    if (!Bridge || !Target->IsOwnerActorAuthoritative()) return;
    FGameplayEffectSpec Spec(Input.GetOwningSpec());
    for (const auto& Parameter : Parameters)
        if (!Spec.SetByCallerTagMagnitudes.Contains(Parameter.DataTag))
            Spec.SetSetByCallerMagnitude(Parameter.DataTag, Parameter.DefaultValue);
    FMassGASExecutionInput Values{*Bridge, Spec, Input.GetSourceAbilitySystemComponent(), Target};
    for (const auto& Attribute : AttributeBindings)
    {
        float Value = 0;
        if (!Values.ReadAttribute(Attribute.AttributeTag, Attribute.bSource, Value) && !Attribute.bOptional) return;
    }
    TArray<FGameplayModifierEvaluatedData> Results;
    if (!Evaluate(Values, Results)) return;
    for (const auto& Result : Results)
        if (!Result.Attribute.IsValid() || !Target->HasAttributeSetForAttribute(Result.Attribute)
            || !FMath::IsFinite(Result.Magnitude)) return;
    for (const auto& Result : Results) Output.AddOutputModifier(Result);
}

UMassGASDamageExecution::UMassGASDamageExecution()
{
    const auto* Mass = GetDefault<UMassDamageExecution>();
    ExecutionTag = Mass->ExecutionTag;
    Parameters = Mass->Parameters;
}

bool UMassGASDamageExecution::Evaluate(const FMassGASExecutionInput& Input,
    TArray<FGameplayModifierEvaluatedData>& Results) const
{
    if (Parameters.Num() != 1) return false;
    float Damage = 0, Delta = 0;
    const auto Health = Input.Bridge.FindGASAttribute(GetDefault<UMassRuntimeSettings>()->HealthAttributeTag);
    if (!Health.IsValid() || !Input.ReadParameter(Parameters[0].DataTag, Damage)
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
    const auto* Context = static_cast<const FMassGASGameplayEffectContext*>(Raw);
    if (const auto* Execution = Bridge->FindExecution(Context->SemanticTag))
        Execution->Execute_Implementation(Input, Output);
}
