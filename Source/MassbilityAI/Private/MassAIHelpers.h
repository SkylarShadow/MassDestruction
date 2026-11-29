#pragma once
#include "Ability/MassAbilitySubsystem.h"
#include "Behavior/MassAIBehaviorSubsystem.h"
#include "Behavior/MassAIFragments.h"
#include "Entity/MassFragments.h"
#include "Mass/EntityFragments.h"
#include "MassEntityManager.h"
#include "MassStateTreeExecutionContext.h"
#include "Engine/World.h"

namespace MassbilityAI
{
inline bool TargetValid(const FMassEntityManager& Manager, FMassEntityHandle Source, FMassEntityHandle Target)
{
	if (!Manager.IsEntityValid(Source) || !Manager.IsEntityValid(Target) || Source == Target) return false;
	const auto* State = Manager.GetFragmentDataPtr<FMassStateFragment>(Target);
	const auto* Team = Manager.GetFragmentDataPtr<FMassUnitFragment>(Target);
	const auto* SourceTeam = Manager.GetFragmentDataPtr<FMassUnitFragment>(Source);
	return State && Team && SourceTeam && Team->TeamId != SourceTeam->TeamId
		&& EnumHasAnyFlags(State->StateFlags, EMassStateFlags::Targetable)
		&& !EnumHasAnyFlags(State->StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead)
		&& Manager.GetFragmentDataPtr<FTransformFragment>(Target);
}
inline const FMassCompiledAbility* ResolveAbility(FMassStateTreeExecutionContext& Context, FGameplayTag Role, uint8& Slot)
{
	auto& Manager = Context.GetEntityManager();
	const auto* AI = Context.GetWorld()->GetSubsystem<UMassAIBehaviorSubsystem>();
	const auto* Abilities = Context.GetWorld()->GetSubsystem<UMassAbilitySubsystem>();
	const auto* State = Manager.GetFragmentDataPtr<FMassAIBehaviorFragment>(Context.GetEntity());
	const auto* AbilityState = Manager.GetFragmentDataPtr<FMassAbilityFragment>(Context.GetEntity());
	const auto* Config = AI && State ? AI->Find(State->ConfigId) : nullptr;
	const uint8* Binding = Config ? Config->AbilitySlots.Find(Role) : nullptr;
	const auto* Loadout = Abilities && AbilityState ? Abilities->FindLoadout(AbilityState->AbilityLoadoutId) : nullptr;
	if (!Binding || !Loadout || *Binding >= Loadout->AbilityCount) return nullptr;
	Slot = *Binding;
	return Abilities->FindAbility(Loadout->AbilityIds[Slot]);
}
inline void StopMovement(FMassStateTreeExecutionContext& Context)
{
	if (auto* Intent = Context.GetEntityManager().GetFragmentDataPtr<FMassMoveIntentFragment>(Context.GetEntity()))
	{
		Intent->Mode = EMassAIMoveMode::None;
		Intent->bArrived = false;
		Intent->bFailed = false;
		++Intent->OwnerSerial;
	}
}
}
