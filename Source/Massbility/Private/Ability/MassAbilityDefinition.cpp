// Copyright MassDestruction. All Rights Reserved.

#include "Ability/MassAbilityDefinition.h"

bool UMassAbilityDefinition::Validate(FString& OutError) const
{
	OutError.Reset();
	if (!AbilityTag.IsValid())
	{
		OutError = TEXT("AbilityTag is invalid.");
		return false;
	}
	if (!FMath::IsFinite(CooldownSeconds) || CooldownSeconds < 0.0f || !FMath::IsFinite(Range) || Range < 0.0f)
	{
		OutError = TEXT("Cooldown and range must be finite non-negative values.");
		return false;
	}
	if (!FMath::IsFinite(MaxDurationSeconds) || MaxDurationSeconds < 0.0f
		|| Events.Num() > Massbility::MaxAbilityEvents)
	{
		OutError = TEXT("Invalid maximum duration or too many ability events.");
		return false;
	}
	if (Events.IsEmpty() && (Outputs.IsEmpty() || Outputs.Num() > Massbility::MaxAbilityOutputs))
	{
		OutError = FString::Printf(TEXT("Ability needs 1..%d outputs."), Massbility::MaxAbilityOutputs);
		return false;
	}
	if (!Events.IsEmpty() && !Outputs.IsEmpty())
	{
		OutError = TEXT("Event-driven abilities must place outputs on their action, not on the legacy Outputs field.");
		return false;
	}
	TSet<FGameplayTag> EventTags;
	uint8 OnBeginCount = 0;
	for (const FMassAbilityEventDefinition& Event : Events)
	{
		if (!Event.EventTag.IsValid() || EventTags.Contains(Event.EventTag)
			|| (EndEventTag.IsValid() && Event.EventTag == EndEventTag)
			|| !FMath::IsFinite(Event.DelaySeconds) || Event.DelaySeconds < 0.0f
			|| (Event.Trigger == EMassAbilityEventTrigger::AfterSimulationTime && Event.DelaySeconds > MaxDurationSeconds)
			|| !Event.Action || !Cast<UMassAbilityAction_ApplyOutputs>(Event.Action))
		{
			OutError = TEXT("Each event needs a unique tag, valid delay and an ApplyOutputs action.");
			return false;
		}
		EventTags.Add(Event.EventTag);
		OnBeginCount += Event.Trigger == EMassAbilityEventTrigger::OnBegin ? 1 : 0;
		const UMassAbilityAction_ApplyOutputs* Action = CastChecked<UMassAbilityAction_ApplyOutputs>(Event.Action);
		if (Action->GetOutputs().IsEmpty() || Action->GetOutputs().Num() > Massbility::MaxAbilityOutputs)
		{
			OutError = TEXT("An ApplyOutputs action needs 1..4 outputs.");
			return false;
		}
	}
	if (OnBeginCount > 1)
	{
		OutError = TEXT("Only one OnBegin event is supported so activation remains atomic.");
		return false;
	}
	if (!Events.IsEmpty() && MaxDurationSeconds <= 0.0f)
	{
		OutError = TEXT("Event-driven abilities require a positive maximum duration.");
		return false;
	}
	const auto ValidateOutputs = [&OutError](const TArray<FMassAbilityOutputDefinition>& SourceOutputs) -> bool
	{
	for (const FMassAbilityOutputDefinition& Output : SourceOutputs)
	{
		if (!FMath::IsFinite(Output.MagnitudeScale) || Output.MagnitudeScale <= 0.0f)
		{
			OutError = TEXT("Output MagnitudeScale must be finite and positive.");
			return false;
		}
		if (Output.Type == EMassAbilityOutputType::Effect && !Output.Effect)
		{
			OutError = TEXT("Effect output requires an Effect Definition.");
			return false;
		}
		if (Output.SetByCallerValues.Num() > Massbility::MaxEffectSetByCallerValues)
		{
			OutError = FString::Printf(TEXT("An output supports at most %d SetByCaller values."), Massbility::MaxEffectSetByCallerValues);
			return false;
		}
		for (const FMassEffectSetByCallerValue& Value : Output.SetByCallerValues)
		{
			if (!Value.DataTag.IsValid() || !FMath::IsFinite(Value.Value))
			{
				OutError = TEXT("Every output SetByCaller value needs a valid tag and finite value.");
				return false;
			}
		}
		if (Output.Type == EMassAbilityOutputType::Damage && (!FMath::IsFinite(Output.Damage) || Output.Damage <= 0.0f))
		{
			OutError = TEXT("Damage output requires a finite positive Damage value.");
			return false;
		}
		if (Output.Type == EMassAbilityOutputType::Damage && !Output.SemanticTag.IsValid())
		{
			OutError = TEXT("Damage output requires a valid SemanticTag for cross-runtime routing.");
			return false;
		}
	}
	return true;
	};
	if (!ValidateOutputs(Outputs))
	{
		return false;
	}
	for (const FMassAbilityEventDefinition& Event : Events)
	{
		if (!ValidateOutputs(CastChecked<UMassAbilityAction_ApplyOutputs>(Event.Action)->GetOutputs()))
		{
			return false;
		}
	}
	return true;
}
