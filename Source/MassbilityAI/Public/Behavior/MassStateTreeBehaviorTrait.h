#pragma once
#include "Behavior/MassUnitBehaviorTrait.h"
#include "GameplayTagContainer.h"
#include "StateTreeReference.h"
#include "MassStateTreeBehaviorTrait.generated.h"

USTRUCT(BlueprintType)
struct MASSBILITYAI_API FMassAITargetingSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, Category = Targeting)
	bool bEnableTargetAcquisition = false;
	UPROPERTY(EditAnywhere, Category = Targeting, meta = (ClampMin = "0", Units = "cm"))
	float SenseRadius = 1500.f;
	UPROPERTY(EditAnywhere, Category = Targeting, meta = (ClampMin = "0", Units = "cm"))
	float LoseTargetRadius = 2000.f;
	UPROPERTY(EditAnywhere, Category = Targeting, meta = (ClampMin = "0.01", Units = "s"))
	float TargetRefreshInterval = 0.2f;
	UPROPERTY(EditAnywhere, Category = Targeting)
	bool bKeepCurrentTarget = true;
	UPROPERTY(EditAnywhere, Category = Targeting)
	FGameplayTagContainer RequiredTargetTags;
	UPROPERTY(EditAnywhere, Category = Targeting)
	FGameplayTagContainer BlockedTargetTags;
};

/** Derivable configuration; individual units never mutate this object. */
UCLASS(BlueprintType, Blueprintable, EditInlineNew, DefaultToInstanced)
class MASSBILITYAI_API UMassStateTreeBehaviorTrait : public UMassUnitBehaviorTrait
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = Behavior, meta = (Schema = "/Script/MassbilityAI.MassbilityStateTreeSchema"))
	FStateTreeReference StateTreeRef;
	UPROPERTY(EditAnywhere, Category = Behavior)
	FMassAITargetingSettings Targeting;
	/** Role -> AbilityTag. Resolved against this unit's granted loadout at spawn. */
	UPROPERTY(EditAnywhere, Category = Behavior)
	TMap<FGameplayTag, FGameplayTag> AbilityBindings;
	UPROPERTY(EditAnywhere, Category = Behavior, meta = (ClampMin = "0.01", Units = "s"))
	float DecisionRefreshInterval = 0.1f;

	virtual bool Validate(UMassRuntimeSubsystem& Runtime, const UMassUnitDefinition& Definition,
		bool bGrantAbilities, FString& Error) const override;
	virtual void GetRuntimeTagRequirements(FGameplayTagContainer& OutTags) const override
	{
		OutTags.AppendTags(Targeting.RequiredTargetTags);
		OutTags.AppendTags(Targeting.BlockedTargetTags);
	}
	virtual bool InitializeEntity(UMassRuntimeSubsystem& Runtime, FMassEntityManager& Manager,
		FMassEntityHandle Entity, FString& Error) const override;
};
