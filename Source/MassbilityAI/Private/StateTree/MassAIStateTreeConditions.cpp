#include "StateTree/MassAIStateTreeConditions.h"
#include "MassAIHelpers.h"

bool FMassAITargetCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	auto& Mass = static_cast<FMassStateTreeExecutionContext&>(Context);
	auto& Manager = Mass.GetEntityManager();
	const auto Source = Mass.GetEntity();
	const auto Target = Manager.GetFragmentDataChecked<FMassTargetFragment>(Source).Target;
	bool bValid = MassbilityAI::TargetValid(Manager, Source, Target);
	if (bTestDistance && (!FMath::IsFinite(Distance) || Distance < 0.f)) return false;
	if (bValid && bTestDistance)
	{
		const FVector A = Manager.GetFragmentDataChecked<FTransformFragment>(Source).GetTransform().GetLocation();
		const FVector B = Manager.GetFragmentDataChecked<FTransformFragment>(Target).GetTransform().GetLocation();
		bValid = (bUse2DDistance ? FVector::DistSquared2D(A, B) : FVector::DistSquared(A, B)) <= FMath::Square(Distance);
	}
	if (bValid && AbilityRole.IsValid())
	{
		uint8 Slot = 0;
		const auto* Ability = MassbilityAI::ResolveAbility(Mass, AbilityRole, Slot);
		if (!Ability) bValid = false;
		else
		{
			const FVector A = Manager.GetFragmentDataChecked<FTransformFragment>(Source).GetTransform().GetLocation();
			const FVector B = Manager.GetFragmentDataChecked<FTransformFragment>(Target).GetTransform().GetLocation();
			const auto& Tags = Manager.GetFragmentDataChecked<FMassStateFragment>(Target).RuntimeTags;
			bValid = (Ability->bUse2DDistance ? FVector::DistSquared2D(A, B) : FVector::DistSquared(A, B)) <= Ability->RangeSquared
				&& Tags.ContainsAll(Ability->RequiredTargetTags) && !Tags.ContainsAny(Ability->BlockedTargetTags);
		}
	}
	return bValid != bInvert;
}
