#include "Behavior/MassStateTreeBehaviorTrait.h"
#include "Behavior/MassAIBehaviorSubsystem.h"
#include "Behavior/MassAIFragments.h"
#include "StateTree/MassbilityStateTreeSchema.h"
#include "StateTree/MassAIStateTreeTasks.h"
#include "StateTree/MassAIStateTreeConditions.h"
#include "Ability/MassAbilityDefinition.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassUnitDefinition.h"
#include "Entity/MassFragments.h"
#include "MassEntityManager.h"
#include "MassEntityView.h"
#include "StateTree.h"
#include "Engine/World.h"
#include "Navigation/MassbilityNavMeshNavigationTrait.h"
#include "Movement/MassUnitMovementTrait.h"

bool UMassStateTreeBehaviorTrait::Validate(UMassRuntimeSubsystem& Runtime,
	const UMassUnitDefinition& Definition, bool bGrantAbilities, FString& Error) const
{
	const UStateTree* Tree = StateTreeRef.GetStateTree();
	if (!Tree || !Tree->IsReadyToRun() || !Tree->GetSchema() || !Tree->GetSchema()->IsA<UMassbilityStateTreeSchema>())
	{ Error = TEXT("Select and compile a StateTree using the Massbility Behavior schema."); return false; }
	if (!FMath::IsFinite(DecisionRefreshInterval) || DecisionRefreshInterval <= 0.f || DecisionRefreshInterval > 60.f
		|| !FMath::IsFinite(Targeting.TargetRefreshInterval) || Targeting.TargetRefreshInterval <= 0.f || Targeting.TargetRefreshInterval > 60.f
		|| !FMath::IsFinite(Targeting.SenseRadius) || Targeting.SenseRadius < 0.f
		|| !FMath::IsFinite(Targeting.LoseTargetRadius) || Targeting.LoseTargetRadius < Targeting.SenseRadius)
	{ Error = TEXT("Invalid AI ranges or intervals (intervals must be in (0, 60] seconds)."); return false; }
	for (const auto& Binding : AbilityBindings)
	{
		int32 Count = 0;
		if (bGrantAbilities) for (const UMassAbilityDefinition* Ability : Definition.GetAbilities())
			if (Ability && Ability->GetAbilityTag() == Binding.Value) ++Count;
		if (!Binding.Key.IsValid() || !Binding.Value.IsValid() || Count != 1)
		{ Error = TEXT("Every ability binding must resolve to exactly one granted ability."); return false; }
	}
	for (int32 Index = 0; Index < Tree->GetNodes().Num(); ++Index)
	{
		const FConstStructView Node = Tree->GetNode(Index);
		FGameplayTag Role;
		if (const auto* Navigate = Node.GetPtr<FMassAINavigateTask>())
		{
			const auto* Nav = Cast<UMassbilityNavMeshNavigationTrait>(Definition.GetNavigationTrait());
			if (!Definition.GetMovementTrait() || !Definition.GetMovementTrait()->IsA<UMassUnitGroundMovementTrait>() || !Nav)
			{ Error = TEXT("Navigate To requires Ground Movement and a NavMesh Navigation trait on the unit definition."); return false; }
			if (Navigate->Mode != EMassAIMoveMode::Location && Navigate->Mode != EMassAIMoveMode::Target)
			{ Error = TEXT("Navigate To supports Location or Target mode only."); return false; }
			if (!Nav->Validate(Error)) return false;
		}
		if (const auto* Move = Node.GetPtr<FMassAIMoveTask>())
		{
			if (!Definition.GetMovementTrait()) { Error = TEXT("Move task requires a MovementTrait."); return false; }
			Role = Move->AbilityRole;
		}
		if (const auto* Attack = Node.GetPtr<FMassAIAbilityTask>())
		{
			Role = Attack->AbilityRole;
			if (!Role.IsValid()) { Error = TEXT("Activate Ability task requires an ability role."); return false; }
		}
		if (const auto* Condition = Node.GetPtr<FMassAITargetCondition>()) Role = Condition->AbilityRole;
		if (Role.IsValid() && !AbilityBindings.Contains(Role)) { Error = TEXT("Tree references an unbound ability role."); return false; }
		if (Node.GetPtr<FMassAIAcquireTargetTask>() && !Targeting.bEnableTargetAcquisition)
		{ Error = TEXT("Acquire Target task requires target acquisition enabled."); return false; }
	}
	FMassTagMask Mask;
	return Runtime.GetRuntimeTagCatalog().BuildMask(Targeting.RequiredTargetTags, Mask, Error)
		&& Runtime.GetRuntimeTagCatalog().BuildMask(Targeting.BlockedTargetTags, Mask, Error);
}

bool UMassStateTreeBehaviorTrait::InitializeEntity(UMassRuntimeSubsystem& Runtime,
	FMassEntityManager& Manager, FMassEntityHandle Entity, FString& Error) const
{
	auto* AI = Runtime.GetWorld()->GetSubsystem<UMassAIBehaviorSubsystem>();
	if (!AI) { Error = TEXT("Missing AI subsystem."); return false; }
	const uint16 Loadout = Manager.GetFragmentDataChecked<FMassAbilityFragment>(Entity).AbilityLoadoutId;
	const int32 ConfigId = AI->Register(*this, Runtime, Loadout, Error);
	if (ConfigId == INDEX_NONE) return false;
	const UScriptStruct* Types[] = { FMassAIBehaviorFragment::StaticStruct(), FMassMoveIntentFragment::StaticStruct() };
	Manager.AddFragmentListToEntity(Entity, MakeArrayView(Types));
	// Validate external requirements before the first execution; a custom C++ node may add requirements.
	FMassEntityView View(Manager, Entity);
	for (const auto& Desc : StateTreeRef.GetStateTree()->GetExternalDataDescs())
	{
		if (Desc.Requirement != EStateTreeExternalDataRequirement::Required || !Desc.Struct) continue;
		if (Desc.Struct->IsChildOf(FMassFragment::StaticStruct()))
		{
			if (!View.GetFragmentDataStruct(CastChecked<UScriptStruct>(Desc.Struct)).IsValid())
			{ Error = FString::Printf(TEXT("Missing behavior fragment: %s"), *Desc.Struct->GetName()); return false; }
		}
		else if (Desc.Struct->IsChildOf(UWorldSubsystem::StaticClass())
			&& !Runtime.GetWorld()->GetSubsystemBase(const_cast<UClass*>(CastChecked<UClass>(Desc.Struct))))
		{ Error = TEXT("Missing behavior subsystem."); return false; }
	}
	auto& State = Manager.GetFragmentDataChecked<FMassAIBehaviorFragment>(Entity);
	State.ConfigId = ConfigId;
	State.LastDecisionTick = Runtime.GetSimulationClock().GetCurrentTick();
	State.NextDecisionTick = State.LastDecisionTick;
	Manager.GetFragmentDataChecked<FMassTargetFragment>(Entity).NextRefreshTick = State.LastDecisionTick
		+ static_cast<uint32>(Entity.Index) % AI->Find(ConfigId)->RefreshTicks;
	return true;
}
