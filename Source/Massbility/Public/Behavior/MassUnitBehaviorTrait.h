#pragma once

#include "CoreMinimal.h"
#include "Mass/EntityHandle.h"
#include "UObject/Object.h"
#include "GameplayTagContainer.h"
#include "MassUnitBehaviorTrait.generated.h"

class UMassRuntimeSubsystem;
class UMassUnitDefinition;
struct FMassEntityManager;

/** Shared authoring configuration. Mutable per-unit state belongs in fragments, never on this object. */
UCLASS(Abstract, BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class MASSBILITY_API UMassUnitBehaviorTrait : public UObject
{
	GENERATED_BODY()
public:
	/** Only tags used as runtime masks; ability-role identifiers must not consume runtime tag bits. */
	virtual void GetRuntimeTagRequirements(FGameplayTagContainer& OutTags) const {}
	/** Called before allocating an entity. Implementations may register immutable world-local configuration. */
	virtual bool Validate(UMassRuntimeSubsystem& Runtime, const UMassUnitDefinition& Definition,
		bool bGrantAbilities, FString& Error) const PURE_VIRTUAL(UMassUnitBehaviorTrait::Validate, return false;);
	/** Called outside processing after base fragments are initialized. Add required composition and runtime data. */
	virtual bool InitializeEntity(UMassRuntimeSubsystem& Runtime, FMassEntityManager& Manager,
		FMassEntityHandle Entity, FString& Error) const PURE_VIRTUAL(UMassUnitBehaviorTrait::InitializeEntity, return false;);
};
