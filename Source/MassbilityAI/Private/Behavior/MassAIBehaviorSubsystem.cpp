#include "Behavior/MassAIBehaviorSubsystem.h"
#include "Ability/MassAbilitySubsystem.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Engine/World.h"

bool UMassAIBehaviorSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
	return Type == EWorldType::Game || Type == EWorldType::PIE || Type == EWorldType::GamePreview;
}
void UMassAIBehaviorSubsystem::Deinitialize()
{
	Configs.Reset(); Traits.Reset(); Super::Deinitialize();
}
int32 UMassAIBehaviorSubsystem::Register(const UMassStateTreeBehaviorTrait& Trait,
	UMassRuntimeSubsystem& Runtime, uint16 LoadoutId, FString& Error)
{
	// Loadout is part of the key: the same configuration can be used by different unit definitions.
	for (int32 Index = 0; Index < Configs.Num(); ++Index)
		if (Configs[Index].Trait == &Trait && Configs[Index].LoadoutId == LoadoutId) return Index;
	UMassAbilitySubsystem* Abilities = GetWorld()->GetSubsystem<UMassAbilitySubsystem>();
	const FMassCompiledAbilityLoadout* Loadout = Abilities ? Abilities->FindLoadout(LoadoutId) : nullptr;
	FMassCompiledAIConfig Config;
	Config.Trait = &Trait;
	Config.LoadoutId = LoadoutId;
	const auto& Catalog = Runtime.GetRuntimeTagCatalog();
	if (!Catalog.BuildMask(Trait.Targeting.RequiredTargetTags, Config.RequiredTags, Error)
		|| !Catalog.BuildMask(Trait.Targeting.BlockedTargetTags, Config.BlockedTags, Error)) return INDEX_NONE;
	for (const auto& Binding : Trait.AbilityBindings)
	{
		int32 Found = INDEX_NONE;
		if (Loadout)
		{
			for (uint8 Slot = 0; Slot < Loadout->AbilityCount; ++Slot)
			{
				const auto* Ability = Abilities->FindAbility(Loadout->AbilityIds[Slot]);
				if (Ability && Ability->AbilityTag == Binding.Value)
				{
					if (Found != INDEX_NONE) { Error = TEXT("Ambiguous ability binding in loadout."); return INDEX_NONE; }
					Found = Slot;
				}
			}
		}
		if (!Binding.Key.IsValid() || Found == INDEX_NONE) { Error = TEXT("Ability role must resolve to exactly one granted ability."); return INDEX_NONE; }
		Config.AbilitySlots.Add(Binding.Key, static_cast<uint8>(Found));
	}
	const float Rate = Runtime.GetSimulationClock().GetTicksPerSecond();
	Config.RefreshTicks = FMath::Max(1, FMath::CeilToInt(Trait.Targeting.TargetRefreshInterval * Rate));
	Config.DecisionTicks = FMath::Max(1, FMath::CeilToInt(Trait.DecisionRefreshInterval * Rate));
	Traits.AddUnique(&Trait);
	return Configs.Add(MoveTemp(Config));
}
