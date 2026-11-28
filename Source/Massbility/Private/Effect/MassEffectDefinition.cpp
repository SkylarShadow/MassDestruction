// Copyright MassDestruction. All Rights Reserved.

#include "Effect/MassEffectDefinition.h"
#include "Effect/MassEffectExecution.h"

bool UMassEffectDefinition::Validate(FString& OutError) const
{
	OutError.Reset();
	if (!EffectTag.IsValid())
	{
		OutError = TEXT("EffectTag is invalid.");
		return false;
	}
	if (!FMath::IsFinite(DurationSeconds) || DurationSeconds < 0.0f || !FMath::IsFinite(PeriodSeconds) || PeriodSeconds < 0.0f)
	{
		OutError = TEXT("Duration and period must be finite non-negative values.");
		return false;
	}
	if (DurationPolicy == EMassEffectDurationPolicy::Duration && DurationSeconds <= 0.0f)
	{
		OutError = TEXT("Duration policy requires DurationSeconds greater than zero.");
		return false;
	}
	if (DurationPolicy != EMassEffectDurationPolicy::Duration && DurationSeconds > 0.0f)
	{
		OutError = TEXT("DurationSeconds is only valid for the Duration policy.");
		return false;
	}
	if (DurationPolicy == EMassEffectDurationPolicy::Instant && (!GrantedTags.IsEmpty() || !BlockedAbilityTags.IsEmpty()))
	{
		OutError = TEXT("Instant effects cannot grant persistent tags or block abilities.");
		return false;
	}
	if (StackLimit == 0)
	{
		OutError = TEXT("StackLimit must be at least one.");
		return false;
	}
	if (Modifiers.Num() > Massbility::MaxEffectModifiers)
	{
		OutError = FString::Printf(TEXT("Effect contains %d modifiers; the maximum is %d."), Modifiers.Num(), Massbility::MaxEffectModifiers);
		return false;
	}

	for (const FMassEffectModifierDefinition& Modifier : Modifiers)
	{
		if (!Modifier.AttributeTag.IsValid() || !FMath::IsFinite(Modifier.Magnitude))
		{
			OutError = TEXT("Every modifier needs a valid attribute tag and finite magnitude.");
			return false;
		}
		if (Modifier.MagnitudeSource == EMassEffectMagnitudeSource::SetByCaller && !Modifier.SetByCallerTag.IsValid())
		{
			OutError = TEXT("A SetByCaller modifier requires a valid SetByCallerTag.");
			return false;
		}
		if (DurationPolicy == EMassEffectDurationPolicy::Instant && Modifier.Timing != EMassModifierTiming::Instant)
		{
			OutError = TEXT("An instant effect can contain only Instant modifiers.");
			return false;
		}
		if (Modifier.Timing == EMassModifierTiming::Periodic && PeriodSeconds <= 0.0f)
		{
			OutError = TEXT("A Periodic modifier requires PeriodSeconds greater than zero.");
			return false;
		}
	}

    if (Executions.Num() > Massbility::MaxEffectExecutions)
    { OutError = TEXT("Too many executions."); return false; }
    // Per-stack source/context/captures are not stored. Reject reapplication rather than silently combining nonlinear calculations.
    if (!Executions.IsEmpty() && DurationPolicy != EMassEffectDurationPolicy::Instant
        && StackPolicy != EMassEffectStackPolicy::Reject)
    { OutError = TEXT("Persistent effects with executions currently require Reject stacking."); return false; }
    for (const auto& Entry : Executions)
    {
        if (!Entry.Execution || Entry.Execution->HasAnyClassFlags(CLASS_Abstract))
        { if (OutError.IsEmpty()) OutError = TEXT("Null execution strategy."); return false; }
        if (Entry.Timing == EMassExecutionTiming::Periodic && (PeriodSeconds <= 0 || DurationPolicy == EMassEffectDurationPolicy::Instant))
        { OutError = TEXT("Periodic execution requires a persistent effect with a period."); return false; }
    }
	return true;
}
